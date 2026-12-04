#include <sys/elf.h>
#include <sys/la_cpu.h>
#include <sys/la_reloc.h>

int at_flags;

int
elfheadcheck(unsigned char data, Elf32_Half machine, Elf32_Word flags)
{
	return (data == ELFDATA2LSB && machine == EM_LOONGARCH &&
	    (flags == (EF_LARCH_OBJABI_V1 | EF_LARCH_ABI_SOFT_FLOAT) ||
	    (flags == (EF_LARCH_OBJABI_V1 | EF_LARCH_ABI_DOUBLE_FLOAT) &&
	    la_fpu_available())));
}
