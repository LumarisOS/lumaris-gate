#include "SYS.h"
#include <sys/ucontext.h>

	.hidden	__riscv64_setjmp_finish, __riscv64_longjmp
	.hidden	__riscv64_sigsetjmp_finish

	ANSI_PRAGMA_WEAK(setjmp, function)
	ENTRY(setjmp)
	sd	ra, 0(a0)
	sd	sp, 8(a0)
	sd	s0, 16(a0)
	sd	s1, 24(a0)
	sd	s2, 32(a0)
	sd	s3, 40(a0)
	sd	s4, 48(a0)
	sd	s5, 56(a0)
	sd	s6, 64(a0)
	sd	s7, 72(a0)
	sd	s8, 80(a0)
	sd	s9, 88(a0)
	sd	s10, 96(a0)
	sd	s11, 104(a0)
	fsd	fs0, 112(a0)
	fsd	fs1, 120(a0)
	fsd	fs2, 128(a0)
	fsd	fs3, 136(a0)
	fsd	fs4, 144(a0)
	fsd	fs5, 152(a0)
	fsd	fs6, 160(a0)
	fsd	fs7, 168(a0)
	fsd	fs8, 176(a0)
	fsd	fs9, 184(a0)
	fsd	fs10, 192(a0)
	fsd	fs11, 200(a0)
	tail	__riscv64_setjmp_finish
	SET_SIZE(setjmp)

	ENTRY(__riscv64_longjmp)
	ld	ra, 0(a0)
	ld	sp, 8(a0)
	ld	s0, 16(a0)
	ld	s1, 24(a0)
	ld	s2, 32(a0)
	ld	s3, 40(a0)
	ld	s4, 48(a0)
	ld	s5, 56(a0)
	ld	s6, 64(a0)
	ld	s7, 72(a0)
	ld	s8, 80(a0)
	ld	s9, 88(a0)
	ld	s10, 96(a0)
	ld	s11, 104(a0)
	fld	fs0, 112(a0)
	fld	fs1, 120(a0)
	fld	fs2, 128(a0)
	fld	fs3, 136(a0)
	fld	fs4, 144(a0)
	fld	fs5, 152(a0)
	fld	fs6, 160(a0)
	fld	fs7, 168(a0)
	fld	fs8, 176(a0)
	fld	fs9, 184(a0)
	fld	fs10, 192(a0)
	fld	fs11, 200(a0)
	mv	a0, a1
	RET
	SET_SIZE(__riscv64_longjmp)

	ANSI_PRAGMA_WEAK(sigsetjmp, function)
	ENTRY(sigsetjmp)
	mv	a2, a0
	mv	a3, a1
	mv	a1, a0
	li	a0, GETCONTEXT
	SYSTRAP_RVAL1(context)
	SYSCERROR
	mv	a0, a2
	mv	a1, a3
	mv	a2, ra
	tail	__riscv64_sigsetjmp_finish
	SET_SIZE(sigsetjmp)

	.section .note.GNU-stack,"",@progbits
