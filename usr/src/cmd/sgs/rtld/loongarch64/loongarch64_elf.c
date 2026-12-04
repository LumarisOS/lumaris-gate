#include <sys/mman.h>
#include <strings.h>
#include <conv.h>
#include <reloc.h>
#include "_rtld.h"
#include "_audit.h"
#include "_elf.h"
#include "_inline_gen.h"
#include "msg.h"

extern void elf_rtbndr(void);

int dyn_plt_ent_size;

const Rel_entry reloc_table[R_LARCH_NUM] = {
	[R_LARCH_32] = { .re_fsize = sizeof (Word) },
	[R_LARCH_64] = { .re_fsize = sizeof (Addr) },
	[R_LARCH_RELATIVE] = { .re_fsize = sizeof (Addr),
	    .re_flags = FLG_RE_ADDRELATIVE },
	[R_LARCH_JUMP_SLOT] = { .re_fsize = sizeof (Addr),
	    .re_flags = FLG_RE_PLTREL },
	[R_LARCH_TLS_DTPMOD64] = { .re_fsize = sizeof (Addr) },
	[R_LARCH_TLS_DTPREL64] = { .re_fsize = sizeof (Addr) },
	[R_LARCH_TLS_TPREL64] = { .re_fsize = sizeof (Addr) },
};

int
elf_mach_flags_check(Rej_desc *rej, Ehdr *ehdr)
{
	if (ehdr->e_flags == (EF_LARCH_OBJABI_V1 | EF_LARCH_ABI_DOUBLE_FLOAT))
		return (1);

	rej->rej_type = SGS_REJ_BADFLAG;
	rej->rej_info = ehdr->e_flags;
	return (0);
}

const char *
_conv_reloc_type(uint_t type)
{
	return (conv_reloc_type_static(EM_LOONGARCH, type, 0));
}

int
do_reloc_rtld(Word type, uchar_t *where, Xword *value, const char *symbol,
    const char *file, void *lml)
{
	(void) symbol;
	switch (type) {
	case R_LARCH_NONE:
		return (1);
	case R_LARCH_32: {
		Word narrow = (Word)*value;

		bcopy(&narrow, where, sizeof (narrow));
		return (1);
	}
	case R_LARCH_64:
	case R_LARCH_RELATIVE:
	case R_LARCH_TLS_DTPMOD64:
	case R_LARCH_TLS_DTPREL64:
	case R_LARCH_TLS_TPREL64:
		bcopy(value, where, sizeof (*value));
		return (1);
	default:
		eprintf(lml, ERR_FATAL, MSG_INTL(MSG_REL_BADTYPE), file,
		    _conv_reloc_type(type));
		return (0);
	}
}

Pltbindtype
elf_plt_write(uintptr_t addr, uintptr_t vaddr, void *rptr, uintptr_t symval,
    Xword pltndx)
{
	const Rela *rel = rptr;
	Addr *slot = (Addr *)(addr + rel->r_offset);

	(void) vaddr;
	(void) pltndx;
	*slot = symval + rel->r_addend;
	return (PLT_T_FULL);
}

static Addr
reloc_addr(Rt_map *lmp, Addr offset)
{
	return ((FLAGS(lmp) & FLG_RT_FIXED) ? offset : ADDR(lmp) + offset);
}

static int
reloc_writeable(Rt_map *lmp, Addr addr, size_t size, APlist **textrel)
{
	mmapobj_result_t *map = find_segment((caddr_t)addr, lmp);

	if (map == NULL || size > map->mr_msize - (addr - (Addr)map->mr_addr))
		return (0);
	if (map->mr_prot & PROT_WRITE)
		return (1);

	return (aplist_append(textrel, map, AL_CNT_TEXTREL) != NULL &&
	    set_prot(lmp, map, 1) != 0);
}

