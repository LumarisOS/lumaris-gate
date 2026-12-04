#include <sys/machtypes.h>

	.text
	.globl setjmp
	.type setjmp, @function
setjmp:
	st.d	$ra, $a0, 8 * LABEL_REG_PC
	st.d	$sp, $a0, 8 * LABEL_REG_SP
	st.d	$fp, $a0, 8 * LABEL_REG_FP
	.irp saved,0,1,2,3,4,5,6,7,8
	st.d	$s\saved, $a0, 8 * (LABEL_REG_S0 + \saved)
	.endr
	move	$a0, $zero
	ret
	.size setjmp, . - setjmp

	.globl longjmp
	.type longjmp, @function
longjmp:
	ld.d	$ra, $a0, 8 * LABEL_REG_PC
	ld.d	$sp, $a0, 8 * LABEL_REG_SP
	ld.d	$fp, $a0, 8 * LABEL_REG_FP
	.irp saved,0,1,2,3,4,5,6,7,8
	ld.d	$s\saved, $a0, 8 * (LABEL_REG_S0 + \saved)
	.endr
	li.w	$a0, 1
	ret
	.size longjmp, . - longjmp

	.globl on_fault
	.type on_fault, @function
on_fault:
	addi.d	$sp, $sp, -16
	st.d	$ra, $sp, 8
	bl	la_on_fault_prepare
	ld.d	$ra, $sp, 8
	addi.d	$sp, $sp, 16
	b	setjmp
	.size on_fault, . - on_fault

	.globl on_trap
	.type on_trap, @function
on_trap:
	addi.d	$sp, $sp, -16
	st.d	$ra, $sp, 8
	bl	la_on_trap_prepare
	ld.d	$ra, $sp, 8
	addi.d	$sp, $sp, 16
	b	setjmp
	.size on_trap, . - on_trap

	.globl la_switch_stack
	.type la_switch_stack, @function
la_switch_stack:
	move	$tp, $a0
	move	$sp, $a1
	move	$t0, $a2
	move	$a0, $a3
	move	$a1, $a4
	move	$a2, $a5
	move	$fp, $zero
	move	$ra, $zero
	jr	$t0
	.size la_switch_stack, . - la_switch_stack

	.globl la_call_on_stack
	.type la_call_on_stack, @function
la_call_on_stack:
	move	$t0, $sp
	addi.d	$sp, $a0, -16
	st.d	$t0, $sp, 0
	st.d	$ra, $sp, 8
	jirl	$ra, $a1, 0
	ld.d	$ra, $sp, 8
	ld.d	$sp, $sp, 0
	ret
	.size la_call_on_stack, . - la_call_on_stack

	.globl threadp
	.type threadp, @function
threadp:
	move	$a0, $tp
	ret
	.size threadp, . - threadp

	.globl caller
	.type caller, @function
caller:
	move	$a0, $ra
	ret
	.size caller, . - caller

	.globl getfp
	.type getfp, @function
getfp:
	move	$a0, $fp
	ret
	.size getfp, . - getfp
