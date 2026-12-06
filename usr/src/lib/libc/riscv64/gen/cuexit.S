#include "SYS.h"
#include <sys/stack.h>

	ENTRY(exit)
	addi	sp, sp, -STACK_ALIGN
	sd	a0, 0(sp)
	call	_exithandle
	ld	a0, 0(sp)
	addi	sp, sp, STACK_ALIGN
	tail	_exit
	SET_SIZE(exit)

	.section .note.GNU-stack,"",@progbits
