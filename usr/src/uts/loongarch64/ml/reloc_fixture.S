	.section .rodata.la_reloc_fixture,"a",@progbits
	.p2align 2
	.globl la_reloc_fixture, la_reloc_fixture_call, la_reloc_fixture_end
	.hidden la_reloc_fixture, la_reloc_fixture_call, la_reloc_fixture_end
la_reloc_fixture:
	pcalau12i $t0, 0
	addi.d $t1, $zero, 0
	lu32i.d $t1, 0
	lu52i.d $t1, $t1, 0
	add.d $a0, $t0, $t1
	ret
la_reloc_fixture_call:
	pcaddu18i $t0, 0
	jirl $zero, $t0, 0
la_reloc_fixture_end:
