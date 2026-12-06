#include "SYS.h"
#include "assym.h"

	ENTRY_NP(vfork)
	li	a0, 0
	ALTENTRY(vforkx)
	mv	t2, a0
	ld	t3, -8(tp)
	li	a0, SIG_SETMASK
	li	a1, MASKSET0
	li	a2, MASKSET1
	li	a3, MASKSET2
	li	a4, MASKSET3
	SYSTRAP_RVAL2(lwp_sigmask)
	SYSCERROR

	li	a0, 2
	mv	a1, t2
	SYSTRAP_2RVALS(forksys)
	mv	t2, a0
	mv	t4, t0
	mv	t5, t1
	bnez	t4, .Lrestore_mask

	li	t6, UL_VFORK
	add	t6, t3, t6
	lw	a2, 0(t6)
	beqz	a1, .Lparent
	li	t2, 0
	addiw	a2, a2, 1
	j	.Lupdate
.Lparent:
	beqz	a2, .Lupdate
	addiw	a2, a2, -1
.Lupdate:
	sw	a2, 0(t6)
	li	t6, UL_SCHEDCTL
	add	t6, t3, t6
	sd	zero, 0(t6)
	li	t6, UL_SCHEDCTL_CALLED
	add	t6, t3, t6
	sd	zero, 0(t6)

.Lrestore_mask:
	li	a0, SIG_SETMASK
	li	t6, UL_SIGMASK
	add	t6, t3, t6
	lwu	a1, 0(t6)
	lwu	a2, 4(t6)
	lwu	a3, 8(t6)
	lwu	a4, 12(t6)
	SYSTRAP_RVAL2(lwp_sigmask)
	mv	a0, t2
	beqz	t4, .Lreturn
	mv	a0, t5
	tail	__cerror
.Lreturn:
	RET
	SET_SIZE(vforkx)
	SET_SIZE(vfork)

	.section .note.GNU-stack,"",@progbits
