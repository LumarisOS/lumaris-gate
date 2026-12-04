#include <sys/errno.h>

	.text
	.globl la_kcopy
	.type la_kcopy, @function
la_kcopy:
	ld.d	$t0, $a3, 0
	la.local $t1, .Lkcopy_fault
	st.d	$t1, $a3, 0
.Lkcopy_loop:
	beqz	$a2, .Lkcopy_ok
	.globl la_kcopy_access_start
la_kcopy_access_start:
	ld.bu	$t2, $a0, 0
	st.b	$t2, $a1, 0
	.globl la_kcopy_access_end
la_kcopy_access_end:
	addi.d	$a0, $a0, 1
	addi.d	$a1, $a1, 1
	addi.d	$a2, $a2, -1
	b	.Lkcopy_loop
.Lkcopy_ok:
	move	$a0, $zero
	b	.Lkcopy_return
.Lkcopy_fault:
	li.w	$a0, EFAULT
.Lkcopy_return:
	st.d	$t0, $a3, 0
	ret
	.size la_kcopy, . - la_kcopy

	.globl la_kzero
	.type la_kzero, @function
la_kzero:
	move	$a3, $a2
	move	$a2, $a1
	ld.d	$t0, $a3, 0
	la.local $t1, .Lkcopy_fault
	st.d	$t1, $a3, 0
.Lkzero_loop:
	beqz	$a2, .Lkcopy_ok
	.globl la_kzero_access_start
la_kzero_access_start:
	st.b	$zero, $a0, 0
	.globl la_kzero_access_end
la_kzero_access_end:
	addi.d	$a0, $a0, 1
	addi.d	$a2, $a2, -1
	b	.Lkzero_loop
	.size la_kzero, . - la_kzero
