#include <sys/la_reloc.h>
#include <sys/link.h>

int
rtld_loongarch64_self_relocate(uintptr_t base, const Elf64_Dyn *dynamic)
{
	Elf64_Addr rela_offset = 0;
	Elf64_Addr plt_offset = 0;
	Elf64_Xword rela_size = 0;
	Elf64_Xword plt_size = 0;
	Elf64_Xword plt_type = 0;
	Elf64_Xword rela_entry = sizeof (Elf64_Rela);
	const Elf64_Rela *rela;

	if (base == 0)
		return (0);
	for (const Elf64_Dyn *entry = dynamic; entry->d_tag != DT_NULL; entry++) {
		switch (entry->d_tag) {
		case DT_RELA:
			rela_offset = entry->d_un.d_ptr;
			break;
		case DT_RELASZ:
			rela_size = entry->d_un.d_val;
			break;
		case DT_RELAENT:
			rela_entry = entry->d_un.d_val;
			break;
		case DT_JMPREL:
			plt_offset = entry->d_un.d_ptr;
			break;
		case DT_PLTRELSZ:
			plt_size = entry->d_un.d_val;
			break;
		case DT_PLTREL:
			plt_type = entry->d_un.d_val;
			break;
		case DT_REL:
			return (0);
		}
	}
	if (rela_entry != sizeof (Elf64_Rela) ||
	    rela_size % rela_entry != 0 || plt_size % rela_entry != 0 ||
	    (rela_size != 0 && rela_offset == 0) ||
	    (plt_size != 0 && (plt_offset == 0 || plt_type != DT_RELA)))
		return (0);

	if (rela_size != 0 && plt_size != 0) {
		if (plt_offset >= rela_offset && plt_offset - rela_offset <
		    rela_size) {
			Elf64_Xword delta = plt_offset - rela_offset;

			if (delta % rela_entry != 0 || plt_size > rela_size - delta)
				return (0);
		} else if (rela_offset >= plt_offset && rela_offset - plt_offset <
		    plt_size) {
			return (0);
		}
	}

	rela = (const Elf64_Rela *)(base + rela_offset);
	for (Elf64_Xword offset = 0; offset < rela_size; offset += rela_entry,
	    rela++) {
		Elf64_Addr addr = rela_offset + offset;

		if (addr >= plt_offset && addr - plt_offset < plt_size)
			continue;
		if (ELF64_R_TYPE(rela->r_info) != R_LARCH_RELATIVE ||
		    ELF64_R_SYM(rela->r_info) != STN_UNDEF)
			return (0);
		*(Elf64_Addr *)(base + rela->r_offset) = base + rela->r_addend;
	}

	rela = (const Elf64_Rela *)(base + plt_offset);
	for (Elf64_Xword offset = 0; offset < plt_size; offset += rela_entry,
	    rela++) {
		if (ELF64_R_TYPE(rela->r_info) != R_LARCH_JUMP_SLOT ||
		    ELF64_R_SYM(rela->r_info) == STN_UNDEF ||
		    rela->r_offset % sizeof (Elf64_Addr) != 0)
			return (0);
		*(Elf64_Addr *)(base + rela->r_offset) += base;
	}
	return (1);
}
