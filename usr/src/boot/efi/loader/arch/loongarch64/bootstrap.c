#include <sys/elf.h>
#undef	__unused
#include <efi.h>
#include <Guid/Acpi.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/SimpleFileSystem.h>
#include <sys/la_boot.h>

typedef void (*la_kernel_entry_t)(const struct la_boot_info *);

#define	LA_ELF_MAX_PHDR	8
#define	LA_MAP_SLACK	16

_Static_assert(sizeof (EFI_MEMORY_DESCRIPTOR) == sizeof (struct la_efi_memdesc),
    "loader and kernel must agree on the EFI memory descriptor layout");

static EFI_STATUS
open_esp_file(EFI_BOOT_SERVICES *bs, EFI_HANDLE image, CHAR16 *path,
    EFI_FILE_PROTOCOL **file)
{
	EFI_GUID loaded_guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
	EFI_GUID fs_guid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
	EFI_LOADED_IMAGE_PROTOCOL *loaded;
	EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs;
	EFI_FILE_PROTOCOL *root;
	EFI_STATUS status;

	status = bs->HandleProtocol(image, &loaded_guid, (VOID **)&loaded);
	if (EFI_ERROR(status))
		return (status);
	status = bs->HandleProtocol(loaded->DeviceHandle, &fs_guid, (VOID **)&fs);
	if (EFI_ERROR(status))
		return (status);
	status = fs->OpenVolume(fs, &root);
	if (EFI_ERROR(status))
		return (status);
	status = root->Open(root, file, path, EFI_FILE_MODE_READ, 0);
	root->Close(root);
	return (status);
}

static EFI_STATUS
file_length(EFI_FILE_PROTOCOL *file, UINT64 *length)
{
	EFI_STATUS status = file->SetPosition(file, MAX_UINT64);

	if (!EFI_ERROR(status))
		status = file->GetPosition(file, length);
	if (!EFI_ERROR(status))
		status = file->SetPosition(file, 0);
	return (status);
}

static EFI_STATUS
read_kernel(EFI_BOOT_SERVICES *bs, EFI_HANDLE image, VOID **file, UINTN *size)
{
	EFI_FILE_PROTOCOL *handle;
	EFI_STATUS status;
	UINT64 length;

	status = open_esp_file(bs, image, L"\\platform\\loongvirt\\kernel\\unix",
	    &handle);
	if (EFI_ERROR(status))
		return (status);
	status = file_length(handle, &length);
	if (!EFI_ERROR(status) && (length < sizeof (Elf64_Ehdr) ||
	    length > LA_BOOT_MAX_IMAGE))
		status = EFI_LOAD_ERROR;
	if (!EFI_ERROR(status))
		status = bs->AllocatePool(EfiLoaderData, length, file);
	if (!EFI_ERROR(status)) {
		*size = length;
		status = handle->Read(handle, size, *file);
		if (!EFI_ERROR(status) && *size != length)
			status = EFI_LOAD_ERROR;
		if (EFI_ERROR(status))
			bs->FreePool(*file);
	}
	handle->Close(handle);
	return (status);
}

static EFI_STATUS
load_boot_archive(EFI_BOOT_SERVICES *bs, EFI_HANDLE image,
    struct la_boot_info *info)
{
	EFI_FILE_PROTOCOL *file;
	EFI_STATUS status;
	EFI_PHYSICAL_ADDRESS pa = MAX_ALLOC_ADDRESS;
	UINT64 length;
	UINTN pages, size;

	status = open_esp_file(bs, image, L"\\boot_archive", &file);
	if (status == EFI_NOT_FOUND)
		return (EFI_SUCCESS);
	if (EFI_ERROR(status))
		return (status);

	status = file_length(file, &length);
	if (!EFI_ERROR(status) && (length == 0 || length > LA_BOOT_MAX_ARCHIVE))
		status = EFI_LOAD_ERROR;
	if (!EFI_ERROR(status)) {
		pages = (length + LA_PAGE_SIZE - 1) >> LA_PAGE_SHIFT;
		status = bs->AllocatePages(AllocateMaxAddress, EfiLoaderData, pages, &pa);
		if (!EFI_ERROR(status)) {
			bs->SetMem((VOID *)(UINTN)(pa + length),
			    pages * LA_PAGE_SIZE - length, 0);
			size = length;
			status = file->Read(file, &size, (VOID *)(UINTN)pa);
			if (!EFI_ERROR(status) && size != length)
				status = EFI_LOAD_ERROR;
			if (EFI_ERROR(status)) {
				bs->FreePages(pa, pages);
			} else {
				info->bi_archive_pa = pa;
				info->bi_archive_size = length;
			}
		}
	}
	file->Close(file);
	return (status);
}

