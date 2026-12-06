#include <string.h>
#include <sys/byteorder.h>
#include <debug.h>
#include <reloc.h>

#include "_libld.h"
#include "loongarch64_plt.h"

extern int la_elf_relocate(void *, size_t, uint64_t, const Elf64_Rela *,
    uint64_t);

#define	LA_PC	(FLG_RE_PCREL | FLG_RE_LOCLBND)
#define	LA_PAGE	(FLG_RE_PAGE | LA_PC)
#define	LA_GOT	(FLG_RE_GOTADD | FLG_RE_GOTPC)

static const Rel_entry loongarch_relocs[R_LARCH_NUM] = {
	[R_LARCH_32] = { 0, 0, 4 },
	[R_LARCH_64] = { 0, 0, 8 },
	[R_LARCH_RELATIVE] = { 0, FLG_RE_ADDRELATIVE, 8 },
	[R_LARCH_COPY] = { 0, 0, 0 },
	[R_LARCH_JUMP_SLOT] = { 0, FLG_RE_PLTREL, 8 },
	[R_LARCH_TLS_DTPMOD64] = { 0, 0, 8 },
	[R_LARCH_TLS_DTPREL64] = { 0, FLG_RE_UNALIGN, 8 },
	[R_LARCH_TLS_TPREL64] = { 0, 0, 8 },
	[R_LARCH_ADD32] = { 0, FLG_RE_LOCLBND | FLG_RE_UNALIGN, 4 },
	[R_LARCH_ADD64] = { 0, FLG_RE_LOCLBND | FLG_RE_UNALIGN, 8 },
	[R_LARCH_SUB32] = { 0, FLG_RE_LOCLBND | FLG_RE_UNALIGN, 4 },
	[R_LARCH_SUB64] = { 0, FLG_RE_LOCLBND | FLG_RE_UNALIGN, 8 },
	[R_LARCH_B16] = { 0, LA_PC, 4 },
	[R_LARCH_B21] = { 0, LA_PC, 4 },
	[R_LARCH_B26] = { 0, FLG_RE_PCREL | FLG_RE_PLTREL, 4 },
	[R_LARCH_ABS_HI20] = { 0, 0, 4 },
	[R_LARCH_ABS_LO12] = { 0, 0, 4 },
	[R_LARCH_ABS64_LO20] = { 0, 0, 4 },
	[R_LARCH_ABS64_HI12] = { 0, 0, 4 },
	[R_LARCH_PCALA_HI20] = { 0, LA_PAGE, 4 },
	[R_LARCH_PCALA_LO12] = { 0, LA_PAGE, 4 },
	[R_LARCH_PCALA64_LO20] = { 0, LA_PAGE, 4 },
	[R_LARCH_PCALA64_HI12] = { 0, LA_PAGE, 4 },
	[R_LARCH_GOT_PC_HI20] = { 0, LA_GOT, 4 },
	[R_LARCH_GOT_PC_LO12] = { 0, LA_GOT, 4 },
	[R_LARCH_GOT64_PC_LO20] = { 0, LA_GOT, 4 },
	[R_LARCH_GOT64_PC_HI12] = { 0, LA_GOT, 4 },
	[R_LARCH_GOT_HI20] = { 0, LA_GOT, 4 },
	[R_LARCH_GOT_LO12] = { 0, LA_GOT, 4 },
	[R_LARCH_GOT64_LO20] = { 0, LA_GOT, 4 },
	[R_LARCH_GOT64_HI12] = { 0, LA_GOT, 4 },
	[R_LARCH_TLS_LE_HI20] = { 0, FLG_RE_TLSLE, 4 },
	[R_LARCH_TLS_LE_LO12] = { 0, FLG_RE_TLSLE, 4 },
	[R_LARCH_TLS_LE64_LO20] = { 0, FLG_RE_TLSLE, 4 },
	[R_LARCH_TLS_LE64_HI12] = { 0, FLG_RE_TLSLE, 4 },
	[R_LARCH_TLS_IE_PC_HI20] = { 0, FLG_RE_TLSIE, 4 },
	[R_LARCH_TLS_IE_PC_LO12] = { 0, FLG_RE_TLSIE, 4 },
	[R_LARCH_TLS_IE64_PC_LO20] = { 0, FLG_RE_TLSIE, 4 },
	[R_LARCH_TLS_IE64_PC_HI12] = { 0, FLG_RE_TLSIE, 4 },
	[R_LARCH_TLS_IE_HI20] = { 0, FLG_RE_TLSIE, 4 },
	[R_LARCH_TLS_IE_LO12] = { 0, FLG_RE_TLSIE, 4 },
	[R_LARCH_TLS_IE64_LO20] = { 0, FLG_RE_TLSIE, 4 },
	[R_LARCH_TLS_IE64_HI12] = { 0, FLG_RE_TLSIE, 4 },
	[R_LARCH_TLS_LD_PC_HI20] = { 0, FLG_RE_TLSLD, 4 },
	[R_LARCH_TLS_LD_HI20] = { 0, FLG_RE_TLSLD, 4 },
	[R_LARCH_TLS_GD_PC_HI20] = { 0, FLG_RE_TLSGD, 4 },
	[R_LARCH_TLS_GD_HI20] = { 0, FLG_RE_TLSGD, 4 },
	[R_LARCH_32_PCREL] = { 0, LA_PC | FLG_RE_UNALIGN, 4 },
	[R_LARCH_PCREL20_S2] = { 0, LA_PC, 4 },
	[R_LARCH_64_PCREL] = { 0, LA_PC | FLG_RE_UNALIGN, 8 },
	[R_LARCH_CALL36] = { 0, FLG_RE_PCREL | FLG_RE_PLTREL, 8 },
	[R_LARCH_TLS_LE_HI20_R] = { 0, FLG_RE_TLSLE, 4 },
	[R_LARCH_TLS_LE_ADD_R] = { 0, FLG_RE_TLSLE, 4 },
	[R_LARCH_TLS_LE_LO12_R] = { 0, FLG_RE_TLSLE, 4 },
};

