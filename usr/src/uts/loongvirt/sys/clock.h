#ifndef _SYS_CLOCK_H
#define	_SYS_CLOCK_H

#include <sys/time.h>
#include <sys/machlock.h>

#define	ADJ_SHIFT	4
#define	CBE_HIGH_PIL	15
#define	CBE_LOCK_PIL	LOCK_LEVEL
#define	CBE_LOW_PIL	2

#ifdef _KERNEL
extern uint64_t la_timer_delta_ticks(hrtime_t, uint64_t);
extern hrtime_t la_timer_resolution(void);
extern void la_timer_arm(hrtime_t);
extern void la_timer_disarm(void);
extern void la_timer_set_handler(void (*)(void));
extern void la_timer_intr(void);
extern void la_softint_set_handler(void (*)(int));
extern void la_softint_post(int);
extern uint32_t la_softint_pending(void);
extern void la_softint_intr(void);
extern boolean_t la_rtc_read(todinfo_t *);
extern void la_rtc_write(const todinfo_t *);
extern void la_hres_init(void);
extern boolean_t la_hres_tick(void);
#endif

#endif
