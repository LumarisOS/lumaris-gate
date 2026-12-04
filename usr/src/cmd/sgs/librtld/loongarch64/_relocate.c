#include <string.h>
#include "machdep.h"
#include "reloc.h"
#include "_librtld.h"
#include "_elf.h"

void
undo_reloc(void *vrel, uchar_t *oaddr, uchar_t *iaddr, Reloc *reloc)
{
	const Rela *rel = vrel;
	Word type = ELF_R_TYPE(rel->r_info, M_MACH);
	size_t width;

	if (type == R_LARCH_COPY) {
		(void) memset(oaddr, 0, reloc->r_size);
		return;
	}
	if (type >= R_LARCH_NUM || (width = reloc_table[type].re_fsize) == 0)
		return;
	if (iaddr != NULL)
		(void) memcpy(oaddr, iaddr, width);
	else
		(void) memset(oaddr, 0, width);
}

void
inc_reloc(void *vnrel, void *vorel, Reloc *reloc, uchar_t *oaddr,
    uchar_t *iaddr)
{
	Rela *nrel = vnrel;
	const Rela *orel = vorel;
	Word type = ELF_R_TYPE(orel->r_info, M_MACH);
	Addr slot = 0;

	*nrel = *orel;
	nrel->r_offset += reloc->r_value;
	if (type == R_LARCH_RELATIVE) {
		nrel->r_addend = (Addr)orel->r_addend + reloc->r_value;
	} else if (type == R_LARCH_JUMP_SLOT) {
		if (iaddr != NULL)
			(void) memcpy(&slot, iaddr, sizeof (slot));
		slot += reloc->r_value;
		(void) memcpy(oaddr, &slot, sizeof (slot));
	}
}

void
clear_reloc(void *vrel)
{
	Rela *rel = vrel;

	*rel = (Rela){ .r_info = ELF_R_INFO(0, R_LARCH_NONE) };
}

void
apply_reloc(void *vrel, Reloc *reloc, const char *name, uchar_t *oaddr,
    Rt_map *lmp)
{
	Rela *rel = vrel;
	Word type = ELF_R_TYPE(rel->r_info, M_MACH);
	Xword value = reloc->r_value + rel->r_addend;

	if (type == R_LARCH_JUMP_SLOT) {
		(void) elf_plt_write((uintptr_t)oaddr - rel->r_offset, 0, rel,
		    reloc->r_value, reloc->r_pltndx);
	} else if (type == R_LARCH_COPY) {
		(void) memcpy(oaddr, (const void *)value, reloc->r_size);
	} else {
		(void) do_reloc_rtld(type, oaddr, &value, reloc->r_name, name,
		    LIST(lmp));
	}
}
