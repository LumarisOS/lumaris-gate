#ifndef _SYS_PRIVREGS_H
#define	_SYS_PRIVREGS_H

#define	LA_REG_OFF(reg)	((reg) * 8)
#define	LA_REG_PC	LA_REG_OFF(32)
#define	LA_REG_PRMD	LA_REG_OFF(33)
#define	LA_REG_ESTAT	LA_REG_OFF(34)
#define	LA_REG_BADV	LA_REG_OFF(35)
#define	LA_REG_FRAME	LA_REG_OFF(36)

#define	LA_ESTAT_ECODE(value)	(((value) >> 16) & 0x3f)
#define	LA_ECODE_PIL	1
#define	LA_ECODE_PIS	2
#define	LA_ECODE_PIF	3
#define	LA_ECODE_PME	4
#define	LA_ECODE_PNR	5
#define	LA_ECODE_PPI	7
#define	LA_ECODE_SYS	11
#define	LA_ECODE_BREAK	12

#if !defined(_ASM) && !defined(__ASSEMBLER__)
#include <sys/stdint.h>

struct regs {
	uint64_t r_gpr[32];
	uint64_t r_pc;
	uint64_t r_prmd;
	uint64_t r_estat;
	uint64_t r_badv;
};

#define	r_ra	r_gpr[1]
#define	r_tp	r_gpr[2]
#define	r_sp	r_gpr[3]
#define	r_a0	r_gpr[4]
#define	r_a1	r_gpr[5]
#define	r_a2	r_gpr[6]
#define	r_t0	r_gpr[12]
#define	r_t1	r_gpr[13]
#define	r_fp	r_gpr[22]

_Static_assert(__builtin_offsetof(struct regs, r_pc) == LA_REG_PC,
    "exception PC offset");
_Static_assert(__builtin_offsetof(struct regs, r_prmd) == LA_REG_PRMD,
    "exception PRMD offset");
_Static_assert(__builtin_offsetof(struct regs, r_estat) == LA_REG_ESTAT,
    "exception ESTAT offset");
_Static_assert(__builtin_offsetof(struct regs, r_badv) == LA_REG_BADV,
    "exception BADV offset");
_Static_assert(sizeof (struct regs) == LA_REG_FRAME && LA_REG_FRAME % 16 == 0,
    "exception frame size and alignment");
#endif

#endif
