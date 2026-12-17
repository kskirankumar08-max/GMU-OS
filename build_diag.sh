#!/bin/bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

echo "=========================================================="
echo "  GMU OS 0.2 -- MILESTONE 11.3.2 DIAGNOSTIC BUILD"
echo "=========================================================="

mkdir -p build_diag disk_images_diag

echo "[1/6] Assembling 64-bit kernel entry point and interrupt stubs..."
nasm -f elf64 kernel/arch/x86_64/entry.asm -o build_diag/entry.o
nasm -f elf64 kernel/arch/x86_64/interrupts.asm -o build_diag/interrupts.o
nasm -f elf64 kernel/arch/x86_64/thread_asm.asm -o build_diag/thread_asm.o

echo "[2/6] Compiling 64-bit freestanding kernel C sources..."
K_CFLAGS="-m64 -mgeneral-regs-only -ffreestanding -fno-pic -fno-pie -fno-stack-protector -fno-stack-check -mno-red-zone -nostdlib -Wall -Wextra -Os -Ikernel"

gcc $K_CFLAGS -c kernel/arch/x86_64/gdt.c -o build_diag/gdt.o
gcc $K_CFLAGS -c kernel/arch/x86_64/idt.c -o build_diag/idt.o
gcc $K_CFLAGS -c kernel/arch/x86_64/exceptions.c -o build_diag/exceptions.o
gcc $K_CFLAGS -c kernel/arch/x86_64/irq.c -o build_diag/irq.o
gcc $K_CFLAGS -c kernel/mm/pmm.c -o build_diag/pmm.o
gcc $K_CFLAGS -c kernel/mm/vmm.c -o build_diag/vmm.o
gcc $K_CFLAGS -c kernel/mm/heap.c -o build_diag/heap.o
gcc $K_CFLAGS -c kernel/sched/thread.c -o build_diag/thread.o
gcc $K_CFLAGS -c kernel/sched/sync.c -o build_diag/sync.o
gcc $K_CFLAGS -c kernel/sched/validate.c -o build_diag/validate.o
gcc $K_CFLAGS -c kernel/drivers/pic.c -o build_diag/pic.o
gcc $K_CFLAGS -c kernel/drivers/timer.c -o build_diag/timer.o
gcc $K_CFLAGS -c kernel/drivers/keyboard.c -o build_diag/keyboard.o
gcc $K_CFLAGS -c kernel/drivers/diag.c -o build_diag/diag.o
gcc $K_CFLAGS -c kernel/drivers/storage/block_dev.c -o build_diag/block_dev.o
gcc $K_CFLAGS -c kernel/drivers/storage/ata.c -o build_diag/ata.o
gcc $K_CFLAGS -c kernel/fs/fat32.c -o build_diag/fat32.o
gcc $K_CFLAGS -c kernel/drivers/font.c -o build_diag/font.o
gcc $K_CFLAGS -c kernel/drivers/fb.c -o build_diag/fb.o
gcc $K_CFLAGS -c kernel/shell/term.c -o build_diag/term.o
gcc $K_CFLAGS -c kernel/shell/history.c -o build_diag/history.o
gcc $K_CFLAGS -c kernel/shell/line_editor.c -o build_diag/line_editor.o
gcc $K_CFLAGS -c kernel/shell/parser.c -o build_diag/parser.o
gcc $K_CFLAGS -c kernel/shell/commands.c -o build_diag/commands.o
gcc $K_CFLAGS -c kernel/shell/shell.c -o build_diag/shell.o
gcc $K_CFLAGS -c kernel/ui/renderer.c -o build_diag/renderer.o
gcc $K_CFLAGS -c kernel/ui/dock.c -o build_diag/dock.o
gcc $K_CFLAGS -c kernel/apps/app_registry.c -o build_diag/app_registry.o
gcc $K_CFLAGS -c kernel/ui/desktop.c -o build_diag/desktop.o
gcc $K_CFLAGS -c kernel/kernel_main.c -o build_diag/kernel_main.o

echo "[3/6] Linking freestanding x86-64 ELF64 kernel (build_diag/KERNEL64.ELF)..."
ld -m elf_x86_64 -nostdlib -T kernel/kernel.ld \
   build_diag/entry.o build_diag/interrupts.o build_diag/thread_asm.o \
   build_diag/gdt.o build_diag/idt.o build_diag/exceptions.o build_diag/irq.o \
   build_diag/pmm.o build_diag/vmm.o build_diag/heap.o build_diag/thread.o build_diag/sync.o build_diag/validate.o \
   build_diag/pic.o build_diag/timer.o build_diag/keyboard.o build_diag/diag.o \
   build_diag/block_dev.o build_diag/ata.o build_diag/fat32.o \
   build_diag/font.o build_diag/fb.o build_diag/term.o build_diag/history.o build_diag/line_editor.o \
   build_diag/parser.o build_diag/commands.o build_diag/shell.o \
   build_diag/renderer.o build_diag/dock.o build_diag/app_registry.o build_diag/desktop.o \
   build_diag/kernel_main.o \
   -o build_diag/KERNEL64.ELF

