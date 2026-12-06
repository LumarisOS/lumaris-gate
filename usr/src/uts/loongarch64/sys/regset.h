#ifndef _SYS_REGSET_H
#define	_SYS_REGSET_H

#include <sys/feature_tests.h>

#define	_NGREG	33

#if !defined(_XPG4_2) || defined(__EXTENSIONS__)
#define	REG_RA	1
#define	REG_TP	2
#define	REG_SP	3
#define	REG_A0	4
#define	REG_T0	12
#define	REG_FP	22
#define	REG_S8	31
#define	REG_PC	32
#endif

#if !defined(_ASM) && !defined(__ASSEMBLER__)
#include <sys/types.h>

typedef long greg_t;
typedef greg_t gregset_t[_NGREG];

typedef struct prfpregset {
	uint64_t __fpr[32];
	uint64_t __fcc;
	uint32_t __fcsr;
	uint32_t __pad;
} fpregset_t;

typedef struct {
#if !defined(_XPG4_2) || defined(__EXTENSIONS__)
	gregset_t gregs;
	fpregset_t fpregs;
#else
	gregset_t __gregs;
	fpregset_t __fpregs;
#endif
} mcontext_t;
#endif

#endif
