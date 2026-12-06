#include "SYS.h"

	.text
	.p2align 2
	.globl	__cerror
	.type	__cerror, @function
__cerror:
	.cfi_startproc
	addi.d	$sp, $sp, -16
	.cfi_def_cfa_offset 16
	st.d	$ra, $sp, 8
	.cfi_offset 1, -8
	li.w	$t0, ERESTART
	bne	$a0, $t0, 1f
	li.w	$a0, EINTR
1:	st.w	$a0, $sp, 0
	bl	___errno
	ld.w	$t0, $sp, 0
	st.w	$t0, $a0, 0
	li.d	$a0, -1
	ld.d	$ra, $sp, 8
	.cfi_restore 1
	addi.d	$sp, $sp, 16
	.cfi_def_cfa_offset 0
	jr	$ra
	.cfi_endproc
	.size	__cerror, . - __cerror

	.comm	errno, 4, 4

	.section .note.GNU-stack,"",@progbits
