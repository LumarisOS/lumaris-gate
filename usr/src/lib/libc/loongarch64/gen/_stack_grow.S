#include <sys/stack.h>
#include "SYS.h"
#include "assym.h"

	ENTRY(_stack_grow)
	li.w	$t0, -ULWP_SIZE
	add.d	$t0, $tp, $t0
	ld.d	$t2, $t0, UL_STACK_SIZE
	beqz	$t2, .Lreturn
	ld.d	$t1, $t0, UL_STACK_BASE
	sub.d	$t3, $a0, $t1
	bltu	$t3, $t2, .Lreturn
	sub.d	$t3, $sp, $t1
	bgeu	$t3, $t2, .Lguard
	addi.d	$sp, $t1, -STACK_ALIGN
.Lguard:
	ld.b	$zero, $t1, -1
	SYSTRAP_RVAL1(lwp_self)
	li.w	$a1, SIGSEGV
	SYSTRAP_RVAL1(lwp_kill)
	ld.d	$zero, $zero, 0
.Lreturn:
	RET
	SET_SIZE(_stack_grow)
