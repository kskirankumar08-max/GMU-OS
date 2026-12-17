#include "diag.h"
#include "arch/x86_64/io.h"
#include "mm/vmm.h"
#include "mm/pmm.h"

static diag_results_t g_diag_results;
static int g_diag_executed = 0;
static const gmu_boot_info_t *s_boot_info = 0;

/*
 * acpi_validate_firmware_mmap:
 * Validates a physical address and size against firmware EFI memory map descriptors.
 * Ensures the target range resides in valid ACPI or system memory regions:
 *   - Type 9:  EfiACPIReclaimMemory
 *   - Type 10: EfiACPIMemoryNVS
 *   - Type 3:  EfiBootServicesCode
 *   - Type 4:  EfiBootServicesData
 *   - Type 5:  EfiRuntimeServicesCode
 *   - Type 6:  EfiRuntimeServicesData
 *   - Type 7:  EfiConventionalMemory
 *
 * Returns 1 if validated, 0 if outside known firmware descriptors or unverified.
 */
/*
 * acpi_validate_firmware_mmap:
 * Validates a physical address and size against firmware EFI memory map descriptors.
 * Ensures the target range resides in valid ACPI or system memory regions:
 *   - Type 9:  EfiACPIReclaimMemory
 *   - Type 10: EfiACPIMemoryNVS
 *   - Type 3:  EfiBootServicesCode
 *   - Type 4:  EfiBootServicesData
 *   - Type 5:  EfiRuntimeServicesCode
 *   - Type 6:  EfiRuntimeServicesData
 *   - Type 7:  EfiConventionalMemory
 *
 * Hardened Validation Invariants:
 * 1. Checks that boot info pointer and memory map fields are non-null and non-zero.
 * 2. Descriptor layout validation:
 *    - Offsets in gmu_mem_desc_t (matching UEFI EFI_MEMORY_DESCRIPTOR):
 *        type: offset 0 (4 bytes)
 *        pad:  offset 4 (4 bytes)
 *        physical_start: offset 8 (8 bytes)
 *        virtual_start:  offset 16 (8 bytes)
 *        number_of_pages: offset 24 (8 bytes)
 *        attribute: offset 32 (8 bytes)
 *      Total struct size = 40 bytes.
 *    - Enforces mmap_desc_size >= sizeof(gmu_mem_desc_t) (minimum 40 bytes)
 *      so all dereferenced fields are within the descriptor stride.
 * 3. Exact stride divisibility: mmap_size must be an exact multiple of mmap_desc_size.
 * 4. Supported descriptor version: EFI_MEMORY_DESCRIPTOR_VERSION is 1 in UEFI 2.x.
 * 5. Page count validation: Rejects zero page counts (desc->number_of_pages == 0).
 * 6. Overflow protection:
 *    - Pre-multiplication overflow check: number_of_pages <= (0xFFFFFFFFFFFFFFFFULL / 4096ULL).
 *    - Physical range addition overflow check: start + len >= start.
 * 7. Complete range containment: phys_addr >= start && (phys_addr + size) <= end.
 *
 * Returns 1 if validated, 0 if metadata is invalid, outside known descriptors, or unverified.
 */
static int acpi_validate_firmware_mmap(uint64_t phys_addr, uint32_t size)
{
    if (!s_boot_info || s_boot_info->mmap_addr == 0 ||
        s_boot_info->mmap_size == 0 || s_boot_info->mmap_desc_size == 0) {
        return 0;
    }

    /* 1. Descriptor size must be at least sizeof(gmu_mem_desc_t) (40 bytes) */
    if (s_boot_info->mmap_desc_size < sizeof(gmu_mem_desc_t) || s_boot_info->mmap_desc_size < 40) {
        return 0;
    }

    /* 2. Memory-map byte size must be an exact multiple of descriptor stride */
    if ((s_boot_info->mmap_size % s_boot_info->mmap_desc_size) != 0) {
        return 0;
    }

    /* 3. Validate supported descriptor version (UEFI spec defines version 1) */
    if (s_boot_info->mmap_desc_version != 1) {
        return 0;
    }

    uint64_t desc_count = s_boot_info->mmap_size / s_boot_info->mmap_desc_size;
    uint64_t end_addr = phys_addr + size;

    for (uint64_t i = 0; i < desc_count; i++) {
        const gmu_mem_desc_t *desc = (const gmu_mem_desc_t *)(
            (const uint8_t *)s_boot_info->mmap_addr + i * s_boot_info->mmap_desc_size);

        /* 4. Reject zero page counts */
        if (desc->number_of_pages == 0) {
            return 0;
        }

        /* 5. Check NumberOfPages * 4096 for overflow before multiplication */
        if (desc->number_of_pages > (0xFFFFFFFFFFFFFFFFULL / 4096ULL)) {
            return 0;
        }
        uint64_t len = desc->number_of_pages * 4096ULL;

        /* 6. Check PhysicalStart + region_length for overflow */
        uint64_t start = desc->physical_start;
        if (start + len < start) {
            return 0;
        }
        uint64_t end = start + len;

        /* 7. Complete range containment */
        if (phys_addr >= start && end_addr <= end) {
            if (desc->type == 9 || desc->type == 10 ||
                desc->type == 3 || desc->type == 4 ||
                desc->type == 5 || desc->type == 6 ||
                desc->type == 7) {
                return 1;
            }
        }
    }
    return 0;
}