static Word
init_rel(Rel_desc *rel, Word *typedata, void *data)
{
	const Rela *rela = data;

	rel->rel_rtype = ELF64_R_TYPE(rela->r_info);
	rel->rel_roffset = rela->r_offset;
	rel->rel_raddend = rela->r_addend;
	rel->rel_flags |= FLG_REL_RELA;
	*typedata = 0;
	return (ELF64_R_SYM(rela->r_info));
}

static void
mach_eflags(Ehdr *ehdr, Ofl_desc *ofl)
{
	Word established = ofl->ofl_dehdr->e_flags;
	Word flags = ehdr->e_flags;

	if ((flags != (EF_LARCH_OBJABI_V1 | EF_LARCH_ABI_DOUBLE_FLOAT) &&
	    (flags != (EF_LARCH_OBJABI_V1 | EF_LARCH_ABI_SOFT_FLOAT) ||
	    (ofl->ofl_flags & FLG_OF_DYNAMIC))) ||
	    (established != 0 && established != flags)) {
		ld_eprintf(ofl, ERR_FATAL, MSG_INTL(MSG_LARCH_EFLAGS), flags,
		    established);
		return;
	}
	ofl->ofl_dehdr->e_flags = flags;
}

static Gotref
got_ref(Rel_desc *rel)
{
	if (rel->rel_flags & FLG_REL_DTLS)
		return (GOT_REF_TLSGD);
	return ((rel->rel_flags & FLG_REL_STLS) ? GOT_REF_TLSIE :
	    GOT_REF_GENERIC);
}

static Gotndx *
find_got_ndx(Alist *list, Gotref ref, Ofl_desc *ofl, Rel_desc *rel)
{
	Aliste index;
	Gotndx *entry;

	for (ALIST_TRAVERSE(list, index, entry)) {
		if (entry->gn_gotref == ref &&
		    entry->gn_addend == (Xword)rel->rel_raddend)
			return (entry);
	}
	return (NULL);
}

static Xword
calc_got_offset(Rel_desc *rel, Ofl_desc *ofl)
{
	Gotndx *entry = find_got_ndx(rel->rel_sym->sd_GOTndxs, got_ref(rel),
	    ofl, rel);
	Xword slot;

	assert(entry != NULL);
	slot = entry->gn_gotndx;
	if ((rel->rel_flags & FLG_REL_DTLS) &&
	    rel->rel_rtype == R_LARCH_TLS_DTPREL64)
		slot++;
	return (ofl->ofl_osgot->os_shdr->sh_addr +
	    slot * LA_GOT_ENTSIZE);
}

