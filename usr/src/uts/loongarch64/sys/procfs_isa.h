#ifndef _SYS_PROCFS_ISA_H
#define	_SYS_PROCFS_ISA_H

#include <sys/regset.h>

#define	PR_MODEL_UNKNOWN	0
#define	PR_MODEL_ILP32		1
#define	PR_MODEL_LP64		2
#define	PR_MODEL_NATIVE		PR_MODEL_LP64

typedef uint32_t instr_t;
typedef greg_t prgreg_t;
typedef gregset_t prgregset_t;
typedef fpregset_t prfpregset_t;
typedef struct prxregset prxregset_t;

#define	NPRGREG		_NGREG
#define	R_PC		REG_PC
#define	R_SP		REG_SP

#endif
