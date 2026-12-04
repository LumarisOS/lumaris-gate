#ifndef _SYS_UCONTEXT_H
#define	_SYS_UCONTEXT_H

#include <sys/regset.h>

#define	LA_UC_GREGS_OFFSET	56

#if !defined(_XPG4_2) || defined(__EXTENSIONS__)
#define	GETCONTEXT	0
#define	SETCONTEXT	1
#define	GETUSTACK	2
#define	SETUSTACK	3
#define	GETCONTEXT_EXTD	4
#endif

#if !defined(_ASM) && !defined(__ASSEMBLER__)
#include <sys/types.h>

#if !defined(_XPG4_2) || defined(__EXTENSIONS__)
#include <sys/signal.h>
typedef struct ucontext ucontext_t;
#else
#ifndef _SIGSET_T
#define	_SIGSET_T
typedef struct {
	unsigned int __sigbits[4];
} sigset_t;
#endif
#ifndef _STACK_T
#define	_STACK_T
typedef struct {
	void *ss_sp;
	size_t ss_size;
	int ss_flags;
} stack_t;
#endif
typedef struct __ucontext ucontext_t;
#endif

#if !defined(_XPG4_2) || defined(__EXTENSIONS__)
struct ucontext {
#else
struct __ucontext {
#endif
	unsigned long uc_flags;
	ucontext_t *uc_link;
	sigset_t uc_sigmask;
	stack_t uc_stack;
	mcontext_t uc_mcontext;
};

#if !defined(_XPG4_2) || defined(__EXTENSIONS__)
#define	UC_SIGMASK	0x01
#define	UC_STACK	0x02
#define	UC_CPU		0x04
#define	UC_MAU		0x08
#define	UC_FPU		UC_MAU
#define	UC_MCONTEXT	(UC_CPU | UC_FPU)
#define	UC_ALL		(UC_SIGMASK | UC_STACK | UC_MCONTEXT)
#endif

#ifdef _KERNEL
extern void savecontext(ucontext_t *, const k_sigset_t *);
extern void restorecontext(ucontext_t *);
#endif

#endif
#endif