static uintptr_t
assign_got_ndx(Alist **list, Gotndx *existing, Gotref ref, Ofl_desc *ofl,
    Rel_desc *rel, Sym_desc *sdp)
{
	Gotndx entry = {
		.gn_addend = rel->rel_raddend,
		.gn_gotref = ref,
		.gn_gotndx = ofl->ofl_gotcnt,
	};

	if (existing != NULL)
		return (1);
	if (alist_append(list, &entry, sizeof (entry), AL_CNT_SDP_GOT) == NULL)
		return (S_ERROR);
	ofl->ofl_gotcnt += ref == GOT_REF_TLSGD ? 2 : 1;
	return (1);
}

static void
assign_plt_ndx(Sym_desc *sym, Ofl_desc *ofl)
{
	sym->sd_aux->sa_PLTndx = ++ofl->ofl_pltcnt;
	ofl->ofl_flags |= FLG_OF_BLDGOT;
}

static Xword
calc_plt_addr(Sym_desc *sym, Ofl_desc *ofl)
{
	return (ofl->ofl_osplt->os_shdr->sh_addr + LA_PLT_RESERVSZ +
	    (Xword)(sym->sd_aux->sa_PLTndx - 1) * LA_PLT_ENTSIZE);
}

static void
mach_make_dynamic(Ofl_desc *ofl, size_t *count)
{
	if (ofl->ofl_pltcnt != 0)
		(*count)++;
}

static void
mach_update_odynamic(Ofl_desc *ofl, Dyn **dyn)
{
	if (ofl->ofl_pltcnt != 0) {
		(*dyn)->d_tag = DT_PLTGOT;
		(*dyn)->d_un.d_ptr = ofl->ofl_osgotplt->os_shdr->sh_addr;
		(*dyn)++;
	}
}

static uintptr_t
write_plt(Ofl_desc *ofl, Os_desc *section, Xword pc, Xword got, int reserved)
{
	Xword offset = pc - section->os_shdr->sh_addr;

	if (OFL_DO_RELOC(ofl) && !loongarch64_plt_write(
	    (uchar_t *)section->os_outdata->d_buf + offset, pc, got, reserved)) {
		ld_eprintf(ofl, ERR_FATAL, MSG_INTL(MSG_LARCH_PLTRANGE));
		return (S_ERROR);
	}
	return (1);
}

static uintptr_t
fillin_gotplt(Ofl_desc *ofl)
{
	Sym_desc *dynamic = ld_sym_find(MSG_ORIG(MSG_SYM_DYNAMIC_U), SYM_NOHASH,
	    NULL, ofl);
	Os_desc *plt = ofl->ofl_osplt;
	Os_desc *gotplt = ofl->ofl_osgotplt;

	if (dynamic != NULL && ofl->ofl_osgot != NULL) {
		Xword *slots = ofl->ofl_osgot->os_outdata->d_buf;
		slots[LA_GOT_DYNAMIC] = LE_64(dynamic->sd_sym->st_value);
	}
	if (dynamic != NULL && gotplt != NULL) {
		Xword *slots = gotplt->os_outdata->d_buf;
		slots[LA_GOT_DYNAMIC] = LE_64(dynamic->sd_sym->st_value);
	}
	if (plt == NULL)
		return (1);
	return (write_plt(ofl, plt, plt->os_shdr->sh_addr,
	    gotplt->os_shdr->sh_addr, 1));
}

static uintptr_t
reloc_error(Ofl_desc *ofl, Rel_desc *rel)
{
	Is_desc *input = rel->rel_isdesc;

	ld_eprintf(ofl, ERR_FATAL, MSG_INTL(MSG_REL_LARCH),
	    input->is_file->ifl_name, input->is_name, EC_XWORD(rel->rel_roffset),
	    rel->rel_rtype, ld_reloc_sym_name(rel));
	return (S_ERROR);
}

static int
discarded(Rel_desc *rel)
{
	return (rel->rel_isdesc != NULL &&
	    (rel->rel_isdesc->is_flags & FLG_IS_DISCARD) &&
	    (rel->rel_flags & (FLG_REL_GOT | FLG_REL_BSS | FLG_REL_PLT |
	    FLG_REL_NOINFO)) == 0);
}

static Xword
symbol_value(Ofl_desc *ofl, Rel_desc *rel)
{
	Sym_desc *sym = rel->rel_sym;
	Is_desc *section = sym->sd_isc;
	Xword value;

	if (ELF_ST_TYPE(sym->sd_sym->st_info) != STT_SECTION || section == NULL)
		return (sym->sd_sym->st_value);
	value = _elf_getxoff(section->is_indata);
	if ((ofl->ofl_flags & FLG_OF_RELOBJ) == 0 &&
	    (section->is_shdr->sh_flags & SHF_ALLOC)) {
		value += section->is_osdesc->os_shdr->sh_addr;
		if (section->is_shdr->sh_flags & SHF_TLS)
			value -= ofl->ofl_tlsphdr->p_vaddr;
	}
	return (value);
}

