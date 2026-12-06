#include <sys/asm_linkage.h>

	ENTRY(getfp)
	mv	a0, s0
	RET
	SET_SIZE(getfp)

	ENTRY(_breakpoint)
	ebreak
	RET
	SET_SIZE(_breakpoint)