void
elf_plt_init(void *got, caddr_t lmp)
{
	Addr *slots = got;

	slots[LA_GOT_LINKMAP] = (Addr)lmp;
	slots[LA_GOT_BINDER] = (Addr)elf_rtbndr;
}

void
ldso_plt_init(Rt_map *lmp)
{
	if (PLTGOT(lmp) != NULL && PLTRELSZ(lmp) != 0)
		elf_plt_init(PLTGOT(lmp), (caddr_t)lmp);
}

Addr
elf_bndr(Rt_map *lmp, size_t offset, Addr caller_addr)
{
	Lm_list *lml;
	Rt_map *tail, *defmap;
	Rela *rel;
	Sym *ref, *def;
	Slookup lookup;
	Sresult result;
	uint_t bindinfo, audit_flags = 0, dbg_class = 0;
	ulong_t symndx;
	const char *name;
	Addr value;
	int entry, rtldmap;

	if (lmp == NULL || JMPREL(lmp) == NULL || offset % sizeof (Rela) != 0 ||
	    offset >= PLTRELSZ(lmp)) {
		eprintf(&lml_main, ERR_FATAL, MSG_INTL(MSG_REL_PLTREF),
		    _conv_reloc_type(R_LARCH_JUMP_SLOT), EC_ADDR((Addr)lmp),
		    EC_XWORD(offset), EC_ADDR(caller_addr));
		rtldexit(&lml_main, 1);
		return (0);
	}

	entry = enter(0);
	lml = LIST(lmp);
	rtldmap = lml->lm_flags & LML_FLG_RTLDLM;
	if (rtldmap) {
		dbg_class = dbg_desc->d_class;
		dbg_desc->d_class = 0;
	}
	tail = lml->lm_tail;
	rel = (Rela *)((uintptr_t)JMPREL(lmp) + offset);
	symndx = ELF_R_SYM(rel->r_info);
	ref = (Sym *)((uintptr_t)SYMTAB(lmp) + symndx * SYMENT(lmp));
	name = STRTAB(lmp) + ref->st_name;
	SLOOKUP_INIT(lookup, name, lmp, lml->lm_head, ld_entry_cnt, 0,
	    symndx, ref, R_LARCH_JUMP_SLOT, LKUP_DEFT);
	SRESULT_INIT(result, name);
	if (lookup_sym(&lookup, &result, &bindinfo, NULL) == 0) {
		rtldexit(lml, 1);
		return (0);
	}

	defmap = result.sr_dmap;
	def = result.sr_sym;
	value = def->st_shndx == SHN_ABS ? def->st_value :
	    reloc_addr(defmap, def->st_value);
	if (lmp != defmap && (FLAGS1(defmap) & FL1_RT_NOINIFIN) == 0 &&
	    bind_one(lmp, defmap, BND_REFER) == 0) {
		rtldexit(lml, 1);
		return (0);
	}
	if ((lml->lm_tflags | AFLAGS(lmp) | AFLAGS(defmap)) &
	    LML_TFLG_AUD_SYMBIND) {
		uint_t index = ((uintptr_t)def - (uintptr_t)SYMTAB(defmap)) /
		    SYMENT(defmap);
		value = audit_symbind(lmp, defmap, def, index, value, &audit_flags);
	}
	if ((rtld_flags & RT_FL_NOBIND) == 0)
		(void) elf_plt_write(reloc_addr(lmp, 0), 0, rel, value, 0);
	value += rel->r_addend;

	if (entry)
		load_completion(tail);
	if ((LIST(defmap)->lm_flags & LML_FLG_RTLDLM) && LIST(defmap)->lm_init)
		load_completion(defmap);
	if (rtldmap)
		dbg_desc->d_class = dbg_class;
	if (entry) {
		is_dep_init(defmap, lmp);
		leave(lml, 0);
	}
	return (value);
}

