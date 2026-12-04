#include <sys/la_reloc.h>
#include <sys/link.h>

int
rtld_loongarch64_self_relocate(uintptr_t base, const Elf64_Dyn *dynamic)
{
	Elf64_Addr rela_offset = 0;
	Elf64_Xword rela_size = 0;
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
		case DT_REL:
		case DT_JMPREL:
			return (0);
		}
	}
	if (rela_size == 0)
		return (1);
	if (rela_offset == 0 || rela_entry != sizeof (Elf64_Rela) ||
	    rela_size % sizeof (Elf64_Rela) != 0)
		return (0);

	rela = (const Elf64_Rela *)(base + rela_offset);
	for (Elf64_Xword index = 0; index < rela_size / sizeof (*rela); index++) {
		if (ELF64_R_TYPE(rela[index].r_info) != R_LARCH_RELATIVE ||
		    ELF64_R_SYM(rela[index].r_info) != STN_UNDEF)
			return (0);
		*(Elf64_Addr *)(base + rela[index].r_offset) =
		    base + rela[index].r_addend;
	}
	return (1);
}
