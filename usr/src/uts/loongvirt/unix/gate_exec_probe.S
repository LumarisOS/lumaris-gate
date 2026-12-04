#include <sys/syscall.h>

	.section .interp,"a",@progbits
	.asciz "/sbin/gate-interp-probe"

	.text
	.globl _start
	.type _start, @function
_start:
	ld.d	$t0, $sp, 0
	li.w	$t1, 2
	bne	$t0, $t1, 1f
	beqz	$a2, 1f
	jr	$a2
1:	li.w	$a0, 11
	li.w	$t0, SYS_exit
	syscall	0
	break	0
	.size _start, . - _start
