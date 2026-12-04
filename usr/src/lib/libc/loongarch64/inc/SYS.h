#ifndef _LIBC_LOONGARCH64_INC_SYS_H
#define	_LIBC_LOONGARCH64_INC_SYS_H

#include <sys/asm_linkage.h>
#include <sys/errno.h>
#include <sys/la_syscall.h>
#include <sys/syscall.h>

#define	__SYSCALL(name)		\
	li.w	$t0, SYS_##name;	\
	syscall	0

#define	SYSTRAP_RVAL1(name)	__SYSCALL(name)
#define	SYSTRAP_RVAL2(name)	__SYSCALL(name)
#define	SYSTRAP_2RVALS(name)	__SYSCALL(name)
#define	SYSTRAP_64RVAL(name)	__SYSCALL(name)

#define	SYSFASTTRAP(name)	\
	li.w	$t0, LA_FAST_##name;\
	syscall	0

#define	SYSCERROR		\
	beqz	$t0, 1f;		\
	move	$a0, $t1;		\
	b	__cerror;		\
1:

#define	SYSLWPERR		\
	move	$a0, $zero;		\
	beqz	$t0, 1f;		\
	move	$a0, $t1;		\
	li.w	$t2, ERESTART;		\
	bne	$t1, $t2, 1f;		\
	li.w	$a0, EINTR;		\
1:

#define	SYSREENTRY(name)		\
	ENTRY(name);		\
.restart_##name:

#define	SYSRESTART(target)		\
	beqz	$t0, 1f;		\
	li.w	$t2, ERESTART;		\
	beq	$t1, $t2, target;	\
	move	$a0, $t1;		\
	b	__cerror;		\
1:

#define	SYSINTR_RESTART(target)		\
	beqz	$t0, 1f;		\
	li.w	$t2, ERESTART;		\
	beq	$t1, $t2, target;	\
	li.w	$t2, EINTR;		\
	beq	$t1, $t2, target;	\
	move	$a0, $t1;		\
	b	2f;			\
1:	move	$a0, $zero;		\
2:

#define	SYSCALL2(entry, call)		\
	ENTRY(entry);		\
	__SYSCALL(call);		\
	SYSCERROR

#define	SYSCALL(name)			SYSCALL2(name, name)
#define	SYSCALL_RVAL1(name)		SYSCALL(name)
#define	SYSCALL64(name)			SYSCALL(name)
#define	SYSCALL2_RVAL1(entry, call)	SYSCALL2(entry, call)

#define	SYSCALL2_RESTART_RVAL1(entry, call)	\
	SYSREENTRY(entry);			\
	__SYSCALL(call);			\
	SYSRESTART(.restart_##entry)

#define	SYSCALL2_RESTART(entry, call)	SYSCALL2_RESTART_RVAL1(entry, call)
#define	SYSCALL_RESTART(name)		SYSCALL2_RESTART(name, name)
#define	SYSCALL_RESTART_RVAL1(name)	SYSCALL_RESTART(name)

#define	SYSCALL_NOERROR(name)		\
	ENTRY(name);		\
	__SYSCALL(name)

#define	SYSCALL_NOERROR_RVAL1(name)	SYSCALL_NOERROR(name)

#define	RET	jr $ra
#define	RET2	move $a0, $a1; RET
#define	RETC	move $a0, $zero; RET

#endif
