#include <sys/frame.h>
#include <sys/machelf.h>
#include <sys/stack.h>

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#include "Pcontrol.h"
#include "Pisadep.h"
#include "Pstack.h"

#define	LA_SYSCALL_INSN	0x002b0000

const char *
Ppltdest(struct ps_prochandle *P, uintptr_t addr)
{
	map_info_t *map = Paddr2mptr(P, addr);
	file_info_t *file;
	uintptr_t offset;
	size_t index;
	Elf64_Rela rela;
	const Elf64_Sym *symbols;

	if (map == NULL || (file = map->map_file) == NULL ||
	    file->file_plt_base == 0 || addr < file->file_plt_base ||
	    (offset = addr - file->file_plt_base) < LA_PLT_RESERVSZ ||
	    offset >= file->file_plt_size || file->file_jmp_rel == 0) {
		errno = EINVAL;
		return (NULL);
	}

	index = (offset - LA_PLT_RESERVSZ) / LA_PLT_ENTSIZE;
	if (Pread(P, &rela, sizeof (rela), file->file_jmp_rel +
	    index * sizeof (rela)) != sizeof (rela) ||
	    ELF64_R_TYPE(rela.r_info) != R_LARCH_JUMP_SLOT ||
	    (index = ELF64_R_SYM(rela.r_info)) >= file->file_dynsym.sym_symn ||
	    file->file_dynsym.sym_data_pri == NULL ||
	    file->file_dynsym.sym_strs == NULL)
		return (NULL);

	symbols = file->file_dynsym.sym_data_pri->d_buf;
	if (symbols == NULL || symbols[index].st_name >= file->file_dynsym.sym_strsz)
		return (NULL);
	return (file->file_dynsym.sym_strs + symbols[index].st_name);
}

int
Pissyscall_text(struct ps_prochandle *P __unused, const void *buf, size_t size)
{
	instr_t instruction;

	if (size < sizeof (instruction))
		return (0);
	(void) memcpy(&instruction, buf, sizeof (instruction));
	return (instruction == LA_SYSCALL_INSN);
}

int
Pissyscall(struct ps_prochandle *P, uintptr_t addr)
{
	instr_t instruction;

	return (Pread(P, &instruction, sizeof (instruction), addr) ==
	    sizeof (instruction) &&
	    Pissyscall_text(P, &instruction, sizeof (instruction)));
}

int
Pissyscall_indirect(struct ps_prochandle *P, uintptr_t addr)
{
	return (Pissyscall(P, addr));
}

int
Pissyscall_prev(struct ps_prochandle *P, uintptr_t addr, uintptr_t *dst)
{
	if (addr < sizeof (instr_t) || !Pissyscall(P, addr - sizeof (instr_t)))
		return (0);
	if (dst != NULL)
		*dst = addr - sizeof (instr_t);
	return (1);
}

int
Pissyscall_prev_indirect(struct ps_prochandle *P, uintptr_t addr, uintptr_t *dst)
{
	return (Pissyscall_prev(P, addr, dst));
}

int
Pstack_iter(struct ps_prochandle *P, const prgregset_t regs,
    proc_stack_f *func, void *arg)
{
	prgregset_t gregs;
	prgreg_t *previous = NULL;
	int count = 0;
	uint_t capacity = 0;
	uclist_t contexts;
	int result = 0;

	(void) memcpy(gregs, regs, sizeof (gregs));
	init_uclist(&contexts, P);
	while (gregs[REG_PC] != 0) {
		uintptr_t fp = gregs[REG_FP];
		uintptr_t frame_addr;
		struct frame frame;

		if (stack_loop(fp, &previous, &count, &capacity))
			break;
		if ((result = func(arg, gregs, 0, NULL)) != 0)
			break;
		if (fp < sizeof (frame) || (fp & (STACK_ALIGN - 1)) != 0)
			break;
		frame_addr = fp - sizeof (frame);
		if (Pread(P, &frame, sizeof (frame), frame_addr) != sizeof (frame))
			break;

		if (frame.fr_savpc == -1) {
			ucontext_t context;
			uintptr_t address = frame_addr + sizeof (la_sigframe_t);

			if (!find_uclink(&contexts, address) ||
			    Pread(P, &context, sizeof (context), address) !=
			    sizeof (context))
				break;
			(void) memcpy(gregs, context.uc_mcontext.gregs, sizeof (gregs));
			continue;
		}
		if (frame.fr_savfp != 0 && (uintptr_t)frame.fr_savfp <= fp)
			break;
		gregs[REG_SP] = fp;
		gregs[REG_FP] = frame.fr_savfp;
		gregs[REG_PC] = frame.fr_savpc;
	}
	free(previous);
	free_uclist(&contexts);
	return (result);
}

uintptr_t
Psyscall_setup(struct ps_prochandle *P, int nargs __unused, int sysindex,
    uintptr_t sp)
{
	prgreg_t *regs = P->status.pr_lwp.pr_reg;

	sp = PSTACK_ALIGN64(sp);
	regs[REG_T0] = sysindex;
	regs[REG_PC] = P->sysaddr;
	regs[REG_SP] = sp;
	return (sp);
}

int
Psyscall_copyinargs(struct ps_prochandle *P, int nargs, argdes_t *args,
    uintptr_t ap __unused)
{
	if (nargs > REG_T0 - REG_A0)
		return (-1);
	for (int index = 0; index < nargs; index++) {
		if (Pputareg(P, REG_A0 + index, args[index].arg_value) != 0)
			return (-1);
	}
	return (0);
}

int
Psyscall_copyoutargs(struct ps_prochandle *P __unused, int nargs __unused,
    argdes_t *args __unused, uintptr_t ap __unused)
{
	return (0);
}
