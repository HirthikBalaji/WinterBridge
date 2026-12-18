.section .text

.global arch_context_switch
/* void arch_context_switch(wb_cpu_context_t *old_ctx, wb_cpu_context_t *new_ctx) */
/* x0 = old_ctx, x1 = new_ctx */
/* wb_cpu_context_t: regs[16] (0..127), sp (128), pc (136) */
arch_context_switch:
    stp     x19, x20, [x0, #0]
    stp     x21, x22, [x0, #16]
    stp     x23, x24, [x0, #32]
    stp     x25, x26, [x0, #48]
    stp     x27, x28, [x0, #64]
    str     x29, [x0, #80]
    mov     x9, sp
    str     x9,  [x0, #128]
    str     x30, [x0, #136]

    ldp     x19, x20, [x1, #0]
    ldp     x21, x22, [x1, #16]
    ldp     x23, x24, [x1, #32]
    ldp     x25, x26, [x1, #48]
    ldp     x27, x28, [x1, #64]
    ldr     x29, [x1, #80]
    ldr     x9,  [x1, #128]
    mov     sp, x9
    ldr     x30, [x1, #136]
    ret

.extern aarch64_exception_handler
.extern aarch64_irq_handler

.macro SAVE_REGS
    sub     sp, sp, #272
    stp     x0,  x1,  [sp, #0]
    stp     x2,  x3,  [sp, #16]
    stp     x4,  x5,  [sp, #32]
    stp     x6,  x7,  [sp, #48]
    stp     x8,  x9,  [sp, #64]
    stp     x10, x11, [sp, #80]
    stp     x12, x13, [sp, #96]
    stp     x14, x15, [sp, #112]
    stp     x16, x17, [sp, #128]
    stp     x18, x19, [sp, #144]
    stp     x20, x21, [sp, #160]
    stp     x22, x23, [sp, #176]
    stp     x24, x25, [sp, #192]
    stp     x26, x27, [sp, #208]
    stp     x28, x29, [sp, #224]
    mrs     x9, elr_el1
    mrs     x10, spsr_el1
    stp     x30, x9,  [sp, #240]
    str     x10,      [sp, #256]
.endm

.macro RESTORE_REGS
    ldr     x10,      [sp, #256]
    ldp     x30, x9,  [sp, #240]
    msr     spsr_el1, x10
    msr     elr_el1,  x9
    ldp     x28, x29, [sp, #224]
    ldp     x26, x27, [sp, #208]
    ldp     x24, x25, [sp, #192]
    ldp     x22, x23, [sp, #176]
    ldp     x20, x21, [sp, #160]
    ldp     x18, x19, [sp, #144]
    ldp     x16, x17, [sp, #128]
    ldp     x14, x15, [sp, #112]
    ldp     x12, x13, [sp, #96]
    ldp     x10, x11, [sp, #80]
    ldp     x8,  x9,  [sp, #64]
    ldp     x6,  x7,  [sp, #48]
    ldp     x4,  x5,  [sp, #32]
    ldp     x2,  x3,  [sp, #16]
    ldp     x0,  x1,  [sp, #0]
    add     sp, sp, #272
.endm

.balign 2048
.global aarch64_vector_table
aarch64_vector_table:
    /* Current EL with SP0 */
    .balign 128
    mov x0, #0
    b   .exc_common
    .balign 128
    b   .irq_common
    .balign 128
    mov x0, #2
    b   .exc_common
    .balign 128
    mov x0, #3
    b   .exc_common

    /* Current EL with SPx */
    .balign 128
    mov x0, #4
    b   .exc_common
    .balign 128
    b   .irq_common
    .balign 128
    mov x0, #6
    b   .exc_common
    .balign 128
    mov x0, #7
    b   .exc_common

    /* Lower EL AArch64 */
    .balign 128
    mov x0, #8
    b   .exc_common
    .balign 128
    b   .irq_common
    .balign 128
    mov x0, #10
    b   .exc_common
    .balign 128
    mov x0, #11
    b   .exc_common

    /* Lower EL AArch32 */
    .balign 128
    mov x0, #12
    b   .exc_common
    .balign 128
    b   .irq_common
    .balign 128
    mov x0, #14
    b   .exc_common
    .balign 128
    mov x0, #15
    b   .exc_common

.exc_common:
    /* x0 holds vector slot; save regs and pass args to C */
    sub     sp, sp, #16
    str     x0, [sp, #0]
    SAVE_REGS
    ldr     x0, [sp, #272]
    mrs     x1, esr_el1
    mrs     x2, elr_el1
    mrs     x3, far_el1
    bl      aarch64_exception_handler
    RESTORE_REGS
    add     sp, sp, #16
    eret

.irq_common:
    SAVE_REGS
    bl      aarch64_irq_handler
    RESTORE_REGS
    eret
