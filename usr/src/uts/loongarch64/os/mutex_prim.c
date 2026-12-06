#include <sys/cpu.h>
#include <sys/cpuvar.h>
#include <sys/la_mp.h>
#include <sys/lockstat.h>
#include <sys/mutex_impl.h>
#include <sys/thread.h>

extern void mutex_vector_enter(mutex_impl_t *);
extern void mutex_vector_exit(mutex_impl_t *);
extern int mutex_vector_tryenter(mutex_impl_t *);

int
mutex_adaptive_tryenter(mutex_impl_t *lock)
{
	uintptr_t expected = 0;

	return (__atomic_compare_exchange_n(&lock->m_owner, &expected,
	    (uintptr_t)curthread, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED));
}

void
mutex_enter(kmutex_t *mp)
{
	mutex_impl_t *lock = (mutex_impl_t *)mp;

	if (!mutex_adaptive_tryenter(lock)) {
		mutex_vector_enter(lock);
		return;
	}
	LOCKSTAT_RECORD0(LS_MUTEX_ENTER_ACQUIRE, lock);
}

int
mutex_tryenter(kmutex_t *mp)
{
	mutex_impl_t *lock = (mutex_impl_t *)mp;

	if (!mutex_adaptive_tryenter(lock))
		return (mutex_vector_tryenter(lock));
	LOCKSTAT_RECORD0(LS_MUTEX_ENTER_ACQUIRE, lock);
	return (1);
}

void
mutex_exit(kmutex_t *mp)
{
	mutex_impl_t *lock = (mutex_impl_t *)mp;
	uintptr_t expected = (uintptr_t)curthread;

	if (!__atomic_compare_exchange_n(&lock->m_owner, &expected, 0, 0,
	    __ATOMIC_RELEASE, __ATOMIC_RELAXED)) {
		mutex_vector_exit(lock);
		return;
	}
	LOCKSTAT_RECORD0(LS_MUTEX_EXIT_RELEASE, lock);
}

void *
mutex_owner_running(mutex_impl_t *lock)
{
	kthread_id_t owner = MUTEX_OWNER(lock);

	return (owner == CPU->cpu_thread ? owner : NULL);
}

void
mutex_delay_default(void)
{
	la_mp_tlb_poll();
}
