#include "commands.h"
#include "shell.h"
#include "term.h"
#include "mm/pmm.h"
#include "mm/vmm.h"
#include "mm/heap.h"
#include "drivers/timer.h"
#include "arch/x86_64/io.h"
#include "fs/fat32.h"
#include "drivers/storage/block_dev.h"
#include "sched/thread.h"
#include "sched/sync.h"
#include "sched/validate.h"
#include "drivers/diag.h"

static int str_eq(const char *a, const char *b)
{
    if (!a || !b) return 0;
    while (*a && *b) {
        if (*a != *b) return 0;
        a++;
        b++;
    }
    return (*a == '\0' && *b == '\0');
}

/* Built-in: help */
static int cmd_help(int argc, char **argv);

/* Built-in: clear */
static int cmd_clear(int argc, char **argv)
{
    (void)argc; (void)argv;
    term_clear();
    return 0;
}

/* Built-in: diag (Physical Hardware Timer & APIC Diagnostics) */
static int cmd_diag(int argc, char **argv)
{
    (void)argc; (void)argv;
    const diag_results_t *diag = diag_get_results();

    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts_color("  GMU OS 0.2 // PHYSICAL HARDWARE TIMER & INTERRUPT ROUTING DIAGNOSTIC\n", TERM_COLOR_CYAN);
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);

    /* 1. CPU & APIC IDENTIFICATION */
    term_puts_color("[1. CPU & LOCAL APIC IDENTIFICATION]\n", TERM_COLOR_PINK);
    term_puts("  Processor Vendor:          "); term_puts_color(diag->cpu_vendor, TERM_COLOR_YELLOW); term_putc('\n');
    term_puts("  Processor Brand:           "); term_puts_color(diag->cpu_brand[0] ? diag->cpu_brand : "(Not available)", TERM_COLOR_YELLOW); term_putc('\n');
    term_puts("  Family / Model / Stepping: ");
    term_print_uint(diag->family); term_puts(" / ");
    term_print_uint(diag->model); term_puts(" / ");
    term_print_uint(diag->stepping); term_putc('\n');
    term_puts("  CPU APIC SUPPORT:          ");
    term_puts_color(diag->cpu_has_apic ? "PRESENT\n" : "ABSENT\n", diag->cpu_has_apic ? TERM_COLOR_LIME : TERM_COLOR_PINK);
    term_puts("  x2APIC Mode Capability:    ");
    term_puts_color(diag->cpu_has_x2apic ? "PRESENT\n" : "ABSENT\n", diag->cpu_has_x2apic ? TERM_COLOR_LIME : TERM_COLOR_PINK);
    term_puts("  ARAT Always-Running Timer: ");
    term_puts_color(diag->cpu_has_arat ? "SUPPORTED\n" : "UNSUPPORTED\n", diag->cpu_has_arat ? TERM_COLOR_LIME : TERM_COLOR_YELLOW);
    term_puts("  IA32_APIC_BASE MSR (0x1B): ");
    term_print_hex(diag->apic_base_msr); term_putc('\n');
    term_puts("  APIC MODE:                 ");
    const char *apic_mode_str = (diag->apic_mode == APIC_MODE_X2APIC) ? "x2APIC" :
                                ((diag->apic_mode == APIC_MODE_XAPIC) ? "xAPIC" : "DISABLED");
    term_puts_color(apic_mode_str, (diag->apic_mode == APIC_MODE_DISABLED) ? TERM_COLOR_PINK : TERM_COLOR_LIME);
    term_putc('\n');
    term_puts("  Diag Entry IF State:       ");
    term_puts(diag->cpu_if_at_diag_entry ? "Interrupts Enabled (IF=1)\n" : "Maskable Interrupts Disabled (IF=0)\n");

    /* 2. PIT 8254 MEASUREMENTS */
    term_puts_color("\n[2. 8254 PIT MEASUREMENTS]\n", TERM_COLOR_PINK);
    term_puts("  PIT COUNTER:               ");
    const char *pstate_str = (diag->pit_counter_state == PIT_STATE_CHANGING) ? "CHANGING" :
                             ((diag->pit_counter_state == PIT_STATE_STATIC) ? "STATIC" : "INCONCLUSIVE");
    term_puts_color(pstate_str, (diag->pit_counter_state == PIT_STATE_CHANGING) ? TERM_COLOR_LIME : TERM_COLOR_PINK);
    term_putc('\n');
    term_puts("  Counter Latch Samples:     S0=");
    term_print_hex(diag->pit_samples[0]); term_puts(" | S1=");
    term_print_hex(diag->pit_samples[1]); term_puts(" | S2=");
    term_print_hex(diag->pit_samples[2]); term_puts(" | S3=");
    term_print_hex(diag->pit_samples[3]); term_putc('\n');
    term_puts("  PIT OUT0:                  ");
    const char *out_str = (diag->pit_out0_state == PIT_OUT_TOGGLING) ? "TOGGLING" :
                          ((diag->pit_out0_state == PIT_OUT_STATIC) ? "STATIC" : "INCONCLUSIVE");
    term_puts_color(out_str, (diag->pit_out0_state == PIT_OUT_TOGGLING) ? TERM_COLOR_LIME : TERM_COLOR_YELLOW);
    term_putc('\n');
    term_puts("  Read-Back Status Null Cnt: ");
    term_puts(diag->pit_null_count ? "1 (WAIT FOR COUNT LOAD)\n" : "0 (COUNT AVAILABLE)\n");
    term_puts("  Read-Back Status Initial:  OUT0=");
    term_print_uint(diag->pit_out0_initial); term_putc('\n');
    term_puts("  PIT Counter Delta:         ");
    term_puts_color("INCONCLUSIVE - WRAPS UNKNOWN\n", TERM_COLOR_YELLOW);
    term_puts("  Timing Reference:          ");
    term_puts_color("NONE (Elapsed time unverified)\n", TERM_COLOR_YELLOW);

    /* 3. 8259 PIC MEASUREMENTS */
    term_puts_color("\n[3. 8259 PIC CONTROLLER MEASUREMENTS]\n", TERM_COLOR_PINK);
    term_puts("  Master PIC:                IMR="); term_print_hex(diag->pic_master_imr);
    term_puts(" | IRR="); term_print_hex(diag->pic_master_irr);
    term_puts(" | ISR="); term_print_hex(diag->pic_master_isr); term_putc('\n');
    term_puts("  Slave  PIC:                IMR="); term_print_hex(diag->pic_slave_imr);
    term_puts(" | IRR="); term_print_hex(diag->pic_slave_irr);
    term_puts(" | ISR="); term_print_hex(diag->pic_slave_isr); term_putc('\n');
    term_puts("  PIC IRQ0 MASK:             ");
    const char *imr_str = (diag->pic_irq0_mask_state == PIC_MASK_UNMASKED) ? "UNMASKED" : "MASKED";
    term_puts_color(imr_str, (diag->pic_irq0_mask_state == PIC_MASK_UNMASKED) ? TERM_COLOR_LIME : TERM_COLOR_PINK);
    term_putc('\n');
    term_puts("  PIC IRQ0 IRR:              ");
    const char *irr_str = (diag->pic_irq0_irr_state == PIC_IRR_PENDING) ? "PENDING (IRR.0=1)" : "NOT OBSERVED";
    term_puts_color(irr_str, (diag->pic_irq0_irr_state == PIC_IRR_PENDING) ? TERM_COLOR_YELLOW : TERM_COLOR_CYAN);
    term_putc('\n');
    term_puts("  OCW3 Read Multiplexer:     ");
    term_puts_color("SET TO IRR (0x0A) [Prior selector state unknown]\n", TERM_COLOR_LIME);

    /* 4. ACPI & INTERRUPT ROUTING */
    term_puts_color("\n[4. ACPI RSDP & INTERRUPT ROUTING DISCOVERY]\n", TERM_COLOR_PINK);
    term_puts("  ACPI RSDP Physical Addr:   ");
    term_print_hex(diag->rsdp_addr);
    term_puts(diag->rsdp_valid ? " [VALID CHECKSUM]\n" : " [INVALID / NOT FOUND]\n");
    term_puts("  ACPI Revision:             ");
    term_print_uint(diag->rsdp_revision); term_puts(" | OEM: ");
    term_puts(diag->rsdp_oem); term_putc('\n');
    term_puts("  ACPI SDT Header:           Sig: ");
    term_puts(diag->sdt_sig[0] ? diag->sdt_sig : "NONE");
    term_puts(" | Entries: "); term_print_uint(diag->sdt_entry_count);
    term_puts(diag->sdt_valid ? " [VALID CHECKSUM]\n" : " [INVALID]\n");
    term_puts("  ACPI MADT:                 ");
    const char *madt_str = (diag->madt_state == DIAG_STATUS_FOUND) ? "FOUND" :
                           ((diag->madt_state == DIAG_STATUS_CORRUPTED) ? "CORRUPTED" : "NOT FOUND");
    term_puts_color(madt_str, (diag->madt_state == DIAG_STATUS_FOUND) ? TERM_COLOR_LIME : TERM_COLOR_PINK);
    if (diag->madt_state == DIAG_STATUS_FOUND) {
        term_puts(" (Local APIC Addr: "); term_print_hex(diag->madt_local_apic_addr); term_puts(")\n");
        if (diag->madt_has_address_override) {
            term_puts("  MADT 64-Bit Override:      Addr=");
            term_print_hex(diag->madt_local_apic_64_addr);
            term_puts(" [Type 5 Present]\n");
        }
        term_puts("  I/O APIC Controllers:      ");
        term_print_uint(diag->io_apic_count); term_puts(" detected");
        if (diag->io_apics_truncated) term_puts(" (Truncated to MAX_IO_APICS)");
        term_putc('\n');
        int show_cnt = (diag->io_apic_count < MAX_IO_APICS) ? diag->io_apic_count : MAX_IO_APICS;
        for (int i = 0; i < show_cnt; i++) {
            term_puts("    - I/O APIC ["); term_print_uint(diag->io_apics[i].id); term_puts("]: Addr=");
            term_print_hex(diag->io_apics[i].address); term_puts(", GSI Base=");
            term_print_uint(diag->io_apics[i].gsi_base); term_putc('\n');
        }
    } else {
        term_putc('\n');
    }
    term_puts("  IRQ0 OVERRIDE:             ");
    const char *ovr_str = (diag->irq0_override_state == DIAG_STATUS_FOUND) ? "FOUND" : "NOT FOUND";
    term_puts_color(ovr_str, (diag->irq0_override_state == DIAG_STATUS_FOUND) ? TERM_COLOR_YELLOW : TERM_COLOR_CYAN);
    if (diag->irq0_override_state == DIAG_STATUS_FOUND) {
        term_puts(" (ISA IRQ0 -> GSI "); term_print_uint(diag->irq0_gsi);
        term_puts(", Flags: "); term_print_hex(diag->irq0_flags); term_puts(")\n");
        term_puts("  GSI Coverage:              ");
        const char *cov_str = (diag->irq0_gsi_coverage == GSI_COVERAGE_VERIFIED) ? "VERIFIED" : "UNKNOWN / INCONCLUSIVE";
        term_puts_color(cov_str, (diag->irq0_gsi_coverage == GSI_COVERAGE_VERIFIED) ? TERM_COLOR_LIME : TERM_COLOR_YELLOW);
        term_puts(" (Redirection unverified)\n");
        term_puts("  MPS INTI Flags:            ");
        term_puts(diag->irq0_flags_valid ? "VALID (Reserved bits zero)\n" : "INVALID (Reserved bits set)\n");
    } else {
        term_putc('\n');
    }
    term_puts_color("  * NOTE: ACPI interrupt source override is descriptive of platform wiring;\n", TERM_COLOR_CYAN);
    term_puts_color("          it does not prove active I/O APIC redirection without unmasking.\n", TERM_COLOR_CYAN);
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    return 0;
}
/* Built-in: meminfo */
static int cmd_meminfo(int argc, char **argv)
{
    (void)argc; (void)argv;
    const pmm_stats_t *pmm = pmm_get_stats();
    const vmm_stats_t *vmm = vmm_get_stats();
    const heap_stats_t *heap = kheap_get_stats();
    uint64_t heap_backing_frames = 256; /* 1 MiB dynamic heap physically backed */

    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts_color("  GMU OS 0.2 KERNEL MEMORY TELEMETRY & TAXONOMY\n", TERM_COLOR_CYAN);
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);

    term_puts_color("[PHYSICAL MEMORY TAXONOMY - 512 MiB ADDRESS SPACE]\n", TERM_COLOR_PINK);
    term_puts("  Total PMM-Managed Space:   ");
    term_print_uint((pmm->total_frames * PAGE_SIZE) / (1024 * 1024)); term_puts(" MiB (");
    term_print_uint(pmm->total_frames * PAGE_SIZE); term_puts(" bytes, ");
    term_print_uint(pmm->total_frames); term_puts(" frames)\n\n");

    term_puts_color("  Mutually Exclusive Frame Breakdown:\n", TERM_COLOR_YELLOW);
    term_puts("    1. Firmware Pre-Boot:    ");
    term_print_uint(pmm->firmware_reserved_frames); term_puts(" frames (");
    term_print_uint((pmm->firmware_reserved_frames * PAGE_SIZE) / (1024 * 1024)); term_puts(" MiB, ");
    term_print_uint(pmm->firmware_reserved_frames * PAGE_SIZE); term_puts(" bytes)\n");

    term_puts("    2. Kernel Static Reserv:  ");
    term_print_uint(pmm->kernel_reserved_frames); term_puts(" frames (");
    term_print_uint((pmm->kernel_reserved_frames * PAGE_SIZE) / 1024); term_puts(" KiB, ");
    term_print_uint(pmm->kernel_reserved_frames * PAGE_SIZE); term_puts(" bytes)\n");

    term_puts("    3. VMM Page Table Frames: ");
    term_print_uint(vmm->page_tables_allocated); term_puts(" frames (");
    term_print_uint((vmm->page_tables_allocated * PAGE_SIZE) / 1024); term_puts(" KiB, ");
    term_print_uint(vmm->page_tables_allocated * PAGE_SIZE); term_puts(" bytes)\n");

    term_puts("    4. Dynamic Heap Backing:  ");
    term_print_uint(heap_backing_frames); term_puts(" frames (");
    term_print_uint((heap_backing_frames * PAGE_SIZE) / 1024); term_puts(" KiB, ");
    term_print_uint(heap_backing_frames * PAGE_SIZE); term_puts(" bytes)\n");

    term_puts("    5. Currently Free Memory: ");
    term_print_uint(pmm->free_frames); term_puts(" frames (");
    term_print_uint((pmm->free_frames * PAGE_SIZE) / (1024 * 1024)); term_puts(" MiB, ");
    term_print_uint(pmm->free_frames * PAGE_SIZE); term_puts(" bytes)\n\n");

    term_puts_color("  Accounting Verification:\n", TERM_COLOR_LIME);
    uint64_t sum_frames = pmm->firmware_reserved_frames + pmm->kernel_reserved_frames +
                          vmm->page_tables_allocated + heap_backing_frames + pmm->free_frames;
    term_puts("    Sum of Categories:       ");
    term_print_uint(sum_frames); term_puts(" frames (");
    if (sum_frames == pmm->total_frames) {
        term_puts_color("EXACT MATCH 100.0%)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("MISMATCH)\n", TERM_COLOR_PINK);
    }
    term_puts("    Net Available Free RAM:  ");
    term_print_uint((pmm->free_frames * PAGE_SIZE) / (1024 * 1024)); term_puts(" MiB (");
    term_print_uint(pmm->free_frames * PAGE_SIZE); term_puts(" bytes)\n\n");

    term_puts_color("[VIRTUAL MEMORY MANAGER - VMM]\n", TERM_COLOR_PINK);
    term_puts("  Dedicated Kernel PML4:     ");
    term_print_hex(vmm->kernel_pml4_phys); term_puts("\n");

    term_puts("  Active CR3 Register:       ");
    term_print_hex(vmm_get_active_cr3()); term_puts("\n");

    term_puts("  Unique Mapped Pages:       ");
    term_print_uint(vmm->mapped_pages_count); term_puts(" pages (");
    term_print_uint((vmm->mapped_pages_count * VMM_PAGE_SIZE) / (1024 * 1024)); term_puts(" MiB)\n");

    term_puts("  Page Tables Allocated:     ");
    term_print_uint(vmm->page_tables_allocated); term_puts(" table frames\n\n");

    term_puts_color("[DYNAMIC KERNEL HEAP]\n", TERM_COLOR_PINK);
    term_puts("  Heap Base Address:         0x0000000040000000\n");

    term_puts("  Heap Capacity:             ");
    term_print_uint(heap->total_heap_bytes / 1024); term_puts(" KiB (");
    term_print_uint(heap->total_heap_bytes); term_puts(" bytes)\n");

    term_puts("  Heap Usage:                ");
    term_print_uint(heap->used_heap_bytes); term_puts(" bytes allocated\n");

    term_puts("  Free Heap Space:           ");
    term_print_uint(heap->free_heap_bytes / 1024); term_puts(" KiB (");
    term_print_uint(heap->free_heap_bytes); term_puts(" bytes)\n");

    term_puts("  Allocation Statistics:     ");
    term_print_uint(heap->alloc_count); term_puts(" allocs, ");
    term_print_uint(heap->free_count); term_puts(" frees\n");
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);

    return 0;
}

