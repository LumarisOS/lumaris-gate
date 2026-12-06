#include "SYS.h"

	ENTRY(_lwp_start)
	.cfi_startproc
	.cfi_undefined 1
	call	_thrp_terminate
	ebreak
	.cfi_endproc
	SET_SIZE(_lwp_start)

	ENTRY(_lwp_terminate)
	SYSTRAP_RVAL1(lwp_exit)
	RET
	SET_SIZE(_lwp_terminate)

	ENTRY(__sighndlr)
	.cfi_startproc
	addi	sp, sp, -16
	.cfi_def_cfa_offset 16
	sd	ra, 8(sp)
	.cfi_offset 1, -8
	sd	s0, 0(sp)
	.cfi_offset 8, -16
	addi	s0, sp, 16
	jalr	a3
	ld	s0, 0(sp)
	.cfi_restore 8
	ld	ra, 8(sp)
	.cfi_restore 1
	addi	sp, sp, 16
	.cfi_def_cfa_offset 0
	RET
	.cfi_endproc
	.globl	__sighndlrend
__sighndlrend:
	SET_SIZE(__sighndlr)

	.section .note.GNU-stack,"",@progbits
