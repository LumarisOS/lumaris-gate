#ifndef _LIBC_RISCV64_INC_SYS_H
#define _LIBC_RISCV64_INC_SYS_H

#include <sys/asm_linkage.h>
#include <sys/errno.h>
#include <sys/syscall.h>
#include <sys/trap.h>

#define RET			ret
#define RET2			mv a0, a1; RET
#define RETC			li a0, 0; RET

#define SYSTRAP_RVAL1(name)	li t0, SYS_##name; ecall
#define SYSTRAP_RVAL2(name)	SYSTRAP_RVAL1(name)
#define SYSTRAP_2RVALS(name)	SYSTRAP_RVAL1(name)
#define SYSTRAP_64RVAL(name)	SYSTRAP_RVAL1(name)
#define SYSFASTTRAP(name)	li t0, (T_##name + 0x8000); ecall

#define SYSCERROR		\
	beqz t0, 1f;		\
	mv a0, t1;		\
	tail __cerror;		\
1:

#define SYSLWPERR		\
	li a0, 0;		\
	beqz t0, 1f;		\
	mv a0, t1;		\
	li t2, ERESTART;	\
	bne t1, t2, 1f;	\
	li a0, EINTR;		\
1:

#define SYSREENTRY(entry)	ENTRY(entry); .restart_##entry:

#define SYSRESTART(target)	\
	beqz t0, 1f;		\
	li t2, ERESTART;	\
	beq t1, t2, target;	\
	mv a0, t1;		\
	tail __cerror;		\
1:

#define SYSINTR_RESTART(target)	\
	beqz t0, 1f;		\
	li t2, ERESTART;	\
	beq t1, t2, target;	\
	li t2, EINTR;		\
	beq t1, t2, target;	\
	mv a0, t1;		\
	j 2f;			\
1:	li a0, 0;		\
2:

#define SYSCALL2(entry, name)		ENTRY(entry); SYSTRAP_RVAL1(name); SYSCERROR
#define SYSCALL2_RVAL1(entry, name)	SYSCALL2(entry, name)
#define SYSCALL(name)			SYSCALL2(name, name)
#define SYSCALL_RVAL1(name)		SYSCALL(name)
#define SYSCALL64(name)			SYSCALL(name)

#define SYSCALL2_RESTART(entry, name)	\
	SYSREENTRY(entry);		\
	SYSTRAP_RVAL1(name);		\
	SYSRESTART(.restart_##entry)

#define SYSCALL2_RESTART_RVAL1(entry, name) SYSCALL2_RESTART(entry, name)
#define SYSCALL_RESTART(name)		SYSCALL2_RESTART(name, name)
#define SYSCALL_RESTART_RVAL1(name)	SYSCALL_RESTART(name)
#define SYSCALL_NOERROR(name)		ENTRY(name); SYSTRAP_RVAL1(name)
#define SYSCALL_NOERROR_RVAL1(name)	SYSCALL_NOERROR(name)

#endif
