# GMU OS 0.2 — Cyberpunk 64-Bit Operating System

A from-scratch, experimental **64-bit x86-64 UEFI operating system** developed as a systems-programming project at GM University. GMU OS 0.2 boots in QEMU/OVMF and presents a custom framebuffer desktop with native kernel utilities and demonstration applications.

> **Project scope:** This is an educational OS prototype tested in a virtualized environment. It is not intended to replace a production operating system.

## At a glance

- **Architecture:** x86-64 (AMD64), long mode
- **Boot:** UEFI 2.x boot flow
- **Kernel:** Freestanding C with NASM assembly
- **Graphics:** UEFI Graphics Output Protocol (GOP), linear framebuffer
- **Virtual hardware:** QEMU with OVMF firmware
- **Storage demonstration:** FAT32 volume browser (read-only)
- **Display shown in the captured demo:** 1280 × 800

## Features

### Desktop and interaction
- Custom cyberpunk-themed 64-bit desktop and application dock
- Keyboard-driven application navigation and launch shortcuts
- Return-to-desktop flow after closing applications
- Reboot confirmation screen with cancel and confirm paths

### Kernel and architecture
- x86-64 long-mode kernel startup
- Global Descriptor Table (GDT) and Interrupt Descriptor Table (IDT) setup
- CPU exception and interrupt handling
- Physical memory management and page-table initialization
- Kernel memory and system-state telemetry

### Hardware and diagnostics
- Programmable Interrupt Controller (PIC) and timer diagnostics
- CPU and APIC identity/status reporting where supported by the virtual CPU
- ACPI table and interrupt-routing inspection
- Live system monitor with timer/interrupt counters and memory-utilization display

### Built-in applications
- **Terminal:** command-oriented kernel interaction and system inspection
- **GMU Info / Control Center:** architecture, memory, and hardware information
- **File Sentinel:** FAT32 volume and directory explorer; mounted read-only
- **Corewatch:** hardware, timer, interrupt, and memory telemetry
- **ResQ Editor:** read-only source-code preview
- **Neon Pong:** keyboard-controlled Pong demonstration

### Kernel development milestones
The repository also contains implementation and regression evidence for scheduler, thread, preemption, and synchronization work (including mutex/semaphore demonstrations). See the milestone reports and evidence folders for the associated test records.

## Screenshots

The images below are selected from the project's committed milestone evidence.

### Desktop and power controls
![GMU OS reboot confirmation](evidence/milestone8/m8_12_reboot_dialog_cancel.png)

### Code editor preview
![ResQ read-only code editor](evidence/milestone11_2/m11_2_08_editor_preview.png)

### Pong application
![Neon Pong gameplay](evidence/milestone11_2/m11_2_07_pong_active_gameplay.png)

### Hardware and interrupt monitor
![Corewatch hardware diagnostics](evidence/milestone11_2/m11_2_02_corewatch_immediate_render.png)

### FAT32 file explorer
![File Sentinel storage explorer](evidence/milestone10_1/m10_1_06_file_sentinel.png)

### 64-bit architecture information
![GMU OS architecture telemetry](evidence/milestone8/m8_03_app_gmuinfo.png)

For the complete milestone-by-milestone screenshot collection, open the [evidence directory](evidence/).

## Repository layout

| Path | Purpose |
| --- | --- |
| `bootloader/` | UEFI bootloader source |
| `kernel/` | Kernel, architecture, drivers, and desktop source |
| `build/` | Standard build outputs and test artifacts |
| `build_diag/` | Diagnostic build outputs and test artifacts |
| `evidence/` | Screenshot evidence organized by milestone |
| `reports/` | Technical milestone and validation reports |
| `original_reference/` | Selected reference material from the separate OS 0.1 project |
| `build_uefi.sh` | Standard build script |
| `build_diag.sh` | Diagnostic build script |
| `run_qemu_64.bat` | Windows QEMU launcher |

## Build

Build from Ubuntu or WSL with the required toolchain installed:

```bash
bash build_uefi.sh
```

Diagnostic build:

```bash
bash build_diag.sh
```

### Requirements

- Ubuntu or WSL
- GCC / GNU binutils
- NASM
- GNU-EFI
- mtools
- Python 3
- QEMU and OVMF for virtual-machine testing

Build scripts generate the required build and disk-image artifacts. Large disk images, temporary scratch data, and firmware binaries are intentionally not tracked in Git. The QEMU launcher expects the local OVMF firmware and disk image at the paths documented in the script; build or provision those locally before launching.

## Documentation and evidence

- [Architecture notes](README-ARCH.txt)
- [Milestone reports](reports/)
- [Project evidence and screenshots](evidence/)
- [Final conversion closure report](GMU_OS_0.2_FINAL_CONVERSION_CLOSURE_REPORT.md)

## Project notes

- GMU OS 0.2 is the independent 64-bit evolution of the earlier project.
- GMU OS 0.1 remains a separate, frozen 16-bit project.
- The diagnostic build script currently identifies itself as **Milestone 11.3.2**; milestone labels are retained as recorded in the source.
- Hardware readings and device behavior shown in QEMU are virtual-machine results and may differ from physical hardware.
