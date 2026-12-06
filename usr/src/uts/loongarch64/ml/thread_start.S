#include <sys/la_cpu.h>
#include <sys/la_thread.h>

	.text
	.globl la_thread_start
	.type la_thread_start, @function
la_thread_start:
	ld.d	$a0, $sp, LA_THREAD_ARG
	ld.d	$a1, $sp, LA_THREAD_LEN
	ld.d	$t0, $sp, LA_THREAD_PROC
	addi.d	$sp, $sp, LA_THREAD_FRAME_SIZE
	move	$fp, $zero
	la.local $ra, thread_exit
	li.w	$t1, LA_CRMD_IE
	move	$t2, $t1
	csrxchg	$t1, $t2, LA_CSR_CRMD
	jr	$t0
	.size la_thread_start, . - la_thread_start
