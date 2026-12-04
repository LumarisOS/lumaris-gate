#include "SYS.h"
#include <sys/ucontext.h>

	.hidden	__loongarch_setjmp_finish, __loongarch_longjmp
	.hidden	__loongarch_sigsetjmp_finish

	ANSI_PRAGMA_WEAK(setjmp, function)
	ENTRY(setjmp)
	st.d	$ra, $a0, 0
	st.d	$sp, $a0, 8
	st.d	$fp, $a0, 16
	st.d	$s0, $a0, 24
	st.d	$s1, $a0, 32
	st.d	$s2, $a0, 40
	st.d	$s3, $a0, 48
	st.d	$s4, $a0, 56
	st.d	$s5, $a0, 64
	st.d	$s6, $a0, 72
	st.d	$s7, $a0, 80
	st.d	$s8, $a0, 88
	fst.d	$fs0, $a0, 96
	fst.d	$fs1, $a0, 104
	fst.d	$fs2, $a0, 112
	fst.d	$fs3, $a0, 120
	fst.d	$fs4, $a0, 128
	fst.d	$fs5, $a0, 136
	fst.d	$fs6, $a0, 144
	fst.d	$fs7, $a0, 152
	b	__loongarch_setjmp_finish
	SET_SIZE(setjmp)

	ENTRY(__loongarch_longjmp)
	ld.d	$ra, $a0, 0
	ld.d	$sp, $a0, 8
	ld.d	$fp, $a0, 16
	ld.d	$s0, $a0, 24
	ld.d	$s1, $a0, 32
	ld.d	$s2, $a0, 40
	ld.d	$s3, $a0, 48
	ld.d	$s4, $a0, 56
	ld.d	$s5, $a0, 64
	ld.d	$s6, $a0, 72
	ld.d	$s7, $a0, 80
	ld.d	$s8, $a0, 88
	fld.d	$fs0, $a0, 96
	fld.d	$fs1, $a0, 104
	fld.d	$fs2, $a0, 112
	fld.d	$fs3, $a0, 120
	fld.d	$fs4, $a0, 128
	fld.d	$fs5, $a0, 136
	fld.d	$fs6, $a0, 144
	fld.d	$fs7, $a0, 152
	move	$a0, $a1
	RET
	SET_SIZE(__loongarch_longjmp)

	ANSI_PRAGMA_WEAK(sigsetjmp, function)
	ENTRY(sigsetjmp)
	move	$a2, $a1
	move	$a1, $a0
	li.w	$a0, GETCONTEXT
	SYSTRAP_RVAL1(context)
	SYSCERROR
	st.d	$ra, $a1, LA_UC_GREGS_OFFSET + 8 * REG_PC
	move	$a0, $a1
	move	$a1, $a2
	b	__loongarch_sigsetjmp_finish
	SET_SIZE(sigsetjmp)

	.section .note.GNU-stack,"",@progbits
