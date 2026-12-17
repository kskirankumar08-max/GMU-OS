#include <efi.h>
#include <efilib.h>
#include "bootinfo.h"
#include "gmu_gop.h"

/* Standard ELF64 Structures */
typedef struct {
    unsigned char e_ident[16];
    uint16_t      e_type;
    uint16_t      e_machine;
    uint32_t      e_version;
    uint64_t      e_entry;
    uint64_t      e_phoff;
    uint64_t      e_shoff;
    uint32_t      e_flags;
    uint16_t      e_ehsize;
    uint16_t      e_phentsize;
    uint16_t      e_phnum;
    uint16_t      e_shentsize;
    uint16_t      e_shnum;
    uint16_t      e_shstrndx;
} Elf64_Ehdr;

typedef struct {
    uint32_t p_type;
    uint32_t p_flags;
    uint64_t p_offset;
    uint64_t p_vaddr;
    uint64_t p_paddr;
    uint64_t p_filesz;
    uint64_t p_memsz;
    uint64_t p_align;
} Elf64_Phdr;

#define PT_LOAD 1

static gmu_boot_info_t boot_info;

static inline int guid_eq(const EFI_GUID *a, const EFI_GUID *b)
{
    const uint8_t *p1 = (const uint8_t *)a;
    const uint8_t *p2 = (const uint8_t *)b;
    for (int i = 0; i < 16; i++) {
        if (p1[i] != p2[i]) return 0;
    }
    return 1;
}

static void draw_progress_pixel(gmu_framebuffer_t *fb, uint32_t x, uint32_t y, uint32_t size, uint32_t color)
{
    uint32_t *p = (uint32_t *)(UINTN)fb->fb_base;
    for (uint32_t dy = 0; dy < size; dy++) {
        for (uint32_t dx = 0; dx < size; dx++) {
            p[(y + dy) * fb->pitch + (x + dx)] = color;
        }
    }
}