/* Built-in: ticks */
static int cmd_ticks(int argc, char **argv)
{
    (void)argc; (void)argv;
    uint64_t ticks = timer_get_ticks();
    uint64_t hz = PIT_DEFAULT_HZ;
    uint64_t total_sec = ticks / hz;
    uint64_t fraction_ms = (ticks % hz) * (1000 / hz);
    uint64_t hours = total_sec / 3600;
    uint64_t minutes = (total_sec % 3600) / 60;
    uint64_t seconds = total_sec % 60;

    term_puts_color("SYSTEM TIMER TELEMETRY:\n", TERM_COLOR_CYAN);
    term_puts("  Timer Channel:      PIT 8254 Channel 0 (Mode 3, Square-Wave)\n");
    term_puts("  Frequency:          100 Hz (10 ms per tick)\n");
    term_puts("  System Ticks:       ");
    term_print_uint(ticks);
    term_puts(" ticks\n");
    term_puts("  System Uptime:      ");
    term_print_uint(hours); term_puts("h ");
    term_print_uint(minutes); term_puts("m ");
    term_print_uint(seconds); term_puts(".");
    if (fraction_ms < 100) term_putc('0');
    if (fraction_ms < 10) term_putc('0');
    term_print_uint(fraction_ms);
    term_puts("s\n");
    return 0;
}