static BOOLEAN
find_symbols(const Elf64_Ehdr *ehdr, UINTN size, const Elf64_Shdr **out_sym,
    const Elf64_Shdr **out_str)
{
	const UINT8 *file = (const UINT8 *)ehdr;
	const Elf64_Shdr *sections, *sym = NULL, *str;
	const Elf64_Sym *symbols;

	if (ehdr->e_shnum == 0 || ehdr->e_shnum >= SHN_LORESERVE ||
	    ehdr->e_shentsize != sizeof (*sections) ||
	    ehdr->e_shoff < ehdr->e_ehsize || ehdr->e_shoff > size ||
	    ehdr->e_shoff % _Alignof(Elf64_Shdr) != 0 ||
	    ehdr->e_shnum > (size - ehdr->e_shoff) / sizeof (*sections))
		return (FALSE);

	sections = (const Elf64_Shdr *)(file + ehdr->e_shoff);
	for (UINTN index = 1; index < ehdr->e_shnum; index++) {
		if (sections[index].sh_type != SHT_SYMTAB)
			continue;
		if (sym != NULL)
			return (FALSE);
		sym = &sections[index];
	}
	if (sym == NULL || sym->sh_entsize != sizeof (*symbols) ||
	    sym->sh_size < 2 * sizeof (*symbols) ||
	    sym->sh_size >= LA_BOOT_MAX_SYMBOLS ||
	    sym->sh_size % sizeof (*symbols) != 0 ||
	    sym->sh_offset % _Alignof(Elf64_Sym) != 0 ||
	    sym->sh_offset > size || sym->sh_size > size - sym->sh_offset ||
	    sym->sh_link == SHN_UNDEF || sym->sh_link >= ehdr->e_shnum)
		return (FALSE);

	str = &sections[sym->sh_link];
	if (str->sh_type != SHT_STRTAB || str->sh_size == 0 ||
	    str->sh_size > LA_BOOT_MAX_SYMBOLS - sym->sh_size ||
	    str->sh_offset > size || str->sh_size > size - str->sh_offset ||
	    file[str->sh_offset] != '\0' ||
	    file[str->sh_offset + str->sh_size - 1] != '\0')
		return (FALSE);

	symbols = (const Elf64_Sym *)(file + sym->sh_offset);
	for (UINTN index = 0; index < sym->sh_size / sizeof (*symbols); index++) {
		const Elf64_Sym *symbol = &symbols[index];

		if (symbol->st_name >= str->sh_size ||
		    (symbol->st_shndx >= ehdr->e_shnum && symbol->st_shndx != SHN_ABS))
			return (FALSE);
	}
	*out_sym = sym;
	*out_str = str;
	return (TRUE);
}

static EFI_STATUS
load_kernel(EFI_BOOT_SERVICES *bs, VOID *file, UINTN size,
    struct la_boot_info **info, la_kernel_entry_t *entry)
{
	const Elf64_Ehdr *ehdr = file;
	const Elf64_Phdr *phdr;
	const Elf64_Shdr *sym, *str;
	uint64_t limit = LA_PAGE_SIZE, entry_offset, sym_offset, alloc_size;
	BOOLEAN has_entry = FALSE;
	EFI_PHYSICAL_ADDRESS pa = MAX_ALLOC_ADDRESS;
	EFI_STATUS status;

	if (ehdr->e_ident[EI_MAG0] != ELFMAG0 ||
	    ehdr->e_ident[EI_MAG1] != ELFMAG1 ||
	    ehdr->e_ident[EI_MAG2] != ELFMAG2 ||
	    ehdr->e_ident[EI_MAG3] != ELFMAG3 ||
	    ehdr->e_ident[EI_CLASS] != ELFCLASS64 ||
	    ehdr->e_ident[EI_DATA] != ELFDATA2LSB ||
	    ehdr->e_ident[EI_VERSION] != EV_CURRENT ||
	    ehdr->e_machine != EM_LOONGARCH || ehdr->e_type != ET_EXEC ||
	    ehdr->e_version != EV_CURRENT || ehdr->e_flags != LA_BOOT_ELF_FLAGS ||
	    ehdr->e_ehsize != sizeof (*ehdr) || ehdr->e_entry < LA_KERNEL_BASE ||
	    ehdr->e_entry - LA_KERNEL_BASE >= LA_BOOT_MAX_IMAGE || ehdr->e_entry % 4 != 0 ||
	    ehdr->e_phentsize != sizeof (*phdr) || ehdr->e_phnum == 0 ||
	    ehdr->e_phnum > LA_ELF_MAX_PHDR || ehdr->e_phoff < sizeof (*ehdr) ||
	    ehdr->e_phoff % _Alignof(Elf64_Phdr) != 0 || ehdr->e_phoff > size ||
	    ehdr->e_phnum > (size - ehdr->e_phoff) / sizeof (*phdr))
		return (EFI_UNSUPPORTED);