static Boolean
outrel_uses_symbol(Word type, Word flags)
{
	return (type != R_LARCH_RELATIVE &&
	    !((type == R_LARCH_TLS_TPREL64 || type == R_LARCH_TLS_DTPMOD64) &&
	    (flags & FLG_REL_ADVAL)));
}

static uintptr_t
perform_outreloc(Rel_desc *rel, Ofl_desc *ofl, Boolean *remain_seen)
{
	Sym_desc *sym = rel->rel_sym;
	Word type = rel->rel_rtype;
	Word flags = rel->rel_flags;
	Os_desc *section = RELAUX_GET_OSDESC(rel);
	Os_desc *relsec;
	Xword offset;
	Xword index = sym->sd_symndx;
	Sxword addend = rel->rel_raddend;
	Boolean section_sym = ELF_ST_TYPE(sym->sd_sym->st_info) == STT_SECTION;
	Rela rela;

	if (discarded(rel))
		return (1);

	if (flags & FLG_REL_GOT) {
		section = ofl->ofl_osgot;
		offset = calc_got_offset(rel, ofl);
	} else if (flags & FLG_REL_PLT) {
		Os_desc *gotplt = ofl->ofl_osgotplt;
		Xword got_offset = (Xword)(sym->sd_aux->sa_PLTndx - 1 +
		    LA_GOT_RESERVED) * LA_GOT_ENTSIZE;
		Xword *slots = gotplt->os_outdata->d_buf;

		section = ofl->ofl_osplt;
		offset = gotplt->os_shdr->sh_addr + got_offset;
		addend = 0;
		if (write_plt(ofl, section, calc_plt_addr(sym, ofl), offset, 0) ==
		    S_ERROR)
			return (S_ERROR);
		slots[got_offset / LA_GOT_ENTSIZE] = LE_64(section->os_shdr->sh_addr);
	} else if (flags & FLG_REL_BSS) {
		section = ofl->ofl_isbss->is_osdesc;
		offset = sym->sd_sym->st_value;
		addend = 0;
	} else {
		offset = rel->rel_roffset + _elf_getxoff(rel->rel_isdesc->is_indata);
		if ((ofl->ofl_flags & FLG_OF_RELOBJ) == 0)
			offset += rel->rel_isdesc->is_osdesc->os_shdr->sh_addr;
	}

	if (!outrel_uses_symbol(type, flags)) {
		index = STN_UNDEF;
	} else if (section_sym || (flags & FLG_REL_SCNNDX)) {
		index = sym->sd_isc != NULL && sym->sd_isc->is_osdesc != NULL ?
		    sym->sd_isc->is_osdesc->os_identndx : sym->sd_shndx;
	}
	if (section_sym || (flags & FLG_REL_ADVAL))
		addend += symbol_value(ofl, rel);
	if (type == R_LARCH_TLS_DTPMOD64)
		addend = 0;
	if (index == STN_UNDEF && outrel_uses_symbol(type, flags))
		return (reloc_error(ofl, rel));

	relsec = section != NULL && section->os_relosdesc != NULL ?
	    section->os_relosdesc : ofl->ofl_osrel;
	if (relsec == NULL || relsec->os_szoutrels > relsec->os_shdr->sh_size ||
	    sizeof (rela) > relsec->os_shdr->sh_size - relsec->os_szoutrels)
		return (reloc_error(ofl, rel));
	if ((ofl->ofl_flags & FLG_OF_RELOBJ) != 0 && section_sym &&
	    (flags & FLG_REL_ADVAL) != 0)
		addend -= sym->sd_sym->st_value;
	rela = (Rela){ offset, ELF64_R_INFO(index, type), addend };
	(void) memcpy((uchar_t *)relsec->os_outdata->d_buf + relsec->os_szoutrels,
	    &rela, sizeof (rela));
	relsec->os_szoutrels += sizeof (rela);
	DBG_CALL(Dbg_reloc_out(ofl, ELF_DBG_LD, SHT_RELA, &rela, relsec->os_name,
	    ld_reloc_sym_name(rel)));
	ld_reloc_remain_entry(rel, (flags & FLG_REL_PLT) ? ofl->ofl_osgotplt :
	    section, ofl, remain_seen);
	return (1);
}

