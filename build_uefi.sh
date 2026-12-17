#!/bin/bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

echo "=========================================================="
echo "  GMU OS 0.2 -- MILESTONE 9: NATIVE STORAGE ACCESS & FAT32"
echo "=========================================================="

mkdir -p build disk_images

echo "[1/6] Assembling 64-bit kernel entry point and interrupt stubs..."
nasm -f elf64 kernel/arch/x86_64/entry.asm -o build/entry.o
nasm -f elf64 kernel/arch/x86_64/interrupts.asm -o build/interrupts.o
nasm -f elf64 kernel/arch/x86_64/thread_asm.asm -o build/thread_asm.o

echo "[2/6] Compiling 64-bit freestanding kernel C sources..."
K_CFLAGS="-m64 -mgeneral-regs-only -ffreestanding -fno-pic -fno-pie -fno-stack-protector -fno-stack-check -mno-red-zone -nostdlib -Wall -Wextra -Os -Ikernel"

gcc $K_CFLAGS -c kernel/arch/x86_64/gdt.c -o build/gdt.o
gcc $K_CFLAGS -c kernel/arch/x86_64/idt.c -o build/idt.o
gcc $K_CFLAGS -c kernel/arch/x86_64/exceptions.c -o build/exceptions.o
gcc $K_CFLAGS -c kernel/arch/x86_64/irq.c -o build/irq.o
gcc $K_CFLAGS -c kernel/mm/pmm.c -o build/pmm.o
gcc $K_CFLAGS -c kernel/mm/vmm.c -o build/vmm.o
gcc $K_CFLAGS -c kernel/mm/heap.c -o build/heap.o
gcc $K_CFLAGS -c kernel/sched/thread.c -o build/thread.o
gcc $K_CFLAGS -c kernel/sched/sync.c -o build/sync.o
gcc $K_CFLAGS -c kernel/sched/validate.c -o build/validate.o
gcc $K_CFLAGS -c kernel/drivers/pic.c -o build/pic.o
gcc $K_CFLAGS -c kernel/drivers/timer.c -o build/timer.o
gcc $K_CFLAGS -c kernel/drivers/keyboard.c -o build/keyboard.o
gcc $K_CFLAGS -c kernel/drivers/storage/block_dev.c -o build/block_dev.o
gcc $K_CFLAGS -c kernel/drivers/storage/ata.c -o build/ata.o
gcc $K_CFLAGS -c kernel/fs/fat32.c -o build/fat32.o
gcc $K_CFLAGS -c kernel/drivers/font.c -o build/font.o
gcc $K_CFLAGS -c kernel/drivers/fb.c -o build/fb.o
gcc $K_CFLAGS -c kernel/shell/term.c -o build/term.o
gcc $K_CFLAGS -c kernel/shell/history.c -o build/history.o
gcc $K_CFLAGS -c kernel/shell/line_editor.c -o build/line_editor.o
gcc $K_CFLAGS -c kernel/shell/parser.c -o build/parser.o
gcc $K_CFLAGS -c kernel/shell/commands.c -o build/commands.o
gcc $K_CFLAGS -c kernel/shell/shell.c -o build/shell.o
gcc $K_CFLAGS -c kernel/ui/renderer.c -o build/renderer.o
gcc $K_CFLAGS -c kernel/ui/dock.c -o build/dock.o
gcc $K_CFLAGS -c kernel/apps/app_registry.c -o build/app_registry.o
gcc $K_CFLAGS -c kernel/ui/desktop.c -o build/desktop.o
gcc $K_CFLAGS -c kernel/kernel_main.c -o build/kernel_main.o

echo "[3/6] Linking freestanding x86-64 ELF64 kernel (KERNEL64.ELF)..."
ld -m elf_x86_64 -nostdlib -T kernel/kernel.ld \
   build/entry.o build/interrupts.o build/thread_asm.o \
   build/gdt.o build/idt.o build/exceptions.o build/irq.o \
   build/pmm.o build/vmm.o build/heap.o build/thread.o build/sync.o build/validate.o \
   build/pic.o build/timer.o build/keyboard.o \
   build/block_dev.o build/ata.o build/fat32.o \
   build/font.o build/fb.o build/term.o build/history.o build/line_editor.o \
   build/parser.o build/commands.o build/shell.o \
   build/renderer.o build/dock.o build/app_registry.o build/desktop.o \
   build/kernel_main.o \
   -o build/KERNEL64.ELF

