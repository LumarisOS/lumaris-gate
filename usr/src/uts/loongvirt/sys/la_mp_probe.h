#ifndef _SYS_LA_MP_PROBE_H
#define	_SYS_LA_MP_PROBE_H

#define	LA_MP_READY	1
#define	LA_MP_ACK	2
#define	LA_MP_WAKE_VECTOR	0
#define	LA_MP_TEST_VECTOR	1
#define	LA_MP_TEST_BIT	(1 << LA_MP_TEST_VECTOR)

#if !defined(_ASM) && !defined(__ASSEMBLER__)
extern unsigned int la_mp_cpu_count(void);
extern unsigned int la_mp_core_id(unsigned int);
extern void la_mp_wake(unsigned int, uint64_t);
#endif

#endif
