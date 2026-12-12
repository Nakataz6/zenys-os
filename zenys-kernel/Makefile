CC      := gcc
LD      := ld
AS      := nasm
BUILD   := build
# Номерът на сглобяването (в GitHub: номерът на изпълнението); 0 = местно сглобяване
BUILD_NUMBER ?= 0
VERSION := 1.0.$(BUILD_NUMBER)
UPDATE_URL ?=
CFLAGS  := -std=gnu11 -O2 -Wall -Wextra -ffreestanding -fno-stack-protector -fno-pic -fno-pie \
           -mno-red-zone -mgeneral-regs-only -fno-asynchronous-unwind-tables -Ikernel -I$(BUILD)
CFLAGS  += -DZENYS_BUILD=$(BUILD_NUMBER) -DZENYS_VERSION='"$(VERSION)"' $(if $(UPDATE_URL),-DUPDATE_URL='"$(UPDATE_URL)"')
CFLAGS  += $(TESTDEFS)    # само за тестове, напр. TESTDEFS=-DTEST_AUTOINSTALL
LDFLAGS := -n -nostdlib -T linker.ld -z noexecstack --no-warn-rwx-segments

C_SRC   := $(wildcard kernel/*.c)
ASM_SRC := $(wildcard boot/*.asm)
OBJS    := $(patsubst %.asm,$(BUILD)/%.o,$(ASM_SRC)) $(patsubst %.c,$(BUILD)/%.o,$(C_SRC))
KERNEL  := $(BUILD)/kernel.elf
ISO     := $(BUILD)/zenys-kernel.iso
DISK    := $(BUILD)/disk.img

.PHONY: all iso run clean disk
UPDATE_PAK := $(BUILD)/zenys-update.pak
all: $(ISO) $(DISK) $(UPDATE_PAK)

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

ASSETS  := $(BUILD)/wallpaper.raw $(BUILD)/logo.raw $(BUILD)/icons.raw $(BUILD)/assets.h \
           $(BUILD)/splash_logo.raw $(BUILD)/splash.png

# Картинки от artwork/ и assets/icons (нужен е python3-pil)
$(ASSETS) &: tools/gen_assets.py $(wildcard assets/icons/*.png) assets/splash-logo.png ../artwork/wallpaper-source.png ../artwork/zenys-logo-1024.png
	python3 tools/gen_assets.py $(BUILD)

$(BUILD)/boot/assets.o: boot/assets.asm $(ASSETS)
	@mkdir -p $(dir $@)
	$(AS) -f elf64 -i $(BUILD)/ $< -o $@

# Коренни сертификати за HTTPS (EXTRA_CA=файл.pem добавя още, напр. за тестове)
EXTRA_CA ?=
$(BUILD)/roots.bin: assets/ca-roots.pem tools/make_roots.py $(EXTRA_CA) FORCE_ROOTS
	@mkdir -p $(BUILD)
	python3 tools/make_roots.py $@.new assets/ca-roots.pem $(EXTRA_CA)
	@cmp -s $@.new $@ && rm $@.new || mv $@.new $@

.PHONY: FORCE_ROOTS
FORCE_ROOTS:

$(BUILD)/boot/roots.o: boot/roots.asm $(BUILD)/roots.bin
	@mkdir -p $(dir $@)
	$(AS) -f elf64 -i $(BUILD)/ $< -o $@

$(BUILD)/%.o: %.asm
	@mkdir -p $(dir $@)
	$(AS) -f elf64 $< -o $@

$(BUILD)/%.o: %.c $(wildcard kernel/*.h) $(BUILD)/assets.h
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(KERNEL): $(OBJS) linker.ld
	$(LD) $(LDFLAGS) -o $@ $(OBJS)

# Зареждаща програма за инсталираната система (UEFI) и инсталационният пакет
EFI_BOOT := $(BUILD)/BOOTX64.EFI
PAK      := $(BUILD)/install.pak
BIOS_MBR := $(BUILD)/bios-mbr.bin
BIOS_CORE := $(BUILD)/bios-core.bin
GRUB_PC  := /usr/lib/grub/i386-pc
BIOS_MODS := biosdisk part_gpt part_msdos fat search search_fs_file configfile normal test echo \
             multiboot2 boot all_video vbe vga video_bochs video_cirrus gfxterm gfxterm_background png
$(EFI_BOOT): tools/grub-early.cfg
	grub-mkstandalone -O x86_64-efi --compress=xz -o $@ "boot/grub/grub.cfg=tools/grub-early.cfg"
$(BIOS_CORE): tools/grub-early.cfg tools/make_bios_boot.py
	grub-mkimage -O i386-pc -d $(GRUB_PC) -p /boot/grub -c tools/grub-early.cfg -o $(BUILD)/core.img $(BIOS_MODS)
	python3 tools/make_bios_boot.py $(GRUB_PC)/boot.img $(BUILD)/core.img $(BIOS_MBR) $@
$(BIOS_MBR): $(BIOS_CORE)

$(PAK): tools/make_install.py tools/grub-installed.cfg $(EFI_BOOT) $(BIOS_CORE) $(BUILD)/splash.png $(KERNEL) $(USER_ELFS) $(shell find disk -type f | sed 's/ /\\ /g')
	python3 tools/make_install.py $@ $(EFI_BOOT) $(KERNEL) disk $(USER_ELFS)

$(UPDATE_PAK): tools/make_update.py $(KERNEL) tools/grub-installed.cfg $(BUILD)/splash.png $(USER_ELFS)
	python3 tools/make_update.py $@ $(BUILD)/zenys-update.txt $(BUILD_NUMBER) $(VERSION) $(KERNEL) tools/grub-installed.cfg $(BUILD)/splash.png $(USER_ELFS)

$(ISO): $(KERNEL) $(PAK) iso/boot/grub/grub.cfg $(BUILD)/splash.png
	rm -rf $(BUILD)/iso && cp -r iso $(BUILD)/iso && cp $(KERNEL) $(PAK) $(BUILD)/iso/boot/ && cp $(BUILD)/splash.png $(BUILD)/iso/boot/grub/
	grub-mkrescue -o $@ $(BUILD)/iso 2>/dev/null

# Стартиране във виртуална машина (QEMU)
run: $(ISO) $(DISK)
	qemu-system-x86_64 -drive file=$(DISK),format=raw,if=ide,index=0 -cdrom $(ISO) -boot d \
	    -m 512M -serial stdio -rtc base=localtime -nic user,model=e1000

clean:
	rm -rf $(BUILD)
.SECONDARY:

$(BUILD)/kernel/fonts.o: kernel/font_data.h
