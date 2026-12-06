#include "SYS.h"
#include <sys/ucontext.h>

	.hidden	__riscv64_getcontext_finish, __riscv64_swapcontext_finish

	ENTRY2(__getcontext, __getcontext_extd)
	mv	a1, a0
	li	a0, GETCONTEXT
	SYSTRAP_RVAL1(context)
	SYSCERROR
	RETC
	SET_SIZE(__getcontext)
	SET_SIZE(__getcontext_extd)

	ANSI_PRAGMA_WEAK(getcontext, function)
	ENTRY(getcontext)
	mv	a2, a0
	mv	a1, a0
	li	a0, GETCONTEXT
	SYSTRAP_RVAL1(context)
	SYSCERROR
	mv	a0, a2
	mv	a1, ra
	tail	__riscv64_getcontext_finish
	SET_SIZE(getcontext)

	ENTRY(getcontext_extd)
	beqz	a1, getcontext
	li	a0, EINVAL
	tail	__cerror
	SET_SIZE(getcontext_extd)

	ANSI_PRAGMA_WEAK(swapcontext, function)
	ENTRY(swapcontext)
	mv	a2, a0
	mv	a3, a1
	mv	a1, a0
	li	a0, GETCONTEXT
	SYSTRAP_RVAL1(context)
	SYSCERROR
	mv	a0, a2
	mv	a1, a3
	mv	a2, ra
	tail	__riscv64_swapcontext_finish
	SET_SIZE(swapcontext)

	ENTRY(swapcontext_extd)
	bnez	a1, 1f
	mv	a1, a2
	j	swapcontext
1:	li	a0, EINVAL
	tail	__cerror
	SET_SIZE(swapcontext_extd)

	.section .note.GNU-stack,"",@progbits
