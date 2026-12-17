#include <stdint.h>
#include "include/bootinfo.h"
#include "arch/x86_64/gdt.h"
#include "arch/x86_64/idt.h"
#include "arch/x86_64/exceptions.h"
#include "arch/x86_64/irq.h"
#include "mm/pmm.h"
#include "mm/vmm.h"
#include "mm/heap.h"
#include "sched/thread.h"
#include "drivers/pic.h"
#include "drivers/timer.h"
#include "drivers/keyboard.h"
#include "drivers/diag.h"
#include "drivers/storage/ata.h"
#include "fs/fat32.h"
#include "drivers/fb.h"
#include "shell/shell.h"
#include "ui/desktop.h"

void kernel_main(gmu_boot_info_t *boot_info)
{
    /* 1. Initialize Framebuffer for visual diagnostics */
    if (boot_info && boot_info->magic == GMU_MAGIC_BOOT) {
        fb_init(&boot_info->fb);
    }

    /* 2. Initialize 64-bit GDT */
    gdt_init();

    /* 3. Validate Boot Information Packet */
    if (!boot_info || boot_info->magic != GMU_MAGIC_BOOT) {
        while (1) { __asm__ volatile ("cli; hlt"); }
    }

    /* 4. Initialize 64-bit IDT & Exception Handlers */
    idt_init();
    exceptions_init();

    /* 5. Initialize Physical Memory Manager (PMM) */
    pmm_init(boot_info);

    /* 6. Initialize Independent VMM & Switch CR3 */
    vmm_init(boot_info);

    /* 7. Initialize Dynamic Kernel Heap */
    kheap_init();

    /* 7b. Milestone 10.1: Initialize Kernel Thread Subsystem (TCB & Stack Foundation) */
    thread_init();

    /* 8. Hardware Interrupts, Timer & PS/2 Keyboard Init */
    pic_init();
    irq_init();
    timer_init(PIT_DEFAULT_HZ); /* 100 Hz timer tick */
    keyboard_init();
    diag_run_measurements(boot_info);

    /* 8b. Milestone 9: Native Storage Access & Read-Only FAT32 Filesystem */
    ata_init();
    fat32_init(block_dev_get_default());

    /* 9. Milestone 7: Initialize CYBERDSK 64-Bit Desktop Environment */
    desktop_init(boot_info);

    /* 10. Safe Hardware Interrupt Enablement */
    __asm__ volatile ("sti");

    /* 11. Main Kernel Interactive Loop */
    while (1) {
        desktop_step();
        __asm__ volatile ("hlt");
    }
}
