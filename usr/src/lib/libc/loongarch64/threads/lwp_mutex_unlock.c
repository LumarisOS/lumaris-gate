#include "thr_uberdata.h"

int
_lwp_mutex_unlock(mutex_t *mutex)
{
	if (atomic_swap_32(&mutex->mutex_lockword, 0) & WAITERMASK)
		return (___lwp_mutex_wakeup(mutex, 0));
	return (0);
}
