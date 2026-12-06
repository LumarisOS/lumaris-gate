	.macro	crt_epilogue name
	.section .\name,"ax",@progbits
	ld	ra, 8(sp)
	addi	sp, sp, 16
	ret
	.endm

	crt_epilogue init
	crt_epilogue fini

	.section .note.GNU-stack,"",@progbits
