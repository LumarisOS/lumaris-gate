#ifndef _SYS_MACHTYPES_H
#define	_SYS_MACHTYPES_H

#include <sys/feature_tests.h>

#define	LABEL_REG_PC	0
#define	LABEL_REG_SP	1
#define	LABEL_REG_FP	2
#define	LABEL_REG_S0	3
#define	LABEL_REG_S1	4
#define	LABEL_REG_S2	5
#define	LABEL_REG_S3	6
#define	LABEL_REG_S4	7
#define	LABEL_REG_S5	8
#define	LABEL_REG_S6	9
#define	LABEL_REG_S7	10
#define	LABEL_REG_S8	11
#define	LABEL_T_SIZE	12

#if !defined(_ASM) && !defined(__ASSEMBLER__)
#if (!defined(_POSIX_C_SOURCE) && !defined(_XOPEN_SOURCE)) || \
	defined(__EXTENSIONS__)
typedef struct _label_t {
	long val[LABEL_T_SIZE];
} label_t;
#endif

typedef unsigned char lock_t;
#endif

#endif
