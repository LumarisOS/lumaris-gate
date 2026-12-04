#include <sys/bootconf.h>
#include <sys/bootvfs.h>
#include <sys/cmn_err.h>
#include <sys/errno.h>
#include <sys/fssnap_if.h>
#include <sys/kobj_impl.h>
#include <sys/la_mmu.h>
#include <sys/la_platform.h>
#include <sys/param.h>
#include <sys/systm.h>
#include <vm/as.h>
#include <vm/hat.h>

int
boot_compinfo(int fd, struct compinfo *info)
{
	struct bootstat stat;

	if (bfs_ops == NULL || BRD_FSTAT(bfs_ops, fd, &stat) != 0)
		return (-1);
	*info = (struct compinfo){ .fsize = stat.st_size, .blksize = MAXBSIZE };
	return (0);
}

static uintptr_t
archive_module_function(struct module *mp, const char *name)
{
	const Shdr *sections = (const Shdr *)mp->shdrs;
	uintptr_t address = kobj_lookup(mp, name);
	uint64_t entry;

	if (address != 0 && (address & 3) == 0) {
		for (uint_t index = 1; index < mp->shnum; index++) {
			const Shdr *section = &sections[index];

			if ((section->sh_flags & (SHF_ALLOC | SHF_EXECINSTR)) !=
			    (SHF_ALLOC | SHF_EXECINSTR) || address < section->sh_addr ||
			    address - section->sh_addr >= section->sh_size)
				continue;
			(void) *(volatile uint32_t *)address;
			entry = la_boot_tlb_entry(address);
			if ((entry & (LA_PTE_VALID | LA_PTE_DIRTY | LA_PTE_NX)) ==
			    LA_PTE_VALID)
				return (address);
		}
	}
	la_boot_fail("boot archive module function is not executable text");
}

static void
la_boot_archive_module_check(void)
{
	char path[] = "/kernel/misc/fssnap_if";
	struct module *mp;
	struct modinfo info = { 0 };
	int error;
	int (*init)(void), (*fini)(void), (*modinfo)(struct modinfo *);
	int (*candidate)(void *, u_offset_t);
	uintptr_t ops;

	error = kobj_load_boot_module(path, &mp);
	if (error == ENOENT)
		return;
	if (error != 0)
		la_boot_fail("cannot load fssnap_if from boot archive");

	init = (void *)archive_module_function(mp, "_init");
	fini = (void *)archive_module_function(mp, "_fini");
	modinfo = (void *)archive_module_function(mp, "_info");
	candidate = (void *)archive_module_function(mp, "fssnap_is_candidate");
	ops = kobj_lookup(mp, "snapops");
	if (ops == 0 || ops < (uintptr_t)mp->data ||
	    ops - (uintptr_t)mp->data >= mp->data_size)
		la_boot_fail("fssnap_if module data symbol is outside data");
	if (init() != 0 || modinfo(&info) != 1 || info.mi_rev != MODREV_1 ||
	    strcmp(info.mi_msinfo[0].msi_linkinfo,
	    "File System Snapshot Interface") != 0 || candidate(NULL, 0) != 0 ||
	    fini() != 0)
		la_boot_fail("fssnap_if module entry points failed");

	kobj_free_boot_module(mp);
	if (hat_probe(kas.a_hat, (caddr_t)init) || hat_probe(kas.a_hat, (caddr_t)ops))
		la_boot_fail("boot archive module mappings survived release");
	printf("Lumaris: Gate krtld loaded, ran and released fssnap_if from boot archive\n");
}

boolean_t
la_boot_archive_mount(void)
{
	if (BOP_GETPROPLEN(bootops, "ramdisk_start") < 0)
		return (B_FALSE);
	if (kobj_boot_mountroot(bootops) != 0)
		la_boot_fail("cannot mount boot archive");
	printf("Lumaris: Gate boot archive mounted from EFI (%s)\n",
	    bfs_ops->fsw_name);
	return (B_TRUE);
}

void
la_boot_archive_check(void)
{
	char path[] = "/etc/system";
	char buf[256];
	int fd;

	if (!la_boot_archive_mount())
		return;
	fd = BRD_OPEN(bfs_ops, path, 0);
	if (fd >= 0) {
		struct compinfo info;
		ssize_t size;

		if (boot_compinfo(fd, &info) != 0 || info.iscmp != 0 ||
		    info.blksize != MAXBSIZE ||
		    BRD_SEEK(bfs_ops, fd, 0, SEEK_SET) < 0)
			la_boot_fail("cannot stat or seek /etc/system in boot archive");
		size = BRD_READ(bfs_ops, fd, buf, sizeof (buf));
		if (size < 0 || BRD_CLOSE(bfs_ops, fd) != 0)
			la_boot_fail("cannot read /etc/system from boot archive");
		printf("Lumaris: Gate boot archive /etc/system read (%ld bytes)\n",
		    size);
	}
	la_boot_archive_module_check();
	kobj_boot_unmountroot();
}
