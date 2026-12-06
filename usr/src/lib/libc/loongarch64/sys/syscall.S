#include "SYS.h"

	.text
	.macro	libc_syscall name, full
	.p2align 2
	.globl	\name
	.type	\name, @function
\name:
	slli.w	$t0, $a0, 0
	move	$a0, $a1
	move	$a1, $a2
	move	$a2, $a3
	move	$a3, $a4
	move	$a4, $a5
	move	$a5, $a6
	.if \full
	move	$a6, $a7
	ld.d	$a7, $sp, 0
	.endif
	syscall	0
	SYSCERROR
	jr	$ra
	.size	\name, . - \name
	.endm

	libc_syscall syscall, 1
	libc_syscall _syscall6, 0

	.weak	_syscall
	.set	_syscall, syscall

	.macro	libc_systemcall name, full
	.p2align 2
	.globl	\name
	.type	\name, @function
\name:
	.cfi_startproc
	addi.d	$sp, $sp, -16
	.cfi_def_cfa_offset 16
	st.d	$a0, $sp, 0
	slli.w	$t0, $a1, 0
	move	$a0, $a2
	move	$a1, $a3
	move	$a2, $a4
	move	$a3, $a5
	move	$a4, $a6
	move	$a5, $a7
	.if \full
	ld.d	$a6, $sp, 16
	ld.d	$a7, $sp, 24
	.endif
	syscall	0
	ld.d	$t2, $sp, 0
	addi.d	$sp, $sp, 16
	.cfi_def_cfa_offset 0
	beqz	$t0, 1f
	li.d	$a0, -1
	move	$a1, $a0
	b	2f
1:	move	$t1, $zero
2:	st.d	$a0, $t2, 0
	st.d	$a1, $t2, 8
	move	$a0, $t1
	jr	$ra
	.cfi_endproc
	.size	\name, . - \name
	.endm

	libc_systemcall __systemcall, 1
	libc_systemcall __systemcall6, 0

	ENTRY(__lwp_park)
	move	$a2, $a1
	move	$a1, $a0
	li.w	$a0, 0
	SYSTRAP_RVAL1(lwp_park)
	SYSLWPERR
	RET
	SET_SIZE(__lwp_park)

	ENTRY(__lwp_unpark)
	move	$a1, $a0
	li.w	$a0, 1
	SYSTRAP_RVAL1(lwp_park)
	SYSLWPERR
	RET
	SET_SIZE(__lwp_unpark)

	ENTRY(__lwp_unpark_all)
	move	$a2, $a1
	move	$a1, $a0
	li.w	$a0, 2
	SYSTRAP_RVAL1(lwp_park)
	SYSLWPERR
	RET
	SET_SIZE(__lwp_unpark_all)

	.section .note.GNU-stack,"",@progbits
