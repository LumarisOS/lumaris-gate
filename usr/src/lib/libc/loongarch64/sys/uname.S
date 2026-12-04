#include "SYS.h"

	ANSI_PRAGMA_WEAK(uname, function)
	SYSCALL_RVAL1(uname)
	RET
	SET_SIZE(uname)
