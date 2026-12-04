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
	jr	$t0
	.size la_thread_start, . - la_thread_start
