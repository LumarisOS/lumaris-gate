#ifndef _SYS_SPL_H
#define	_SYS_SPL_H

#define	ipltospl(pil)	(pil)
#define	spltoipl(spl)	(spl)
#define	SPL8		15

#if defined(_KERNEL) && !defined(_ASM) && !defined(__ASSEMBLER__)
extern int getpil(void);
extern int interrupts_enabled(void);
#endif

#endif
