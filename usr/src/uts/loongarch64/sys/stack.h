#ifndef _SYS_STACK_H
#define	_SYS_STACK_H

#define	STACK_ALIGN64		16
#define	STACK_ENTRY_ALIGN64	16
#define	STACK_BIAS64		0
#define	SA64(size)		(((size) + STACK_ALIGN64 - 1) & ~(STACK_ALIGN64 - 1))
#define	MINFRAME64		0

#define	STACK_ALIGN		STACK_ALIGN64
#define	STACK_ENTRY_ALIGN	STACK_ENTRY_ALIGN64
#define	STACK_BIAS		STACK_BIAS64
#define	SA(size)		SA64(size)
#define	MINFRAME		MINFRAME64
#define	STACK_GROWTH_DOWN

#if defined(_KERNEL) && !defined(_ASM) && !defined(__ASSEMBLER__)
#include <sys/debug.h>
#include <sys/types.h>

static inline void
ASSERT_STACK_ALIGNED(void)
{
#ifdef DEBUG
	uintptr_t sp;

	__asm__ volatile ("move %0, $sp" : "=r" (sp));
	ASSERT((sp & (STACK_ALIGN - 1)) == 0);
#endif
}

struct regs;
extern void traceregs(struct regs *);
extern void traceback(caddr_t);
#endif

#endif
