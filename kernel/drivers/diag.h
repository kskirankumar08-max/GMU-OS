#ifndef GMU_KERNEL_DIAG_H
#define GMU_KERNEL_DIAG_H

#include <stdint.h>
#include "include/bootinfo.h"

/* PIT Diagnostic States */
typedef enum {
    PIT_STATE_INCONCLUSIVE = 0,
    PIT_STATE_CHANGING     = 1,
    PIT_STATE_STATIC       = 2
} pit_counter_state_t;

typedef enum {
    PIT_OUT_INCONCLUSIVE   = 0,
    PIT_OUT_TOGGLING       = 1,
    PIT_OUT_STATIC         = 2
} pit_out_state_t;

/* PIC Diagnostic States */
typedef enum {
    PIC_MASK_UNMASKED      = 0,
    PIC_MASK_MASKED        = 1
} pic_mask_state_t;

typedef enum {
    PIC_IRR_NOT_OBSERVED   = 0,
    PIC_IRR_PENDING        = 1
} pic_irr_state_t;

/* Local APIC Modes */
typedef enum {
    APIC_MODE_DISABLED     = 0,
    APIC_MODE_XAPIC        = 1,
    APIC_MODE_X2APIC       = 2
} apic_mode_state_t;

/* Discovery Status */
typedef enum {
    DIAG_STATUS_NOT_FOUND  = 0,
    DIAG_STATUS_FOUND      = 1,
    DIAG_STATUS_CORRUPTED  = 2
} diag_found_state_t;

/* GSI Coverage State */
typedef enum {
    GSI_COVERAGE_UNKNOWN      = 0,
    GSI_COVERAGE_INCONCLUSIVE = 1,
    GSI_COVERAGE_VERIFIED     = 2
} gsi_coverage_state_t;

/* I/O APIC Entry Information */
#define MAX_IO_APICS 4
typedef struct {
    uint8_t id;
    uint32_t address;
    uint32_t gsi_base;
} io_apic_info_t;

/* Master Diagnostic Result Structure */
typedef struct {
    /* CPU & Architecture Identity */
    char cpu_vendor[13];
    char cpu_brand[49];
    uint32_t family;
    uint32_t model;
    uint32_t stepping;
    int cpu_has_apic;
    int cpu_has_x2apic;
    int cpu_has_arat;

    /* APIC MSR Status */
    uint64_t apic_base_msr;
    apic_mode_state_t apic_mode;
    uint64_t apic_base_phys;

    /* CPU Interrupt State */
    uint8_t cpu_if_at_diag_entry;

    /* PIT Measurements */
    uint16_t pit_samples[4];
    pit_counter_state_t pit_counter_state;
    uint8_t pit_status_samples[4];
    uint8_t pit_null_count;
    uint8_t pit_out0_initial;
    pit_out_state_t pit_out0_state;
    uint32_t pit_count_delta;
    int pit_timing_reference_available;          /* 0 = No calibrated timing reference; cannot prove elapsed ms */
    int pit_mode3_alternating_observed;         /* 1 = Mode 3 countdown alternation detected */
    int pit_delta_inconclusive_wraps_unknown;   /* 1 = Wraps unknown between samples; delta inconclusive */

    /* 8259 PIC Measurements */
    uint8_t pic_master_imr;
    uint8_t pic_master_irr;
    uint8_t pic_master_isr;
    uint8_t pic_slave_imr;
    uint8_t pic_slave_irr;
    uint8_t pic_slave_isr;
    pic_mask_state_t pic_irq0_mask_state;
    pic_irr_state_t pic_irq0_irr_state;
    int pic_ocw3_irr_configured;                 /* 1 = Explicitly set to IRR (0x0A); prior selector unknown */

    /* VMM & ACPI Mapping Diagnostics */
    uint32_t vmm_mapping_errors;
    int acpi_firmware_mmap_verified;            /* 1 = Physical range verified against firmware memory map */
    int acpi_mapping_inconclusive;               /* 1 = Mapping/range could not be established conclusively */

    /* ACPI Table Diagnostics */
    uint64_t rsdp_addr;
    uint8_t rsdp_revision;
    int rsdp_valid;
    uint32_t rsdp_length;
    char rsdp_oem[7];

    uint64_t sdt_addr; /* RSDT or XSDT */
    char sdt_sig[5];
    int sdt_valid;
    uint32_t sdt_entry_count;

    diag_found_state_t madt_state;
    uint64_t madt_addr;
    uint32_t madt_length;
    uint32_t madt_local_apic_addr;
    uint32_t madt_flags;
    int madt_has_address_override;               /* Type 5: 64-bit Local APIC address override present */
    uint64_t madt_local_apic_64_addr;            /* Type 5: 64-bit Local APIC physical address */

    int io_apic_count;
    io_apic_info_t io_apics[MAX_IO_APICS];
    int io_apics_truncated;

    diag_found_state_t irq0_override_state;
    uint8_t irq0_bus;
    uint8_t irq0_source;
    uint32_t irq0_gsi;
    uint16_t irq0_flags;
    gsi_coverage_state_t irq0_gsi_coverage;      /* Coverage: GSI_COVERAGE_INCONCLUSIVE without IOAPICVER */
    int irq0_gsi_valid;                          /* Deprecated: 0 = not claimed as verified */
    int irq0_flags_valid;                        /* MPS INTI reserved bits are 0 */
} diag_results_t;

/* Public API */
void diag_run_measurements(const gmu_boot_info_t *boot_info);
const diag_results_t *diag_get_results(void);

#endif /* GMU_KERNEL_DIAG_H */
