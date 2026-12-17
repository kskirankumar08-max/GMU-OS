# GMU OS 0.2 — 64-Bit Operating System

GMU OS 0.2 is an independent 64-bit x86-64 UEFI operating system project.

## Architecture
- x86-64 architecture
- UEFI 2.x boot
- Freestanding C and NASM kernel
- UEFI Graphics Output Protocol
- QEMU and OVMF testing

## Project Structure
- bootloader/ : UEFI bootloader source
- kernel/ : Kernel source code
- build/ : Standard build outputs
- build_diag/ : Diagnostic build outputs
- evidence/ : Project screenshots and evidence
- reports/ : Technical milestone reports
- original_reference/ : Selected OS 0.1 reference sources

## Build Variants
Standard: bash build_uefi.sh
Diagnostic: bash build_diag.sh

## Requirements
Ubuntu or WSL, GCC, NASM, GNU binutils, GNU-EFI, mtools and Python 3.

## QEMU
Use run_qemu_64.bat for the standard Windows QEMU launcher.

Diagnostic build script identifies itself as Milestone 11.3.2.

Disk images and temporary scratch files are excluded from this repository.
Firmware binaries are excluded from Git.

GMU OS 0.1 remains a separate frozen project.
