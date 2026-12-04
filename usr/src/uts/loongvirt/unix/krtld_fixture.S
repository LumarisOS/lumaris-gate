	.section .rodata.la_krtld_fixture,"a",@progbits
	.p2align 3
	.globl la_krtld_fixture_start, la_krtld_fixture_end
	.hidden la_krtld_fixture_start, la_krtld_fixture_end
la_krtld_fixture_start:
	.incbin MODULE_ELF
la_krtld_fixture_end:
