#ifndef _SYS_CPU_H
#define	_SYS_CPU_H

#if defined(_KERNEL) && !defined(_ASM) && !defined(__ASSEMBLER__)
#define	SMT_PAUSE()	__asm__ volatile ("" ::: "memory")
#endif

#endif
