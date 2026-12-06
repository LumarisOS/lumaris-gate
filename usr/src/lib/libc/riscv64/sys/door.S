#include "SYS.h"
#include <sys/door.h>

#define DOOR_COOKIE	0
#define DOOR_DATA_PTR	8
#define DOOR_DATA_SIZE	16
#define DOOR_DESC_PTR	24
#define DOOR_DESC_SIZE	32
#define DOOR_PC		40
#define DOOR_SERVERS	48
#define DOOR_INFO_PTR	56

	ANSI_PRAGMA_WEAK2(door_bind, __door_bind, function)
	ANSI_PRAGMA_WEAK2(door_getparam, __door_getparam, function)
	ANSI_PRAGMA_WEAK2(door_info, __door_info, function)
	ANSI_PRAGMA_WEAK2(door_revoke, __door_revoke, function)
	ANSI_PRAGMA_WEAK2(door_setparam, __door_setparam, function)

	.macro door_syscall name, subcode
	ENTRY(\name)
	li	a5, \subcode
	SYSTRAP_RVAL1(door)
	SYSCERROR
	RET
	SET_SIZE(\name)
	.endm

	door_syscall __door_bind, DOOR_BIND
	door_syscall __door_call, DOOR_CALL
	door_syscall __door_create, DOOR_CREATE
	door_syscall __door_getparam, DOOR_GETPARAM
	door_syscall __door_info, DOOR_INFO
	door_syscall __door_revoke, DOOR_REVOKE
	door_syscall __door_setparam, DOOR_SETPARAM
	door_syscall __door_ucred, DOOR_UCRED
	door_syscall __door_unbind, DOOR_UNBIND
	door_syscall __door_unref, DOOR_UNREFSYS

	ENTRY(__door_return)
	.cfi_startproc
	addi	sp, sp, -32
	.cfi_def_cfa_offset 32
	sd	ra, 24(sp)
	.cfi_offset 1, -8
	sd	a3, 8(sp)
	sd	a4, 16(sp)
.Ldoor_restart:
	li	a5, DOOR_RETURN
	SYSTRAP_RVAL1(door)
	bnez	t0, .Ldoor_error

	.cfi_remember_state
	.cfi_def_cfa_offset 0
	.cfi_undefined ra
	lw	t0, DOOR_SERVERS(sp)
	bnez	t0, .Ldoor_dispatch
	ld	a0, DOOR_INFO_PTR(sp)
	call	door_depletion_cb
.Ldoor_dispatch:
	ld	a0, DOOR_COOKIE(sp)
	ld	a1, DOOR_DATA_PTR(sp)
	ld	a2, DOOR_DATA_SIZE(sp)
	ld	a3, DOOR_DESC_PTR(sp)
	ld	a4, DOOR_DESC_SIZE(sp)
	ld	t0, DOOR_PC(sp)
	jalr	t0
	li	a0, 0
	tail	_thrp_terminate

.Ldoor_error:
	.cfi_restore_state
	mv	a0, t1
	li	t2, EINTR
	beq	t1, t2, .Ldoor_interrupted
	li	t2, ERESTART
	bne	t1, t2, .Ldoor_cerror
.Ldoor_interrupted:
	SYSTRAP_RVAL1(getpid)
	la	t0, door_create_pid
	lw	t0, 0(t0)
	bne	a0, t0, .Ldoor_not_server
	li	a0, 0
	li	a1, 0
	li	a2, 0
	ld	a3, 8(sp)
	ld	a4, 16(sp)
	j	.Ldoor_restart
.Ldoor_not_server:
	li	a0, EINTR
.Ldoor_cerror:
	ld	ra, 24(sp)
	.cfi_restore 1
	addi	sp, sp, 32
	.cfi_def_cfa_offset 0
	tail	__cerror
	.cfi_endproc
	SET_SIZE(__door_return)

	.section .note.GNU-stack,"",@progbits