static int
relocate_entry(Rt_map *lmp, Rela *rel, int lazy, int promote, int *in_nfavl,
    APlist **textrel, APlist **bound)
{
	Word type = ELF_R_TYPE(rel->r_info, M_MACH);
	ulong_t symndx = ELF_R_SYM(rel->r_info);
	Addr where = reloc_addr(lmp, rel->r_offset), value = 0;
	Rt_map *defmap = lmp;
	Sym *ref = NULL, *def = NULL;
	char *name = NULL;
	uint_t bindinfo = 0, audit_flags = 0;
	size_t width = sizeof (Addr);

	switch (type) {
	case R_LARCH_NONE:
		return (1);
	case R_LARCH_32:
		width = sizeof (Word);
		break;
	case R_LARCH_64:
	case R_LARCH_RELATIVE:
	case R_LARCH_COPY:
	case R_LARCH_JUMP_SLOT:
	case R_LARCH_TLS_DTPMOD64:
	case R_LARCH_TLS_DTPREL64:
	case R_LARCH_TLS_TPREL64:
		break;
	default:
		eprintf(LIST(lmp), ERR_FATAL, MSG_INTL(MSG_REL_BADTYPE),
		    NAME(lmp), _conv_reloc_type(type));
		return (0);
	}

	if (symndx != STN_UNDEF) {
		ref = (Sym *)((uintptr_t)SYMTAB(lmp) + symndx * SYMENT(lmp));
		name = STRTAB(lmp) + ref->st_name;
	}
	if (type == R_LARCH_COPY && ref != NULL)
		width = ref->st_size;
	if (!reloc_writeable(lmp, where, width, textrel)) {
		elf_reloc_bad(lmp, rel, type, where, symndx);
		return (0);
	}

	if (type == R_LARCH_JUMP_SLOT) {
		if (where % sizeof (Addr) != 0)
			return (0);
		if (promote && *(Addr *)where != LAZYPLT(lmp))
			return (1);
		if (lazy) {
			value = reloc_addr(lmp, *(Addr *)where);
			if (LAZYPLT(lmp) == 0)
				LAZYPLT(lmp) = value;
			if (value != LAZYPLT(lmp))
				return (0);
			*(Addr *)where = value;
			return (1);
		}
	}

	if (ref != NULL && ELF_ST_BIND(ref->st_info) == STB_LOCAL) {
		def = ref;
	} else if (ref != NULL) {
		Slookup lookup;
		Sresult result;

		SLOOKUP_INIT(lookup, name, lmp, NULL, ld_entry_cnt, 0, symndx,
		    ref, type, LKUP_STDRELOC);
		SRESULT_INIT(result, name);
		if (lookup_sym(&lookup, &result, &bindinfo, in_nfavl)) {
			defmap = result.sr_dmap;
			def = result.sr_sym;
			name = (char *)result.sr_name;
		} else if (lookup.sl_bind != STB_WEAK) {
			return (elf_reloc_error(lmp, name, rel, bindinfo));
		}
	}

	if (def != NULL) {
		if (defmap != lmp && (FLAGS1(defmap) & FL1_RT_NOINIFIN) == 0 &&
		    aplist_test(bound, defmap, AL_CNT_RELBIND) == 0)
			return (0);
		value = def->st_value;
		if (def->st_shndx != SHN_ABS && ELF_ST_TYPE(def->st_info) != STT_TLS)
			value = reloc_addr(defmap, value);
		if (((LIST(lmp)->lm_tflags | AFLAGS(lmp) | AFLAGS(defmap)) &
		    LML_TFLG_AUD_SYMBIND) && ELF_ST_BIND(def->st_info) != STB_LOCAL) {
			uint_t index = ((uintptr_t)def - (uintptr_t)SYMTAB(defmap)) /
			    SYMENT(defmap);
			value = audit_symbind(lmp, defmap, def, index, value,
			    &audit_flags);
		}
	}

	DBG_CALL(Dbg_reloc_in(LIST(lmp), ELF_DBG_RTLD, M_MACH,
	    M_REL_SHT_TYPE, rel, NULL, 0, name));
	switch (type) {
	case R_LARCH_COPY:
		return (def != NULL && elf_copy_reloc(name, ref, lmp,
		    (void *)where, def, defmap, (const void *)value));
	case R_LARCH_JUMP_SLOT:
		(void) elf_plt_write(reloc_addr(lmp, 0), 0, rel, value, 0);
		DBG_CALL(Dbg_reloc_apply_val(LIST(lmp), ELF_DBG_RTLD, where,
		    value + rel->r_addend));
		return (1);
	case R_LARCH_RELATIVE:
		value = reloc_addr(lmp, rel->r_addend);
		break;
	case R_LARCH_TLS_DTPMOD64:
		value = def == NULL && ref != NULL ? 0 : TLSMODID(defmap);
		break;
	case R_LARCH_TLS_TPREL64:
		if (def != NULL || ref == NULL) {
			if (!elf_static_tls_assign(defmap, rel, type, name))
				return (0);
			value += TLSSTATOFF(defmap);
		}
		value += rel->r_addend;
		break;
	default:
		value += rel->r_addend;
		break;
	}

	if (!do_reloc_rtld(type, (uchar_t *)where, &value, name, NAME(lmp),
	    LIST(lmp)))
		return (0);
	DBG_CALL(Dbg_reloc_apply_val(LIST(lmp), ELF_DBG_RTLD, where, value));
	return (1);
}

