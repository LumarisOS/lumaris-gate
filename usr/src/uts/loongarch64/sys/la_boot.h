#ifndef _SYS_LA_BOOT_H
#define	_SYS_LA_BOOT_H

#define	LA_PAGE_SHIFT		12
#define	LA_PAGE_SIZE		0x1000
#define	LA_PA_BITS		48
#define	LA_DMW_CACHED		0x9000000000000000
#define	LA_DMW_UNCACHED		0x8000000000000000
#define	LA_KERNEL_BASE		0xffff800000000000
#define	LA_BOOT_MAGIC		0x4c554d415249534cULL
#define	LA_BOOT_VERSION		4
#define	LA_BOOT_MAX_IMAGE	(64 * 1024 * 1024)
#define	LA_BOOT_MAX_ARCHIVE	(48 * 1024 * 1024)
#define	LA_BOOT_MAX_SYMBOLS	(4 * 1024 * 1024)
#define	LA_BOOT_ELF_FLAGS	0x41

#ifndef __ASSEMBLER__
#ifdef _KERNEL
#include <sys/stdint.h>
#else
#include <stdint.h>
#endif

struct la_boot_info {
	uint64_t bi_magic;
	uint32_t bi_version;
	uint32_t bi_size;
	uint64_t bi_kernel_pa;
	uint64_t bi_kernel_size;
	uint64_t bi_memmap_pa;
	uint64_t bi_memmap_size;
	uint32_t bi_memdesc_size;
	uint32_t bi_memdesc_version;
	uint64_t bi_rsdp_pa;
	uint64_t bi_archive_pa;
	uint64_t bi_archive_size;
	uint64_t bi_symtab_size;
	uint64_t bi_strtab_size;
};

struct la_efi_memdesc {
	uint32_t md_type;
	uint32_t md_pad;
	uint64_t md_phys;
	uint64_t md_virt;
	uint64_t md_pages;
	uint64_t md_attributes;
};

#define	LA_EFI_LOADER_CODE		1
#define	LA_EFI_LOADER_DATA		2
#define	LA_EFI_CONVENTIONAL_MEMORY	7
#define	LA_EFI_ACPI_RECLAIM_MEMORY	9
#define	LA_EFI_ACPI_NVS_MEMORY		10
#define	LA_EFI_MEMDESC_VERSION		1
#define	LA_EFI_MEMORY_RUNTIME		(1ULL << 63)

_Static_assert(sizeof (struct la_boot_info) == 96, "boot info layout");
_Static_assert(sizeof (struct la_efi_memdesc) == 40, "EFI map layout");
#endif

#endif
