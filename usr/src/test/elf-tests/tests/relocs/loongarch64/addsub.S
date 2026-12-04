	.text
base:
	nop
	nop
	nop
destination:
	nop

	.section .rodata.probe,"a",@progbits
	.globl operand_pair
	.type operand_pair,@object
operand_pair:
	.dword 1
	.reloc operand_pair, R_LARCH_ADD64, destination + 2
#ifndef LUMARIS_RELOC_INCOMPLETE
	.reloc operand_pair, R_LARCH_SUB64, base + 1
#endif
word_operand:
	.word 3
	.reloc word_operand, R_LARCH_ADD32, destination + 1
	.reloc word_operand, R_LARCH_SUB32, base + 2
	.size operand_pair, . - operand_pair
