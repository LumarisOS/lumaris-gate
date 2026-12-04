	.macro	crt_prologue name
	.section .\name,"ax",@progbits
	.p2align 2
	.globl	_\name
	.hidden	_\name
	.type	_\name, @function
_\name:
	addi.d	$sp, $sp, -16
	st.d	$ra, $sp, 8
	.endm

	crt_prologue init
	crt_prologue fini

	.section .note.GNU-stack,"",@progbits