static uintptr_t
add_outrel(Word flags, Rel_desc *rel, Ofl_desc *ofl)
{
	Sym_desc *sym = rel->rel_sym;
	Word type = rel->rel_rtype;
	Rel_desc *cached;

	if (OFL_IS_STATIC_EXEC(ofl))
		return (1);
	if ((ofl->ofl_flags & FLG_OF_RELOBJ) == 0 &&
	    ((loongarch_relocs[type].re_fsize == 0 && type != R_LARCH_COPY) ||
	    type > R_LARCH_TLS_TPREL64))
		return (reloc_error(ofl, rel));
	if (type != R_LARCH_RELATIVE && (flags & FLG_REL_ADVAL) == 0 &&
	    sym->sd_sym->st_shndx == SHN_UNDEF && ld_sym_reducable(ofl, sym))
		return (1);
	if (outrel_uses_symbol(type, flags) &&
	    ((flags & FLG_REL_SCNNDX) ||
	    ELF_ST_TYPE(sym->sd_sym->st_info) == STT_SECTION)) {
		if ((sym->sd_flags & FLG_SY_SPECSEC) &&
		    sym->sd_sym->st_shndx == SHN_COMMON) {
			ofl->ofl_flags1 |= ELF_ST_TYPE(sym->sd_sym->st_info) == STT_TLS ?
			    FLG_OF1_TLSOREL : FLG_OF1_BSSOREL;
		} else if (sym->sd_isc != NULL && sym->sd_isc->is_osdesc != NULL &&
		    (sym->sd_isc->is_osdesc->os_flags & FLG_OS_OUTREL) == 0) {
			ofl->ofl_dynshdrcnt++;
			sym->sd_isc->is_osdesc->os_flags |= FLG_OS_OUTREL;
		}
	}
	if ((cached = ld_reloc_enter(ofl, &ofl->ofl_outrels, rel, flags)) == NULL)
		return (S_ERROR);
	if (flags & FLG_REL_GOT)
		ofl->ofl_relocgotsz += sizeof (Rela);
	else if (flags & FLG_REL_PLT)
		ofl->ofl_relocpltsz += sizeof (Rela);
	else if (flags & FLG_REL_BSS)
		ofl->ofl_relocbsssz += sizeof (Rela);
	else if (flags & FLG_REL_NOINFO)
		ofl->ofl_relocrelsz += sizeof (Rela);
	else
		RELAUX_GET_OSDESC(cached)->os_szoutrels += sizeof (Rela);
	if (type == R_LARCH_RELATIVE)
		ofl->ofl_relocrelcnt++;
	if ((flags & FLG_REL_PLT) == 0)
		ofl->ofl_reloccnt++;
	if (flags & FLG_REL_GOT)
		ofl->ofl_flags |= FLG_OF_BLDGOT;
	DBG_CALL(Dbg_reloc_ors_entry(ofl->ofl_lml, ELF_DBG_LD, SHT_RELA,
	    EM_LOONGARCH, cached));
	return (1);
}

static uintptr_t
reloc_local(Rel_desc *rel, Ofl_desc *ofl)
{
	Word type = rel->rel_rtype;
	Sym_desc *sym = rel->rel_sym;
	uintptr_t result;

	if (type == R_LARCH_ADD32 || type == R_LARCH_SUB32 ||
	    type == R_LARCH_ADD64 || type == R_LARCH_SUB64) {
		if (sym->sd_ref != REF_REL_NEED || sym->sd_sym->st_shndx ==
		    SHN_UNDEF)
			return (reloc_error(ofl, rel));
		return (ld_add_actrel(0, rel, ofl));
	}

	if ((ofl->ofl_flags & FLG_OF_SHAROBJ) && (rel->rel_flags & FLG_REL_LOAD) &&
	    !(loongarch_relocs[type].re_flags & FLG_RE_PCREL) &&
	    (sym->sd_sym->st_shndx != SHN_ABS ||
	    (sym->sd_flags & FLG_SY_SPECSEC) == 0 ||
	    (sym->sd_aux != NULL && sym->sd_aux->sa_symspec)) &&
	    rel->rel_isdesc->is_shdr->sh_type != SHT_SUNW_dof) {
		if (type != R_LARCH_64)
			return (reloc_error(ofl, rel));
		rel->rel_rtype = R_LARCH_RELATIVE;
		result = add_outrel(FLG_REL_ADVAL, rel, ofl);
		rel->rel_rtype = type;
		return (result);
	}
	return (ld_add_actrel(0, rel, ofl));
}

