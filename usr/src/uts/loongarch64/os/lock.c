#include <sys/la_mp.h>
#include <sys/machlock.h>
#include <sys/systm.h>

int
lock_try(lock_t *lock)
{
	lock_t expected = 0;

	return (__atomic_compare_exchange_n(lock, &expected, LOCK_HELD_VALUE,
	    0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED));
}

int
lock_spin_try(lock_t *lock)
{
	return (lock_try(lock));
}

void
lock_set(lock_t *lock)
{
	while (!lock_try(lock)) {
		while (__atomic_load_n(lock, __ATOMIC_RELAXED) != 0)
			la_mp_tlb_poll();
	}
}

void
lock_clear(lock_t *lock)
{
	__atomic_store_n(lock, 0, __ATOMIC_RELEASE);
}

void
lock_set_spl(lock_t *lock, int level, ushort_t *old_pil)
{
	*old_pil = splr(level);
	lock_set(lock);
}

void
lock_clear_splx(lock_t *lock, int level)
{
	lock_clear(lock);
	splx(level);
}
