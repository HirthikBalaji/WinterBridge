#include "arch.h"
#include "kernel.h"
#include "printk.h"
#include "memory.h"
#include "scheduler.h"

#define PIC1_CMD  0x20
#define PIC1_DATA 0x21
#define PIC2_CMD  0xA0
#define PIC2_DATA 0xA1
#define PIC_EOI   0x20

typedef struct __attribute__((packed)) {
    uint16_t offset_low;
    uint16_t selector;
    uint8_t  ist;
    uint8_t  type_attr;
    uint16_t offset_mid;
    uint32_t offset_high;
    uint32_t zero;
} idt_entry_t;

typedef struct __attribute__((packed)) {
    uint16_t limit;
    uint64_t base;
} idtr_t;

typedef struct __attribute__((packed)) {
    uint64_t r15, r14, r13, r12, r11, r10, r9, r8;
    uint64_t rbp, rdi, rsi, rdx, rcx, rbx, rax;
    uint64_t vector;
    uint64_t error_code;
    uint64_t rip;
    uint64_t cs;
    uint64_t rflags;
    uint64_t rsp;
    uint64_t ss;
} x86_64_interrupt_frame_t;

extern uint64_t isr_stub_table[48];

static idt_entry_t g_idt[256];
static idtr_t g_idtr;

static const char *g_exception_names[32] = {
    "Division By Zero", "Debug", "Non-Maskable Interrupt", "Breakpoint",
    "Overflow", "Bound Range Exceeded", "Invalid Opcode", "Device Not Available",
    "Double Fault", "Coprocessor Segment Overrun", "Invalid TSS", "Segment Not Present",
    "Stack-Segment Fault", "General Protection Fault", "Page Fault", "Reserved",
    "x87 Floating-Point", "Alignment Check", "Machine Check", "SIMD Floating-Point",
    "Virtualization", "Control Protection", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Reserved",
    "Hypervisor Injection", "VMM Communication", "Security Exception", "Reserved"
};

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile ("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline void io_wait(void) {
    outb(0x80, 0);
}

static void pic_remap(void) {
    outb(PIC1_CMD, 0x11); io_wait();
    outb(PIC2_CMD, 0x11); io_wait();
    outb(PIC1_DATA, 0x20); io_wait(); /* Master PIC offset 32 */
    outb(PIC2_DATA, 0x28); io_wait(); /* Slave PIC offset 40 */
    outb(PIC1_DATA, 0x04); io_wait();
    outb(PIC2_DATA, 0x02); io_wait();
    outb(PIC1_DATA, 0x01); io_wait();
    outb(PIC2_DATA, 0x01); io_wait();

    /* Unmask only IRQ0 (timer) on Master, mask all on Slave */
    outb(PIC1_DATA, 0xFE);
    outb(PIC2_DATA, 0xFF);
}

static void pic_send_eoi(uint8_t irq) {
    if (irq >= 8) {
        outb(PIC2_CMD, PIC_EOI);
    }
    outb(PIC1_CMD, PIC_EOI);
}

static void idt_set_gate(uint8_t vector, uint64_t handler, uint8_t flags) {
    g_idt[vector].offset_low  = (uint16_t)(handler & 0xFFFF);
    g_idt[vector].selector    = 0x08;
    g_idt[vector].ist         = 0;
    g_idt[vector].type_attr   = flags;
    g_idt[vector].offset_mid  = (uint16_t)((handler >> 16) & 0xFFFF);
    g_idt[vector].offset_high = (uint32_t)((handler >> 32) & 0xFFFFFFFF);
    g_idt[vector].zero        = 0;
}

void arch_interrupt_init(void) {
    kmemset(g_idt, 0, sizeof(g_idt));

    for (uint8_t i = 0; i < 48; i++) {
        idt_set_gate(i, isr_stub_table[i], 0x8E);
    }

    pic_remap();

    g_idtr.limit = sizeof(g_idt) - 1;
    g_idtr.base = (uint64_t)(uintptr_t)&g_idt;
    __asm__ volatile ("lidt %0" : : "m"(g_idtr));

    printk_log(WB_LOG_INFO, "x86_64: IDT (256 entries) and 8259 PIC initialized\n");
}

void x86_64_interrupt_handler(x86_64_interrupt_frame_t *frame) {
    if (frame->vector < 32) {
        uint64_t cr2 = 0;
        if (frame->vector == 14) {
            __asm__ volatile ("mov %%cr2, %0" : "=r"(cr2));
        }
        printk_log(WB_LOG_ERROR,
                   "x86_64 Exception #%lu (%s) err=0x%lx RIP=0x%lx CS=0x%lx RFLAGS=0x%lx RSP=0x%lx CR2=0x%lx\n",
                   frame->vector, g_exception_names[frame->vector],
                   frame->error_code, frame->rip, frame->cs, frame->rflags, frame->rsp, cr2);
        WB_PANIC("Unhandled CPU exception #%lu (%s)", frame->vector, g_exception_names[frame->vector]);
    } else if (frame->vector >= 32 && frame->vector < 48) {
        uint8_t irq = (uint8_t)(frame->vector - 32);
        if (irq == 0) {
            arch_timer_tick_handler();
        }
        pic_send_eoi(irq);
    }
}

void arch_context_init(wb_cpu_context_t *ctx, uint64_t entry_addr, uint64_t stack_top) {
    kmemset(ctx, 0, sizeof(*ctx));
    ctx->sp = stack_top;
    ctx->pc = entry_addr;
}
