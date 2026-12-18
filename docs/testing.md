# WinterBridge Testing & Debugging Guide

## Automated QEMU Self-Tests

Run the full build and test suite:

```bash
make test
```

Or run each architecture individually:

```bash
make run-x86
make run-arm
```

The test harness (`scripts/test.sh`) boots both `x86_64` and `aarch64` kernels in QEMU with `-serial stdio` (or `-nographic`), captures output to `tests/results/x86_64.log` and `tests/results/aarch64.log`, and verifies that all self-tests report `PASS` and the kernel reaches `[WinterBridge] System ready`.

## Self-Test Coverage

- Kernel initialization & architecture identification
- Physical memory map validation
- Physical page allocation & deallocation (including double-free & alignment guards)
- Virtual memory mapping, translation (`vmm_virt_to_phys`), and unmapping
- Kernel heap (`kmalloc` / `kfree`)
- Serial logging (`printk` levels)
- Hardware timer tick progression
- Scheduler initialization, task creation, and ready-queue / cooperative yield

## Debugging with GDB

1. Start QEMU in paused GDB-server mode:
   - x86_64: `make debug-x86` (starts QEMU with `-s -S`)
   - AArch64: `make debug-arm` (starts QEMU with `-s -S`)
2. In another terminal, attach `gdb-multiarch`:
   ```bash
   gdb-multiarch build/x86_64/winterbridge-x86_64.elf -ex "target remote :1234"
   # or for AArch64:
   gdb-multiarch build/aarch64/winterbridge-aarch64.elf -ex "target remote :1234"
   ```
3. Set breakpoints (e.g., `b kernel_main`) and continue (`c`).
