#ifndef _SYS_MACHBRAND_H
#define	_SYS_MACHBRAND_H

#define	BRAND_CB_CALLSYS	0

#if !defined(_ASM) && !defined(__ASSEMBLER__)
struct brand_mach_ops {
	void (*b_callsys)(void);
};
#endif

#endif
