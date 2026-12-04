#ifndef _SYS_MUTEX_IMPL_H
#define	_SYS_MUTEX_IMPL_H

#include <sys/la_cpu.h>
#include <sys/machlock.h>
#include <sys/mutex.h>

typedef union mutex_impl {
	uintptr_t m_owner;
	struct {
		lock_t m_dummylock;
		lock_t m_spinlock;
		ushort_t m_filler;
		ushort_t m_oldspl;
		ushort_t m_minspl;
	} m_spin;
} mutex_impl_t;

_Static_assert(sizeof (mutex_impl_t) == sizeof (kmutex_t), "mutex layout");

#define	MUTEX_WAITERS	1U
#define	MUTEX_DEAD	6U
#define	MUTEX_THREAD	(~(uintptr_t)(PTR24_ALIGN - 1))
#define	MUTEX_NO_OWNER	((kthread_id_t)NULL)

#define	MUTEX_TYPE_ADAPTIVE(lp)	\
	((__atomic_load_n(&(lp)->m_owner, __ATOMIC_RELAXED) & MUTEX_DEAD) == 0)
#define	MUTEX_TYPE_SPIN(lp)	((lp)->m_spin.m_dummylock == LOCK_HELD_VALUE)
#define	MUTEX_SET_TYPE(lp, type)	((void)0)
#define	MUTEX_DESTROY(lp)	\
	__atomic_store_n(&(lp)->m_owner, MUTEX_DEAD, __ATOMIC_RELEASE)
#define	MUTEX_CLEAR_LOCK_AND_WAITERS(lp)	\
	__atomic_store_n(&(lp)->m_owner, 0, __ATOMIC_RELEASE)
#define	MUTEX_HAS_WAITERS(lp)	\
	((__atomic_load_n(&(lp)->m_owner, __ATOMIC_ACQUIRE) & MUTEX_WAITERS) != 0)

#define	MUTEX_BACKOFF_BASE	1
#define	MUTEX_BACKOFF_SHIFT	2
#define	MUTEX_CAP_FACTOR	64
#define	MUTEX_DELAY()		mutex_delay()
#define	MUTEX_GETTICK()		la_rdtime()
#define	MUTEX_SYNC()		__atomic_thread_fence(__ATOMIC_SEQ_CST)

static inline kthread_id_t
MUTEX_OWNER(const volatile mutex_impl_t *lock)
{
	uintptr_t owner = __atomic_load_n(&lock->m_owner, __ATOMIC_ACQUIRE);

	return ((kthread_id_t)(owner & MUTEX_THREAD));
}

static inline void
MUTEX_SET_WAITERS(volatile mutex_impl_t *lock)
{
	uintptr_t owner = __atomic_load_n(&lock->m_owner, __ATOMIC_RELAXED);

	while (owner != 0 && !(owner & MUTEX_WAITERS) &&
	    !__atomic_compare_exchange_n(&lock->m_owner, &owner,
	    owner | MUTEX_WAITERS, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED))
		;
}

extern int mutex_adaptive_tryenter(mutex_impl_t *);
extern void *mutex_owner_running(mutex_impl_t *);

#endif