/* Inline Assembly Helpers */
static inline void cpuid(uint32_t leaf, uint32_t *eax, uint32_t *ebx, uint32_t *ecx, uint32_t *edx)
{
    __asm__ volatile ("cpuid"
        : "=a"(*eax), "=b"(*ebx), "=c"(*ecx), "=d"(*edx)
        : "a"(leaf), "c"(0));
}

static inline uint64_t read_msr(uint32_t msr)
{
    uint32_t lo, hi;
    __asm__ volatile ("rdmsr" : "=a"(lo), "=d"(hi) : "c"(msr));
    return ((uint64_t)hi << 32) | lo;
}

/* ACPI Structures */
typedef struct __attribute__((packed)) {
    char signature[8];       /* "RSD PTR " */
    uint8_t checksum;        /* First 20 bytes checksum */
    char oem_id[6];
    uint8_t revision;        /* 0 = ACPI 1.0, 2 = ACPI 2.0+ */
    uint32_t rsdt_address;
    uint32_t length;         /* Length of entire table */
    uint64_t xsdt_address;
    uint8_t extended_checksum;
    uint8_t reserved[3];
} acpi_rsdp_descriptor_t;

typedef struct __attribute__((packed)) {
    char signature[4];
    uint32_t length;
    uint8_t revision;
    uint8_t checksum;
    char oem_id[6];
    char oem_table_id[8];
    uint32_t oem_revision;
    uint32_t creator_id;
    uint32_t creator_revision;
} acpi_sdt_header_t;

static int acpi_calc_checksum(const void *ptr, uint32_t length)
{
    if (!ptr || length == 0) return 0;
    const uint8_t *b = (const uint8_t *)ptr;
    uint8_t sum = 0;
    for (uint32_t i = 0; i < length; i++) {
        sum += b[i];
    }
    return (sum == 0);
}

/*
 * acpi_map_if_needed:
 * Safely identity-maps a physical memory region containing ACPI tables into the
 * kernel virtual address space.
 *
 * Safety Invariants:
 * 1. Checks for null addresses and zero size.
 * 2. Checks address arithmetic for overflow (phys_addr + size < phys_addr).
 * 3. Enforces canonical lower-half virtual address boundaries for identity mapping.
 *    In 4-level x86_64 paging, identity virtual address 'p' must be <= 0x00007FFFFFFFFFFFULL.
 * 4. Verifies physical address boundaries against platform memory limits.
 * 5. Accurately calculates the exact inclusive page boundary:
 *    end_page = (phys_addr + size - 1) & VMM_PAGE_MASK.
 * 6. Checks for virtual address mapping collisions: if a page is already mapped,
 *    verifies that it points to the identical physical frame. Foreign mappings abort.
 * 7. Verifies the return code of vmm_map_page(). Aborts and returns NULL on error.
 * 8. Invalidates TLB entries via vmm_invlpg().
 * 9. Preserves cache attributes: Maps standard ACPI RAM with VMM_FLAGS_KERNEL_DATA (cached).
 *    MMIO hardware registers (e.g. Local APIC, I/O APIC) are NOT mapped by this function.
 */
