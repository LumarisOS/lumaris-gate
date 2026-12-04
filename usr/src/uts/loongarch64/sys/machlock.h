#ifndef _SYS_MACHLOCK_H
#define	_SYS_MACHLOCK_H

#define	LOCK_HELD_VALUE		0xff
#define	PIL_MAX			15
#define	CLOCK_LEVEL		10
#define	LOCK_LEVEL		10
#define	DISP_LEVEL		(LOCK_LEVEL + 1)
#define	HIGH_LEVELS		(PIL_MAX - LOCK_LEVEL)
#define	CPU_INTR_ACTV_HIGH_LEVEL_MASK	0xf800
#define	CPU_INTR_ACTV_INTR_STACK_MASK	(1 << (PIL_MAX + 1))

#define	PTR24_LSB		5
#define	PTR24_ALIGN		(1 << PTR24_LSB)

#if !defined(_ASM) && !defined(__ASSEMBLER__)
#include <sys/types.h>
#include <sys/time.h>

#define	LOCK_INIT_CLEAR(lock)	(*(lock) = 0)
#define	LOCK_INIT_HELD(lock)	(*(lock) = LOCK_HELD_VALUE)
#define	LOCK_HELD(lock)		(*(volatile lock_t *)(lock) != 0)
#define	SPIN_LOCK(level)	((level) > ipltospl(LOCK_LEVEL))
#define	LOCK_SAMPLE_INTERVAL(index)	(((index) & 0xff) == 0)

typedef lock_t disp_lock_t;

#ifdef _KERNEL
#ifdef __cplusplus
extern "C" {
#endif
extern int lock_try(lock_t *);
extern int lock_spin_try(lock_t *);
extern void lock_set(lock_t *);
extern void lock_clear(lock_t *);
extern void lock_set_spl(lock_t *, int, ushort_t *);
extern void lock_clear_splx(lock_t *, int);
extern int ulock_try(lock_t *);
extern void ulock_clear(lock_t *);

extern volatile int hres_lock;
extern hrtime_t hrtime_base;
extern int clock_res;
#ifdef __cplusplus
}
#endif
#endif
#endif

#endif
