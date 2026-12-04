#include <sys/rwlock_impl.h>

extern void rw_enter_sleep(rwlock_impl_t *, krw_t);
extern void rw_exit_wakeup(rwlock_impl_t *);

void
rw_enter(krwlock_t *lock, krw_t type)
{
	rw_enter_sleep((rwlock_impl_t *)lock, type);
}

void
rw_exit(krwlock_t *lock)
{
	rw_exit_wakeup((rwlock_impl_t *)lock);
}
