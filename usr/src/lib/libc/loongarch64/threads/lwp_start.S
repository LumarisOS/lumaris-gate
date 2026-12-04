#include "SYS.h"

	ENTRY(_lwp_start)
	.cfi_startproc
	.cfi_undefined 1
	bl	_thrp_terminate
	break	0
	.cfi_endproc
	SET_SIZE(_lwp_start)

	ENTRY(_lwp_terminate)
	SYSTRAP_RVAL1(lwp_exit)
	RET
	SET_SIZE(_lwp_terminate)

	ENTRY(__sighndlr)
	.cfi_startproc
	addi.d	$sp, $sp, -16
	.cfi_def_cfa_offset 16
	st.d	$ra, $sp, 8
	.cfi_offset 1, -8
	st.d	$fp, $sp, 0
	.cfi_offset 22, -16
	addi.d	$fp, $sp, 16
	jirl	$ra, $a3, 0
	ld.d	$fp, $sp, 0
	.cfi_restore 22
	ld.d	$ra, $sp, 8
	.cfi_restore 1
	addi.d	$sp, $sp, 16
	.cfi_def_cfa_offset 0
	RET
	.cfi_endproc
	.globl	__sighndlrend
__sighndlrend:
	SET_SIZE(__sighndlr)

	.section .note.GNU-stack,"",@progbits
