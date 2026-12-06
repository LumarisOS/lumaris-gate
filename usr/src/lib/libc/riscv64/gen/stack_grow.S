#include "SYS.h"
#include "assym.h"
#include <sys/stack.h>

	ENTRY(_getsp)
	mv	a0, sp
	RET
	SET_SIZE(_getsp)

	ENTRY(_getfp)
	mv	a0, s0
	RET
	SET_SIZE(_getfp)

	ENTRY(_stack_grow)
	ld	t0, -8(tp)
	ld	t1, (UL_USTACK + SS_SP)(t0)
	ld	t2, (UL_USTACK + SS_SIZE)(t0)
	beqz	t2, 2f
	sub	t3, a0, t1
	bltu	t3, t2, 2f
	sub	t3, sp, t1
	bgeu	t3, t2, 1f
	addi	sp, t1, -STACK_ALIGN
1:	lb	zero, -1(t1)
	SYSTRAP_RVAL1(lwp_self)
	li	a1, SIGSEGV
	SYSTRAP_RVAL1(lwp_kill)
	unimp
2:	RET
	SET_SIZE(_stack_grow)

	.section .note.GNU-stack,"",@progbits