static uintptr_t
reloc_tls_dynamic(Boolean local, Rel_desc *rel, Ofl_desc *ofl)
{
	Sym_desc *sym = rel->rel_sym;
	Word type = rel->rel_rtype;
	Word flags = FLG_REL_GOT | FLG_REL_DTLS;
	uintptr_t result;

	if (find_got_ndx(sym->sd_GOTndxs, GOT_REF_TLSGD, ofl, rel) == NULL) {
		if (assign_got_ndx(&sym->sd_GOTndxs, NULL, GOT_REF_TLSGD, ofl,
		    rel, sym) == S_ERROR)
			return (S_ERROR);
		rel->rel_rtype = R_LARCH_TLS_DTPMOD64;
		result = add_outrel(flags | (local ? FLG_REL_ADVAL : 0), rel, ofl);
		if (result != S_ERROR) {
			rel->rel_rtype = R_LARCH_TLS_DTPREL64;
			result = local ? ld_add_actrel(flags, rel, ofl) :
			    add_outrel(flags, rel, ofl);
		}
		rel->rel_rtype = type;
		if (result == S_ERROR)
			return (S_ERROR);
	}
	return (ld_add_actrel(FLG_REL_DTLS, rel, ofl));
}

static uintptr_t
reloc_tls(Boolean local, Rel_desc *rel, Ofl_desc *ofl)
{
	Word type = rel->rel_rtype;
	Sym_desc *sym = rel->rel_sym;
	Boolean executable = (ofl->ofl_flags & FLG_OF_EXEC) != 0;

	if (loongarch_relocs[type].re_flags & FLG_RE_TLSLE)
		return (local && executable ? ld_add_actrel(0, rel, ofl) :
		    reloc_error(ofl, rel));
	if (!(loongarch_relocs[type].re_flags & FLG_RE_TLSIE))
		return (reloc_tls_dynamic(local, rel, ofl));
	ofl->ofl_dtflags |= DF_STATIC_TLS;
	if (find_got_ndx(sym->sd_GOTndxs, GOT_REF_TLSIE, ofl, rel) == NULL) {
		Word flags = FLG_REL_GOT | FLG_REL_STLS;
		uintptr_t result;

		if (assign_got_ndx(&sym->sd_GOTndxs, NULL, GOT_REF_TLSIE, ofl,
		    rel, sym) == S_ERROR)
			return (S_ERROR);
		rel->rel_rtype = R_LARCH_TLS_TPREL64;
		if (local && executable)
			result = ld_add_actrel(flags, rel, ofl);
		else
			result = add_outrel(flags | (local ? FLG_REL_ADVAL : 0),
			    rel, ofl);
		rel->rel_rtype = type;
		if (result == S_ERROR)
			return (S_ERROR);
	}
	return (ld_add_actrel(FLG_REL_STLS, rel, ofl));
}

static Word
machine_reloc(Word type)
{
	if (type >= R_LARCH_GOT_PC_HI20 && type <= R_LARCH_GOT64_PC_HI12)
		return (R_LARCH_PCALA_HI20 + type - R_LARCH_GOT_PC_HI20);
	if (type >= R_LARCH_GOT_HI20 && type <= R_LARCH_GOT64_HI12)
		return (R_LARCH_ABS_HI20 + type - R_LARCH_GOT_HI20);
	if (type >= R_LARCH_TLS_LE_HI20 && type <= R_LARCH_TLS_LE64_HI12)
		return (R_LARCH_ABS_HI20 + type - R_LARCH_TLS_LE_HI20);
	if (type >= R_LARCH_TLS_IE_PC_HI20 && type <= R_LARCH_TLS_IE64_PC_HI12)
		return (R_LARCH_PCALA_HI20 + type - R_LARCH_TLS_IE_PC_HI20);
	if (type >= R_LARCH_TLS_IE_HI20 && type <= R_LARCH_TLS_IE64_HI12)
		return (R_LARCH_ABS_HI20 + type - R_LARCH_TLS_IE_HI20);
	if (type == R_LARCH_TLS_GD_PC_HI20 || type == R_LARCH_TLS_LD_PC_HI20)
		return (R_LARCH_PCALA_HI20);
	if (type == R_LARCH_TLS_GD_HI20 || type == R_LARCH_TLS_LD_HI20)
		return (R_LARCH_ABS_HI20);
	return (type);
}

