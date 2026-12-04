	.text
	.p2align 2
	.globl	_start
	.type	_start, @function
_start:
	.cfi_startproc
	.cfi_undefined 1
	move	$fp, $zero
	ld.d	$a0, $sp, 0
	addi.d	$a1, $sp, 8
	bl	_start_crt
1:	b	1b
	.cfi_endproc
	.size	_start, . - _start

	.section .note.GNU-stack,"",@progbits
