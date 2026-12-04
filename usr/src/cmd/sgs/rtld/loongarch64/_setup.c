#include <sys/auxv.h>
#include "_rtld.h"

Addr
_setup(const Boot *boot, const Dyn *dynamic)
{
	char **argv = NULL, **envp = NULL;
	char *platform = NULL, *execname = NULL;
	char *name = "/lib/ld.so.1";
	const auxv_t *aux;
	auxv_t *auxv = NULL;
	Phdr *phdr = NULL;
	Addr ld_base = 0, interp_base = 0, strtab = 0;
	Xword soname = 0, strsz = 0;
	Word flags = 0;
	int pagesize = 0, fd = -1, auxflags = -1;
	uid_t uid = (uid_t)-1, euid = (uid_t)-1;
	gid_t gid = (gid_t)-1, egid = (gid_t)-1;
	uint_t hwcap[3] = { 0 };
	Rt_map *map;

	for (; boot->eb_tag != EB_NULL; boot++) {
		switch (boot->eb_tag) {
		case EB_ARGV:
			argv = (char **)boot->eb_un.eb_ptr;
			break;
		case EB_ENVP:
			envp = (char **)boot->eb_un.eb_ptr;
			break;
		case EB_AUXV:
			auxv = (auxv_t *)boot->eb_un.eb_ptr;
			break;
		case EB_LDSO_BASE:
			ld_base = boot->eb_un.eb_val;
			break;
		}
	}
	if (argv == NULL || envp == NULL || auxv == NULL || ld_base == 0)
		return (0);

	for (aux = auxv; aux->a_type != AT_NULL; aux++) {
		switch (aux->a_type) {
		case AT_EXECFD:
			fd = aux->a_un.a_val;
			break;
		case AT_FLAGS:
			flags = aux->a_un.a_val;
			break;
		case AT_PAGESZ:
			pagesize = aux->a_un.a_val;
			break;
		case AT_PHDR:
			phdr = aux->a_un.a_ptr;
			break;
		case AT_BASE:
			interp_base = aux->a_un.a_val;
			break;
		case AT_SUN_PLATFORM:
			platform = aux->a_un.a_ptr;
			break;
		case AT_SUN_EXECNAME:
			execname = aux->a_un.a_ptr;
			break;
		case AT_SUN_AUXFLAGS:
			auxflags = aux->a_un.a_val;
			break;
		case AT_SUN_HWCAP:
			hwcap[0] = aux->a_un.a_val;
			break;
		case AT_SUN_HWCAP2:
			hwcap[1] = aux->a_un.a_val;
			break;
		case AT_SUN_HWCAP3:
			hwcap[2] = aux->a_un.a_val;
			break;
		case AT_SUN_RUID:
			uid = aux->a_un.a_val;
			break;
		case AT_SUN_UID:
			euid = aux->a_un.a_val;
			break;
		case AT_SUN_RGID:
			gid = aux->a_un.a_val;
			break;
		case AT_SUN_GID:
			egid = aux->a_un.a_val;
			break;
		}
	}
	if (interp_base != ld_base)
		return (0);

	for (; dynamic->d_tag != DT_NULL; dynamic++) {
		switch (dynamic->d_tag) {
		case DT_STRTAB:
			strtab = dynamic->d_un.d_ptr;
			break;
		case DT_STRSZ:
			strsz = dynamic->d_un.d_val;
			break;
		case DT_SONAME:
			soname = dynamic->d_un.d_val;
			break;
		}
	}
	if (soname != 0) {
		if (strtab == 0 || soname >= strsz)
			return (0);
		name = (char *)(ld_base + strtab + soname);
	}

	map = setup(envp, auxv, flags, platform, pagesize, name, ld_base,
	    interp_base, fd, phdr, execname, argv, uid, euid, gid, egid,
	    auxflags, hwcap);
	if (map == NULL) {
		rtldexit(&lml_main, 1);
		return (0);
	}
	return (LM_ENTRY_PT(map)());
}
