#include <sys/bootconf.h>
#include <sys/kobj.h>
#include <sys/kobj_impl.h>
#include <sys/la_reloc.h>
#include <sys/mman.h>
#include <sys/param.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>
#include <vm/as.h>
#include <vm/hat.h>

int
elf_mach_ok(Ehdr *hdr)
{
	return (hdr->e_ident[EI_CLASS] == ELFCLASS64 &&
	    hdr->e_ident[EI_VERSION] == EV_CURRENT &&
	    hdr->e_version == EV_CURRENT &&
	    hdr->e_ehsize == sizeof (*hdr) &&
	    hdr->e_shentsize == sizeof (Shdr) &&
	    hdr->e_ident[EI_DATA] == ELFDATA2LSB &&
	    hdr->e_machine == EM_LOONGARCH &&
	    hdr->e_flags == (EF_LARCH_OBJABI_V1 | EF_LARCH_ABI_SOFT_FLOAT));
}

static boolean_t
in_segment(caddr_t addr, size_t width, uintptr_t base, size_t size)
{
	uintptr_t start = (uintptr_t)addr;

	return (width <= size && start >= base && start - base <= size - width);
}

int
kobj_addrcheck(void *arg, caddr_t addr)
{
	struct module *mp = arg;

	return (!(in_segment(addr, 1, (uintptr_t)mp->text, mp->text_size) ||
	    in_segment(addr, 1, (uintptr_t)mp->data, mp->data_size) ||
	    in_segment(addr, 1, mp->bss, mp->bss_size)));
}

int
get_progbits_size(struct module *mp, struct proginfo *text,
    struct proginfo *data, struct proginfo *unused)
{
	Shdr *sections = (Shdr *)mp->shdrs;

	(void) unused;
	for (uint_t index = 1; index < mp->shnum; index++) {
		Shdr *section = &sections[index];
		struct proginfo *segment;
		size_t offset;

		if (!(section->sh_flags & SHF_ALLOC))
			continue;
		if (section->sh_addr != 0 || section->sh_addralign > PAGESIZE ||
		    (section->sh_addralign != 0 &&
		    !ISP2(section->sh_addralign)) ||
		    (section->sh_type != SHT_PROGBITS &&
		    section->sh_type != SHT_NOBITS && section->sh_type != SHT_NOTE) ||
		    (section->sh_flags & SHF_TLS) != 0 ||
		    (section->sh_flags & (SHF_WRITE | SHF_EXECINSTR)) ==
		    (SHF_WRITE | SHF_EXECINSTR))
			return (-1);
		segment = section->sh_flags & SHF_WRITE ? data : text;
		if (segment == text && section->sh_size != 0)
			section->sh_addralign = PAGESIZE;
		if (section->sh_addralign > segment->align)
			segment->align = section->sh_addralign;
		offset = ALIGN(segment->size, section->sh_addralign);
		if (offset > INT_MAX - PAGESIZE ||
		    section->sh_size > INT_MAX - PAGESIZE - offset)
			return (-1);
		segment->size = offset + section->sh_size;
	}
	text->size = P2ROUNDUP((size_t)text->size, PAGESIZE);
	return (0);
}

int
do_relocate(struct module *mp, char *rela, int count, int entsize, Addr base)
{
	(void) mp;
	(void) rela;
	(void) entsize;
	(void) base;
	return (count == 0 ? 0 : -1);
}

int
la_kobj_relocate_module(struct module *mp)
{
	Shdr *sections = (Shdr *)mp->shdrs;

	if ((mp->flags & KOBJ_RELOCATED) != 0 ||
	    la_kobj_relocate_sections(mp) != 0)
		return (-1);
	for (uint_t index = 1; index < mp->shnum; index++) {
		const Shdr *section = &sections[index];

		if ((section->sh_flags & (SHF_ALLOC | SHF_WRITE)) != SHF_ALLOC ||
		    section->sh_size == 0)
			continue;
		hat_chgprot(kas.a_hat, (caddr_t)section->sh_addr,
		    P2ROUNDUP(section->sh_size, PAGESIZE), PROT_READ |
		    ((section->sh_flags & SHF_EXECINSTR) != 0 ? PROT_EXEC : 0));
	}
	kobj_sync_instruction_memory(mp->text, mp->text_size);
	mp->flags |= KOBJ_RELOCATED;
	return (0);
}

int
do_relocations(struct module *mp)
{
	Shdr *sections = (Shdr *)mp->shdrs;

	if (la_kobj_relocate_module(mp) != 0) {
		_kobj_printf(ops, "%s: invalid or unsupported LoongArch ELF\n",
		    mp->filename);
		return (-1);
	}
	for (uint_t index = 1; index < mp->shnum; index++) {
		Shdr *section = &sections[index];

		if ((section->sh_type == SHT_RELA || section->sh_type == SHT_REL) &&
		    section->sh_addr != 0) {
			kobj_free((void *)section->sh_addr, section->sh_size);
			section->sh_addr = 0;
		}
	}
	return (0);
}
