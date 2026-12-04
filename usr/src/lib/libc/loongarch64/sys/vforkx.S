#include "SYS.h"
#include "assym.h"

	ENTRY(vfork)
	move	$a0, $zero
	ALTENTRY(vforkx)
	move	$t2, $a0
	li.w	$t3, -ULWP_SIZE
	add.d	$t3, $tp, $t3
	li.w	$a0, SIG_SETMASK
	li.w	$a1, MASKSET0
	li.w	$a2, MASKSET1
	li.w	$a3, MASKSET2
	li.w	$a4, MASKSET3
	SYSTRAP_RVAL2(lwp_sigmask)
	SYSCERROR

	li.w	$a0, 2
	move	$a1, $t2
	SYSTRAP_RVAL2(forksys)
	move	$t2, $a0
	move	$t4, $t0
	move	$t5, $t1
	bnez	$t4, .Lrestore_mask

	ld.w	$t6, $t3, UL_VFORK
	beqz	$a1, .Lparent
	move	$t2, $zero
	addi.w	$t6, $t6, 1
	b	.Lupdate
.Lparent:
	beqz	$t6, .Lupdate
	addi.w	$t6, $t6, -1
.Lupdate:
	st.w	$t6, $t3, UL_VFORK
	st.d	$zero, $t3, UL_SCHEDCTL
	st.d	$zero, $t3, UL_SCHEDCTL_CALLED

.Lrestore_mask:
	li.w	$a0, SIG_SETMASK
	li.w	$t6, UL_SIGMASK
	add.d	$t6, $t3, $t6
	ld.wu	$a1, $t6, 0
	ld.wu	$a2, $t6, 4
	ld.wu	$a3, $t6, 8
	ld.wu	$a4, $t6, 12
	SYSTRAP_RVAL2(lwp_sigmask)
	move	$a0, $t2
	beqz	$t4, .Lreturn
	move	$a0, $t5
	b	__cerror
.Lreturn:
	RET
	SET_SIZE(vforkx)
	SET_SIZE(vfork)