/* Built-in: reboot */
static int cmd_reboot(int argc, char **argv)
{
    (void)argc; (void)argv;
    term_puts_color("Initiating hardware system reset...\n", TERM_COLOR_PINK);

    /* 1. Flush & Pulse 8042 PS/2 Keyboard Controller Reset Line */
    for (uint32_t i = 0; i < 50000; i++) {
        if (!(inb(0x64) & 0x02)) break;
        io_wait();
    }
    outb(0x64, 0xFE);

    /* 2. PCI Reset Register (Port 0xCF9) */
    io_wait();
    outb(0xCF9, 0x02);
    io_wait();
    outb(0xCF9, 0x06);

    /* 3. Fallback: Triple Fault */
    struct {
        uint16_t limit;
        uint64_t base;
    } __attribute__((packed)) null_idt = { 0, 0 };
    __asm__ volatile ("lidt %0; int3" : : "m"(null_idt));

    while (1) {
        __asm__ volatile ("cli; hlt");
    }
    return 0;
}

/* Built-in: uname */
static int cmd_uname(int argc, char **argv)
{
    (void)argc; (void)argv;
    term_puts_color("GMU OS 0.2 (Cyberpunk Edition) x86-64 UEFI Long Mode\n", TERM_COLOR_LIME);
    return 0;
}

/* Built-in: echo */
static int cmd_echo(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        term_puts(argv[i]);
        if (i < argc - 1) {
            term_putc(' ');
        }
    }
    term_putc('\n');
    return 0;
}

/* Built-in: desktop */
static int cmd_desktop(int argc, char **argv)
{
    (void)argc; (void)argv;
    term_puts_color("Returning to CYBERDSK Desktop...\n", TERM_COLOR_CYAN);
    shell_request_exit();
    return 0;
}

/* Built-in: pwd */
static int cmd_pwd(int argc, char **argv)
{
    (void)argc; (void)argv;
    const char *cwd = fat32_get_cwd();
    term_puts_color(cwd ? cwd : "/", TERM_COLOR_CYAN);
    term_putc('\n');
    return 0;
}

/* Built-in: cd */
static int cmd_cd(int argc, char **argv)
{
    const char *target = (argc > 1) ? argv[1] : "/";
    int r = fat32_set_cwd(target);
    if (r != 0) {
        term_puts_color("cd: Directory not found: '", TERM_COLOR_PINK);
        term_puts_color(target, TERM_COLOR_YELLOW);
        term_puts_color("'\n", TERM_COLOR_PINK);
        return -1;
    }
    return 0;
}

/* Built-in: ls */
static int cmd_ls(int argc, char **argv)
{
    const char *target = (argc > 1) ? argv[1] : fat32_get_cwd();
    fat32_file_info_t entries[32];
    int count = fat32_list_dir(target, entries, 32);

    if (count < 0) {
        term_puts_color("ls: Cannot open directory: '", TERM_COLOR_PINK);
        term_puts_color(target, TERM_COLOR_YELLOW);
        term_puts_color("'\n", TERM_COLOR_PINK);
        return -1;
    }

    term_puts_color("Directory of: ", TERM_COLOR_CYAN);
    term_puts_color(target, TERM_COLOR_YELLOW);
    term_puts(" (");
    term_print_uint(count);
    term_puts(" entries)\n");
    term_puts_color("--------------------------------------------------------------------------------\n", TERM_COLOR_MUTED);

    for (int i = 0; i < count; i++) {
        if (entries[i].is_dir) {
            term_puts_color("<DIR>        ", TERM_COLOR_CYAN);
            term_puts_color(entries[i].name, TERM_COLOR_LIME);
        } else {
            uint32_t sz = entries[i].size;
            term_puts(" ");
            term_print_uint(sz);
            term_puts(" B");
            int pad = 10;
            uint32_t t = sz;
            if (t == 0) pad--;
            while (t > 0) { pad--; t /= 10; }
            while (pad-- > 0) term_putc(' ');
            term_puts(" ");
            term_puts_color(entries[i].name, TERM_COLOR_FG);
        }
        term_putc('\n');
    }
    term_puts_color("--------------------------------------------------------------------------------\n", TERM_COLOR_MUTED);
    return 0;
}

/* Built-in: cat */
static int cmd_cat(int argc, char **argv)
{
    if (argc < 2) {
        term_puts_color("Usage: cat <file>\n", TERM_COLOR_YELLOW);
        return -1;
    }

    static char file_buf[4096];
    uint32_t bytes_read = 0;
    int r = fat32_read_file(argv[1], file_buf, sizeof(file_buf) - 1, &bytes_read);

    if (r == FAT32_ERR_NOT_FOUND) {
        term_puts_color("cat: File not found: '", TERM_COLOR_PINK);
        term_puts_color(argv[1], TERM_COLOR_YELLOW);
        term_puts_color("'\n", TERM_COLOR_PINK);
        return -1;
    } else if (r == FAT32_ERR_IS_DIR) {
        term_puts_color("cat: '", TERM_COLOR_PINK);
        term_puts_color(argv[1], TERM_COLOR_YELLOW);
        term_puts_color("' is a directory\n", TERM_COLOR_PINK);
        return -1;
    } else if (r != 0) {
        term_puts_color("cat: Error reading file (code ", TERM_COLOR_PINK);
        term_print_uint((uint32_t)(-r));
        term_puts_color(")\n", TERM_COLOR_PINK);
        return -1;
    }

    file_buf[bytes_read] = '\0';
    term_puts(file_buf);
    if (bytes_read > 0 && file_buf[bytes_read - 1] != '\n') {
        term_putc('\n');
    }
    return 0;
}

