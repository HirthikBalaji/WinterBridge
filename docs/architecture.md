# WinterBridge Architecture Design (Phase 1)

## Overview

WinterBridge is a standalone, dual-architecture hybrid kernel targeting **x86_64** and **AArch64 (ARM64)** from a single shared kernel core. Phase 1 establishes the freestanding bootable foundation: serial logging, CPU initialization, physical and virtual memory management, interrupt/exception infrastructure, hardware timers, cooperative scheduler foundations, and kernel self-tests.

## Separation of Concerns

```
+-------------------------------------------------------------------+
|                     Shared Kernel Core (C11)                      |
|  kernel_main() | printk() | panic() | PMM | VMM | Scheduler | Test|
+-------------------------------------------------------------------+
|             Architecture Abstraction Layer (arch.h)               |
|  arch_init() | arch_cpu_init() | arch_memory_init() | ...         |
+---------------------------------+---------------------------------+
|         x86_64 Backend          |         AArch64 Backend         |
|  Limine boot | GDT/IDT | PIC    |  QEMU virt boot | VBAR_EL1      |
|  4-level Paging | PIT/TSC       |  GICv2 | 4-level TTBR0/TTBR1    |
|  COM1 16550 UART                |  ARM Generic Timer | PL011 UART |
+---------------------------------+---------------------------------+
```

### Strict Architectural Boundary

1. **Shared Core (`kernel/core/`, `kernel/mm/`, `kernel/scheduler/`, `tests/common/`)**:
   - Compiled with `-ffreestanding -nostdlib` without any architecture-specific inline assembly or register access.
   - Communicates with hardware exclusively through `kernel/include/arch.h` and driver interfaces (`uart`, `timer`).
2. **Architecture Backends (`boot/<arch>/`, `kernel/arch/<arch>/`, `kernel/drivers/`)**:
   - Encapsulate all CPU control registers, page-table formats, interrupt descriptors/vectors, and platform-specific devices.
   - Translate boot-protocol-specific structures (Limine on x86_64, FDT/DTB on AArch64) into a unified `wb_boot_info_t` structure before invoking `kernel_main()`.

## Boot-to-Kernel Contract

Both architectures produce a `wb_boot_info_t` containing:
- Architecture name and identifier
- Higher-Half Direct Map (HHDM) physical-to-virtual offset (0 for identity-mapped early AArch64, Limine HHDM offset for x86_64)
- Kernel physical and virtual base/end addresses
- Normalized physical memory map (`wb_memmap_entry_t[]`) distinguishing usable RAM from reserved/kernel/MMIO regions

## Memory Model (Phase 1)

- **Physical Memory Manager (`kernel/mm/physical.c`)**: Bitmap page allocator managing 4 KiB frames, initialized from the normalized `wb_boot_info_t` memory map. Explicitly reserves frame 0 (where applicable), kernel image frames, and bitmap storage frames.
- **Virtual Memory Manager (`kernel/mm/virtual.c`)**: Architecture-independent mapping interface (`vmm_map_page`, `vmm_unmap_page`, `vmm_virt_to_phys`) backed by `arch_mmu_*` operations.
- **Kernel Heap (`kernel/mm/allocator.c`)**: Simple first-fit block allocator backed by PMM pages for kernel data structures (e.g., task control blocks).

## Interrupts, Timers, and Scheduler

- **x86_64**: 256-entry IDT with ISR stubs for CPU exceptions (0-31) and remapped 8259 PIC IRQs (32-47). PIT (8254) configured at 100 Hz for monotonic tick progression.
- **AArch64**: EL1 exception vector table (`VBAR_EL1`, 16x 128-byte slots), GICv2 distributor/CPU interface initialization, and ARM Generic Timer (`CNTP_TVAL_EL0` / `CNTP_CTL_EL0`) at 100 Hz.
- **Scheduler (`kernel/scheduler/`)**: Cooperative round-robin ready queue with `wb_task_t` task control blocks, task states, and architecture-specific `context_switch` assembly stubs.
