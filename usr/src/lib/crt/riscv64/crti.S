	.macro	crt_prologue name
	.section .\name,"ax",@progbits
	.p2align 2
	.globl	_\name
	.hidden	_\name
	.type	_\name, @function
_\name:
	addi	sp, sp, -16
	sd	ra, 8(sp)
	.endm

	crt_prologue init
	crt_prologue fini

	.section .note.GNU-stack,"",@progbits
