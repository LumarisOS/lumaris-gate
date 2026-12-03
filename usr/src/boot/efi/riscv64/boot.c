#include <Uefi.h>
#include <Library/BaseMemoryLib.h>
#include <Library/FdtLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiLib.h>
#include <Protocol/LoadedImage.h>
#include <Protocol/RiscVBootProtocol.h>
#include <Protocol/SimpleFileSystem.h>

#define STAGE_ADDRESS  0x84000000UL
#define STAGE_BYTES    (64 * 1024 * 1024UL)
#define STAGE_MAX_FILE (2 * 1024 * 1024UL)
#define ARCHIVE_OFFSET (4 * 1024 * 1024UL)
#define ARCHIVE_BYTES  (48 * 1024 * 1024UL)
#define FDT_MAX_BYTES  (128 * 1024UL)
#define BOOTARGS_BYTES 256

typedef VOID (*STAGE_ENTRY)(UINTN, VOID *);

STATIC EFI_STATUS
ReadFile(EFI_FILE_PROTOCOL *Root, CHAR16 *Path, VOID *Buffer, UINTN *Size)
{
	EFI_FILE_PROTOCOL *File;
	EFI_STATUS Status;
	UINTN ExtraSize = 1;
	UINT8 ExtraByte;

	Status = Root->Open(Root, &File, Path, EFI_FILE_MODE_READ, 0);
	if (EFI_ERROR(Status))
		return (Status);

	Status = File->Read(File, Size, Buffer);
	if (!EFI_ERROR(Status)) {
		Status = File->Read(File, &ExtraSize, &ExtraByte);
		if (!EFI_ERROR(Status) && ExtraSize != 0)
			Status = EFI_BAD_BUFFER_SIZE;
	}
	File->Close(File);
	return (Status);
}

STATIC EFI_STATUS
LoadStage(EFI_HANDLE Image, EFI_PHYSICAL_ADDRESS Address, VOID *Fdt)
{
	EFI_LOADED_IMAGE_PROTOCOL *Loaded;
	EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *Fs;
	EFI_FILE_PROTOCOL *Root;
	EFI_STATUS Status;
	UINTN Size = STAGE_MAX_FILE;
	UINTN ArchiveSize = ARCHIVE_BYTES;
	CHAR8 Args[BOOTARGS_BYTES];
	UINTN ArgSize = sizeof (Args) - 1;
	INT32 Chosen;

	Status = gBS->HandleProtocol(Image, &gEfiLoadedImageProtocolGuid,
	    (VOID **)&Loaded);
	if (EFI_ERROR(Status))
		return (Status);
	Status = gBS->HandleProtocol(Loaded->DeviceHandle,
	    &gEfiSimpleFileSystemProtocolGuid, (VOID **)&Fs);
	if (EFI_ERROR(Status))
		return (Status);
	Status = Fs->OpenVolume(Fs, &Root);
	if (EFI_ERROR(Status))
		return (Status);

	Status = ReadFile(Root, L"\\inetboot.bin", (VOID *)(UINTN)Address,
	    &Size);
	if (!EFI_ERROR(Status) && Size == 0)
		Status = EFI_LOAD_ERROR;
	if (!EFI_ERROR(Status)) {
		Status = ReadFile(Root, L"\\boot_archive",
		    (VOID *)(UINTN)(Address + ARCHIVE_OFFSET), &ArchiveSize);
		if (Status == EFI_NOT_FOUND) {
			Status = EFI_SUCCESS;
		} else if (!EFI_ERROR(Status)) {
			Chosen = FdtPathOffset(Fdt, "/chosen");
			if (Chosen < 0)
				Chosen = FdtAddSubnode(Fdt, 0, "chosen");
			if (ArchiveSize == 0 || Chosen < 0 || FdtSetProp(Fdt,
			    Chosen, "lumaris,esp-boot-archive", NULL, 0) != 0)
				Status = EFI_LOAD_ERROR;
		}
	}
	if (!EFI_ERROR(Status)) {
		Status = ReadFile(Root, L"\\bootargs", Args, &ArgSize);
		if (Status == EFI_NOT_FOUND) {
			Status = EFI_SUCCESS;
		} else if (!EFI_ERROR(Status)) {
			while (ArgSize != 0 && (Args[ArgSize - 1] == '\n' ||
			    Args[ArgSize - 1] == '\r'))
				ArgSize--;
			Args[ArgSize] = '\0';
			Chosen = FdtPathOffset(Fdt, "/chosen");
			if (Chosen < 0)
				Chosen = FdtAddSubnode(Fdt, 0, "chosen");
			if (Chosen < 0 || FdtSetProp(Fdt, Chosen, "bootargs",
			    Args, (INT32)ArgSize + 1) != 0)
				Status = EFI_LOAD_ERROR;
		}
	}
	Root->Close(Root);
	return (Status);
}