	entry_offset = ehdr->e_entry - LA_KERNEL_BASE;
	phdr = (const Elf64_Phdr *)((const UINT8 *)file + ehdr->e_phoff);
	for (UINTN index = 0; index < ehdr->e_phnum; index++) {
		const Elf64_Phdr *seg = &phdr[index];

		if (seg->p_type != PT_LOAD || seg->p_paddr >= LA_BOOT_MAX_IMAGE ||
		    seg->p_vaddr != LA_KERNEL_BASE + seg->p_paddr ||
		    seg->p_align != LA_PAGE_SIZE || seg->p_paddr % LA_PAGE_SIZE != 0 ||
		    seg->p_offset % LA_PAGE_SIZE != 0 || seg->p_paddr < limit ||
		    seg->p_memsz == 0 || seg->p_memsz > LA_BOOT_MAX_IMAGE - seg->p_paddr ||
		    seg->p_filesz > seg->p_memsz || seg->p_offset > size ||
		    seg->p_filesz > size - seg->p_offset ||
		    (seg->p_flags & ~(PF_R | PF_W | PF_X)) != 0 || (seg->p_flags & PF_R) == 0 ||
		    (seg->p_flags & (PF_W | PF_X)) == (PF_W | PF_X))
			return (EFI_LOAD_ERROR);

		limit = seg->p_paddr + seg->p_memsz;
		if ((seg->p_flags & PF_X) != 0 && entry_offset >= seg->p_paddr &&
		    entry_offset - seg->p_paddr < seg->p_filesz)
			has_entry = TRUE;
	}
	if (!has_entry)
		return (EFI_LOAD_ERROR);
	if (!find_symbols(ehdr, size, &sym, &str))
		return (EFI_LOAD_ERROR);

	limit = (limit + LA_PAGE_SIZE - 1) & ~(LA_PAGE_SIZE - 1UL);
	sym_offset = limit + LA_PAGE_SIZE;
	alloc_size = (sym_offset + sym->sh_size + str->sh_size + LA_PAGE_SIZE - 1) &
	    ~(LA_PAGE_SIZE - 1UL);
	status = bs->AllocatePages(AllocateMaxAddress, EfiLoaderCode,
	    alloc_size >> LA_PAGE_SHIFT, &pa);
	if (EFI_ERROR(status))
		return (status);

	bs->SetMem((VOID *)(UINTN)pa, alloc_size, 0);
	for (UINTN index = 0; index < ehdr->e_phnum; index++) {
		const Elf64_Phdr *seg = &phdr[index];

		if (seg->p_filesz != 0)
			bs->CopyMem((VOID *)(UINTN)(pa + seg->p_paddr),
			    (UINT8 *)file + seg->p_offset, seg->p_filesz);
	}
	bs->CopyMem((VOID *)(UINTN)(pa + sym_offset),
	    (UINT8 *)file + sym->sh_offset, sym->sh_size);
	bs->CopyMem((VOID *)(UINTN)(pa + sym_offset + sym->sh_size),
	    (UINT8 *)file + str->sh_offset, str->sh_size);

	*info = (struct la_boot_info *)(UINTN)(pa + limit);
	(*info)->bi_magic = LA_BOOT_MAGIC;
	(*info)->bi_version = LA_BOOT_VERSION;
	(*info)->bi_size = sizeof (**info);
	(*info)->bi_kernel_pa = pa;
	(*info)->bi_kernel_size = alloc_size;
	(*info)->bi_symtab_size = sym->sh_size;
	(*info)->bi_strtab_size = str->sh_size;
	*entry = (la_kernel_entry_t)(UINTN)(pa + entry_offset);
	return (EFI_SUCCESS);
}

