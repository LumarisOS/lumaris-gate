#ifndef _SYS_LA_RELOC_H
#define	_SYS_LA_RELOC_H

#include <sys/types.h>
#include <sys/elf.h>

#include <sys/elf_loongarch.h>

extern int elf_mach_ok(Elf64_Ehdr *);
extern int la_elf_relocate(void *, size_t, uint64_t, const Elf64_Rela *,
    uint64_t);
struct module;
extern int la_kobj_relocate_sections(struct module *);
extern int la_kobj_relocate_module(struct module *);
extern void kobj_sync_instruction_memory(caddr_t, size_t);

#endif