file build/KERNEL64.ELF
ls -la build/KERNEL64.ELF

echo "[4/6] Compiling 64-bit EFI bootloader..."
gcc -Ibootloader -I/usr/include/efi -I/usr/include/efi/x86_64 -I/usr/include/efi/protocol \
    -fpic -ffreestanding -fno-stack-protector -fno-stack-check -fshort-wchar \
    -mno-red-zone -maccumulate-outgoing-args -Wall -Wextra -Os \
    -c bootloader/main.c -o build/main.o

gcc -Ibootloader -I/usr/include/efi -I/usr/include/efi/x86_64 -I/usr/include/efi/protocol \
    -fpic -ffreestanding -fno-stack-protector -fno-stack-check -fshort-wchar \
    -mno-red-zone -maccumulate-outgoing-args -Wall -Wextra -Os \
    -c bootloader/gmu_gop.c -o build/gmu_gop.o

echo "[5/6] Linking and converting PE32+ BOOTX64.EFI..."
ld -nostdlib -znocombreloc -T /usr/lib/elf_x86_64_efi.lds -shared -Bsymbolic \
   /usr/lib/crt0-efi-x86_64.o build/main.o build/gmu_gop.o \
   -o build/gmu_boot.so -L/usr/lib -lgnuefi -lefi

objcopy -j .text -j .sdata -j .data -j .rodata -j .dynamic -j .dynsym -j .rel \
        -j .rela -j .rel.* -j .rela.* -j .reloc \
        -O pei-x86-64 --subsystem=10 \
        build/gmu_boot.so build/BOOTX64.EFI

file build/BOOTX64.EFI
ls -la build/BOOTX64.EFI

echo "[6/6] Creating 64 MB FAT32 UEFI boot disk image (gmuos2.img)..."
dd if=/dev/zero of=disk_images/gmuos2.img bs=1M count=64 status=none
mformat -i disk_images/gmuos2.img -F -v "GMUOS2" ::
mmd -i disk_images/gmuos2.img ::/EFI
mmd -i disk_images/gmuos2.img ::/EFI/BOOT
echo "\EFI\BOOT\BOOTX64.EFI" > build/startup.nsh
mcopy -i disk_images/gmuos2.img build/startup.nsh ::/startup.nsh
mcopy -i disk_images/gmuos2.img build/BOOTX64.EFI ::/EFI/BOOT/BOOTX64.EFI
mcopy -i disk_images/gmuos2.img build/KERNEL64.ELF ::/EFI/BOOT/KERNEL64.ELF
mcopy -i disk_images/gmuos2.img build/KERNEL64.ELF ::/KERNEL64.ELF

# Populate Milestone 9 FAT32 Test Files & Directories
mmd -i disk_images/gmuos2.img ::/TESTS
mmd -i disk_images/gmuos2.img ::/TESTS/NESTED
echo "CYBERPUNK 64-BIT FAT32 STORAGE VERIFIED" > build/hello.txt
mcopy -i disk_images/gmuos2.img build/hello.txt ::/HELLO.TXT
echo "DEEP NESTED STORAGE ACCESS OK" > build/cyber.txt
mcopy -i disk_images/gmuos2.img build/cyber.txt ::/TESTS/NESTED/CYBER.TXT
python3 -c "open('build/bigfile.txt','w').write('CLUSTER_DATA_'*150)"
mcopy -i disk_images/gmuos2.img build/bigfile.txt ::/TESTS/BIGFILE.TXT

echo "=========================================================="
echo "  MILESTONE 9 BUILD SUCCESSFUL!"
echo "  Kernel Binary:     build/KERNEL64.ELF"
echo "  Bootloader Binary: build/BOOTX64.EFI"
echo "  Bootable Image:    disk_images/gmuos2.img"
echo "=========================================================="
