#include "SYS.h"

	.macro	fork_entry name, subcode
	ENTRY(\name)
	move	$a1, $a0
	li.w	$a0, \subcode
	SYSTRAP_2RVALS(forksys)
	SYSCERROR
	bnez	$a1, 2f
	RET
2:
	RETC
	SET_SIZE(\name)
	.endm

	fork_entry __forkx, 0
	fork_entry __forkallx, 1

	.section .note.GNU-stack,"",@progbits
