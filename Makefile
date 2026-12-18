# WinterBridge Dual-Architecture Kernel Makefile

BUILD_DIR := build
X86_DIR   := $(BUILD_DIR)/x86_64
ARM_DIR   := $(BUILD_DIR)/aarch64
LIMINE_DIR := third_party/limine

# Toolchains (overrideable from environment)
X86_CC := $(shell command -v x86_64-elf-gcc 2>/dev/null || command -v gcc 2>/dev/null)
X86_LD := $(shell command -v x86_64-elf-ld 2>/dev/null || command -v ld 2>/dev/null)

ARM_CC := $(shell command -v aarch64-none-elf-gcc 2>/dev/null || command -v aarch64-linux-gnu-gcc 2>/dev/null)
ARM_LD := $(shell command -v aarch64-none-elf-ld 2>/dev/null || command -v aarch64-linux-gnu-ld 2>/dev/null)
ARM_OBJCOPY := $(shell command -v aarch64-none-elf-objcopy 2>/dev/null || command -v aarch64-linux-gnu-objcopy 2>/dev/null)

QEMU_X86 := $(shell command -v qemu-system-x86_64 2>/dev/null)
QEMU_ARM := $(shell command -v qemu-system-aarch64 2>/dev/null)
XORRISO  := $(shell command -v xorriso 2>/dev/null)

COMMON_CFLAGS := -std=c11 -ffreestanding -fno-stack-protector -fno-builtin \
                 -fno-pic -fno-pie -O2 -g -Wall -Wextra -Werror \
                 -Ikernel/include

X86_CFLAGS := $(COMMON_CFLAGS) -m64 -march=x86-64 -mno-red-zone -mcmodel=kernel \
              -mno-mmx -mno-sse -mno-sse2 -I$(LIMINE_DIR)
X86_LDFLAGS := -nostdlib -static -z max-page-size=0x1000 -T boot/x86_64/linker.ld

ARM_CFLAGS := $(COMMON_CFLAGS) -mgeneral-regs-only
ARM_LDFLAGS := -nostdlib -static -z max-page-size=0x1000 -T boot/aarch64/linker.ld

# Shared kernel sources
SHARED_C_SRCS := \
	kernel/core/kernel.c \
	kernel/core/panic.c \
	kernel/core/printk.c \
	kernel/mm/physical.c \
	kernel/mm/virtual.c \
	kernel/mm/allocator.c \
	kernel/scheduler/scheduler.c \
	kernel/scheduler/task.c \
	tests/common/self_tests.c

# x86_64 sources
X86_C_SRCS := $(SHARED_C_SRCS) \
	kernel/arch/x86_64/cpu.c \
	kernel/arch/x86_64/interrupts.c \
	kernel/arch/x86_64/memory.c \
	kernel/drivers/uart/uart_16550.c \
	kernel/drivers/timer/pit.c

X86_S_SRCS := \
	boot/x86_64/boot.S \
	kernel/arch/x86_64/context.S

X86_OBJS := $(patsubst %.c,$(X86_DIR)/obj/%.o,$(X86_C_SRCS)) \
            $(patsubst %.S,$(X86_DIR)/obj/%.o,$(X86_S_SRCS))

# aarch64 sources
ARM_C_SRCS := $(SHARED_C_SRCS) \
	kernel/arch/aarch64/cpu.c \
	kernel/arch/aarch64/interrupts.c \
	kernel/arch/aarch64/memory.c \
	kernel/drivers/uart/uart_pl011.c \
	kernel/drivers/timer/arm_generic_timer.c

ARM_S_SRCS := \
	boot/aarch64/boot.S \
	kernel/arch/aarch64/context.S

ARM_OBJS := $(patsubst %.c,$(ARM_DIR)/obj/%.o,$(ARM_C_SRCS)) \
            $(patsubst %.S,$(ARM_DIR)/obj/%.o,$(ARM_S_SRCS))

X86_ELF := $(X86_DIR)/winterbridge-x86_64.elf
X86_ISO := $(X86_DIR)/winterbridge-x86_64.iso
ARM_ELF := $(ARM_DIR)/winterbridge-aarch64.elf
ARM_IMG := $(ARM_DIR)/winterbridge-aarch64.img

.PHONY: all x86_64 aarch64 clean run-x86 run-arm debug-x86 debug-arm test check-x86-tools check-arm-tools

all: x86_64 aarch64

