#include "SYS.h"

	.macro fork_entry name, subcode
	ENTRY(\name)
	mv	a1, a0
	li	a0, \subcode
	SYSTRAP_2RVALS(forksys)
	SYSCERROR
	beqz	a1, 2f
	li	a0, 0
2:	RET
	SET_SIZE(\name)
	.endm

	fork_entry __forkx, 0
	fork_entry __forkallx, 1

	.section .note.GNU-stack,"",@progbits
