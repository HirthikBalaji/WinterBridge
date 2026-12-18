.section .bss
.align 16
_stack_bottom:
    .skip 16384
_stack_top:

.section .text
.global _start
.extern x86_64_boot_entry

_start:
    cli
    cld
    lea _stack_top(%rip), %rsp
    xor %rbp, %rbp
    call x86_64_boot_entry
.halt_loop:
    hlt
    jmp .halt_loop