check-x86-tools:
	@test -n "$(X86_CC)" || (echo "ERROR: x86_64 C compiler not found (install x86_64-elf-gcc or gcc)" && exit 1)
	@test -n "$(X86_LD)" || (echo "ERROR: x86_64 linker not found" && exit 1)
	@test -n "$(XORRISO)" || (echo "ERROR: xorriso not found (required for x86_64 Limine ISO)" && exit 1)
	@test -f "$(LIMINE_DIR)/limine.h" || (echo "ERROR: Limine not found in $(LIMINE_DIR)" && exit 1)

check-arm-tools:
	@test -n "$(ARM_CC)" || (echo "ERROR: aarch64 C compiler not found (install aarch64-none-elf-gcc or gcc-aarch64-linux-gnu)" && exit 1)
	@test -n "$(ARM_LD)" || (echo "ERROR: aarch64 linker not found" && exit 1)

x86_64: check-x86-tools $(X86_ISO)
	@echo "[BUILD] x86_64 kernel & ISO ready: $(X86_ISO)"

aarch64: check-arm-tools $(ARM_ELF) $(ARM_IMG)
	@echo "[BUILD] AArch64 kernel ready: $(ARM_ELF) (Image: $(ARM_IMG))"

$(X86_DIR)/obj/%.o: %.c
	@mkdir -p $(dir $@)
	$(X86_CC) $(X86_CFLAGS) -c $< -o $@

$(X86_DIR)/obj/%.o: %.S
	@mkdir -p $(dir $@)
	$(X86_CC) $(X86_CFLAGS) -c $< -o $@

$(X86_ELF): $(X86_OBJS) boot/x86_64/linker.ld
	@mkdir -p $(dir $@)
	$(X86_LD) $(X86_LDFLAGS) $(X86_OBJS) -o $@

$(LIMINE_DIR)/limine:
	$(MAKE) -C $(LIMINE_DIR)

$(X86_ISO): $(X86_ELF) boot/x86_64/limine.conf $(LIMINE_DIR)/limine
	@mkdir -p $(X86_DIR)/iso_root/boot/limine
	@cp $(X86_ELF) $(X86_DIR)/iso_root/boot/winterbridge-x86_64.elf
	@cp boot/x86_64/limine.conf $(X86_DIR)/iso_root/boot/limine/limine.conf
	@cp $(LIMINE_DIR)/limine-bios.sys $(LIMINE_DIR)/limine-bios-cd.bin $(LIMINE_DIR)/limine-uefi-cd.bin $(X86_DIR)/iso_root/boot/limine/
	$(XORRISO) -as mkisofs -b boot/limine/limine-bios-cd.bin \
		-no-emul-boot -boot-load-size 4 -boot-info-table \
		--efi-boot boot/limine/limine-uefi-cd.bin \
		-efi-boot-part --efi-boot-image --protective-msdos-label \
		$(X86_DIR)/iso_root -o $(X86_ISO)
	$(LIMINE_DIR)/limine bios-install $(X86_ISO)

$(ARM_DIR)/obj/%.o: %.c
	@mkdir -p $(dir $@)
	$(ARM_CC) $(ARM_CFLAGS) -c $< -o $@

$(ARM_DIR)/obj/%.o: %.S
	@mkdir -p $(dir $@)
	$(ARM_CC) $(ARM_CFLAGS) -c $< -o $@

$(ARM_ELF): $(ARM_OBJS) boot/aarch64/linker.ld
	@mkdir -p $(dir $@)
	$(ARM_LD) $(ARM_LDFLAGS) $(ARM_OBJS) -o $@

$(ARM_IMG): $(ARM_ELF)
	$(ARM_OBJCOPY) -O binary $< $@

run-x86: x86_64
	@test -n "$(QEMU_X86)" || (echo "ERROR: qemu-system-x86_64 not found" && exit 1)
	./scripts/run-x86.sh

run-arm: aarch64
	@test -n "$(QEMU_ARM)" || (echo "ERROR: qemu-system-aarch64 not found" && exit 1)
	./scripts/run-arm.sh

debug-x86: x86_64
	@test -n "$(QEMU_X86)" || (echo "ERROR: qemu-system-x86_64 not found" && exit 1)
	$(QEMU_X86) -M q35 -cpu qemu64 -m 128M -cdrom $(X86_ISO) -serial stdio -display none -no-reboot -s -S

debug-arm: aarch64
	@test -n "$(QEMU_ARM)" || (echo "ERROR: qemu-system-aarch64 not found" && exit 1)
	$(QEMU_ARM) -M virt -cpu cortex-a57 -m 128M -kernel $(ARM_ELF) -nographic -no-reboot -s -S

test: all
	./scripts/test.sh

clean:
	rm -rf $(BUILD_DIR)
