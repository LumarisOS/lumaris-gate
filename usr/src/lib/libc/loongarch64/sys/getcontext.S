#include "SYS.h"
#include <sys/ucontext.h>

	.macro	getctx operation
	move	$a1, $a0
	li.w	$a0, \operation
	SYSTRAP_RVAL1(context)
	SYSCERROR
	.endm

	.macro	resume_at_caller
	st.d	$ra, $a1, LA_UC_GREGS_OFFSET + 8 * REG_PC
	st.d	$zero, $a1, LA_UC_GREGS_OFFSET + 8 * REG_A0
	.endm

	ENTRY(__getcontext)
	getctx	GETCONTEXT
	RETC
	SET_SIZE(__getcontext)

	ENTRY(__getcontext_extd)
	getctx	GETCONTEXT_EXTD
	RETC
	SET_SIZE(__getcontext_extd)

	ANSI_PRAGMA_WEAK(getcontext, function)
	ENTRY(getcontext)
	getctx	GETCONTEXT
	resume_at_caller
	RETC
	SET_SIZE(getcontext)

	ENTRY(getcontext_extd)
	beqz	$a1, 1f
	li.w	$a0, EINVAL
	b	__cerror
1:	getctx	GETCONTEXT_EXTD
	resume_at_caller
	RETC
	SET_SIZE(getcontext_extd)

	.section .note.GNU-stack,"",@progbits
