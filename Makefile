CC ?= gcc
LD ?= ld
NASM ?= nasm
GRUB_MKRESCUE ?= grub-mkrescue
QEMU ?= qemu-system-x86_64

CFLAGS ?= -m32 -mno-sse -mno-sse2 -mno-mmx -ffreestanding -nostdlib -fno-pie -fno-stack-protector
CPPFLAGS += -Ithird_party/fatfs
DEPFLAGS = -MMD -MP
LDFLAGS ?= -m elf_i386 -T link.ld

SOURCES=multiboot_header.asm kernel_entry.asm kernel.c disk.c diskio.c string.c graphics.c acpi.c third_party/fatfs/ff.c third_party/fatfs/ffunicode.c
OBJS=multiboot_header.o kernel_entry.o kernel.o disk.o diskio.o string.o graphics.o acpi.o ff.o ffunicode.o
C_OBJS=kernel.o disk.o diskio.o string.o graphics.o acpi.o ff.o ffunicode.o
DEPS=$(C_OBJS:.o=.d)

all: kernel.elf os.iso

multiboot_header.o: multiboot_header.asm
	$(NASM) -f elf $< -o $@

kernel_entry.o: kernel_entry.asm
	$(NASM) -f elf $< -o $@

kernel.o: kernel.c disk.h string.h graphics.h acpi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

graphics.o: graphics.c graphics.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

disk.o: disk.c disk.h third_party/fatfs/ff.h third_party/fatfs/ffconf.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

diskio.o: diskio.c disk.h third_party/fatfs/ff.h third_party/fatfs/diskio.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

ff.o: third_party/fatfs/ff.c third_party/fatfs/ff.h third_party/fatfs/ffconf.h third_party/fatfs/diskio.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

ffunicode.o: third_party/fatfs/ffunicode.c third_party/fatfs/ff.h third_party/fatfs/ffconf.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

string.o: string.c string.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

acpi.o: acpi.c acpi.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

kernel.elf: $(OBJS) link.ld
	$(LD) $(LDFLAGS) $(OBJS) -o $@

os.iso: kernel.elf grub/grub.cfg
	mkdir -p isodir/boot/grub
	cp kernel.elf isodir/boot/kernel.elf
	cp grub/grub.cfg isodir/boot/grub/grub.cfg
	$(GRUB_MKRESCUE) -o $@ isodir

clean:
	rm -f $(OBJS) $(DEPS) kernel.elf os.iso
	rm -rf isodir

rebuild: clean
	$(MAKE) all

check: kernel.elf
	grub-file --is-x86-multiboot2 kernel.elf

run: os.iso disk.img
	$(QEMU) -cdrom os.iso -boot d -drive file=disk.img,format=raw


disk.img:
	@echo "Creating raw disk..."
	qemu-img create -f raw disk.img 100M

	@echo "Writing partition table..."
	echo ',,b,*' | sfdisk disk.img

	@echo "Mapping loop device..."
	sudo losetup -fP disk.img

	@echo "Formatting FAT32 partition..."
	LOOP=$$(losetup -j disk.img | cut -d: -f1); \
	sudo mkfs.vfat -F 32 "$$LOOP"p1; \
	sudo losetup -d $$LOOP

	@echo "Done."

-include $(DEPS)

.PHONY: all clean rebuild check run
