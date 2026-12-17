#include "gdt.h"

static gdt_entry_t gdt[3];
static gdt_ptr_t   gdt_ptr;

static void set_gdt_gate(int num, uint32_t base, uint32_t limit, uint8_t access, uint8_t gran)
{
    gdt[num].base_low    = (base & 0xFFFF);
    gdt[num].base_mid    = (base >> 16) & 0xFF;
    gdt[num].base_high   = (base >> 24) & 0xFF;
    gdt[num].limit_low   = (limit & 0xFFFF);
    gdt[num].granularity = (limit >> 16) & 0x0F;
    gdt[num].granularity |= (gran & 0xF0);
    gdt[num].access      = access;
}

void gdt_init(void)
{
    /* 0: Null Descriptor */
    set_gdt_gate(0, 0, 0, 0, 0);

    /* 1: 64-bit Kernel Code Segment (0x08)
     * Access: 0x9A (Present, Ring 0, Code, Exec/Read)
     * Granularity: 0xAF (4K granularity, 64-bit Long Mode flag L=1, D=0)
     */
    set_gdt_gate(1, 0, 0xFFFFF, 0x9A, 0xA0);

    /* 2: 64-bit Kernel Data Segment (0x10)
     * Access: 0x92 (Present, Ring 0, Data, Read/Write)
     * Granularity: 0xCF (4K granularity, 32-bit/flat)
     */
    set_gdt_gate(2, 0, 0xFFFFF, 0x92, 0xC0);

    gdt_ptr.limit = sizeof(gdt) - 1;
    gdt_ptr.base  = (uint64_t)&gdt;

    __asm__ volatile (
        "lgdt %0\n\t"
        "mov $0x10, %%ax\n\t"
        "mov %%ax, %%ds\n\t"
        "mov %%ax, %%es\n\t"
        "mov %%ax, %%ss\n\t"
        "mov %%ax, %%fs\n\t"
        "mov %%ax, %%gs\n\t"
        "pushq $0x08\n\t"
        "leaq 1f(%%rip), %%rax\n\t"
        "pushq %%rax\n\t"
        "lretq\n\t"
        "1:\n\t"
        : : "m"(gdt_ptr) : "rax", "memory"
    );
}
