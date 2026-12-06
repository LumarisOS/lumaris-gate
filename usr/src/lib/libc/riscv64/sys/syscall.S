#include "SYS.h"

	.macro libc_syscall name, full
	ENTRY(\name)
	sext.w	t0, a0
	mv	a0, a1
	mv	a1, a2
	mv	a2, a3
	mv	a3, a4
	mv	a4, a5
	mv	a5, a6
	.if \full
	mv	a6, a7
	ld	a7, 0(sp)
	.endif
	ecall
	SYSCERROR
	RET
	SET_SIZE(\name)
	.endm

	libc_syscall syscall, 1
	libc_syscall _syscall6, 0
	ANSI_PRAGMA_WEAK(syscall, function)

	.macro libc_systemcall name, full
	ENTRY(\name)
	.cfi_startproc
	addi	sp, sp, -16
	.cfi_def_cfa_offset 16
	sd	a0, 0(sp)
	sext.w	t0, a1
	mv	a0, a2
	mv	a1, a3
	mv	a2, a4
	mv	a3, a5
	mv	a4, a6
	mv	a5, a7
	.if \full
	ld	a6, 16(sp)
	ld	a7, 24(sp)
	.endif
	ecall
	ld	t2, 0(sp)
	addi	sp, sp, 16
	.cfi_def_cfa_offset 0
	beqz	t0, 1f
	li	a0, -1
	li	a1, -1
	j	2f
1:	mv	t1, zero
2:	sd	a0, 0(t2)
	sd	a1, 8(t2)
	mv	a0, t1
	RET
	.cfi_endproc
	SET_SIZE(\name)
	.endm

	libc_systemcall __systemcall, 1
	libc_systemcall __systemcall6, 0

	ENTRY(__lwp_park)
	mv	a2, a1
	mv	a1, a0
	li	a0, 0
	SYSTRAP_RVAL1(lwp_park)
	SYSLWPERR
	RET
	SET_SIZE(__lwp_park)

	ENTRY(__lwp_unpark)
	mv	a1, a0
	li	a0, 1
	SYSTRAP_RVAL1(lwp_park)
	SYSLWPERR
	RET
	SET_SIZE(__lwp_unpark)

	ENTRY(__lwp_unpark_all)
	mv	a2, a1
	mv	a1, a0
	li	a0, 2
	SYSTRAP_RVAL1(lwp_park)
	SYSLWPERR
	RET
	SET_SIZE(__lwp_unpark_all)

	.section .note.GNU-stack,"",@progbits
