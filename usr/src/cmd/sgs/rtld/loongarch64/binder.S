	.text
	.p2align 2
	.globl	elf_rtbndr
	.hidden	elf_bndr
	.weak	_elf_rtbndr
	.set	_elf_rtbndr, elf_rtbndr
	.type	elf_rtbndr, @function
elf_rtbndr:
	.cfi_startproc
	addi.d	$sp, $sp, -144
	.cfi_def_cfa_offset 144
	st.d	$ra, $sp, 0
	.cfi_offset 1, -144
	st.d	$a0, $sp, 8
	st.d	$a1, $sp, 16
	st.d	$a2, $sp, 24
	st.d	$a3, $sp, 32
	st.d	$a4, $sp, 40
	st.d	$a5, $sp, 48
	st.d	$a6, $sp, 56
	st.d	$a7, $sp, 64
	fst.d	$fa0, $sp, 72
	fst.d	$fa1, $sp, 80
	fst.d	$fa2, $sp, 88
	fst.d	$fa3, $sp, 96
	fst.d	$fa4, $sp, 104
	fst.d	$fa5, $sp, 112
	fst.d	$fa6, $sp, 120
	fst.d	$fa7, $sp, 128
	move	$a0, $t0
	move	$a1, $t1
	move	$a2, $ra
	bl	elf_bndr
	move	$t0, $a0
	fld.d	$fa0, $sp, 72
	fld.d	$fa1, $sp, 80
	fld.d	$fa2, $sp, 88
	fld.d	$fa3, $sp, 96
	fld.d	$fa4, $sp, 104
	fld.d	$fa5, $sp, 112
	fld.d	$fa6, $sp, 120
	fld.d	$fa7, $sp, 128
	ld.d	$a0, $sp, 8
	ld.d	$a1, $sp, 16
	ld.d	$a2, $sp, 24
	ld.d	$a3, $sp, 32
	ld.d	$a4, $sp, 40
	ld.d	$a5, $sp, 48
	ld.d	$a6, $sp, 56
	ld.d	$a7, $sp, 64
	ld.d	$ra, $sp, 0
	.cfi_restore 1
	addi.d	$sp, $sp, 144
	.cfi_def_cfa_offset 0
	jr	$t0
	.cfi_endproc
	.size	elf_rtbndr, . - elf_rtbndr

	.section .note.GNU-stack,"",@progbits
