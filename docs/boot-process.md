# WinterBridge Boot Process

## x86_64 Boot Process (Limine Protocol)

1. **QEMU & ISO Boot**: QEMU (`qemu-system-x86_64`) boots a hybrid BIOS/UEFI ISO image built with `xorriso` and Limine (`limine-bios-cd.bin`).
2. **Limine Stage**: Limine reads `limine.conf`, loads `winterbridge-x86_64.elf` into memory, sets up 64-bit Long Mode with 4-level paging enabled, maps the kernel at its higher-half virtual address (`0xffffffff80000000`), and creates a Higher-Half Direct Map (HHDM) of physical memory.
3. **Kernel Entry (`boot/x86_64/boot.S` -> `x86_64_boot_entry`)**:
   - Limine transfers control to `_start` with interrupts disabled (`CLI`).
   - `boot.S` verifies the Limine base revision, switches to the kernel's dedicated 16 KiB initial stack (`_stack_top`), and calls `x86_64_boot_entry()`.
   - `x86_64_boot_entry()` validates the Limine memmap, HHDM, and kernel address responses. If any required response is missing, it halts safely via serial/CPU halt.
   - It translates Limine's memory map entries into `wb_boot_info_t` and transfers control to `kernel_main(&boot_info)`.

## AArch64 Boot Process (QEMU `virt` Direct Kernel Boot)

1. **QEMU Direct Boot**: `qemu-system-aarch64 -M virt -cpu cortex-a57 -m 128M -nographic -kernel winterbridge-aarch64.elf` loads the ELF segments starting at physical address `0x40080000` and places the Flattened Device Tree (DTB) at `0x40000000`.
2. **Entry Contract**:
   - Primary core (MPIDR affinity 0) enters `_start` with MMU disabled, caches disabled, and `x0` holding the physical address of the DTB.
   - Secondary cores (if any) are parked in a `wfe` loop.
3. **Kernel Entry (`boot/aarch64/boot.S` -> `aarch64_boot_entry`)**:
   - Checks `CurrentEL`: if booted in EL2, configures `HCR_EL2.RW = 1` (AArch64 EL1), sets `SPSR_EL2` to EL1h with interrupts masked, and executes `eret` to drop to EL1.
   - Configures the initial 16 KiB kernel stack (`_stack_top`) and zeroes `.bss`.
   - Calls `aarch64_boot_entry(uint64_t dtb_addr)` which validates the FDT magic (`0xd00dfeed`), parses `/memory` `reg` properties to discover physical RAM ranges, populates `wb_boot_info_t`, and calls `kernel_main(&boot_info)`.
