#ifndef _MACHDEP_LOONGARCH64_H
#define	_MACHDEP_LOONGARCH64_H

#include <sys/elf_loongarch.h>
#include <sys/machelf.h>

#define	M_MACH			EM_LOONGARCH
#define	M_MACH_32		EM_NONE
#define	M_MACH_64		EM_LOONGARCH
#define	M_CLASS			ELFCLASS64
#define	M_DATA			ELFDATA2LSB
#define	M_PTRUNC(value)		((value) & ~(syspagsz - 1))
#define	M_TLSSTATALIGN		16

#define	M_RELOC			Rela
#define	M_REL_SHT_TYPE		SHT_RELA
#define	M_R_NONE		R_LARCH_NONE
#define	M_R_COPY		R_LARCH_COPY
#define	M_R_JMP_SLOT		R_LARCH_JUMP_SLOT
#define	M_R_RELATIVE		R_LARCH_RELATIVE
#define	M_DT_REGISTER		0xffffffff

#define	LA_GOT_ENTSIZE		8
#define	LA_GOT_DYNAMIC		0
#define	LA_GOT_LINKMAP		1
#define	LA_GOT_BINDER		2
#define	LA_GOT_RESERVED		3
#define	LA_PLT_ENTSIZE		16
#define	LA_PLT_RESERVSZ		32

#endif
