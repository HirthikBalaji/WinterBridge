.section .bss
.align 16
_stack_bottom:
    .skip 16384
_stack_top:

.section .text.boot
.global _start
.extern aarch64_boot_entry

/* Standard 64-byte AArch64 Image header for QEMU -kernel DTB passing */
_image_header:
    b       _start                      /* code0: branch to kernel entry */
    .long   0                           /* code1 */
    .quad   0x00080000                  /* text_offset: 0x40080000 */
    .quad   0x00200000                  /* image_size: 2 MiB */
    .quad   0x0A                        /* flags: LE, 4K pages */
    .quad   0                           /* res2 */
    .quad   0                           /* res3 */
    .quad   0                           /* res4 */
    .ascii  "ARM\x64"                   /* magic: 0x644d5241 */
    .long   0                           /* res5 */

_start:
    /* Preserve DTB physical address passed in x0 */
    mov     x19, x0

    /* Park secondary cores */
    mrs     x1, mpidr_el1
    and     x1, x1, #0xFF
    cbnz    x1, .park_core

    /* Check CurrentEL; drop from EL2 to EL1 if necessary */
    mrs     x1, CurrentEL
    lsr     x1, x1, #2
    cmp     x1, #2
    b.ne    .el1_entry

    /* Configure EL1 as AArch64 (HCR_EL2.RW = 1) */
    mov     x1, #(1 << 31)
    msr     hcr_el2, x1

    /* SPSR_EL2: EL1h (0b0101) with D, A, I, F masked (0x3C0) -> 0x3C5 */
    mov     x1, #0x3C5
    msr     spsr_el2, x1

    adr     x1, .el1_entry
    msr     elr_el2, x1
    eret

.el1_entry:
    /* Enable FP/SIMD in EL1 (CPACR_EL1.FPEN = 0b11) */
    mov     x1, #(3 << 20)
    msr     cpacr_el1, x1
    isb

    /* Set initial kernel stack */
    adrp    x1, _stack_top
    add     x1, x1, :lo12:_stack_top
    mov     sp, x1

    /* Zero .bss section */
    adrp    x1, __bss_start
    add     x1, x1, :lo12:__bss_start
    adrp    x2, __bss_end
    add     x2, x2, :lo12:__bss_end
.bss_loop:
    cmp     x1, x2
    b.hs    .bss_done
    str     xzr, [x1], #8
    b       .bss_loop
.bss_done:

    /* Transfer control to C boot entry with DTB address in x0 */
    mov     x0, x19
    bl      aarch64_boot_entry

.park_core:
    wfe
    b       .park_core