file build_diag/KERNEL64.ELF
ls -la build_diag/KERNEL64.ELF

echo "[4/6] Compiling 64-bit EFI bootloader..."
gcc -Ibootloader -I/usr/include/efi -I/usr/include/efi/x86_64 -I/usr/include/efi/protocol \
    -fpic -ffreestanding -fno-stack-protector -fno-stack-check -fshort-wchar \
    -mno-red-zone -maccumulate-outgoing-args -Wall -Wextra -Os \
    -c bootloader/main.c -o build_diag/main.o

gcc -Ibootloader -I/usr/include/efi -I/usr/include/efi/x86_64 -I/usr/include/efi/protocol \
    -fpic -ffreestanding -fno-stack-protector -fno-stack-check -fshort-wchar \
    -mno-red-zone -maccumulate-outgoing-args -Wall -Wextra -Os \
    -c bootloader/gmu_gop.c -o build_diag/gmu_gop.o

echo "[5/6] Linking and converting PE32+ BOOTX64.EFI..."
ld -nostdlib -znocombreloc -T /usr/lib/elf_x86_64_efi.lds -shared -Bsymbolic \
   /usr/lib/crt0-efi-x86_64.o build_diag/main.o build_diag/gmu_gop.o \
   -o build_diag/gmu_boot.so -L/usr/lib -lgnuefi -lefi

objcopy -j .text -j .sdata -j .data -j .rodata -j .dynamic -j .dynsym -j .rel \
        -j .rela -j .rel.* -j .rela.* -j .reloc \
        -O pei-x86-64 --subsystem=10 \
        build_diag/gmu_boot.so build_diag/BOOTX64.EFI

file build_diag/BOOTX64.EFI
ls -la build_diag/BOOTX64.EFI

echo "[6/6] Creating 64 MB FAT32 UEFI diagnostic boot disk image (gmuos2_diag.img)..."
dd if=/dev/zero of=disk_images_diag/gmuos2_diag.img bs=1M count=64 status=none
mformat -i disk_images_diag/gmuos2_diag.img -F -v "GMUOS2" ::
mmd -i disk_images_diag/gmuos2_diag.img ::/EFI
mmd -i disk_images_diag/gmuos2_diag.img ::/EFI/BOOT
echo "\EFI\BOOT\BOOTX64.EFI" > build_diag/startup.nsh
mcopy -i disk_images_diag/gmuos2_diag.img build_diag/startup.nsh ::/startup.nsh
mcopy -i disk_images_diag/gmuos2_diag.img build_diag/BOOTX64.EFI ::/EFI/BOOT/BOOTX64.EFI
mcopy -i disk_images_diag/gmuos2_diag.img build_diag/KERNEL64.ELF ::/EFI/BOOT/KERNEL64.ELF
mcopy -i disk_images_diag/gmuos2_diag.img build_diag/KERNEL64.ELF ::/KERNEL64.ELF

# Populate Milestone 9 FAT32 Test Files & Directories
mmd -i disk_images_diag/gmuos2_diag.img ::/TESTS
mmd -i disk_images_diag/gmuos2_diag.img ::/TESTS/NESTED
echo "CYBERPUNK 64-BIT FAT32 STORAGE VERIFIED" > build_diag/hello.txt
mcopy -i disk_images_diag/gmuos2_diag.img build_diag/hello.txt ::/HELLO.TXT
echo "DEEP NESTED STORAGE ACCESS OK" > build_diag/cyber.txt
mcopy -i disk_images_diag/gmuos2_diag.img build_diag/cyber.txt ::/TESTS/NESTED/CYBER.TXT
python3 -c "open('build_diag/bigfile.txt','w').write('CLUSTER_DATA_'*150)"
mcopy -i disk_images_diag/gmuos2_diag.img build_diag/bigfile.txt ::/TESTS/BIGFILE.TXT

echo "=========================================================="
echo "  DIAGNOSTIC BUILD SUCCESSFUL!"
echo "  Kernel Binary:     build_diag/KERNEL64.ELF"
echo "  Bootloader Binary: build_diag/BOOTX64.EFI"
echo "  Bootable Image:    disk_images_diag/gmuos2_diag.img"
echo "=========================================================="