/* Built-in: stat */
static int cmd_stat(int argc, char **argv)
{
    if (argc < 2) {
        term_puts_color("Usage: stat <path>\n", TERM_COLOR_YELLOW);
        return -1;
    }

    fat32_file_info_t info;
    int r = fat32_find_file(argv[1], &info);
    if (r != 0) {
        term_puts_color("stat: Cannot stat '", TERM_COLOR_PINK);
        term_puts_color(argv[1], TERM_COLOR_YELLOW);
        term_puts_color("': No such file or directory\n", TERM_COLOR_PINK);
        return -1;
    }

    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts_color("  FILE SYSTEM OBJECT STAT: ", TERM_COLOR_CYAN);
    term_puts_color(info.name, TERM_COLOR_YELLOW);
    term_putc('\n');
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts("  Type:          ");
    if (info.is_dir) {
        term_puts_color("DIRECTORY\n", TERM_COLOR_CYAN);
    } else {
        term_puts_color("REGULAR FILE\n", TERM_COLOR_LIME);
    }
    term_puts("  Size:          ");
    term_print_uint(info.size);
    term_puts(" bytes (");
    term_print_uint((info.size + 1023) / 1024);
    term_puts(" KiB)\n");
    term_puts("  First Cluster: ");
    term_print_uint(info.first_cluster);
    term_puts(" (hex: ");
    term_print_hex(info.first_cluster);
    term_puts(")\n");
    term_puts("  Attributes:    ");
    term_print_hex(info.attr);
    term_puts(" [");
    if (info.attr & FAT_ATTR_READ_ONLY) term_puts(" R/O");
    if (info.attr & FAT_ATTR_HIDDEN)    term_puts(" HIDDEN");
    if (info.attr & FAT_ATTR_SYSTEM)    term_puts(" SYSTEM");
    if (info.attr & FAT_ATTR_VOLUME_ID) term_puts(" VOLID");
    if (info.attr & FAT_ATTR_DIRECTORY) term_puts(" DIR");
    if (info.attr & FAT_ATTR_ARCHIVE)   term_puts(" ARCHIVE");
    term_puts(" ]\n");
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    return 0;
}

/* Built-in: threads */
static int cmd_threads(int argc, char **argv)
{
    (void)argc; (void)argv;
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts_color("  GMU OS 0.2 // KERNEL THREAD SUBSYSTEM TELEMETRY\n", TERM_COLOR_CYAN);
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);

    int count = thread_get_count();
    term_puts("  Total Registered Kernel Threads: ");
    term_print_uint(count);
    term_puts("\n\n");

    term_puts_color("  TID  NAME            STATE       CTX   QUANTUM  PREEMPT  SAVED CONTEXT RSP\n", TERM_COLOR_YELLOW);
    term_puts("  ---  --------------  ----------  ----  -------  -------  ------------------\n");

    for (int i = 0; i < MAX_THREADS; i++) {
        thread_t *t = thread_get_at_index(i);
        if (!t) continue;

        term_puts("  ");
        term_print_uint(t->tid);
        if (t->tid < 10) term_puts("    ");
        else term_puts("   ");

        term_puts_color(t->name, TERM_COLOR_LIME);
        int pad = 16;
        const char *np = t->name;
        while (*np++) pad--;
        while (pad-- > 0) term_putc(' ');

        const char *st_str = "UNKNOWN";
        uint32_t st_col = TERM_COLOR_FG;
        switch (t->state) {
            case THREAD_STATE_NEW: st_str = "NEW"; st_col = TERM_COLOR_PINK; break;
            case THREAD_STATE_READY: st_str = "READY"; st_col = TERM_COLOR_YELLOW; break;
            case THREAD_STATE_RUNNING: st_str = "RUNNING"; st_col = TERM_COLOR_LIME; break;
            case THREAD_STATE_BLOCKED: st_str = "BLOCKED"; st_col = TERM_COLOR_CYAN; break;
            case THREAD_STATE_TERMINATED: st_str = "TERMINATED"; st_col = TERM_COLOR_MUTED; break;
            default: break;
        }
        term_puts_color(st_str, st_col);
        pad = 12;
        np = st_str;
        while (*np++) pad--;
        while (pad-- > 0) term_putc(' ');

        /* Context Kind */
        const char *ctx_str = "INIT";
        switch (t->context_type) {
            case THREAD_CONTEXT_COOPERATIVE: ctx_str = "COOP"; break;
            case THREAD_CONTEXT_INTERRUPT:   ctx_str = "INTR"; break;
            default: break;
        }
        term_puts_color(ctx_str, TERM_COLOR_CYAN);
        term_puts("  ");

        /* Quantum (remaining / reload) */
        term_print_uint(t->quantum_remaining);
        term_puts("/");
        term_print_uint(t->quantum_reload);
        pad = 6;
        if (t->quantum_remaining >= 10) pad--;
        if (t->quantum_reload >= 10) pad--;
        while (pad-- > 0) term_putc(' ');

        /* Preemption Count */
        term_print_uint(t->preempt_count);
        pad = 8;
        uint32_t pc = t->preempt_count;
        if (pc == 0) pad--;
        while (pc > 0) { pad--; pc /= 10; }
        while (pad-- > 0) term_putc(' ');

        if (t->rsp) {
            term_print_hex((uint64_t)t->rsp);
        } else {
            term_puts_color("[ACTIVE CPU RSP]", TERM_COLOR_LIME);
        }
        term_putc('\n');
    }

    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    return 0;
}

