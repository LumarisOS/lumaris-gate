#ifndef _SYS_LA_MP_H
#define	_SYS_LA_MP_H

#define	LA_MP_STACK	0
#define	LA_MP_THREAD	8
#define	LA_MP_PGDL	16
#define	LA_MP_PGDH	24
#define	LA_MP_PWCL	32
#define	LA_MP_PWCH	40
#define	LA_MP_ASID	48

#ifndef __ASSEMBLER__
#include <sys/types.h>

struct cpu;

extern void la_mp_ipi_init(void);
extern void la_mp_cpu_publish(struct cpu *);
extern void la_mp_poke(struct cpu *);
extern void la_mp_softint(struct cpu *, int);
extern void la_mp_xcall(struct cpu *, void (*)(void *), void *);
extern void la_mp_tlb_poll(void);
extern void la_tlb_shootdown(uint64_t, uintptr_t);
#endif

#endif
