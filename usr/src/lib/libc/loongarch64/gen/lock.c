#include <sys/types.h>

int
_lock_try(lock_t *lock)
{
	return (__atomic_exchange_n(lock, 1, __ATOMIC_ACQUIRE) == 0);
}

void
_lock_clear(lock_t *lock)
{
	__atomic_store_n(lock, 0, __ATOMIC_RELEASE);
}
