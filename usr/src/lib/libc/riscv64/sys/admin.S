#include "SYS.h"

	ANSI_PRAGMA_WEAK(uname, function)
	SYSCALL_RVAL1(uname)
	RET
	SET_SIZE(uname)

	SYSCALL_RVAL1(uadmin)
	RET
	SET_SIZE(uadmin)

	.section .note.GNU-stack,"",@progbits
