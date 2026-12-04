	.macro	crt_epilogue name
	.section .\name,"ax",@progbits
	ld.d	$ra, $sp, 8
	addi.d	$sp, $sp, 16
	jr	$ra
	.endm

	crt_epilogue init
	crt_epilogue fini

	.section .note.GNU-stack,"",@progbits
