#ifndef _SYS_PCB_H
#define	_SYS_PCB_H

#define	LA_FPU_FCC_OFFSET	256
#define	LA_FPU_FCSR_OFFSET	264
#define	LA_FPU_FCC_MASK		0x0101010101010101
#define	LA_FPU_FCSR_MASK	0x1f1f031f

#if !defined(_ASM) && !defined(__ASSEMBLER__)
#include <sys/regset.h>

typedef struct pcb {
	fpregset_t pcb_fpu;
	uint_t pcb_flags;
	uint32_t pcb_instr;
	uint_t pcb_syscall_rval;
} pcb_t;

#ifdef _KERNEL
extern void la_fpu_save(fpregset_t *);
extern void la_fpu_restore(const fpregset_t *);

static inline void
la_fpu_setregs(fpregset_t *dst, const fpregset_t *src)
{
	*dst = *src;
	dst->__fcc &= LA_FPU_FCC_MASK;
	dst->__fcsr &= LA_FPU_FCSR_MASK;
	dst->__pad = 0;
}
#endif
#endif

#define	DEBUG_PENDING	0x002
#define	PRSTOP_CALLED	0x004
#define	INSTR_VALID	0x008
#define	NORMAL_STEP	0x010
#define	WATCH_STEP	0x020
#define	CPC_OVERFLOW	0x040
#define	REQUEST_STEP	0x100
#define	REQUEST_NOSTEP	0x200
#define	ASYNC_HWERR	0x400

#endif
