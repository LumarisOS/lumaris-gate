#include <sys/types.h>
#include <sys/elf.h>
#include <sys/elf_loongarch.h>
#include <sys/byteorder.h>

#ifdef _KERNEL
#include <sys/kobj.h>
#include <sys/la_reloc.h>
#include <sys/param.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>
#else
#include <strings.h>
#endif

#define	IMM12_MASK	0x003ffc00U
#define	IMM16_MASK	0x03fffc00U
#define	IMM20_MASK	0x01ffffe0U
#define	JIRL_OPCODE	0x4c000000U
#define	PCADDU18I_OPCODE	0x1e000000U

static boolean_t
fits_signed(uint64_t value, uint_t bits)
{
	uint64_t limit = 1ULL << (bits - 1);

	return (value + limit < 2 * limit);
}

static void
set_insn_bits(uint32_t *insn, uint32_t mask, uint32_t value)
{
	*insn = (*insn & ~mask) | (value & mask);
}

static uint64_t
pcala_offset(uint64_t target, uint64_t pc)
{
	return (((target + 0x800) & ~0xfffULL) - (pc & ~0xfffULL));
}

int
la_elf_relocate(void *section, size_t size, uint64_t va,
    const Elf64_Rela *rela, uint64_t symval)
{
	const uint_t type = ELF64_R_TYPE(rela->r_info);
	const uint64_t offset = rela->r_offset;
	const uint64_t pc = va + offset;
	const uint64_t target = symval + (uint64_t)rela->r_addend;
	uint64_t delta = target - pc;
	uint8_t *field;
	uint32_t insn, next, mask, bits, split;
	size_t width;

	if (type == R_LARCH_NONE)
		return (0);
	width = type == R_LARCH_64 || type == R_LARCH_64_PCREL ||
	    type == R_LARCH_ADD64 || type == R_LARCH_SUB64 ||
	    type == R_LARCH_CALL36 ? 8 : 4;
	if (offset > size || width > size - offset || pc < va)
		return (-1);
	field = (uint8_t *)section + offset;
	switch (type) {
	case R_LARCH_ADD64:
	case R_LARCH_SUB64: {
		uint64_t value;

		bcopy(field, &value, sizeof (value));
		value = LE_64(value);
		value = LE_64(type == R_LARCH_ADD64 ? value + target :
		    value - target);
		bcopy(&value, field, sizeof (value));
		return (0);
	}
	case R_LARCH_ADD32:
	case R_LARCH_SUB32:
		bcopy(field, &bits, sizeof (bits));
		bits = LE_32(bits);
		bits = type == R_LARCH_ADD32 ? bits + (uint32_t)target :
		    bits - (uint32_t)target;
		bits = LE_32(bits);
		bcopy(&bits, field, sizeof (bits));
		return (0);
	case R_LARCH_64:
	case R_LARCH_64_PCREL: {
		uint64_t value = type == R_LARCH_64 ? target : delta;

		value = LE_64(value);
		bcopy(&value, field, sizeof (value));
		return (0);
	}
	case R_LARCH_32:
	case R_LARCH_32_PCREL:
		if (type == R_LARCH_32_PCREL && !fits_signed(delta, 32))
			return (-1);
		bits = type == R_LARCH_32 ? target : delta;
		bits = LE_32(bits);
		bcopy(&bits, field, sizeof (bits));
		return (0);
	}

	if ((pc & 3) != 0)
		return (-1);
	bcopy(field, &insn, sizeof (insn));
	insn = LE_32(insn);
	switch (type) {
	case R_LARCH_B16:
	case R_LARCH_B21:
	case R_LARCH_B26:
		split = type == R_LARCH_B26 ? 10 : type == R_LARCH_B21 ? 5 : 0;
		if ((delta & 3) != 0 || !fits_signed(delta, 18 + split))
			return (-1);
		mask = (1U << split) - 1;
		bits = ((delta >> 2) << 10) | ((delta >> 18) & mask);
		mask |= IMM16_MASK;
		break;
	case R_LARCH_PCREL20_S2:
		if ((delta & 3) != 0 || !fits_signed(delta, 22))
			return (-1);
		mask = IMM20_MASK;
		bits = (delta >> 2) << 5;
		break;
	case R_LARCH_CALL36:
		bcopy(field + sizeof (insn), &next, sizeof (next));
		next = LE_32(next);
		if ((insn & 0xfe000000U) != PCADDU18I_OPCODE ||
		    (next & 0xfc000000U) != JIRL_OPCODE ||
		    (insn & 31) != ((next >> 5) & 31) || (delta & 3) != 0 ||
		    !fits_signed(delta, 38) || !fits_signed(delta + 0x20000, 38))
			return (-1);
		set_insn_bits(&next, IMM16_MASK, (delta >> 2) << 10);
		next = LE_32(next);
		bcopy(&next, field + sizeof (insn), sizeof (next));
		mask = IMM20_MASK;
		bits = ((delta + 0x20000) >> 18) << 5;
		break;
	case R_LARCH_ABS_HI20:
		mask = IMM20_MASK;
		bits = (target >> 12) << 5;
		break;
	case R_LARCH_ABS64_LO20:
		mask = IMM20_MASK;
		bits = (target >> 32) << 5;
		break;
	case R_LARCH_ABS64_HI12:
		mask = IMM12_MASK;
		bits = (target >> 52) << 10;
		break;
	case R_LARCH_ABS_LO12:
	case R_LARCH_PCALA_LO12:
		mask = IMM12_MASK;
		bits = target << 10;
		if (type == R_LARCH_PCALA_LO12 &&
		    (insn & 0xfc000000U) == JIRL_OPCODE) {
			if ((target & 3) != 0)
				return (-1);
			mask = IMM16_MASK;
			bits = (uint32_t)((int32_t)((uint32_t)target << 20) >> 22)
			    << 10;
		}
		break;
	case R_LARCH_PCALA_HI20:
		delta = pcala_offset(target, pc);
		mask = IMM20_MASK;
		bits = (delta >> 12) << 5;
		break;
	case R_LARCH_PCALA64_LO20:
	case R_LARCH_PCALA64_HI12: {
		uint_t back = type == R_LARCH_PCALA64_LO20 ? 8 : 12;
		uint64_t carry = target & 0x800 ? 0x1000ULL - (1ULL << 32) : 0;

		if (offset < back)
			return (-1);
		delta = ((target + 0x80000000ULL + carry) & ~0xfffULL) -
		    ((pc - back) & ~0xfffULL);
		mask = type == R_LARCH_PCALA64_LO20 ? IMM20_MASK : IMM12_MASK;
		bits = type == R_LARCH_PCALA64_LO20 ? (delta >> 32) << 5 :
		    (delta >> 52) << 10;
		break;
	}
	default:
		return (-1);
	}
	set_insn_bits(&insn, mask, bits);
	insn = LE_32(insn);
	bcopy(&insn, field, sizeof (insn));
	return (0);
}