EFI_STATUS EFIAPI efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable)
{
    EFI_STATUS Status;
    EFI_LOADED_IMAGE *LoadedImage = NULL;
    EFI_FILE_HANDLE Root = NULL;
    EFI_FILE_HANDLE KernelFile = NULL;
    Elf64_Ehdr elf_hdr;
    UINTN read_size;

    InitializeLib(ImageHandle, SystemTable);

    /* 1. Initialize GOP Display */
    Status = GMU_InitGOP(&boot_info.fb);
    if (EFI_ERROR(Status)) {
        return Status;
    }

    /* Step 0 indicator: White block at (10, 10) - GOP Ready */
    draw_progress_pixel(&boot_info.fb, 10, 10, 20, 0x00FFFFFF);

    /* 2. Locate Boot Device and File System */
    Status = uefi_call_wrapper(SystemTable->BootServices->HandleProtocol, 3,
                               ImageHandle, &LoadedImageProtocol, (VOID **)&LoadedImage);
    if (EFI_ERROR(Status) || LoadedImage == NULL) {
        return Status;
    }

    Root = LibOpenRoot(LoadedImage->DeviceHandle);
    if (Root == NULL) {
        return EFI_NOT_FOUND;
    }

    /* Step 1 indicator: Cyan block at (40, 10) - Volume Opened */
    draw_progress_pixel(&boot_info.fb, 40, 10, 20, 0x0000F0FF);

    /* 3. Open Kernel File */
    CHAR16 *paths[] = {
        L"\\EFI\\BOOT\\KERNEL64.ELF",
        L"\\KERNEL64.ELF",
        L"KERNEL64.ELF",
        L"EFI\\BOOT\\KERNEL64.ELF"
    };

    for (int p_idx = 0; p_idx < 4; p_idx++) {
        Status = uefi_call_wrapper(Root->Open, 5, Root, &KernelFile,
                                   paths[p_idx], (UINT64)EFI_FILE_MODE_READ, (UINT64)0);
        if (!EFI_ERROR(Status) && KernelFile != NULL) {
            break;
        }
    }

    if (KernelFile == NULL) {
        /* Red block at (70, 10) on failure */
        draw_progress_pixel(&boot_info.fb, 70, 10, 20, 0x00FF0000);
        while (1) {}
        return EFI_NOT_FOUND;
    }

    /* Step 2 indicator: Green block at (70, 10) - Kernel File Found */
    draw_progress_pixel(&boot_info.fb, 70, 10, 20, 0x0000FF50);

    /* 4. Read and Validate ELF Header */
    read_size = sizeof(Elf64_Ehdr);
    Status = uefi_call_wrapper(KernelFile->Read, 3, KernelFile, &read_size, &elf_hdr);
    if (EFI_ERROR(Status) || read_size != sizeof(Elf64_Ehdr)) {
        return Status;
    }

    if (elf_hdr.e_ident[0] != 0x7F || elf_hdr.e_ident[1] != 'E' ||
        elf_hdr.e_ident[2] != 'L'  || elf_hdr.e_ident[3] != 'F' ||
        elf_hdr.e_ident[4] != 2 /* 64-bit */ || elf_hdr.e_machine != 0x3E /* x86-64 */) {
        /* Magenta block on invalid header */
        draw_progress_pixel(&boot_info.fb, 100, 10, 20, 0x00FF007F);
        return EFI_LOAD_ERROR;
    }

    /* Step 3 indicator: Yellow block at (100, 10) - ELF64 Validated */
    draw_progress_pixel(&boot_info.fb, 100, 10, 20, 0x00FFE600);

    /* 5. Load Program Segments (PT_LOAD) using EfiLoaderCode (EXECUTABLE) */
    Elf64_Phdr phdr;
    for (UINTN i = 0; i < elf_hdr.e_phnum; i++) {
        uefi_call_wrapper(KernelFile->SetPosition, 2, KernelFile,
                           elf_hdr.e_phoff + (i * sizeof(Elf64_Phdr)));
        read_size = sizeof(Elf64_Phdr);
        uefi_call_wrapper(KernelFile->Read, 3, KernelFile, &read_size, &phdr);

        if (phdr.p_type == PT_LOAD) {
            UINTN num_pages = (phdr.p_memsz + 4095) / 4096;
            EFI_PHYSICAL_ADDRESS alloc_addr = phdr.p_paddr;

            /* CRITICAL: Must allocate with EfiLoaderCode so NX (No-Execute) is NOT set */
            uefi_call_wrapper(SystemTable->BootServices->AllocatePages, 4,
                               AllocateAddress, EfiLoaderCode, num_pages, &alloc_addr);

            /* Read segment data if filesz > 0 */
            if (phdr.p_filesz > 0) {
                uefi_call_wrapper(KernelFile->SetPosition, 2, KernelFile, phdr.p_offset);
                read_size = phdr.p_filesz;
                uefi_call_wrapper(KernelFile->Read, 3, KernelFile, &read_size, (VOID *)phdr.p_paddr);
            }

            /* Zero .bss if memsz > filesz */
            if (phdr.p_memsz > phdr.p_filesz) {
                SetMem((VOID *)(phdr.p_paddr + phdr.p_filesz), phdr.p_memsz - phdr.p_filesz, 0);
            }
        }
    }

    uefi_call_wrapper(KernelFile->Close, 1, KernelFile);
    uefi_call_wrapper(Root->Close, 1, Root);

    /* Step 4 indicator: Blue block at (130, 10) - Segments Loaded */
    draw_progress_pixel(&boot_info.fb, 130, 10, 20, 0x000078FF);

    /* 6. Pre-allocate Memory Map Buffer and Scan Total RAM */
    UINTN MemMapSize = 0;
    EFI_MEMORY_DESCRIPTOR *MemMap = NULL;
    UINTN MapKey = 0;
    UINTN DescSize = 0;
    UINT32 DescVersion = 0;

    Status = uefi_call_wrapper(SystemTable->BootServices->GetMemoryMap, 5,
                               &MemMapSize, MemMap, &MapKey, &DescSize, &DescVersion);

    MemMapSize += 32 * sizeof(EFI_MEMORY_DESCRIPTOR);
    Status = uefi_call_wrapper(SystemTable->BootServices->AllocatePool, 3,
                               EfiLoaderData, MemMapSize, (VOID **)&MemMap);
    if (EFI_ERROR(Status)) {
        return Status;
    }

    Status = uefi_call_wrapper(SystemTable->BootServices->GetMemoryMap, 5,
                               &MemMapSize, MemMap, &MapKey, &DescSize, &DescVersion);
    if (!EFI_ERROR(Status)) {
        UINT64 total_ram = 0;
        UINTN entries = MemMapSize / DescSize;
        for (UINTN i = 0; i < entries; i++) {
            EFI_MEMORY_DESCRIPTOR *desc = (EFI_MEMORY_DESCRIPTOR *)((CHAR8 *)MemMap + (i * DescSize));
            if (desc->Type == EfiConventionalMemory ||
                desc->Type == EfiBootServicesCode   ||
                desc->Type == EfiBootServicesData   ||
                desc->Type == EfiLoaderCode         ||
                desc->Type == EfiLoaderData) {
                total_ram += desc->NumberOfPages * 4096;
            }
        }
        boot_info.total_ram_bytes = total_ram;
    }

    /* 7. Populate Final Boot Info Packet */
    boot_info.magic              = GMU_MAGIC_BOOT;
    boot_info.version_major      = 0;
    boot_info.version_minor      = 2;
    boot_info.mmap_addr          = (uint64_t)MemMap;
    boot_info.mmap_size          = MemMapSize;
    boot_info.mmap_desc_size     = DescSize;
    boot_info.mmap_desc_version  = DescVersion;

    /* Search for ACPI 2.0 (preferred) and ACPI 1.0 (fallback) RSDP in UEFI ConfigurationTable */
    EFI_GUID Acpi20Guid = {0x8868e871, 0xe4f1, 0x11d3, {0xbc, 0x22, 0x00, 0x80, 0xc7, 0x3c, 0x88, 0x81}};
    EFI_GUID Acpi10Guid = {0xeb9d2d30, 0x2d88, 0x11d3, {0x9a, 0x16, 0x00, 0x90, 0x27, 0x3f, 0xc1, 0x4d}};
    boot_info.rsdp_addr = 0;

    for (UINTN i = 0; i < SystemTable->NumberOfTableEntries; i++) {
        if (guid_eq(&SystemTable->ConfigurationTable[i].VendorGuid, &Acpi20Guid)) {
            boot_info.rsdp_addr = (uint64_t)SystemTable->ConfigurationTable[i].VendorTable;
            break;
        }
    }
    if (boot_info.rsdp_addr == 0) {
        for (UINTN i = 0; i < SystemTable->NumberOfTableEntries; i++) {
            if (guid_eq(&SystemTable->ConfigurationTable[i].VendorGuid, &Acpi10Guid)) {
                boot_info.rsdp_addr = (uint64_t)SystemTable->ConfigurationTable[i].VendorTable;
                break;
            }
        }
    }

    /* Step 5 indicator: Orange block at (160, 10) - Pre-ExitBootServices */
    draw_progress_pixel(&boot_info.fb, 160, 10, 20, 0x00FF8000);

    /* 8. Final GetMemoryMap & ExitBootServices */
    Status = uefi_call_wrapper(SystemTable->BootServices->GetMemoryMap, 5,
                               &MemMapSize, MemMap, &MapKey, &DescSize, &DescVersion);
    boot_info.mmap_size = MemMapSize;

    Status = uefi_call_wrapper(SystemTable->BootServices->ExitBootServices, 2, ImageHandle, MapKey);
    if (EFI_ERROR(Status)) {
        /* Retry once immediately */
        Status = uefi_call_wrapper(SystemTable->BootServices->GetMemoryMap, 5,
                                   &MemMapSize, MemMap, &MapKey, &DescSize, &DescVersion);
        boot_info.mmap_size = MemMapSize;
        Status = uefi_call_wrapper(SystemTable->BootServices->ExitBootServices, 2, ImageHandle, MapKey);
        if (EFI_ERROR(Status)) {
            /* ExitBootServices failed */
            draw_progress_pixel(&boot_info.fb, 190, 10, 20, 0x00FF0000);
            while (1) {}
        }
    }

    /* Step 6 indicator: Bright White block at (190, 10) - ExitBootServices OK! */
    draw_progress_pixel(&boot_info.fb, 190, 10, 20, 0x00FFFFFF);

    /* 9. JUMP TO 64-BIT KERNEL ENTRY POINT!
     * Pass &boot_info in both RDI (System V ABI) and RCX (MS ABI).
     */
    __asm__ volatile (
        "movq %0, %%rdi\n\t"
        "movq %0, %%rcx\n\t"
        "jmp *%1\n\t"
        :
        : "r"((uint64_t)&boot_info), "r"(elf_hdr.e_entry)
        : "rdi", "rcx", "memory"
    );

    while (1) {
        __asm__ volatile ("cli; hlt");
    }

    return EFI_SUCCESS;
}