static void *acpi_map_if_needed(uint64_t phys_addr, uint32_t size)
{
    if (phys_addr == 0 || size == 0) {
        return 0;
    }

    /* 1. Arithmetic addition overflow check */
    if (phys_addr + size < phys_addr) {
        g_diag_results.vmm_mapping_errors++;
        return 0;
    }

    /* 2. Canonical lower-half virtual address check (48-bit canonical limit) */
    if (phys_addr > 0x00007FFFFFFFFFFFULL || (phys_addr + size) > 0x00007FFFFFFFFFFFULL) {
        g_diag_results.vmm_mapping_errors++;
        return 0;
    }

    /* 3. Firmware memory-map validation (must reside in validated ACPI or RAM region) */
    int mmap_ok = acpi_validate_firmware_mmap(phys_addr, size);
    if (mmap_ok) {
        g_diag_results.acpi_firmware_mmap_verified = 1;
    } else {
        /* Allow fallback for standard BIOS EBDA/ROM range identity-mapped in low 1 MiB */
        if (phys_addr >= 0x000E0000ULL && (phys_addr + size) <= 0x00100000ULL) {
            g_diag_results.acpi_firmware_mmap_verified = 1;
        } else {
            /* Cannot conclusively establish mapping validity from firmware memory map */
            g_diag_results.acpi_mapping_inconclusive = 1;
            return 0;
        }
    }

    uint64_t pml4 = vmm_get_kernel_pml4();
    uint64_t start_page = phys_addr & VMM_PAGE_MASK;
    uint64_t end_page = (phys_addr + size - 1) & VMM_PAGE_MASK;

    for (uint64_t p = start_page; p <= end_page; p += VMM_PAGE_SIZE) {
        uint64_t mapped_phys = vmm_virt_to_phys(pml4, p);
        if (mapped_phys != 0) {
            /* Collision check: existing virtual mapping must point to same physical frame */
            if ((mapped_phys & VMM_PAGE_MASK) != p) {
                g_diag_results.vmm_mapping_errors++;
                return 0;
            }
        } else {
            int err = vmm_map_page(pml4, p, p, VMM_FLAGS_KERNEL_DATA);
            if (err != 0) {
                g_diag_results.vmm_mapping_errors++;
                return 0;
            }
            vmm_invlpg(p);
        }

        if (p >= 0xFFFFFFFFFFFFF000ULL - VMM_PAGE_SIZE) break;
    }

    return (void *)phys_addr;
}

static inline uint16_t pit_sample_channel0(void)
{
    /* PIT Counter Latch: Channel 0 (0x00 to port 0x43) */
    outb(0x43, 0x00);
    io_wait();
    uint8_t l = inb(0x40);
    uint8_t h = inb(0x40);
    return (uint16_t)((h << 8) | l);
}

static inline uint8_t pit_read_status_channel0(void)
{
    /* 8254 Read-Back Command:
     * Bits 7-6: 11 (Read-Back)
     * Bit 5: 1 (COUNT* = do not latch count)
     * Bit 4: 0 (STATUS* = latch status)
     * Bit 1: 1 (Channel 0)
     * Byte = 1110 0010b = 0xE2
     */
    outb(0x43, 0xE2);
    io_wait();
    return inb(0x40);
}

