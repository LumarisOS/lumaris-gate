#include <sys/asm_linkage.h>

	ENTRY(getfp)
	move	$a0, $fp
	jr	$ra
	SET_SIZE(getfp)

	ENTRY(_breakpoint)
	break	0
	jr	$ra
	SET_SIZE(_breakpoint)
