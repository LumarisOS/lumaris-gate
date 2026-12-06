#include "SYS.h"

	SYSCALL2_RVAL1(__clock_gettime, clock_gettime)
	RET
	SET_SIZE(__clock_gettime)

	ANSI_PRAGMA_WEAK(gettimeofday, function)
	SYSCALL_RVAL1(gettimeofday)
	RET
	SET_SIZE(gettimeofday)

	.section .note.GNU-stack,"",@progbits