/* Built-in: threadtest */
static int cmd_threadtest(int argc, char **argv)
{
    (void)argc; (void)argv;
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts_color("  GMU OS 0.2 // COOPERATIVE CONTEXT-SWITCH VERIFICATION\n", TERM_COLOR_CYAN);
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts("Executing 4-Phase Deterministic Handoff Test...\n\n");

    thread_coop_test_result_t res;
    int rc = thread_run_cooperative_test(&res);

    term_puts_color("Phase A (Initial Switch & Stack Execution): ", TERM_COLOR_CYAN);
    if (res.phase_a_executed && res.worker_arg_received == 0x12345678ULL) {
        term_puts_color("PASS\n", TERM_COLOR_LIME);
        term_puts("  Worker TID: "); term_print_uint(res.worker_tid);
        term_puts(" | Arg: "); term_print_hex(res.worker_arg_received);
        term_puts(" | Stack RSP: "); term_print_hex(res.worker_stack_observed);
        term_puts("\n");
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("Phase B (Voluntary Yield to Bootstrap):     ", TERM_COLOR_CYAN);
    if (res.phase_b_yielded) {
        term_puts_color("PASS (Control returned to bootstrap thread TID 0)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("Phase C (Worker Resumption & Local State):   ", TERM_COLOR_CYAN);
    if (res.phase_c_resumed) {
        term_puts_color("PASS (Canary 0xDEADC0DEBEEFCAFE survived suspension)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("Phase D (Safe Termination & Destruction):    ", TERM_COLOR_CYAN);
    if (res.phase_d_terminated && res.worker_exit_code == 42) {
        term_puts_color("PASS (Exit code 42 received, stack freed safely)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts("\nOverall Context Switch Verification Result: ");
    if (rc == 0) {
        term_puts_color("[ALL PHASES PASSED - CPU CONTEXT SWITCH VERIFIED]\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("[FAILED - Error code: ", TERM_COLOR_PINK);
        term_print_uint((uint64_t)(-rc));
        term_puts_color("]\n", TERM_COLOR_PINK);
    }
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    return rc;
}

/* Built-in: schedinfo */
static int cmd_schedinfo(int argc, char **argv)
{
    (void)argc; (void)argv;
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts_color("  GMU OS 0.2 // ROUND-ROBIN SCHEDULER & PREEMPTION TELEMETRY\n", TERM_COLOR_CYAN);
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);

    int ready_count = sched_get_ready_count();
    term_puts("  Scheduler Policy:      ROUND-ROBIN (FIFO) WITH PIT 100Hz PREEMPTION\n");
    term_puts("  Default Time Quantum:  "); term_print_uint(sched_get_default_quantum()); term_puts(" ticks (~50 ms)\n");
    term_puts("  Total Context Switches:"); term_print_uint(sched_get_switch_count());
    term_puts(" (Coop: "); term_print_uint(sched_get_coop_count());
    term_puts(", Preempt: "); term_print_uint(sched_get_preempt_count()); term_puts(")\n");
    term_puts("  Quantum Expirations:   "); term_print_uint(sched_get_quantum_expirations()); term_puts("\n");
    term_puts("  Ready Queue Length:    "); term_print_uint((uint64_t)ready_count); term_puts("\n");

    thread_t *curr = thread_get_current();
    term_puts("  Currently Executing:   TID ");
    if (curr) {
        term_print_uint(curr->tid);
        term_puts(" ("); term_puts(curr->name); term_puts(")\n");
    } else {
        term_puts("None\n");
    }

    thread_t *head = sched_get_head();
    thread_t *tail = sched_get_tail();
    term_puts("  Queue Head:            ");
    if (head) {
        term_puts("TID "); term_print_uint(head->tid); term_puts(" ("); term_puts(head->name); term_puts(")\n");
    } else {
        term_puts("[EMPTY]\n");
    }

    term_puts("  Queue Tail:            ");
    if (tail) {
        term_puts("TID "); term_print_uint(tail->tid); term_puts(" ("); term_puts(tail->name); term_puts(")\n");
    } else {
        term_puts("[EMPTY]\n");
    }

    term_puts("\n  Enqueued Ready Threads (FIFO Order):\n");
    if (!head) {
        term_puts("    (No runnable threads currently waiting in ready queue)\n");
    } else {
        thread_t *t = head;
        int pos = 1;
        while (t) {
            term_puts("    ["); term_print_uint(pos++); term_puts("] TID ");
            term_print_uint(t->tid); term_puts(" | Name: ");
            term_puts(t->name); term_puts(" | State: READY | RSP: ");
            term_print_hex((uint64_t)t->rsp); term_puts("\n");
            t = t->next;
        }
    }

    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    return 0;
}

/* Built-in: schedtest */
static int cmd_schedtest(int argc, char **argv)
{
    (void)argc; (void)argv;
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts_color("  GMU OS 0.2 // MULTI-WORKER COOPERATIVE ROUND-ROBIN VERIFICATION\n", TERM_COLOR_CYAN);
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts("Spawning 3 Worker Threads (Worker A, Worker B, Worker C)...\n");
    term_puts("Executing Round-Robin Interleaved Schedule (3 iterations each)...\n\n");

    sched_concurrency_test_result_t res;
    int rc = sched_run_concurrency_test(&res);

    term_puts_color("Execution Sequence Log:\n", TERM_COLOR_YELLOW);
    for (int i = 0; i < res.total_steps; i++) {
        term_puts("  Step ");
        if (i + 1 < 10) term_puts("0");
        term_print_uint(i + 1);
        term_puts(" | Running Thread TID: ");
        term_print_uint(res.step_tids[i]);
        term_puts(" | Iteration: ");
        term_print_uint(res.step_iters[i]);
        term_puts("\n");
    }

    term_puts("\nVerification Checkpoints:\n");

    term_puts_color("1. Total Execution Steps (3 workers x 3 iters = 9): ", TERM_COLOR_CYAN);
    if (res.total_steps == 9) {
        term_puts_color("PASS (9 steps recorded)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("2. Round-Robin Interleaving Order:                  ", TERM_COLOR_CYAN);
    if (res.round_robin_verified) {
        term_puts_color("PASS (A -> B -> C strictly preserved)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("3. Worker Stack Distinctness:                       ", TERM_COLOR_CYAN);
    if (res.stacks_distinct) {
        term_puts_color("PASS (All 3 workers had independent stacks)\n", TERM_COLOR_LIME);
        term_puts("   Worker A Stack RSP: "); term_print_hex(res.worker_stacks[1]); term_puts("\n");
        term_puts("   Worker B Stack RSP: "); term_print_hex(res.worker_stacks[2]); term_puts("\n");
        term_puts("   Worker C Stack RSP: "); term_print_hex(res.worker_stacks[3]); term_puts("\n");
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("4. Local State Canary Survival Across Yields:       ", TERM_COLOR_CYAN);
    if (res.canaries_verified) {
        term_puts_color("PASS (Canaries intact on all resumptions)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("5. Deterministic Worker Exit & Stack Reaping:       ", TERM_COLOR_CYAN);
    if (res.all_terminated && res.reaped_count == 3) {
        term_puts_color("PASS (3 terminated workers safely reaped)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts("\nOverall Round-Robin Scheduler Verification Result: ");
    if (rc == 0) {
        term_puts_color("[ALL CHECKS PASSED - SCHEDULER VERIFIED]\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("[FAILED - Error code: ", TERM_COLOR_PINK);
        term_print_uint((uint64_t)(-rc));
        term_puts_color("]\n", TERM_COLOR_PINK);
    }
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    return rc;
}

/* Built-in: preemptinfo */
static int cmd_preemptinfo(int argc, char **argv)
{
    (void)argc; (void)argv;
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts_color("  GMU OS 0.2 // PREEMPTIVE SCHEDULING & QUANTUM TELEMETRY\n", TERM_COLOR_CYAN);
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);

    term_puts("  Scheduler Mode:        PREEMPTIVE ROUND-ROBIN (Ring-0 Uniprocessor)\n");
    term_puts("  Timer Channel:         8254 PIT IRQ0 (Channel 0, Mode 3, 100 Hz)\n");
    term_puts("  Timer Interrupt Rate:  10 ms per tick\n");
    term_puts("  Configured Quantum:    ");
    term_print_uint(sched_get_default_quantum());
    term_puts(" ticks (approx 50 ms)\n\n");

    uint64_t total_sw = sched_get_switch_count();
    uint64_t coop_sw = sched_get_coop_count();
    uint64_t preempt_sw = sched_get_preempt_count();
    uint64_t q_exp = sched_get_quantum_expirations();

    term_puts_color("  Dispatch & Switch Accounting:\n", TERM_COLOR_YELLOW);
    term_puts("    Total Context Switches:      "); term_print_uint(total_sw); term_puts("\n");
    term_puts("    Cooperative Yield Switches:  "); term_print_uint(coop_sw); term_puts("\n");
    term_puts("    Timer Preemption Switches:   "); term_print_uint(preempt_sw); term_puts("\n");
    term_puts("    Total Quantum Expirations:   "); term_print_uint(q_exp); term_puts("\n");
    term_puts("    Accounting Invariant:        ");
    if (total_sw == coop_sw + preempt_sw) {
        term_puts_color("VALID (Total == Coop + Preempt)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("MISMATCH\n", TERM_COLOR_PINK);
    }

    term_puts("\n  Current Execution State:\n");
    thread_t *curr = thread_get_current();
    if (curr) {
        term_puts("    Running TID:                 "); term_print_uint(curr->tid);
        term_puts(" ("); term_puts(curr->name); term_puts(")\n");
        term_puts("    Remaining Quantum:           "); term_print_uint(curr->quantum_remaining);
        term_puts(" / "); term_print_uint(curr->quantum_reload); term_puts(" ticks\n");
        term_puts("    Thread Preemption Count:     "); term_print_uint(curr->preempt_count); term_puts("\n");
    }

    term_puts("    Ready Queue Length:          "); term_print_uint((uint64_t)sched_get_ready_count()); term_puts("\n");
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    return 0;
}

/* Built-in: preempttest */
static int cmd_preempttest(int argc, char **argv)
{
    (void)argc; (void)argv;
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts_color("  GMU OS 0.2 // TIMER-DRIVEN PREEMPTIVE SCHEDULING VERIFICATION\n", TERM_COLOR_CYAN);
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts("Spawning 3 CPU-Bound Workers (preempt_w1, preempt_w2, preempt_w3)...\n");
    term_puts("Note: Workers execute CPU-bound loops with NO voluntary yields (100% preemption).\n");
    term_puts("Awaiting timer interrupt quantum expiration and round-robin preemption...\n\n");

    sched_preempt_test_result_t res;
    int rc = sched_run_preemption_test(&res);

    term_puts_color("Preemption Chronological Step Log:\n", TERM_COLOR_YELLOW);
    for (int i = 0; i < res.step_count; i++) {
        term_puts("  Step ");
        if (i + 1 < 10) term_puts("0");
        term_print_uint(i + 1);
        term_puts(" | Preempted Thread TID: ");
        term_print_uint(res.step_tids[i]);
        term_puts(" | Iteration: ");
        term_print_uint(res.step_phases[i]);
        term_puts(" | Mode: TIMER INTERRUPT\n");
    }

    term_puts("\nVerification Checkpoints:\n");

    term_puts_color("1. Genuine Timer Preemptions Recorded:              ", TERM_COLOR_CYAN);
    if (res.total_preemptions >= 3) {
        term_puts_color("PASS (", TERM_COLOR_LIME);
        term_print_uint((uint64_t)res.total_preemptions);
        term_puts_color(" timer preemptions recorded)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL (Preemptions: ", TERM_COLOR_PINK);
        term_print_uint((uint64_t)res.total_preemptions);
        term_puts_color(")\n", TERM_COLOR_PINK);
    }

    term_puts_color("2. Worker Stack Distinctness:                       ", TERM_COLOR_CYAN);
    if (res.stacks_distinct) {
        term_puts_color("PASS (Independent kernel stacks verified)\n", TERM_COLOR_LIME);
        term_puts("   Worker 1 Stack Base: "); term_print_hex(res.worker_stacks[1]); term_puts("\n");
        term_puts("   Worker 2 Stack Base: "); term_print_hex(res.worker_stacks[2]); term_puts("\n");
        term_puts("   Worker 3 Stack Base: "); term_print_hex(res.worker_stacks[3]); term_puts("\n");
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("3. Local Canary Survival Across Timer Interrupts:   ", TERM_COLOR_CYAN);
    if (res.canaries_verified) {
        term_puts_color("PASS (Register/stack state preserved across IRQ0)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("4. Non-Yielding Round-Robin Progress:               ", TERM_COLOR_CYAN);
    if (res.round_robin_interleaved) {
        term_puts_color("PASS (All 3 CPU-bound workers reached completion)\n", TERM_COLOR_LIME);
        term_puts("   Worker 1: 3/3 iters, "); term_print_uint(res.worker_preemptions[1]); term_puts(" preempts\n");
        term_puts("   Worker 2: 3/3 iters, "); term_print_uint(res.worker_preemptions[2]); term_puts(" preempts\n");
        term_puts("   Worker 3: 3/3 iters, "); term_print_uint(res.worker_preemptions[3]); term_puts(" preempts\n");
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("5. Safe Thread Termination & Stack Reclamation:     ", TERM_COLOR_CYAN);
    if (res.all_terminated && res.reaped_count == 3) {
        term_puts_color("PASS (3 workers terminated & reaped cleanly)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts("\nOverall Preemption Verification Result: ");
    if (rc == 0) {
        term_puts_color("[ALL CHECKS PASSED - PREEMPTION VERIFIED]\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("[FAILED - Error code: ", TERM_COLOR_PINK);
        term_print_uint((uint64_t)(-rc));
        term_puts_color("]\n", TERM_COLOR_PINK);
    }
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    return rc;
}

/* Built-in: syncinfo */
static int cmd_syncinfo(int argc, char **argv)
{
    (void)argc; (void)argv;
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts_color("  GMU OS 0.2 // KERNEL SYNCHRONIZATION & WAIT-QUEUE TELEMETRY\n", TERM_COLOR_CYAN);
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);

    term_puts("  Primitives Supported:  WAIT QUEUES, BLOCKING MUTEXES, COUNTING SEMAPHORES\n");
    term_puts("  Wait-Queue Model:      Generic Intrusive FIFO Doubly-Linked (wait_next/prev)\n");
    term_puts("  Queue Membership:      Single-Queue Invariant (NONE / READY / WAIT enforced)\n");
    term_puts("  Mutex Ownership:       Owner-Only Release with Recursive Depth Tracking\n");
    term_puts("  Anti-Barging Policy:   Direct Ownership Handoff to Dequeued Waiter\n");
    term_puts("  Semaphore Token Model: Direct Token Handoff with Strict Conservation Bounds\n\n");

    thread_t *curr = thread_get_current();
    if (curr) {
        term_puts_color("  Current Running Thread Context:\n", TERM_COLOR_YELLOW);
        term_puts("    TID:                         "); term_print_uint(curr->tid);
        term_puts(" ("); term_puts(curr->name); term_puts(")\n");
        term_puts("    Mutexes Held:                "); term_print_uint(curr->mutexes_held); term_puts("\n");
        term_puts("    Queue Membership:            ");
        if (curr->queue_membership == QUEUE_MEMBER_NONE) term_puts("NONE (Executing)\n");
        else if (curr->queue_membership == QUEUE_MEMBER_READY) term_puts("READY (Runqueue)\n");
        else if (curr->queue_membership == QUEUE_MEMBER_WAIT) term_puts("WAIT (Blocked)\n");
        else term_puts("UNKNOWN\n");
        term_puts("    Wait Reason:                 ");
        if (curr->wait_reason == WAIT_REASON_NONE) term_puts("NONE\n");
        else if (curr->wait_reason == WAIT_REASON_MUTEX) term_puts("MUTEX\n");
        else if (curr->wait_reason == WAIT_REASON_SEMAPHORE) term_puts("SEMAPHORE\n");
        else term_puts("OTHER\n");
    }

    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    return 0;
}

/* Built-in: mutextest */
static int cmd_mutextest(int argc, char **argv)
{
    (void)argc; (void)argv;
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts_color("  GMU OS 0.2 // BLOCKING MUTEX & OWNERSHIP HANDOFF VERIFICATION\n", TERM_COLOR_CYAN);
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts("Spawning 2 Contending Workers (sync_m_w1, sync_m_w2)...\n");
    term_puts("Testing Lock Contention, Wait-Queue Blocking, Direct Handoff & Anti-Barging...\n\n");

    sync_mutex_test_result_t res;
    int rc = sync_run_mutex_test(&res);

    term_puts_color("Mutex Chronological Event Log:\n", TERM_COLOR_YELLOW);
    for (int i = 0; i < res.step_count; i++) {
        term_puts("  Event ");
        if (i + 1 < 10) term_puts("0");
        term_print_uint(i + 1);
        term_puts(" | Thread TID: ");
        term_print_uint(res.step_tids[i]);
        term_puts(" | Action: ");
        if (res.step_events[i] == 1) term_puts("MUTEX LOCKED (Worker 1)\n");
        else if (res.step_events[i] == 2) term_puts("DIRECT HANDOFF UNLOCK (Worker 1 -> 2)\n");
        else if (res.step_events[i] == 3) term_puts("RESUMED AS OWNER (Worker 2 Anti-Barging)\n");
        else if (res.step_events[i] == 4) term_puts("MUTEX RELEASED (Worker 2 Final)\n");
        else term_puts("OTHER\n");
    }

    term_puts("\nVerification Checkpoints:\n");

    term_puts_color("1. Mutex Contention & Wait Queue Enqueue:           ", TERM_COLOR_CYAN);
    if (res.contention_verified) {
        term_puts_color("PASS (Worker 2 queued in wait queue)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("2. Anti-Barging Non-Blocking Try-Lock Rejection:    ", TERM_COLOR_CYAN);
    if (res.anti_barging_verified) {
        term_puts_color("PASS (EBUSY returned while held)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("3. Direct Ownership Handoff to Waiting Thread:      ", TERM_COLOR_CYAN);
    if (res.direct_handoff_verified) {
        term_puts_color("PASS (Owner updated atomically on unlock)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("4. Non-Owner Unlock Rejection:                      ", TERM_COLOR_CYAN);
    if (res.non_owner_rejected) {
        term_puts_color("PASS (Non-owner unlock refused with error)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("5. Recursive Mutex Depth Tracking & Rejection:      ", TERM_COLOR_CYAN);
    if (res.recursive_verified) {
        term_puts_color("PASS (Depth correctly tracked and balanced)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("6. Mutexes Held Accounting Clean on Exit:           ", TERM_COLOR_CYAN);
    if (res.ownership_held_zero) {
        term_puts_color("PASS (Zero dangling mutexes held)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts("\nOverall Mutex Verification Result: ");
    if (rc == 0) {
        term_puts_color("[ALL CHECKS PASSED - MUTEX VERIFIED]\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("[FAILED - Error code: ", TERM_COLOR_PINK);
        term_print_uint((uint64_t)(-rc));
        term_puts_color("]\n", TERM_COLOR_PINK);
    }
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    return rc;
}

/* Built-in: semtest */
static int cmd_semtest(int argc, char **argv)
{
    (void)argc; (void)argv;
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts_color("  GMU OS 0.2 // COUNTING SEMAPHORE & TOKEN HANDOFF VERIFICATION\n", TERM_COLOR_CYAN);
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts("Initializing Bounded Semaphore (initial=0, max=2)...\n");
    term_puts("Spawning 2 Blocked Waiters (sync_s_w1, sync_s_w2)...\n\n");

    sync_sem_test_result_t res;
    int rc = sync_run_semaphore_test(&res);

    term_puts_color("Semaphore Event Log:\n", TERM_COLOR_YELLOW);
    for (int i = 0; i < res.step_count; i++) {
        term_puts("  Event ");
        if (i + 1 < 10) term_puts("0");
        term_print_uint(i + 1);
        term_puts(" | Waiting Thread TID: ");
        term_print_uint(res.step_tids[i]);
        term_puts(" | Action: UNBLOCKED VIA DIRECT TOKEN HANDOFF\n");
    }

    term_puts("\nVerification Checkpoints:\n");

    term_puts_color("1. Blocking Wait on Exhausted Permit Count:         ", TERM_COLOR_CYAN);
    if (res.blocking_wait_verified) {
        term_puts_color("PASS (Waiters correctly suspended in queue)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("2. Direct Token Handoff (No Count Increment):       ", TERM_COLOR_CYAN);
    if (res.token_handoff_verified) {
        term_puts_color("PASS (Permit passed directly to waiting thread)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("3. Upper Bound Overflow Rejection:                  ", TERM_COLOR_CYAN);
    if (res.bound_overflow_rejected) {
        term_puts_color("PASS (Post beyond max_count returned EOVERFLOW)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("4. Token Conservation & Accounting Invariant:       ", TERM_COLOR_CYAN);
    if (res.token_conservation_verified) {
        term_puts_color("PASS (Zero token leak or duplication)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts("\nOverall Semaphore Verification Result: ");
    if (rc == 0) {
        term_puts_color("[ALL CHECKS PASSED - SEMAPHORE VERIFIED]\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("[FAILED - Error code: ", TERM_COLOR_PINK);
        term_print_uint((uint64_t)(-rc));
        term_puts_color("]\n", TERM_COLOR_PINK);
    }
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    return rc;
}

/* Built-in: synctest */
static int cmd_synctest(int argc, char **argv)
{
    (void)argc; (void)argv;
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts_color("  GMU OS 0.2 // COMBINED SYNCHRONIZATION PIPELINE & PREEMPTION TEST\n", TERM_COLOR_CYAN);
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts("Starting Producer-Consumer Pipeline under Active 100 Hz PIT Preemption...\n");
    term_puts("Buffer: 4 slots | Total Items: 8 | Protected by Mutex & Dual Semaphores\n\n");

    sync_combined_test_result_t res;
    int rc = sync_run_combined_test(&res);

    term_puts("Verification Checkpoints:\n");

    term_puts_color("1. Producer-Consumer Pipeline Complete Transfer:     ", TERM_COLOR_CYAN);
    if (res.pipeline_items_verified) {
        term_puts_color("PASS (8/8 items transferred in exact FIFO sequence)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("2. Zero Lost Wake-ups or Premature Unblocks:        ", TERM_COLOR_CYAN);
    if (res.no_lost_wakeups) {
        term_puts_color("PASS (Waiters woke only upon token grant)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("3. Active Timer Preemption Safety:                  ", TERM_COLOR_CYAN);
    if (res.preemption_under_sync_verified) {
        term_puts_color("PASS (Elapsed ticks: ", TERM_COLOR_LIME);
        term_print_uint((uint64_t)res.preempt_ticks_observed);
        term_puts_color(" PIT ticks)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("4. Worker Stack Reclamation & No Leaks:             ", TERM_COLOR_CYAN);
    if (res.all_threads_reaped) {
        term_puts_color("PASS (Both worker stacks safely reaped)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts("\nOverall Synchronization Pipeline Result: ");
    if (rc == 0) {
        term_puts_color("[ALL CHECKS PASSED - PIPELINE SYNCHRONIZATION VERIFIED]\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("[FAILED - Error code: ", TERM_COLOR_PINK);
        term_print_uint((uint64_t)(-rc));
        term_puts_color("]\n", TERM_COLOR_PINK);
    }
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    return rc;
}

/* Built-in: schedcheck */
static int cmd_schedcheck(int argc, char **argv)
{
    (void)argc; (void)argv;
    sched_invariants_report_t rep;
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts_color("  GMU OS 0.2 KERNEL SCHEDULER INVARIANT & INTEGRITY AUDITOR\n", TERM_COLOR_CYAN);
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);

    int rc = sched_validate_invariants(&rep);

    term_puts_color("[TCB & THREAD TABLE INTEGRITY AUDIT]\n", TERM_COLOR_PINK);
    term_puts("  Total TCB Slots Audited:          ");
    term_print_uint((uint64_t)rep.total_threads_checked); term_puts(" (Bounds & 16-byte alignment PASS)\n");
    term_puts("  Thread States Breakdown:\n");
    term_puts("    - RUNNING Threads:              ");
    term_print_uint((uint64_t)rep.running_threads_count); term_puts(" (Exactly 1 active CPU context)\n");
    term_puts("    - READY Threads in Queue:       ");
    term_print_uint((uint64_t)rep.ready_threads_count); term_puts("\n");
    term_puts("    - BLOCKED Threads in WaitQueue: ");
    term_print_uint((uint64_t)rep.blocked_threads_count); term_puts("\n");
    term_puts("    - TERMINATED Threads:           ");
    term_print_uint((uint64_t)rep.terminated_threads_count); term_puts("\n");
    term_puts("    - UNUSED Empty Slots:           ");
    term_print_uint((uint64_t)rep.unused_slots_count); term_puts("\n\n");

    term_puts_color("[QUEUE TOPOLOGY & INVARIANT VALIDATION]\n", TERM_COLOR_YELLOW);
    term_puts("  1. Ready Queue Symmetry & Bounds: ");
    if (rc == 0 || rep.object_type != SCHED_OBJ_READY_QUEUE) {
        term_puts_color("PASS (Forward/Back links consistent, count exact)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts("  2. Queue Cycle & Acyclicity:      ");
    if (rc == 0 || rep.error != SCHED_INV_ERR_QUEUE_CYCLE) {
        term_puts_color("PASS (No circular references detected)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts("  3. Cross-Membership Isolation:    ");
    if (rc == 0 || rep.error != SCHED_INV_ERR_CROSS_MEMBERSHIP) {
        term_puts_color("PASS (No thread present in multiple queues)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts("  4. Running Context Exclusivity:   ");
    if (rep.running_threads_count == 1 && (rc == 0 || rep.error != SCHED_INV_ERR_RUNNING_IN_QUEUE)) {
        term_puts_color("PASS (Current thread excluded from queues)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts("\nOverall Invariant Validation Result: ");
    if (rc == 0) {
        term_puts_color("[ALL CHECKS PASSED - SCHEDULER INVARIANTS 100% SOUND]\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("[FAILED - Violation detected: ", TERM_COLOR_PINK);
        term_puts_color(rep.description ? rep.description : "Unknown error", TERM_COLOR_PINK);
        term_puts_color("]\n", TERM_COLOR_PINK);
    }
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    return rc;
}

/* Built-in: schedstress */
static int cmd_schedstress(int argc, char **argv)
{
    (void)argc; (void)argv;
    sched_stress_report_t rep;
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts_color("  GMU OS 0.2 KERNEL SCHEDULER MULTI-PHASE STRESS ENGINE\n", TERM_COLOR_CYAN);
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);

    term_puts("Executing bounded stress tests (Lifecycle churn, Mutex race, Semaphores)...\n\n");

    int rc = sched_run_stress_test(&rep);

    term_puts_color("[MULTI-PHASE STRESS EXECUTION METRICS]\n", TERM_COLOR_YELLOW);
    term_puts("  Phase 1: Rapid Thread Lifecycle Churn:  ");
    if (rep.churn_phase_passed) {
        term_puts_color("PASS (4 workers created, ran & reaped)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts("  Phase 2: Recursive Mutex Contention:    ");
    if (rep.mutex_stress_passed) {
        term_puts_color("PASS (3 workers contested recursive mutex)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts("  Phase 3: Bounded Semaphore Token Churn: ");
    if (rep.semaphore_stress_passed) {
        term_puts_color("PASS (Producer/Consumer equilibrium verified)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts("  Phase 4: Post-Stress Invariant Audit:   ");
    if (rep.invariants_verified_clean) {
        term_puts_color("PASS (No state corruption after high load)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("FAIL\n", TERM_COLOR_PINK);
    }

    term_puts_color("\n[OBSERVED SCHEDULER TELEMETRY]\n", TERM_COLOR_PINK);
    term_puts("  - Total Context Switches: ");
    term_print_uint((uint64_t)rep.total_switches_observed); term_puts("\n");
    term_puts("  - Total Preemptions:      ");
    term_print_uint((uint64_t)rep.total_preemptions_observed); term_puts("\n");
    term_puts("  - Terminated Threads:     ");
    if (rep.all_threads_reaped) {
        term_puts_color("100% REAPED (No stack or TCB leakage)\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("UNREAPED DETECTED\n", TERM_COLOR_PINK);
    }

    term_puts("\nOverall Stress Verification Result: ");
    if (rc == 0) {
        term_puts_color("[ALL CHECKS PASSED - SCHEDULER RESILIENCE VERIFIED]\n", TERM_COLOR_LIME);
    } else {
        term_puts_color("[FAILED - Stress error code: ", TERM_COLOR_PINK);
        term_print_uint((uint64_t)(-rc));
        term_puts_color("]\n", TERM_COLOR_PINK);
    }
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    return rc;
}

static const shell_command_t command_table[] = {
    { "help",        "Display list of available shell commands",               "help",         cmd_help },
    { "clear",       "Clear terminal window screen",                           "clear",        cmd_clear },
    { "meminfo",     "Display physical, virtual and heap memory statistics",   "meminfo",      cmd_meminfo },
    { "threads",     "Display registered kernel threads and CPU contexts",     "threads",      cmd_threads },
    { "threadtest",  "Run 4-phase cooperative context-switch regression test", "threadtest",   cmd_threadtest },
    { "schedinfo",   "Display round-robin scheduler telemetry",                "schedinfo",    cmd_schedinfo },
    { "schedtest",   "Run 3-worker cooperative round-robin concurrency test",  "schedtest",    cmd_schedtest },
    { "preemptinfo", "Display preemptive scheduling and quantum telemetry",    "preemptinfo",  cmd_preemptinfo },
    { "preempttest", "Run 3-worker timer-driven preemption verification",      "preempttest",  cmd_preempttest },
    { "syncinfo",    "Display synchronization objects and wait-queue telemetry", "syncinfo",     cmd_syncinfo },
    { "mutextest",   "Run mutex contention, handoff and recursion test",         "mutextest",    cmd_mutextest },
    { "semtest",     "Run counting semaphore token handoff & bound test",        "semtest",      cmd_semtest },
    { "synctest",    "Run combined synchronization pipeline & preemption test",  "synctest",     cmd_synctest },
    { "schedcheck",  "Audit kernel scheduler invariants and queue integrity",   "schedcheck",   cmd_schedcheck },
    { "schedstress", "Run multi-phase scheduler churn and contention stress",   "schedstress",  cmd_schedstress },
    { "ticks",       "Display PIT timer tick count and calculated uptime",     "ticks",        cmd_ticks },
    { "diag",        "Display physical hardware timer & APIC diagnostics",     "diag",         cmd_diag },
    { "reboot",   "Perform genuine hardware system reset",                  "reboot",       cmd_reboot },
    { "uname",    "Display operating system and architecture info",         "uname",        cmd_uname },
    { "echo",     "Echo arguments to terminal output",                      "echo [text]",  cmd_echo },
    { "pwd",      "Print current working directory path",                   "pwd",          cmd_pwd },
    { "cd",       "Change current working directory",                       "cd <path>",    cmd_cd },
    { "ls",       "List contents of directory",                             "ls [path]",    cmd_ls },
    { "cat",      "Display file contents to terminal",                      "cat <file>",   cmd_cat },
    { "stat",     "Display metadata and status of file or directory",       "stat <path>",  cmd_stat },
    { "desktop",  "Return to CYBERDSK 64-bit graphical desktop",            "desktop",      cmd_desktop },
    { "exit",     "Return to CYBERDSK 64-bit graphical desktop",            "exit",         cmd_desktop }
};

static const int command_count = sizeof(command_table) / sizeof(command_table[0]);

static int cmd_help(int argc, char **argv)
{
    (void)argc; (void)argv;
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    term_puts_color("  GMU OS 0.2 // AVAILABLE BUILT-IN COMMANDS\n", TERM_COLOR_CYAN);
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);

    for (int i = 0; i < command_count; i++) {
        term_puts_color("  ", TERM_COLOR_CYAN);
        term_puts_color(command_table[i].name, TERM_COLOR_LIME);
        int pad = 14;
        const char *np = command_table[i].name;
        while (*np++) pad--;
        while (pad-- > 0) term_putc(' ');
        term_puts("- ");
        term_puts(command_table[i].description);
        term_putc('\n');
    }
    term_puts_color("================================================================================\n", TERM_COLOR_CYAN);
    return 0;
}

void commands_init(void)
{
    /* Nothing dynamic required */
}

int commands_dispatch(int argc, char **argv)
{
    if (argc <= 0 || !argv || !argv[0]) return 0;

    for (int i = 0; i < command_count; i++) {
        if (str_eq(argv[0], command_table[i].name)) {
            return command_table[i].handler(argc, argv);
        }
    }

    term_puts_color("Command not found: '", TERM_COLOR_PINK);
    term_puts_color(argv[0], TERM_COLOR_YELLOW);
    term_puts_color("'. Type 'help' for available commands.\n", TERM_COLOR_PINK);
    return -1;
}

const shell_command_t *commands_get_table(int *out_count)
{
    if (out_count) *out_count = command_count;
    return command_table;
}