static uintptr_t
do_activerelocs(Ofl_desc *ofl)
{
	Rel_cachebuf *cache;
	Rel_desc *rel;
	Rel_desc *pending = NULL;
	Aliste index;

	if (!OFL_DO_RELOC(ofl))
		return (1);
	REL_CACHE_TRAVERSE(&ofl->ofl_actrels, index, cache, rel) {
		Is_desc *input = rel->rel_isdesc;
		Os_desc *output = RELAUX_GET_OSDESC(rel);
		Xword value, displacement, base;
		Word type = machine_reloc(rel->rel_rtype);
		Rela rela;
		uchar_t *data;

		if (discarded(rel) || type == R_LARCH_TLS_LE_ADD_R)
			continue;
		if (RELAUX_GET_MOVE(rel) != NULL)
			ld_adj_movereloc(ofl, rel);
		if (pending != NULL) {
			Word complement = pending->rel_rtype == R_LARCH_ADD32 ?
			    R_LARCH_SUB32 : R_LARCH_SUB64;
			Sym_desc *positive = pending->rel_sym;
			Sym_desc *negative = rel->rel_sym;
			Boolean positive_abs = positive->sd_sym->st_shndx == SHN_ABS;
			Boolean negative_abs = negative->sd_sym->st_shndx == SHN_ABS;

			if (type != complement || pending->rel_isdesc != input ||
			    pending->rel_roffset != rel->rel_roffset ||
			    positive_abs != negative_abs || (!positive_abs &&
			    (positive->sd_isc == NULL || negative->sd_isc == NULL ||
			    !(positive->sd_isc->is_shdr->sh_flags & SHF_ALLOC) ||
			    !(negative->sd_isc->is_shdr->sh_flags & SHF_ALLOC))))
				return (reloc_error(ofl, pending));
			pending = NULL;
		} else if ((ofl->ofl_flags & FLG_OF_SHAROBJ) &&
		    (rel->rel_flags & FLG_REL_LOAD)) {
			if (type == R_LARCH_ADD32 || type == R_LARCH_ADD64)
				pending = rel;
			else if (type == R_LARCH_SUB32 || type == R_LARCH_SUB64)
				return (reloc_error(ofl, rel));
		}
		value = symbol_value(ofl, rel);
		if (rel->rel_flags & FLG_REL_GOT) {
			Xword addr = calc_got_offset(rel, ofl);
			Os_desc *got = ofl->ofl_osgot;
			Xword *slots = got->os_outdata->d_buf;

			value = (rel->rel_flags & FLG_REL_GOTCL) ? 0 :
			    value + rel->rel_raddend;
			slots[(addr - got->os_shdr->sh_addr) / LA_GOT_ENTSIZE] = LE_64(value);
			continue;
		}
		if (type == R_LARCH_TLS_DTPREL64 &&
		    (rel->rel_flags & FLG_REL_LOAD) == 0)
			type = R_LARCH_64;
		rela = (Rela){ rel->rel_roffset, ELF64_R_INFO(0, type), rel->rel_raddend };
		if ((rel->rel_flags & FLG_REL_PLT) != 0)
			value = calc_plt_addr(rel->rel_sym, ofl);
		if ((rel->rel_flags & FLG_REL_DTLS) ||
		    (loongarch_relocs[rel->rel_rtype].re_flags &
		    (FLG_RE_GOTADD | FLG_RE_TLSIE)) != 0) {
			value = calc_got_offset(rel, ofl);
			rela.r_addend = 0;
			if ((ofl->ofl_flags & FLG_OF_SHAROBJ) &&
			    type >= R_LARCH_ABS_HI20 && type <= R_LARCH_ABS64_HI12)
				return (reloc_error(ofl, rel));
		}
		if (type == R_LARCH_TLS_LE_HI20_R) {
			value += 0x800;
			rela.r_info = ELF64_R_INFO(0, R_LARCH_ABS_HI20);
		} else if (type == R_LARCH_TLS_LE_LO12_R) {
			rela.r_info = ELF64_R_INFO(0, R_LARCH_ABS_LO12);
		}
		if (input->is_indata->d_buf == NULL || output == NULL ||
		    output->os_outdata->d_buf == NULL)
			return (reloc_error(ofl, rel));
		displacement = _elf_getxoff(input->is_indata);
		base = displacement;
		if ((ofl->ofl_flags & FLG_OF_RELOBJ) == 0)
			base += output->os_shdr->sh_addr;
		data = (uchar_t *)output->os_outdata->d_buf + displacement;
		if (la_elf_relocate(data, input->is_indata->d_size, base, &rela,
		    value) != 0)
			return (reloc_error(ofl, rel));
	}
	if (pending != NULL)
		return (reloc_error(ofl, pending));
	return (1);
}