STATIC EFI_STATUS
ExitBootServices(EFI_HANDLE Image, BOOLEAN *Attempted)
{
	EFI_STATUS Status;
	EFI_MEMORY_DESCRIPTOR *Map;
	UINTN Capacity = 0;
	UINTN Size;
	UINTN Key;
	UINTN DescriptorSize;
	UINT32 Version;

	Status = gBS->GetMemoryMap(&Capacity, NULL, &Key, &DescriptorSize,
	    &Version);
	if (Status != EFI_BUFFER_TOO_SMALL)
		return (EFI_LOAD_ERROR);
	Capacity += EFI_PAGE_SIZE;
	Map = AllocatePool(Capacity);
	if (Map == NULL)
		return (EFI_OUT_OF_RESOURCES);

	for (UINTN Attempt = 0; Attempt < 2; Attempt++) {
		Size = Capacity;
		Status = gBS->GetMemoryMap(&Size, Map, &Key, &DescriptorSize,
		    &Version);
		if (EFI_ERROR(Status))
			break;
		*Attempted = TRUE;
		Status = gBS->ExitBootServices(Image, Key);
		if (Status != EFI_INVALID_PARAMETER)
			break;
	}
	if (EFI_ERROR(Status) && !*Attempted)
		FreePool(Map);
	return (Status);
}

EFI_STATUS EFIAPI
UefiMain(EFI_HANDLE Image, EFI_SYSTEM_TABLE *SystemTable)
{
	RISCV_EFI_BOOT_PROTOCOL *Boot;
	UINTN Hart;
	VOID *FirmwareFdt;
	VOID *Fdt;
	EFI_PHYSICAL_ADDRESS Address = STAGE_ADDRESS;
	EFI_STATUS Status;
	BOOLEAN Attempted = FALSE;

	Status = EfiGetSystemConfigurationTable(&gFdtTableGuid, &FirmwareFdt);
	if (EFI_ERROR(Status) || FdtCheckHeader(FirmwareFdt) != 0 ||
	    FdtTotalSize(FirmwareFdt) > FDT_MAX_BYTES) {
		Print(L"Lumaris RISC-V: firmware device tree unavailable\r\n");
		return (EFI_NOT_FOUND);
	}
	Status = gBS->LocateProtocol(&gRiscVEfiBootProtocolGuid, NULL,
	    (VOID **)&Boot);
	if (!EFI_ERROR(Status))
		Status = Boot->GetBootHartId(Boot, &Hart);
	if (EFI_ERROR(Status)) {
		Print(L"Lumaris RISC-V: cannot identify boot hart: %r\r\n",
		    Status);
		return (Status);
	}

	Status = gBS->AllocatePages(AllocateAddress, EfiLoaderCode,
	    EFI_SIZE_TO_PAGES(STAGE_BYTES), &Address);
	if (EFI_ERROR(Status)) {
		Print(L"Lumaris RISC-V: cannot reserve inetboot memory: %r\r\n",
		    Status);
		return (Status);
	}
	Fdt = AllocatePool(FDT_MAX_BYTES);
	if (Fdt == NULL) {
		Status = EFI_OUT_OF_RESOURCES;
		goto fail;
	}
	if (FdtOpenInto(FirmwareFdt, Fdt, FDT_MAX_BYTES) != 0) {
		Status = EFI_LOAD_ERROR;
		goto fail;
	}
	ZeroMem((VOID *)(UINTN)Address, STAGE_BYTES);
	Status = LoadStage(Image, Address, Fdt);
	if (EFI_ERROR(Status))
		goto fail;
	if (FdtPack(Fdt) != 0) {
		Status = EFI_LOAD_ERROR;
		goto fail;
	}

	Print(L"Lumaris RISC-V: entering inetboot on hart %u\r\n", Hart);
	Status = ExitBootServices(Image, &Attempted);
	if (!EFI_ERROR(Status)) {
		__asm__ __volatile__("fence.i" ::: "memory");
		((STAGE_ENTRY)(UINTN)Address)(Hart, Fdt);
	} else if (!Attempted) {
		goto fail;
	}
	for (;;)
		__asm__ __volatile__("wfi");

fail:
	Print(L"Lumaris RISC-V: inetboot handoff failed: %r\r\n", Status);
	if (Fdt != NULL)
		FreePool(Fdt);
	gBS->FreePages(Address, EFI_SIZE_TO_PAGES(STAGE_BYTES));
	return (Status);
}