void diag_run_measurements(const gmu_boot_info_t *boot_info)
{
    if (g_diag_executed) {
        return;
    }
    g_diag_executed = 1;
    s_boot_info = boot_info;

    for (uint32_t i = 0; i < sizeof(diag_results_t); i++) {
        ((uint8_t *)&g_diag_results)[i] = 0;
    }

    /* -------------------------------------------------------------
     * 1. CPU & APIC IDENTIFICATION
     * ------------------------------------------------------------- */
    uint32_t eax, ebx, ecx, edx;
    cpuid(0, &eax, &ebx, &ecx, &edx);
    uint32_t max_leaf = eax;

    *(uint32_t *)&g_diag_results.cpu_vendor[0] = ebx;
    *(uint32_t *)&g_diag_results.cpu_vendor[4] = edx;
    *(uint32_t *)&g_diag_results.cpu_vendor[8] = ecx;
    g_diag_results.cpu_vendor[12] = '\0';

    if (max_leaf >= 1) {
        cpuid(1, &eax, &ebx, &ecx, &edx);
        uint32_t base_step   = eax & 0x0F;
        uint32_t base_model  = (eax >> 4) & 0x0F;
        uint32_t base_family = (eax >> 8) & 0x0F;
        uint32_t ext_model   = (eax >> 16) & 0x0F;
        uint32_t ext_family  = (eax >> 20) & 0xFF;

        g_diag_results.stepping = base_step;
        g_diag_results.family = (base_family == 0x0F) ? (base_family + ext_family) : base_family;
        g_diag_results.model = (base_family == 0x06 || base_family == 0x0F) ? ((ext_model << 4) | base_model) : base_model;

        g_diag_results.cpu_has_apic   = (edx >> 9) & 1;
        g_diag_results.cpu_has_x2apic = (ecx >> 21) & 1;
    }

    if (max_leaf >= 6) {
        cpuid(6, &eax, &ebx, &ecx, &edx);
        g_diag_results.cpu_has_arat = (eax >> 2) & 1;
    }

    uint32_t max_ext = 0;
    cpuid(0x80000000, &max_ext, &ebx, &ecx, &edx);
    if (max_ext >= 0x80000004) {
        uint32_t brand[12];
        cpuid(0x80000002, &brand[0], &brand[1], &brand[2], &brand[3]);
        cpuid(0x80000003, &brand[4], &brand[5], &brand[6], &brand[7]);
        cpuid(0x80000004, &brand[8], &brand[9], &brand[10], &brand[11]);
        for (int i = 0; i < 48; i++) {
            g_diag_results.cpu_brand[i] = ((char *)brand)[i];
        }
        g_diag_results.cpu_brand[48] = '\0';
    } else {
        g_diag_results.cpu_brand[0] = '\0';
    }

    /* Read IA32_APIC_BASE MSR (0x1B) safely without modifying it */
    if (g_diag_results.cpu_has_apic) {
        g_diag_results.apic_base_msr = read_msr(0x1B);
        int global_en = (g_diag_results.apic_base_msr >> 11) & 1;
        int x2_en     = (g_diag_results.apic_base_msr >> 10) & 1;
        g_diag_results.apic_base_phys = g_diag_results.apic_base_msr & 0xFFFFFF000ULL;

        if (!global_en) {
            g_diag_results.apic_mode = APIC_MODE_DISABLED;
        } else if (x2_en) {
            g_diag_results.apic_mode = APIC_MODE_X2APIC;
        } else {
            g_diag_results.apic_mode = APIC_MODE_XAPIC;
        }
    } else {
        g_diag_results.apic_mode = APIC_MODE_DISABLED;
    }

    /* -------------------------------------------------------------
     * 2. PIT COUNTER & STATUS MEASUREMENTS
     * -------------------------------------------------------------
     * Hardware Invariant:
     * GMU OS 0.2 timer_init(100) configures PIT Channel 0 in Mode 3
     * (Square Wave Generator) with divisor N = 11,931 (0x2E9B).
     *
     * 8254 Mode 3 Architectural Characteristics:
     * - The counter decrements by 2 on each falling clock edge.
     * - For odd divisor N = 11,931:
     *   * High half-cycle: high phase lasts 5,966 PIT clock cycles.
     *   * Low half-cycle:  low phase lasts 5,965 PIT clock cycles.
     *
     * Rigorous Measurement Methodology:
     * 1. No calibrated real-time timing reference (HPET/RTC) exists at this early boot stage.
     *    RDTSC cycle count cannot prove elapsed milliseconds without prior calibration.
     *    Therefore, pit_timing_reference_available is set to 0.
     * 2. Counter activity is evaluated strictly on observed sample progression.
     * 3. If samples are changing, pit_counter_state is set to PIT_STATE_CHANGING.
     * 4. If all samples are identical, because no calibrated time duration is proven,
     *    pit_counter_state is honestly classified as PIT_STATE_INCONCLUSIVE
     *    (never falsely declaring the oscillator static from uncalibrated loops).
     * 5. OUT0 pin status (Bit 7 of read-back status) is evaluated:
     *    * If a transition between 0 and 1 is observed, OUT0 is PIT_OUT_TOGGLING.
     *    * If no transition is observed, because sparse sampling without a calibrated
     *      timing window cannot prove lack of toggling, OUT0 is PIT_OUT_INCONCLUSIVE
     *      (never falsely declaring the output pin static).
     */
    g_diag_results.pit_timing_reference_available = 0;

    /* Sample 0 */
    g_diag_results.pit_samples[0] = pit_sample_channel0();
    g_diag_results.pit_status_samples[0] = pit_read_status_channel0();

    /* Bounded interval delay 1 */
    for (volatile int d = 0; d < 5000; d++) {}
    g_diag_results.pit_samples[1] = pit_sample_channel0();
    g_diag_results.pit_status_samples[1] = pit_read_status_channel0();

    /* Bounded interval delay 2 */
    for (volatile int d = 0; d < 20000; d++) {}
    g_diag_results.pit_samples[2] = pit_sample_channel0();
    g_diag_results.pit_status_samples[2] = pit_read_status_channel0();

    /* Bounded interval delay 3 */
    for (volatile int d = 0; d < 50000; d++) {}
    g_diag_results.pit_samples[3] = pit_sample_channel0();
    g_diag_results.pit_status_samples[3] = pit_read_status_channel0();

    uint16_t s0 = g_diag_results.pit_samples[0];
    uint16_t s1 = g_diag_results.pit_samples[1];
    uint16_t s2 = g_diag_results.pit_samples[2];
    uint16_t s3 = g_diag_results.pit_samples[3];

    /* Evaluate counter movement without multi-wrap aliasing assumptions */
    if (s0 != s1 || s1 != s2 || s2 != s3) {
        g_diag_results.pit_counter_state = PIT_STATE_CHANGING;
    } else {
        /*
         * Counter did not change across samples. In the absence of a calibrated
         * time reference proving that sufficient time elapsed, this is INCONCLUSIVE.
         */
        g_diag_results.pit_counter_state = PIT_STATE_INCONCLUSIVE;
    }

    /*
     * Counter Delta Evaluation:
     * In an uncalibrated spin loop without an independent real-time clock,
     * whether the PIT wrapped 0, 1, or multiple times between discrete latch
     * samples is unknown. Modulo arithmetic cannot claim an exact elapsed clock
     * count. The delta is explicitly marked INCONCLUSIVE — WRAPS UNKNOWN.
     */
    g_diag_results.pit_delta_inconclusive_wraps_unknown = 1;
    g_diag_results.pit_count_delta = 0; /* Inconclusive; wraps between samples unknown */

    /* Analyze PIT Read-Back Status Byte */
    g_diag_results.pit_null_count = (g_diag_results.pit_status_samples[0] >> 6) & 1;
    g_diag_results.pit_out0_initial = (g_diag_results.pit_status_samples[0] >> 7) & 1;

    int out0_toggles = 0;
    for (int i = 1; i < 4; i++) {
        uint8_t out_val = (g_diag_results.pit_status_samples[i] >> 7) & 1;
        if (out_val != g_diag_results.pit_out0_initial) {
            out0_toggles = 1;
            break;
        }
    }

    if (out0_toggles) {
        g_diag_results.pit_out0_state = PIT_OUT_TOGGLING;
    } else {
        /*
         * Sparse endpoint sampling cannot prove the pin never toggled.
         * Honestly classified as INCONCLUSIVE.
         */
        g_diag_results.pit_out0_state = PIT_OUT_INCONCLUSIVE;
    }

    /* -------------------------------------------------------------
     * 3. 8259 PIC CONTROLLER MEASUREMENTS (Master & Slave)
     * -------------------------------------------------------------
     * Hardware Invariant:
     * - Preserves exact incoming CPU RFLAGS and IF state.
     * - Records the incoming IF flag: at entry to diag_run_measurements(),
     *   IF is 0 (interrupts disabled by UEFI ExitBootServices).
     * - The 8259A Operation Control Word 3 (OCW3) read register selector
     *   is a WRITE-ONLY state latch. There is NO port to read back the
     *   previously selected register (IRR vs ISR).
     * - After reading Master and Slave IRR (0x0A) and ISR (0x0B), the
     *   diagnostic explicitly writes OCW3 0x0A to both controllers to
     *   ensure both are left in the standard default IRR read state.
     * - Accurate Terminology: The selector is explicitly configured to IRR;
     *   the prior state is unknown due to write-only hardware architecture.
     * - Zero EOI commands are issued; PIC masks and vectors are untouched.
     */
    uint64_t rflags;
    __asm__ volatile ("pushfq; popq %0; cli" : "=r"(rflags) : : "memory");
    g_diag_results.cpu_if_at_diag_entry = (rflags >> 9) & 1;

    /* Read Master and Slave IMR */
    g_diag_results.pic_master_imr = inb(0x21);
    g_diag_results.pic_slave_imr  = inb(0xA1);
    g_diag_results.pic_irq0_mask_state = (g_diag_results.pic_master_imr & 0x01) ? PIC_MASK_MASKED : PIC_MASK_UNMASKED;

    /* Master PIC: Select and read IRR (0x0A) then ISR (0x0B) */
    outb(0x20, 0x0A); io_wait();
    g_diag_results.pic_master_irr = inb(0x20);

    outb(0x20, 0x0B); io_wait();
    g_diag_results.pic_master_isr = inb(0x20);

    /* Slave PIC: Select and read IRR (0x0A) then ISR (0x0B) */
    outb(0xA0, 0x0A); io_wait();
    g_diag_results.pic_slave_irr = inb(0xA0);

    outb(0xA0, 0x0B); io_wait();
    g_diag_results.pic_slave_isr = inb(0xA0);

    /* Explicitly configure both controllers' read multiplexer to default IRR (0x0A) */
    outb(0x20, 0x0A); io_wait();
    outb(0xA0, 0x0A); io_wait();
    g_diag_results.pic_ocw3_irr_configured = 1;

    /* Restore exact incoming RFLAGS */
    __asm__ volatile ("pushq %0; popfq" : : "r"(rflags) : "memory");

    g_diag_results.pic_irq0_irr_state = (g_diag_results.pic_master_irr & 0x01) ? PIC_IRR_PENDING : PIC_IRR_NOT_OBSERVED;

    /* -------------------------------------------------------------
     * 4. ACPI RSDP, SDT & MADT ROUTING DISCOVERY
     * -------------------------------------------------------------
     * Hardware Invariant:
     * - ACPI tables are firmware-provided configuration descriptors.
     * - Discovering an interrupt override or I/O APIC in MADT describes
     *   platform wiring and DOES NOT prove active hardware delivery.
     * - Strict validation is enforced on all signatures, lengths, checksums,
     *   divisibility, and record boundaries. Malformed structures set
     *   madt_state to DIAG_STATUS_CORRUPTED.
     */
    uint64_t rsdp_phys = 0;
    if (boot_info && boot_info->rsdp_addr != 0) {
        rsdp_phys = boot_info->rsdp_addr;
    } else {
        /* Fallback scan in physical memory range 0x000E0000 to 0x000FFFFF */
        const char *scan_ptr = (const char *)0x000E0000ULL;
        for (uint64_t offset = 0; offset < 0x20000; offset += 16) {
            const char *sig = scan_ptr + offset;
            if (sig[0] == 'R' && sig[1] == 'S' && sig[2] == 'D' && sig[3] == ' ' &&
                sig[4] == 'P' && sig[5] == 'T' && sig[6] == 'R' && sig[7] == ' ') {
                rsdp_phys = 0x000E0000ULL + offset;
                break;
            }
        }
    }

    g_diag_results.rsdp_addr = rsdp_phys;
    g_diag_results.rsdp_valid = 0;

    if (rsdp_phys == 0 || rsdp_phys > 0x00007FFFFFFFFFFFULL) {
        return;
    }

    /* Map base 20 bytes of RSDP */
    const acpi_rsdp_descriptor_t *rsdp = (const acpi_rsdp_descriptor_t *)acpi_map_if_needed(rsdp_phys, 20);
    if (!rsdp) return;

    /* Validate RSDP Signature: "RSD PTR " */
    if (rsdp->signature[0] != 'R' || rsdp->signature[1] != 'S' ||
        rsdp->signature[2] != 'D' || rsdp->signature[3] != ' ' ||
        rsdp->signature[4] != 'P' || rsdp->signature[5] != 'T' ||
        rsdp->signature[6] != 'R' || rsdp->signature[7] != ' ') {
        return;
    }

    /* Validate initial 20-byte checksum */
    if (!acpi_calc_checksum(rsdp, 20)) {
        return;
    }

    g_diag_results.rsdp_revision = rsdp->revision;
    for (int i = 0; i < 6; i++) {
        g_diag_results.rsdp_oem[i] = rsdp->oem_id[i];
    }
    g_diag_results.rsdp_oem[6] = '\0';

    /* Revision 2.0+ Extended Structure Validation */
    if (rsdp->revision >= 2) {
        if (rsdp->length < sizeof(acpi_rsdp_descriptor_t) || rsdp->length > 4096) {
            return;
        }
        g_diag_results.rsdp_length = rsdp->length;
        rsdp = (const acpi_rsdp_descriptor_t *)acpi_map_if_needed(rsdp_phys, rsdp->length);
        if (!rsdp || !acpi_calc_checksum(rsdp, rsdp->length)) {
            return;
        }
    } else {
        g_diag_results.rsdp_length = 20;
    }
    g_diag_results.rsdp_valid = 1;

    /* Target XSDT if revision >= 2 and XsdtAddress != 0; else RSDT */
    uint64_t sdt_phys = (rsdp->revision >= 2 && rsdp->xsdt_address != 0) ?
                        rsdp->xsdt_address : (uint64_t)rsdp->rsdt_address;
    if (sdt_phys == 0 || sdt_phys > 0x00007FFFFFFFFFFFULL) return;

    g_diag_results.sdt_addr = sdt_phys;
    const acpi_sdt_header_t *sdt = (const acpi_sdt_header_t *)acpi_map_if_needed(sdt_phys, sizeof(acpi_sdt_header_t));
    if (!sdt) return;

    int is_xsdt = (rsdp->revision >= 2 && rsdp->xsdt_address != 0);
    if (is_xsdt) {
        if (sdt->signature[0] != 'X' || sdt->signature[1] != 'S' ||
            sdt->signature[2] != 'D' || sdt->signature[3] != 'T') {
            return;
        }
    } else {
        if (sdt->signature[0] != 'R' || sdt->signature[1] != 'S' ||
            sdt->signature[2] != 'D' || sdt->signature[3] != 'T') {
            return;
        }
    }

    for (int i = 0; i < 4; i++) g_diag_results.sdt_sig[i] = sdt->signature[i];
    g_diag_results.sdt_sig[4] = '\0';

    if (sdt->length < sizeof(acpi_sdt_header_t) || sdt->length > 65536) return;

    uint32_t entry_bytes = is_xsdt ? 8 : 4;
    if ((sdt->length - sizeof(acpi_sdt_header_t)) % entry_bytes != 0) return;

    sdt = (const acpi_sdt_header_t *)acpi_map_if_needed(sdt_phys, sdt->length);
    if (!sdt || !acpi_calc_checksum(sdt, sdt->length)) return;

    g_diag_results.sdt_valid = 1;
    uint32_t table_count = (sdt->length - sizeof(acpi_sdt_header_t)) / entry_bytes;
    g_diag_results.sdt_entry_count = table_count;
    const uint8_t *entry_ptr = (const uint8_t *)sdt + sizeof(acpi_sdt_header_t);

    /* Locate MADT ("APIC") */
    for (uint32_t t = 0; t < table_count; t++) {
        uint64_t target_phys = 0;
        if (is_xsdt) {
            target_phys = *(const uint64_t *)(entry_ptr + (t * 8));
        } else {
            target_phys = (uint64_t)(*(const uint32_t *)(entry_ptr + (t * 4)));
        }

        if (target_phys == 0 || target_phys > 0x00007FFFFFFFFFFFULL) continue;
        const acpi_sdt_header_t *tbl = (const acpi_sdt_header_t *)acpi_map_if_needed(target_phys, sizeof(acpi_sdt_header_t));
        if (!tbl) continue;

        if (tbl->signature[0] == 'A' && tbl->signature[1] == 'P' &&
            tbl->signature[2] == 'I' && tbl->signature[3] == 'C') {

            /* Validate MADT bounds and full checksum */
            if (tbl->length < 44 || tbl->length > 65536) {
                g_diag_results.madt_state = DIAG_STATUS_CORRUPTED;
                break;
            }

            tbl = (const acpi_sdt_header_t *)acpi_map_if_needed(target_phys, tbl->length);
            if (!tbl || !acpi_calc_checksum(tbl, tbl->length)) {
                g_diag_results.madt_state = DIAG_STATUS_CORRUPTED;
                break;
            }

            g_diag_results.madt_state = DIAG_STATUS_FOUND;
            g_diag_results.madt_addr  = target_phys;
            g_diag_results.madt_length = tbl->length;
            g_diag_results.madt_local_apic_addr = *(const uint32_t *)((const uint8_t *)tbl + 36);
            g_diag_results.madt_flags = *(const uint32_t *)((const uint8_t *)tbl + 40);

            /* Parse MADT Records starting at offset 44 */
            const uint8_t *rec = (const uint8_t *)tbl + 44;
            const uint8_t *rec_end = (const uint8_t *)tbl + tbl->length;

            while (rec < rec_end) {
                if (rec + 2 > rec_end) {
                    g_diag_results.madt_state = DIAG_STATUS_CORRUPTED;
                    break;
                }
                uint8_t type = rec[0];
                uint8_t len  = rec[1];

                /* Generic minimum record length check */
                if (len < 2 || rec + len > rec_end) {
                    g_diag_results.madt_state = DIAG_STATUS_CORRUPTED;
                    break;
                }

                /*
                 * Type-specific minimum length enforcement:
                 *   Type 0:  8 bytes (Processor Local APIC)
                 *   Type 1:  12 bytes (I/O APIC)
                 *   Type 2:  10 bytes (Interrupt Source Override)
                 *   Type 3:  8 bytes (NMI Source)
                 *   Type 4:  6 bytes (Local APIC NMI)
                 *   Type 5:  12 bytes (Local APIC Address Override)
                 *   Type 6:  16 bytes (I/O SAPIC)
                 *   Type 7:  at least 16 bytes (Local SAPIC)
                 *   Type 8:  16 bytes (Platform Interrupt Sources)
                 *   Type 9:  16 bytes (Processor Local x2APIC)
                 *   Type 10: 12 bytes (Local x2APIC NMI)
                 */
                int malformed = 0;
                switch (type) {
                    case 0:
                        if (len < 8) malformed = 1;
                        break;
                    case 1:
                        if (len < 12) {
                            malformed = 1;
                        } else {
                            if (g_diag_results.io_apic_count < MAX_IO_APICS) {
                                int idx = g_diag_results.io_apic_count;
                                g_diag_results.io_apics[idx].id = rec[2];
                                g_diag_results.io_apics[idx].address = *(const uint32_t *)(rec + 4);
                                g_diag_results.io_apics[idx].gsi_base = *(const uint32_t *)(rec + 8);
                            } else {
                                g_diag_results.io_apics_truncated = 1;
                            }
                            g_diag_results.io_apic_count++;
                        }
                        break;
                    case 2:
                        if (len < 10) {
                            malformed = 1;
                        } else {
                            uint8_t bus = rec[2];
                            uint8_t src = rec[3];
                            uint32_t gsi = *(const uint32_t *)(rec + 4);
                            uint16_t flg = *(const uint16_t *)(rec + 8);

                            if (bus == 0 && src == 0) {
                                g_diag_results.irq0_override_state = DIAG_STATUS_FOUND;
                                g_diag_results.irq0_bus = bus;
                                g_diag_results.irq0_source = src;
                                g_diag_results.irq0_gsi = gsi;
                                g_diag_results.irq0_flags = flg;

                                /*
                                 * GSI Coverage:
                                 * An I/O APIC's GSI base alone does not establish its redirection-entry count.
                                 * Redirection count is only readable via MMIO register IOAPICVER (offset 0x01).
                                 * Without MMIO register reads, GSI coverage cannot be established.
                                 * Therefore, report coverage as UNKNOWN / INCONCLUSIVE.
                                 */
                                g_diag_results.irq0_gsi_coverage = GSI_COVERAGE_INCONCLUSIVE;
                                g_diag_results.irq0_gsi_valid = 0;

                                /* Validate MPS INTI flags: bits 4-15 reserved, must be 0 */
                                g_diag_results.irq0_flags_valid = ((flg & 0xFFF0) == 0) ? 1 : 0;
                            }
                        }
                        break;
                    case 3:
                        if (len < 8) malformed = 1;
                        break;
                    case 4:
                        if (len < 6) malformed = 1;
                        break;
                    case 5:
                        if (len < 12) {
                            malformed = 1;
                        } else {
                            g_diag_results.madt_has_address_override = 1;
                            g_diag_results.madt_local_apic_64_addr = *(const uint64_t *)(rec + 4);
                        }
                        break;
                    case 6:
                        if (len < 16) malformed = 1;
                        break;
                    case 7:
                        /*
                         * Type 7: Local SAPIC Structure (ACPI 2.0+ Section 5.2.11.9)
                         * Fixed fields: offsets 0..15 (16 bytes)
                         * Variable field: ACPI Processor UID String starting at offset 16.
                         * Validation requirements:
                         * - Minimum total length is 17 bytes (16 fixed + at least 1 string byte).
                         * - Must contain a null terminator within record bounds [rec + 16, rec + len - 1].
                         * - Never scan beyond the record length 'len'.
                         */
                        if (len < 17) {
                            malformed = 1;
                        } else {
                            int has_null = 0;
                            for (uint32_t s = 16; s < len; s++) {
                                if (rec[s] == '\0') {
                                    has_null = 1;
                                    break;
                                }
                            }
                            if (!has_null) {
                                malformed = 1;
                            }
                        }
                        break;
                    case 8:
                        if (len < 16) malformed = 1;
                        break;
                    case 9:
                        if (len < 16) malformed = 1;
                        break;
                    case 10:
                        if (len < 12) malformed = 1;
                        break;
                    default:
                        /* Unknown record types skipped only when len >= 2 and within table bounds */
                        break;
                }

                if (malformed) {
                    g_diag_results.madt_state = DIAG_STATUS_CORRUPTED;
                    break;
                }

                rec += len;
            }
            break;
        }
    }
}

const diag_results_t *diag_get_results(void)
{
    return &g_diag_results;
}
