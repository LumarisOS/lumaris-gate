#ifndef _SYS_LA_RELOC_H
#define	_SYS_LA_RELOC_H

#include <sys/types.h>
#include <sys/elf.h>

#define	EF_LARCH_ABI_SOFT_FLOAT	0x01
#define	EF_LARCH_ABI_DOUBLE_FLOAT	0x03
#define	EF_LARCH_OBJABI_V1	0x40

#define	R_LARCH_NONE		0
#define	R_LARCH_32		1
#define	R_LARCH_64		2
#define	R_LARCH_RELATIVE	3
#define	R_LARCH_COPY		4
#define	R_LARCH_JUMP_SLOT	5
#define	R_LARCH_B16		64
#define	R_LARCH_B21		65
#define	R_LARCH_B26		66
#define	R_LARCH_ABS_HI20		67
#define	R_LARCH_ABS_LO12		68
#define	R_LARCH_ABS64_LO20	69
#define	R_LARCH_ABS64_HI12	70
#define	R_LARCH_PCALA_HI20	71
#define	R_LARCH_PCALA_LO12	72
#define	R_LARCH_PCALA64_LO20	73
#define	R_LARCH_PCALA64_HI12	74
#define	R_LARCH_32_PCREL		99
#define	R_LARCH_PCREL20_S2	103
#define	R_LARCH_64_PCREL		109
#define	R_LARCH_CALL36		110

extern int elf_mach_ok(Elf64_Ehdr *);
extern int la_kobj_relocate(void *, size_t, uintptr_t, const Elf64_Rela *,
    uintptr_t);
struct module;
extern int la_kobj_relocate_sections(struct module *);
extern int la_kobj_relocate_module(struct module *);
extern void kobj_sync_instruction_memory(caddr_t, size_t);

#endif
