CC      := gcc
LD      := ld
AS      := nasm
CFLAGS  := -std=gnu11 -O2 -Wall -Wextra -ffreestanding -fno-stack-protector -fno-pic -fno-pie \
           -mno-red-zone -mgeneral-regs-only -fno-asynchronous-unwind-tables -Ikernel
LDFLAGS := -n -nostdlib -T linker.ld -z noexecstack --no-warn-rwx-segments

BUILD   := build
C_SRC   := $(wildcard kernel/*.c)
ASM_SRC := $(wildcard boot/*.asm)
OBJS    := $(patsubst %.asm,$(BUILD)/%.o,$(ASM_SRC)) $(patsubst %.c,$(BUILD)/%.o,$(C_SRC))
KERNEL  := $(BUILD)/kernel.elf
ISO     := $(BUILD)/zenys-kernel.iso

.PHONY: all iso run clean
all: $(ISO)

$(BUILD)/%.o: %.asm
	@mkdir -p $(dir $@)
	$(AS) -f elf64 $< -o $@

$(BUILD)/%.o: %.c kernel/kernel.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(KERNEL): $(OBJS) linker.ld
	$(LD) $(LDFLAGS) -o $@ $(OBJS)

$(ISO): $(KERNEL) iso/boot/grub/grub.cfg
	rm -rf $(BUILD)/iso && cp -r iso $(BUILD)/iso && cp $(KERNEL) $(BUILD)/iso/boot/
	grub-mkrescue -o $@ $(BUILD)/iso 2>/dev/null

# Стартиране във виртуална машина (QEMU)
run: $(ISO)
	qemu-system-x86_64 -cdrom $(ISO) -m 256M -serial stdio

clean:
	rm -rf $(BUILD)