static UINTN
rsdp_address(const EFI_SYSTEM_TABLE *st)
{
	const EFI_GUID acpi = EFI_ACPI_20_TABLE_GUID;
	const UINT8 *wanted = (const UINT8 *)&acpi;

	for (UINTN index = 0; index < st->NumberOfTableEntries; index++) {
		const EFI_CONFIGURATION_TABLE *table = &st->ConfigurationTable[index];
		const UINT8 *found = (const UINT8 *)&table->VendorGuid;
		UINTN count = 0;

		while (count < sizeof (acpi) && found[count] == wanted[count])
			count++;
		if (count == sizeof (acpi))
			return ((UINTN)table->VendorTable);
	}
	return (0);
}

static EFI_STATUS
exit_boot_services(EFI_HANDLE image, EFI_BOOT_SERVICES *bs,
    struct la_boot_info *info, la_kernel_entry_t entry)
{
	EFI_MEMORY_DESCRIPTOR *map;
	UINTN size = 0, key, stride, capacity;
	UINT32 version;
	EFI_STATUS status;

	status = bs->GetMemoryMap(&size, NULL, &key, &stride, &version);
	if (status != EFI_BUFFER_TOO_SMALL)
		return (EFI_LOAD_ERROR);

	for (;;) {
		if (stride < sizeof (*map) || stride > (MAX_UINTN - size) /
		    LA_MAP_SLACK)
			return (EFI_LOAD_ERROR);
		capacity = size + LA_MAP_SLACK * stride;
		status = bs->AllocatePool(EfiLoaderData, capacity, (VOID **)&map);
		if (EFI_ERROR(status))
			return (status);
		size = capacity;
		status = bs->GetMemoryMap(&size, map, &key, &stride, &version);
		if (status != EFI_BUFFER_TOO_SMALL)
			break;
		bs->FreePool(map);
	}
	if (EFI_ERROR(status)) {
		bs->FreePool(map);
		return (status);
	}

	for (UINTN attempt = 0; attempt < 8; attempt++) {
		info->bi_memmap_pa = (UINTN)map;
		info->bi_memmap_size = size;
		info->bi_memdesc_size = stride;
		info->bi_memdesc_version = version;
		status = bs->ExitBootServices(image, key);
		if (!EFI_ERROR(status)) {
			__asm__ volatile ("dbar 0; ibar 0" ::: "memory");
			entry(info);
			break;
		}
		if (status != EFI_INVALID_PARAMETER)
			break;
		size = capacity;
		status = bs->GetMemoryMap(&size, map, &key, &stride, &version);
		if (EFI_ERROR(status))
			break;
	}

	for (;;)
		__asm__ volatile ("idle 0");
}

EFI_STATUS EFIAPI
efi_main(EFI_HANDLE image, EFI_SYSTEM_TABLE *st)
{
	EFI_BOOT_SERVICES *bs = st->BootServices;
	struct la_boot_info *info;
	la_kernel_entry_t entry;
	VOID *file;
	UINTN size;
	EFI_STATUS status;

	st->ConOut->OutputString(st->ConOut, L"Lumaris/loongarch64 EFI loader\r\n");
	status = read_kernel(bs, image, &file, &size);
	if (EFI_ERROR(status)) {
		st->ConOut->OutputString(st->ConOut, L"Cannot read unix from ESP\r\n");
		return (status);
	}
	status = load_kernel(bs, file, size, &info, &entry);
	bs->FreePool(file);
	if (EFI_ERROR(status)) {
		st->ConOut->OutputString(st->ConOut, L"Cannot load LoongArch unix ELF\r\n");
		return (status);
	}

	info->bi_rsdp_pa = rsdp_address(st);
	status = load_boot_archive(bs, image, info);
	if (EFI_ERROR(status)) {
		bs->FreePages(info->bi_kernel_pa, info->bi_kernel_size >> LA_PAGE_SHIFT);
		st->ConOut->OutputString(st->ConOut, L"Cannot load boot_archive from ESP\r\n");
		return (status);
	}
	st->ConOut->OutputString(st->ConOut, L"Lumaris: leaving EFI boot services\r\n");
	status = exit_boot_services(image, bs, info, entry);
	if (info->bi_archive_size != 0)
		bs->FreePages(info->bi_archive_pa,
		    (info->bi_archive_size + LA_PAGE_SIZE - 1) >> LA_PAGE_SHIFT);
	bs->FreePages(info->bi_kernel_pa, info->bi_kernel_size >> LA_PAGE_SHIFT);
	st->ConOut->OutputString(st->ConOut, L"Cannot obtain EFI memory map\r\n");
	return (status);
}