#ifdef _KERNEL
static boolean_t
pcala_long(const Rela *relas, size_t count)
{
	static const uint_t parts[] = { R_LARCH_PCALA_LO12,
	    R_LARCH_PCALA64_LO20, R_LARCH_PCALA64_HI12 };
	const uint_t symbol = ELF_R_SYM(relas->r_info);

	if (count < 4)
		return (B_FALSE);
	for (size_t part = 0; part < 3; part++) {
		const Rela *next = relas + part + 1;

		if (next->r_offset <= relas->r_offset ||
		    next->r_offset - relas->r_offset != (part + 1) * 4 ||
		    next->r_info != ELF_R_INFO(symbol, parts[part]) ||
		    next->r_addend != relas->r_addend)
			return (B_FALSE);
	}
	return (B_TRUE);
}

static int
relocate_section(const struct module *mp, const Shdr *section,
    const Rela *relas, size_t count)
{
	const Sym *symbols = (const Sym *)mp->symtbl;
	const uintptr_t va = section->sh_addr;

	for (size_t index = 0; index < count; index++) {
		const Rela *rela = &relas[index];
		const uint_t type = ELF_R_TYPE(rela->r_info);
		const uint_t symbol = ELF_R_SYM(rela->r_info);
		uintptr_t value;
		size_t parts = 1;
		const Sym *sym;

		if (type == R_LARCH_NONE)
			continue;
		if (symbol >= mp->nsyms || rela->r_offset >= section->sh_size)
			return (-1);
		sym = &symbols[symbol];
		if (sym->st_shndx == SHN_UNDEF) {
			if (symbol != STN_UNDEF &&
			    ELF_ST_BIND(sym->st_info) != STB_WEAK)
				return (-1);
			value = 0;
		} else {
			if (sym->st_shndx != SHN_ABS) {
				const Shdr *sections = (const Shdr *)mp->shdrs;
				const Shdr *def;

				if (sym->st_shndx >= mp->shnum)
					return (-1);
				def = &sections[sym->st_shndx];
				if (!(def->sh_flags & SHF_ALLOC) ||
				    sym->st_value < def->sh_addr ||
				    sym->st_value - def->sh_addr > def->sh_size)
					return (-1);
			}
			value = sym->st_value;
		}
		if (type == R_LARCH_PCALA_HI20) {
			if (pcala_long(rela, count - index))
				parts = 4;
			else if (!fits_signed(pcala_offset(value +
			    (uint64_t)rela->r_addend, va + rela->r_offset), 32))
				return (-1);
		} else if (type == R_LARCH_PCALA64_LO20 ||
		    type == R_LARCH_PCALA64_HI12) {
			return (-1);
		}
		if (parts == 4 && section->sh_size - rela->r_offset < 16)
			return (-1);
		for (size_t part = 0; part < parts; part++) {
			if (la_elf_relocate((void *)va, section->sh_size, va,
			    rela + part, value) != 0)
				return (-1);
		}
		index += parts - 1;
	}
	return (0);
}