const Target *
ld_targ_init_loongarch64(void)
{
	static const uchar_t nullfunc[] = { 0x20, 0, 0, 0x4c };
	static const Target target = {
		.t_m = {
			.m_mach = EM_LOONGARCH,
			.m_machplus = EM_LOONGARCH,
			.m_class = ELFCLASS64,
			.m_data = ELFDATA2LSB,
			.m_segm_align = 0x1000,
			.m_segm_origin = 0x400000,
			.m_segm_aorigin = 0x10000,
			.m_dataseg_perm = PF_R | PF_W,
			.m_stack_perm = PF_R | PF_W,
			.m_word_align = 8,
			.m_def_interp = MSG_ORIG(MSG_PTH_RTLD_LOONGARCH64),
			.m_needs_gotplt = TRUE,
			.m_r_arrayaddr = R_LARCH_64,
			.m_r_copy = R_LARCH_COPY,
			.m_r_glob_dat = R_LARCH_64,
			.m_r_jmp_slot = R_LARCH_JUMP_SLOT,
			.m_r_num = R_LARCH_NUM,
			.m_r_none = R_LARCH_NONE,
			.m_r_relative = R_LARCH_RELATIVE,
			.m_r_register = 0xffffffff,
			.m_rel_dt_count = DT_RELACOUNT,
			.m_rel_dt_ent = DT_RELAENT,
			.m_rel_dt_size = DT_RELASZ,
			.m_rel_dt_type = DT_RELA,
			.m_rel_sht_type = SHT_RELA,
			.m_got_entsize = LA_GOT_ENTSIZE,
			.m_got_xnumber = 1,
			.m_plt_align = LA_PLT_ENTSIZE,
			.m_plt_entsize = LA_PLT_ENTSIZE,
			.m_plt_reservsz = LA_PLT_RESERVSZ,
			.m_plt_shf_flags = SHF_ALLOC | SHF_EXECINSTR,
			.m_sht_unwind = SHT_PROGBITS,
			.m_dt_register = 0xffffffff,
		},
		.t_id = {
			.id_null = 0x00,
			.id_user = 0x01,
			.id_interp = 0x02,
			.id_cap = 0x03,
			.id_capinfo = 0x04,
			.id_capchain = 0x05,
			.id_dynamic = 0x06,
			.id_unwindhdr = 0x07,
			.id_unwind = 0x08,
			.id_syminfo = 0x09,
			.id_hash = 0x0a,
			.id_ldynsym = 0x0b,
			.id_dynsym = 0x0c,
			.id_dynstr = 0x0d,
			.id_version = 0x0e,
			.id_dynsort = 0x0f,
			.id_rel = 0x10,
			.id_plt = 0x11,
			.id_array = 0x12,
			.id_text = 0x13,
			.id_data = 0x20,
			.id_got = 0x03,
			.id_unknown = 0xfb,
			.id_gotdata = 0xfb,
			.id_lbss = 0xfb,
			.id_tls = 0xfc,
			.id_tlsbss = 0xfd,
			.id_bss = 0xfe,
			.id_symtab_ndx = 0x02,
			.id_symtab = 0x03,
			.id_strtab = 0x04,
			.id_dynsym_ndx = 0x05,
			.id_note = 0x06,
		},
		.t_nf = { nullfunc, sizeof (nullfunc) },
		.t_mr = {
			.mr_reloc_table = loongarch_relocs,
			.mr_init_rel = init_rel,
			.mr_mach_eflags = mach_eflags,
			.mr_mach_make_dynamic = mach_make_dynamic,
			.mr_mach_update_odynamic = mach_update_odynamic,
			.mr_calc_plt_addr = calc_plt_addr,
			.mr_perform_outreloc = perform_outreloc,
			.mr_do_activerelocs = do_activerelocs,
			.mr_add_outrel = add_outrel,
			.mr_reloc_local = reloc_local,
			.mr_reloc_TLS = reloc_tls,
			.mr_find_got_ndx = find_got_ndx,
			.mr_calc_got_offset = calc_got_offset,
			.mr_assign_got_ndx = assign_got_ndx,
			.mr_assign_plt_ndx = assign_plt_ndx,
			.mr_fillin_gotplt = fillin_gotplt,
		},
	};

	return (&target);
}
