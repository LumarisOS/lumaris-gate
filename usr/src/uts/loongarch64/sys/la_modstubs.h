#ifndef _SYS_LA_MODSTUBS_H
#define	_SYS_LA_MODSTUBS_H

#define	LA_MODS_TARGET		0
#define	LA_MODS_MODINFO		8
#define	LA_MODS_STUB		16
#define	LA_MODS_FALLBACK	24
#define	LA_MODS_FLAGS		32
#define	LA_MODS_SIZE		40
#define	LA_MODM_STUBS		16

#define	LA_MODS_WEAK		0x01
#define	LA_MODS_NOUNLOAD	0x02
#define	LA_MODS_INSTALLED	0x10

#ifndef __ASSEMBLER__
#include <sys/modctl.h>
#include <sys/sysmacros.h>

#define	LA_CHECK_MODS(member, offset) \
	_Static_assert(offsetof(struct mod_stub_info, member) == (offset), #member)

LA_CHECK_MODS(mods_func_adr, LA_MODS_TARGET);
LA_CHECK_MODS(mods_modinfo, LA_MODS_MODINFO);
LA_CHECK_MODS(mods_stub_adr, LA_MODS_STUB);
LA_CHECK_MODS(mods_errfcn, LA_MODS_FALLBACK);
LA_CHECK_MODS(mods_flag, LA_MODS_FLAGS);
#undef LA_CHECK_MODS

_Static_assert(sizeof (struct mod_stub_info) == LA_MODS_SIZE, "stub size");
_Static_assert(offsetof(struct mod_modinfo, modm_stubs) == LA_MODM_STUBS,
    "first stub offset");
_Static_assert(LA_MODS_WEAK == MODS_WEAK && LA_MODS_NOUNLOAD == MODS_NOUNLOAD &&
    LA_MODS_INSTALLED == MODS_INSTALLED, "stub flags");
#endif

#endif
