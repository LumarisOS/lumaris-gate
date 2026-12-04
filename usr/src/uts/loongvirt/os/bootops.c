#include <sys/bootconf.h>
#include <sys/cmn_err.h>
#include <sys/la_mmu.h>
#include <sys/la_platform.h>
#include <sys/param.h>
#include <sys/systm.h>

static uint64_t archive_start, archive_end;
static const char kernel_path[] = LA_PLATFORM_KERNEL_PATH;
static const char module_path[] = LA_PLATFORM_MODULE_PATH;
static const char boot_args[] = "";
static const char platform_name[] = "loongvirt";

char kern_bootargs[MAXPATHLEN];
char kern_bootfile[MAXPATHLEN];

static const void *
la_bootprop(const char *name, size_t *size)
{
	if (strcmp(name, "whoami") == 0 || strcmp(name, "boot-file") == 0) {
		*size = sizeof (kernel_path);
		return (kernel_path);
	}
	if (strcmp(name, "bootargs") == 0) {
		*size = sizeof (boot_args);
		return (boot_args);
	}
	if (strcmp(name, "module-path") == 0) {
		*size = sizeof (module_path);
		return (module_path);
	}
	if (strcmp(name, "mfg-name") == 0 || strcmp(name, "impl-arch-name") == 0) {
		*size = sizeof (platform_name);
		return (platform_name);
	}
	if (archive_start != 0) {
		*size = sizeof (archive_start);
		if (strcmp(name, "ramdisk_start") == 0)
			return (&archive_start);
		if (strcmp(name, "ramdisk_end") == 0)
			return (&archive_end);
	}
	return (NULL);
}

int
do_bsys_getproplen(bootops_t *ops, const char *name)
{
	size_t size;

	(void) ops;
	return (la_bootprop(name, &size) != NULL ? (int)size : -1);
}

int
do_bsys_getprop(bootops_t *ops, const char *name, void *buf)
{
	size_t size;
	const void *value = la_bootprop(name, &size);

	(void) ops;
	if (value == NULL || buf == NULL)
		return (-1);
	bcopy(value, buf, size);
	return (0);
}

void
vbop_printf(void *ops, const char *format, va_list args)
{
	(void) ops;
	vprintf(format, args);
}

void
bop_printf(void *ops, const char *format, ...)
{
	va_list args;

	va_start(args, format);
	vbop_printf(ops, format, args);
	va_end(args);
}

void
bop_panic(const char *format, ...)
{
	va_list args;

	va_start(args, format);
	vpanic(format, args);
	va_end(args);
}

static bootops_t la_bootops = {
	.bsys_getproplen = do_bsys_getproplen,
	.bsys_getprop = do_bsys_getprop,
};

bootops_t *bootops = &la_bootops;

void
la_bootops_init(uint64_t pa, uint64_t size)
{
	if (size != 0) {
		archive_start = (uintptr_t)la_direct_va(pa);
		archive_end = archive_start + size;
	}
}

boolean_t
la_boot_archive_range(uint64_t *pa, uint64_t *size)
{
	if (archive_start == 0)
		return (B_FALSE);

	*pa = la_direct_pa((void *)(uintptr_t)archive_start);
	*size = archive_end - archive_start;
	return (B_TRUE);
}
