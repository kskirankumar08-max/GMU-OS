@echo off
REM ====================================================================
REM GMU OS 0.2 -- 64-Bit x86-64 UEFI QEMU Runner
REM ====================================================================

set QEMU="C:\Program Files\qemu\qemu-system-x86_64.exe"
set FIRMWARE="firmware\edk2-x86_64-code.fd"
set DISK="disk_images\gmuos2.img"

if not exist %DISK% (
    echo [ERROR] %DISK% not found! Please run build_uefi.sh first.
    exit /b 1
)

echo Starting GMU OS 0.2 (64-Bit UEFI) in QEMU...
%QEMU% -pflash %FIRMWARE% -drive file=%DISK%,format=raw,if=ide -snapshot -m 512M
