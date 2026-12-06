	.text
	.p2align 2
	.globl	_start
	.type	_start, @function
_start:
	.cfi_startproc
	.cfi_undefined ra
	li	s0, 0
	.option push
	.option norelax
	lla	gp, __global_pointer$
	.option pop
	ld	a0, 0(sp)
	addi	a1, sp, 8
	call	_start_crt
	unimp
	.cfi_endproc
	.size	_start, . - _start

.Lset_gp:
	.option push
	.option norelax
	lla	gp, __global_pointer$
	.option pop
	ret

	.section .preinit_array,"aw",@preinit_array
	.p2align 3
	.dword	.Lset_gp

	.section .note.GNU-stack,"",@progbits
