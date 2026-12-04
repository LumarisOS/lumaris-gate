#include "SYS.h"
#include <sys/door.h>

#define	DOOR_COOKIE	0
#define	DOOR_DATA_PTR	8
#define	DOOR_DATA_SIZE	16
#define	DOOR_DESC_PTR	24
#define	DOOR_DESC_SIZE	32
#define	DOOR_PC		40
#define	DOOR_SERVERS	48
#define	DOOR_INFO_PTR	56

	ANSI_PRAGMA_WEAK2(door_bind, __door_bind, function)
	ANSI_PRAGMA_WEAK2(door_getparam, __door_getparam, function)
	ANSI_PRAGMA_WEAK2(door_info, __door_info, function)
	ANSI_PRAGMA_WEAK2(door_revoke, __door_revoke, function)
	ANSI_PRAGMA_WEAK2(door_setparam, __door_setparam, function)

#define	DOOR_SYSCALL(name, code)		\
	ENTRY(name);			\
	li.w	$a5, code;		\
	SYSTRAP_RVAL1(door);		\
	SYSCERROR;			\
	RET;				\
	SET_SIZE(name)

	DOOR_SYSCALL(__door_bind, DOOR_BIND)
	DOOR_SYSCALL(__door_call, DOOR_CALL)
	DOOR_SYSCALL(__door_create, DOOR_CREATE)
	DOOR_SYSCALL(__door_getparam, DOOR_GETPARAM)
	DOOR_SYSCALL(__door_info, DOOR_INFO)
	DOOR_SYSCALL(__door_revoke, DOOR_REVOKE)
	DOOR_SYSCALL(__door_setparam, DOOR_SETPARAM)
	DOOR_SYSCALL(__door_ucred, DOOR_UCRED)
	DOOR_SYSCALL(__door_unbind, DOOR_UNBIND)
	DOOR_SYSCALL(__door_unref, DOOR_UNREFSYS)

	ENTRY(__door_return)
	addi.d	$sp, $sp, -32
	st.d	$ra, $sp, 0
	st.d	$a3, $sp, 8
	st.d	$a4, $sp, 16
.Ldoor_restart:
	li.w	$a5, DOOR_RETURN
	SYSTRAP_RVAL1(door)
	bnez	$t0, .Ldoor_error

	ld.w	$t0, $sp, DOOR_SERVERS
	bnez	$t0, .Ldoor_dispatch
	ld.d	$a0, $sp, DOOR_INFO_PTR
	bl	door_depletion_cb
.Ldoor_dispatch:
	ld.d	$a0, $sp, DOOR_COOKIE
	ld.d	$a1, $sp, DOOR_DATA_PTR
	ld.d	$a2, $sp, DOOR_DATA_SIZE
	ld.d	$a3, $sp, DOOR_DESC_PTR
	ld.d	$a4, $sp, DOOR_DESC_SIZE
	ld.d	$t0, $sp, DOOR_PC
	jirl	$ra, $t0, 0
	move	$a0, $zero
	bl	_thrp_terminate

.Ldoor_error:
	move	$a0, $t1
	li.w	$t2, EINTR
	beq	$t1, $t2, .Ldoor_interrupted
	li.w	$t2, ERESTART
	bne	$t1, $t2, .Ldoor_cerror
.Ldoor_interrupted:
	SYSTRAP_RVAL1(getpid)
	la.got	$t0, door_create_pid
	ld.w	$t0, $t0, 0
	bne	$a0, $t0, .Ldoor_not_server
	move	$a0, $zero
	move	$a1, $zero
	move	$a2, $zero
	ld.d	$a3, $sp, 8
	ld.d	$a4, $sp, 16
	b	.Ldoor_restart
.Ldoor_not_server:
	li.w	$a0, EINTR
.Ldoor_cerror:
	ld.d	$ra, $sp, 0
	addi.d	$sp, $sp, 32
	b	__cerror
	SET_SIZE(__door_return)
