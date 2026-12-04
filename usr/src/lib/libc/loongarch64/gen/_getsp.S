#include "SYS.h"

	ENTRY(_getsp)
	move	$a0, $sp
	RET
	SET_SIZE(_getsp)

	ENTRY(_getfp)
	move	$a0, $fp
	RET
	SET_SIZE(_getfp)
