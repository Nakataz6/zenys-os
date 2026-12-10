CC      := gcc
LD      := ld
AS      := nasm
CFLAGS  := -std=gnu11 -O2 -Wall -Wextra -ffreestanding -fno-stack-protector -fno-pic -fno-pie \
           -mno-red-zone -mgeneral-regs-only -fno-asynchronous-unwind-tables -Ikernel -Ibuild
LDFLAGS := -n -nostdlib -T linker.ld -z noexecstack --no-warn-rwx-segments

BUILD   := build
C_SRC   := $(wildcard kernel/*.c)
ASM_SRC := $(wildcard boot/*.asm)
OBJS    := $(patsubst %.asm,$(BUILD)/%.o,$(ASM_SRC)) $(patsubst %.c,$(BUILD)/%.o,$(C_SRC))
KERNEL  := $(BUILD)/kernel.elf
ISO     := $(BUILD)/zenys-kernel.iso
DISK    := $(BUILD)/disk.img

.PHONY: all iso run clean disk
all: $(ISO) $(DISK)

# Потребителски програми (ring 3), линкнати на адрес 0x8000000000
USER_PROGS := hello counter spin primes crash mandel calc clock paint snake
UCFLAGS := -std=gnu11 -O2 -Wall -ffreestanding -fno-stack-protector -fno-pic -fno-pie -mcmodel=large \
           -fno-asynchronous-unwind-tables -fno-builtin -Iuser
USER_BINS := $(patsubst %,$(BUILD)/user/%.bin,$(USER_PROGS))

$(BUILD)/user/crt0.o: user/crt0.asm
	@mkdir -p $(dir $@)
	$(AS) -f elf64 $< -o $@

$(BUILD)/user/%.o: user/%.c user/zenys.h
	@mkdir -p $(dir $@)
	$(CC) $(UCFLAGS) -c $< -o $@

$(BUILD)/user/%.elf: $(BUILD)/user/%.o $(BUILD)/user/crt0.o user/user.ld
	$(LD) -nostdlib -T user/user.ld -z noexecstack --no-warn-rwx-segments -o $@ $(BUILD)/user/crt0.o $<

$(BUILD)/user/%.bin: $(BUILD)/user/%.elf
	objcopy -O binary $< $@

USER_ELFS := $(patsubst %,$(BUILD)/user/%.elf,$(USER_PROGS))

# Диск с FAT32: съдържанието на disk/ + програмите в /Програми
# (пресъздава се при промяна на програмите – записаното в него се губи)
$(DISK): tools/make_disk.sh $(USER_ELFS)
	tools/make_disk.sh $@ $(USER_ELFS)

disk: $(USER_ELFS)
	tools/make_disk.sh $(DISK) $(USER_ELFS)

$(BUILD)/boot/userprogs.o: boot/userprogs.asm $(USER_BINS)
	@mkdir -p $(dir $@)
	$(AS) -f elf64 -i $(BUILD)/user/ $< -o $@

ASSETS  := $(BUILD)/wallpaper.raw $(BUILD)/logo.raw $(BUILD)/icons.raw $(BUILD)/assets.h

# Картинки от artwork/ и assets/icons (нужен е python3-pil)
$(ASSETS) &: tools/gen_assets.py $(wildcard assets/icons/*.png) ../artwork/wallpaper-source.png ../artwork/zenys-logo-1024.png
	python3 tools/gen_assets.py $(BUILD)

$(BUILD)/boot/assets.o: boot/assets.asm $(ASSETS)
	@mkdir -p $(dir $@)
	$(AS) -f elf64 -i $(BUILD)/ $< -o $@

$(BUILD)/%.o: %.asm
	@mkdir -p $(dir $@)
	$(AS) -f elf64 $< -o $@

$(BUILD)/%.o: %.c kernel/kernel.h kernel/gfx.h kernel/sched.h $(BUILD)/assets.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(KERNEL): $(OBJS) linker.ld
	$(LD) $(LDFLAGS) -o $@ $(OBJS)

$(ISO): $(KERNEL) iso/boot/grub/grub.cfg
	rm -rf $(BUILD)/iso && cp -r iso $(BUILD)/iso && cp $(KERNEL) $(BUILD)/iso/boot/
	grub-mkrescue -o $@ $(BUILD)/iso 2>/dev/null

# Стартиране във виртуална машина (QEMU)
run: $(ISO) $(DISK)
	qemu-system-x86_64 -drive file=$(DISK),format=raw,if=ide,index=0 -cdrom $(ISO) -boot d \
	    -m 512M -serial stdio -rtc base=localtime -nic user,model=e1000

clean:
	rm -rf $(BUILD)
.SECONDARY:

$(BUILD)/kernel/fonts.o: kernel/font_data.h