static int
check_section_layout(const struct module *mp)
{
	const Shdr *sections = (const Shdr *)mp->shdrs;
	const uintptr_t text = (uintptr_t)mp->text;
	const uintptr_t data = (uintptr_t)mp->data;
	uintptr_t text_end = text, data_end = data;

	if (mp->text_size > UINTPTR_MAX - text ||
	    mp->data_size > UINTPTR_MAX - data ||
	    (mp->text_size != 0 && mp->data_size != 0 &&
	    text < data + mp->data_size && data < text + mp->text_size))
		return (-1);
	for (uint_t index = 1; index < mp->shnum; index++) {
		const Shdr *section = &sections[index];
		const boolean_t writable = (section->sh_flags & SHF_WRITE) != 0;
		const uintptr_t va = section->sh_addr;
		const uintptr_t limit = writable ? data + mp->data_size :
		    text + mp->text_size;
		uintptr_t *end = writable ? &data_end : &text_end;
		size_t width = section->sh_size;

		if (!(section->sh_flags & SHF_ALLOC))
			continue;
		if ((section->sh_type != SHT_PROGBITS &&
		    section->sh_type != SHT_NOBITS && section->sh_type != SHT_NOTE) ||
		    (section->sh_flags & SHF_TLS) != 0 ||
		    (writable && (section->sh_flags & SHF_EXECINSTR) != 0))
			return (-1);
		if (width == 0)
			continue;
		if (!writable) {
			if ((va & PAGEOFFSET) != 0 || width > SIZE_MAX - PAGEOFFSET)
				return (-1);
			width = P2ROUNDUP(width, PAGESIZE);
		}
		if (va == 0 || va < *end || va > limit || width > limit - va)
			return (-1);
		*end = va + width;
	}
	return (0);
}

int
la_kobj_relocate_sections(struct module *mp)
{
	const Shdr *sections = (const Shdr *)mp->shdrs;

	if (mp->hdr.e_type != ET_REL || mp->hdr.e_shentsize != sizeof (Shdr) ||
	    mp->shdrs == NULL || mp->symtbl == NULL || mp->symhdr == NULL ||
	    mp->symhdr->sh_entsize != sizeof (Sym) ||
	    mp->symhdr->sh_size % sizeof (Sym) != 0 ||
	    mp->nsyms != mp->symhdr->sh_size / sizeof (Sym) ||
	    mp->destination != NULL || check_section_layout(mp) != 0)
		return (-1);
	for (uint_t index = 1; index < mp->shnum; index++) {
		const Shdr *rela = &sections[index];
		const Shdr *target;

		if (rela->sh_type != SHT_RELA && rela->sh_type != SHT_REL)
			continue;
		if (rela->sh_info == SHN_UNDEF || rela->sh_info >= mp->shnum)
			return (-1);
		target = &sections[rela->sh_info];
		if (!(target->sh_flags & SHF_ALLOC) || rela->sh_size == 0)
			continue;
		if (rela->sh_type != SHT_RELA ||
		    rela->sh_link != mp->symtbl_section ||
		    rela->sh_entsize != sizeof (Rela) ||
		    rela->sh_size % sizeof (Rela) != 0 ||
		    rela->sh_addr == 0 || relocate_section(mp, target,
		    (const Rela *)rela->sh_addr, rela->sh_size / sizeof (Rela)) != 0)
			return (-1);
	}
	return (0);
}

void
kobj_sync_instruction_memory(caddr_t addr, size_t size)
{
	(void) addr;
	(void) size;
	__asm__ volatile ("dbar 0; ibar 0" ::: "memory");
}
#endif
