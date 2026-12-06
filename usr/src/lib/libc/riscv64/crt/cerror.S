#include "SYS.h"

	ENTRY(__cerror)
	.cfi_startproc
	addi	sp, sp, -16
	.cfi_def_cfa_offset 16
	sd	ra, 8(sp)
	.cfi_offset 1, -8
	li	t0, ERESTART
	bne	a0, t0, 1f
	li	a0, EINTR
1:	sw	a0, 0(sp)
	call	___errno
	lw	t0, 0(sp)
	sw	t0, 0(a0)
	li	a0, -1
	ld	ra, 8(sp)
	.cfi_restore 1
	addi	sp, sp, 16
	.cfi_def_cfa_offset 0
	RET
	.cfi_endproc
	SET_SIZE(__cerror)

	.comm errno, 4, 4

	.section .note.GNU-stack,"",@progbits
