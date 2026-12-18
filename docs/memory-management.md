# WinterBridge Memory Management (Phase 1)

## Physical Memory Manager (PMM)

- **Page Size**: 4096 bytes (`WB_PAGE_SIZE`).
- **Representation**: Bitmap allocator (`kernel/mm/physical.c`), where 1 bit = 1 physical 4 KiB frame (`0` = free, `1` = allocated/reserved).
- **Initialization (`pmm_init`)**:
  1. Scans `wb_boot_info_t.memmap` to determine the highest usable physical address (`max_phys_addr`) and total frame count.
  2. Finds a usable memory region large enough to hold the bitmap itself (`total_frames / 8` bytes, page-aligned).
  3. Marks all frames as reserved (`0xFF`) initially, then marks `WB_MEMMAP_USABLE` regions as free (`0x00`).
  4. Explicitly re-reserves:
     - Frame `0` (`0x00000000 - 0x00000FFF`) to prevent null-pointer physical address ambiguity.
     - Kernel image frames (`kernel_phys_base` to `kernel_phys_end`).
     - Bitmap storage frames.
- **Boundary Validation**: `pmm_alloc_page()` and `pmm_free_page()` validate alignment, frame bounds, and double-free conditions.

## Virtual Memory Manager (VMM)

- **Shared Interface (`kernel/mm/virtual.c`, `kernel/include/memory.h`)**:
  - `vmm_init(const wb_boot_info_t *boot_info)`
  - `vmm_map_page(uint64_t virt, uint64_t phys, uint32_t flags)`
  - `vmm_unmap_page(uint64_t virt)`
  - `vmm_virt_to_phys(uint64_t virt, uint64_t *phys_out)`
- **x86_64 (`kernel/arch/x86_64/memory.c`)**:
  - 4-level paging (`PML4 -> PDPT -> PD -> PT`), 4 KiB pages.
  - Reads active `CR3` established by Limine, or allocates a fresh kernel PML4 cloning higher-half mappings and HHDM, and supports mapping/unmapping via `invlpg`.
- **AArch64 (`kernel/arch/aarch64/memory.c`)**:
  - 4-level translation tables (`L0 -> L1 -> L2 -> L3`) with 4 KiB granule (`TCR_EL1.TG0 = 0`, `T0SZ = 16` for 48-bit VA).
  - Configures `MAIR_EL1` (Attribute 0: Normal WB/WA RAM, Attribute 1: Device-nGnRnE MMIO).
  - Identity-maps RAM (`0x40000000`..RAM end) and MMIO peripherals (PL011 UART `0x09000000`, GICv2 `0x08000000`) and enables the MMU via `SCTLR_EL1`.

## Kernel Heap Allocator (`kernel/mm/allocator.c`)

- Backed by `pmm_alloc_page()` mapped through HHDM (`phys_to_virt`).
- Provides `kmalloc(size_t)` and `kfree(void *)` for kernel data structures.
