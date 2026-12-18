# WinterBridge

**WinterBridge** is a standalone, dual-architecture hybrid operating system kernel targeting **x86_64** and **AArch64 (ARM64)** from a single shared, freestanding C11 kernel codebase.

> **Current Milestone:** Phase 1 — Dual-Architecture Bootable Kernel Foundation (verified in QEMU for both `x86_64` and `aarch64`).

---

## Table of Contents

- [Overview & Design Philosophy](#overview--design-philosophy)
- [Architecture](#architecture)
- [Repository Structure](#repository-structure)
- [Implemented Subsystems (Phase 1)](#implemented-subsystems-phase-1)
- [Toolchain & Prerequisites](#toolchain--prerequisites)
- [Building](#building)
- [Booting & Testing in QEMU](#booting--testing-in-qemu)
- [Debugging with GDB](#debugging-with-gdb)
- [Known Limitations & Phase 2+ Roadmap](#known-limitations--phase-2-roadmap)
- [Documentation](#documentation)
- [License](#license)

---

## Overview & Design Philosophy

WinterBridge is built from scratch in **C11** and architecture-specific **GNU assembly** (`-ffreestanding -nostdlib`), without relying on any host OS runtime libraries or underlying kernel.

Core engineering principles:
1. **Strict Architectural Isolation**: Shared kernel subsystems (`kernel/core/`, `kernel/mm/`, `kernel/scheduler/`) contain zero architecture-specific registers or inline assembly and interact with hardware solely through `kernel/include/arch.h`.
2. **Normalized Boot Contract**: Architecture-specific entry stubs translate Limine (x86_64) and QEMU `virt` Flattened Device Tree / DTB (AArch64) boot metadata into a unified `wb_boot_info_t` structure before invoking `kernel_main()`.
3. **Reproducible Builds & Automated Validation**: Both targets are built cleanly with `-Wall -Wextra -Werror` and validated in QEMU via automated self-tests (`make test`), with serial logs preserved under `tests/results/`.

---

## Architecture

```
+-----------------------------------------------------------------------+
|                       Shared Kernel Core (C11)                        |
|   kernel_main() | printk() | panic() | PMM | VMM | KHeap | Scheduler  |
+-----------------------------------------------------------------------+
|               Architecture Abstraction Layer (arch.h)                 |
|  arch_init() | arch_cpu_init() | arch_memory_init() | arch_halt() ... |
+-----------------------------------+-----------------------------------+
|          x86_64 Backend           |          AArch64 Backend          |
|  - Limine v8.x Boot Protocol      |  - QEMU virt FDT/DTB Boot         |
|  - 64-bit GDT & 256-entry IDT     |  - EL2 -> EL1 drop & VBAR_EL1     |
|  - 8259 PIC (remapped IRQs 32-47) |  - GICv2 Distributor & CPU IF     |
|  - 4-level Paging (PML4)          |  - 4-level MMU (TTBR0_EL1)        |
|  - 8254 PIT (100 Hz)              |  - ARM Generic Timer (100 Hz)     |
|  - COM1 16550 UART                |  - PL011 UART                     |
+-----------------------------------+-----------------------------------+
```

---

## Repository Structure

```
WinterBridge/
├── boot/
│   ├── x86_64/             # Limine entry (boot.S), higher-half linker.ld, limine.conf
│   └── aarch64/            # ARM64 Image header & EL1 entry (boot.S), linker.ld
├── kernel/
│   ├── core/               # Shared kernel_main(), kernel_panic(), printk()
│   ├── arch/
│   │   ├── x86_64/         # GDT, IDT/PIC, 4-level paging, ISR & context switch stubs
│   │   └── aarch64/        # FDT parser, VBAR_EL1/GICv2, 4-level MMU, context switch stubs
│   ├── mm/                 # Bitmap PMM, VMM abstraction, first-fit KHeap (kmalloc/kfree)
│   ├── scheduler/          # Task control blocks, ready queue, cooperative yield
│   ├── drivers/
│   │   ├── uart/           # 16550 COM1 (x86_64) and PL011 (AArch64) serial drivers
│   │   └── timer/          # 8254 PIT (x86_64) and ARM Generic Timer (AArch64)
│   └── include/            # Shared kernel headers (arch.h, kernel.h, memory.h, ...)
├── tests/
│   ├── common/             # Architecture-independent kernel self-test suite
│   └── results/            # Captured QEMU serial boot & test logs
├── scripts/                # build.sh, run-x86.sh, run-arm.sh, test.sh
├── docs/                   # Detailed design, boot, memory, and testing documentation
├── third_party/limine/     # Limine v8.x binary assets & host installer source
├── Makefile                # Unified dual-architecture build & QEMU test orchestration
├── LICENSE                 # MIT License
└── README.md
```

---

## Implemented Subsystems (Phase 1)

| Subsystem | x86_64 Implementation | AArch64 Implementation |
| :--- | :--- | :--- |
| **Bootloader & Entry** | Limine v8.x hybrid BIOS/UEFI ISO (`0xffffffff80000000`) | QEMU `virt` ARM64 Image (`0x40080000`) + FDT/DTB parser |
| **Serial Logging** | `COM1` 16550 UART (`0x3F8`) + `printk` (`DEBUG`/`INFO`/`WARN`/`ERROR`) | `PL011` UART (`0x09000000`) + `printk` |
| **Physical Memory (PMM)** | Bitmap 4 KiB frame allocator parsed from Limine memmap | Bitmap 4 KiB frame allocator parsed from `/memory` DTB node |
| **Virtual Memory (VMM)** | 4-level paging (`PML4 -> PDPT -> PD -> PT`) + `invlpg` | 4-level translation (`L0 -> L1 -> L2 -> L3`), `MAIR_EL1`, `TTBR0_EL1`, `SCTLR_EL1` |
| **Kernel Heap** | First-fit block allocator (`kmalloc` / `kfree`) backed by PMM | Shared implementation |
| **Interrupts & Exceptions** | 256-entry IDT, exception diagnostics (0–31), remapped 8259 PIC | 16-slot `VBAR_EL1` vector table, `ESR_EL1`/`FAR_EL1` diagnostics, GICv2 |
| **Hardware Timer** | 8254 PIT configured at 100 Hz (IRQ 0 -> vector 32) | ARM Generic Timer configured at 100 Hz (PPI 30) |
| **Scheduler Foundation** | Cooperative round-robin queue + SysV ABI `arch_context_switch` | Cooperative round-robin queue + AAPCS64 `arch_context_switch` |

---

## Toolchain & Prerequisites

### Ubuntu / Debian / WSL2

```bash
sudo apt-get update
sudo apt-get install -y \
    gcc make xorriso mtools curl \
    gcc-aarch64-linux-gnu binutils-aarch64-linux-gnu \
    qemu-system-x86 qemu-system-arm gdb-multiarch
```

If `third_party/limine/limine` (host CLI) has not been compiled yet, build it once:

```bash
make -C third_party/limine
```

---

## Building

```bash
make all       # Build both x86_64 ISO and AArch64 ELF + Image
make x86_64    # Build build/x86_64/winterbridge-x86_64.iso
make aarch64   # Build build/aarch64/winterbridge-aarch64.elf & .img
make clean     # Remove all build artifacts
```

---

## Booting & Testing in QEMU

Run the automated dual-architecture QEMU test suite:

```bash
make test
```

This boots both `x86_64` and `aarch64` in QEMU, captures serial logs to `tests/results/x86_64.log` and `tests/results/aarch64.log`, and verifies that all 9 self-tests pass and both kernels reach `[WinterBridge] System ready`.

To boot interactively:

```bash
make run-x86   # qemu-system-x86_64 -M q35 -cpu qemu64 -m 128M -cdrom build/x86_64/winterbridge-x86_64.iso
make run-arm   # qemu-system-aarch64 -M virt -cpu cortex-a57 -m 128M -kernel build/aarch64/winterbridge-aarch64.img
```

### Verified Boot Output (Self-Tests)

```text
[WinterBridge] Kernel starting...
[WinterBridge] Version: 0.1.0-phase1
[WinterBridge] Architecture: x86_64 (boot: Limine)
...
[TEST] Architecture Identification          : PASS
[TEST] Memory-Map Validation                : PASS
[TEST] Physical Page Allocation             : PASS
[TEST] Physical Page Deallocation           : PASS
[TEST] Virtual Memory Mapping/Unmapping     : PASS
[TEST] Kernel Heap Allocator                : PASS
[TEST] Serial Logging (printk)              : PASS
[TEST] Timer Tick Progression               : PASS
[TEST] Scheduler & Context Switch           : PASS
[WinterBridge] Kernel self-tests passed
[WinterBridge] System ready
```

Equivalent output is produced on AArch64 (`Architecture: aarch64 (boot: QEMU-virt-FDT)`).

---

## Debugging with GDB

1. Start QEMU paused with GDB server enabled on `:1234`:
   ```bash
   make debug-x86
   # or
   make debug-arm
   ```
2. Attach `gdb-multiarch` in another terminal:
   ```bash
   gdb-multiarch build/x86_64/winterbridge-x86_64.elf -ex "target remote :1234"
   # or for AArch64:
   gdb-multiarch build/aarch64/winterbridge-aarch64.elf -ex "target remote :1234"
   ```
3. Set breakpoints (e.g., `b kernel_main`) and run `c`.

---

## Known Limitations & Phase 2+ Roadmap

- **Cooperative Scheduling Only**: Preemptive timer-driven context switching is deferred to Phase 2.
- **Single-Core (UP)**: Secondary AArch64 cores are parked in `wfe`; SMP support is out of scope for Phase 1.
- **Kernel Space Only**: Userspace isolation, system calls, VFS/filesystems, and networking belong to future phases.

---

## Documentation

- [Architecture Design](docs/architecture.md)
- [Boot Process](docs/boot-process.md)
- [Memory Management](docs/memory-management.md)
- [Testing & Debugging](docs/testing.md)

---

## License

Licensed under the [MIT License](LICENSE).