int
elf_reloc(Rt_map *lmp, uint_t promote, int *in_nfavl, APlist **textrel)
{
	Rela *rel = REL(lmp), *plt = JMPREL(lmp);
	size_t relsz = RELSZ(lmp), pltsz = PLTRELSZ(lmp);
	int lazy = !promote && (MODE(lmp) & RTLD_NOW) == 0;
	APlist *bound = NULL;
	int ret = 1;

	if (relsz == 0 && pltsz == 0)
		return (1);
	if ((RELENT(lmp) != 0 && RELENT(lmp) != sizeof (Rela)) ||
	    relsz % sizeof (Rela) != 0 || pltsz % sizeof (Rela) != 0 ||
	    (relsz != 0 && rel == NULL) || (pltsz != 0 && plt == NULL)) {
		eprintf(LIST(lmp), ERR_FATAL, MSG_INTL(MSG_REL_BADRELA), NAME(lmp));
		return (0);
	}
	if (lazy && pltsz != 0) {
		Addr got = (Addr)PLTGOT(lmp);

		if (got == 0 || got % sizeof (Addr) != 0 ||
		    !reloc_writeable(lmp, got, LA_GOT_RESERVED * sizeof (Addr),
		    textrel))
			return (0);
		elf_plt_init((void *)got, (caddr_t)lmp);
	}

	DBG_CALL(Dbg_reloc_run(lmp, M_REL_SHT_TYPE, promote, DBG_REL_START));
	if (!promote) {
		for (size_t index = 0; index < relsz / sizeof (Rela); index++) {
			uintptr_t addr = (uintptr_t)&rel[index];

			if (addr >= (uintptr_t)plt && addr - (uintptr_t)plt < pltsz)
				continue;
			if (!relocate_entry(lmp, &rel[index], 0, 0, in_nfavl,
			    textrel, &bound)) {
				ret = 0;
				break;
			}
		}
	}
	for (size_t index = 0; ret && index < pltsz / sizeof (Rela); index++) {
		Word type = ELF_R_TYPE(plt[index].r_info, M_MACH);

		if (type == R_LARCH_NONE)
			continue;
		if (type != R_LARCH_JUMP_SLOT ||
		    !relocate_entry(lmp, &plt[index], lazy, promote, in_nfavl,
		    textrel, &bound))
			ret = 0;
	}
	return (relocate_finish(lmp, bound, ret));
}
