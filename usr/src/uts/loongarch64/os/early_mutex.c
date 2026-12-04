#include <sys/cpuvar.h>
#include <sys/la_platform.h>
#include <sys/mutex.h>

_Static_assert(sizeof (kmutex_t) == sizeof (uintptr_t), "adaptive mutex size");

static void **
la_mutex_word(kmutex_t *mp)
{
	return (&mp->_opaque[0]);
}

void
mutex_init(kmutex_t *mp, char *name, kmutex_type_t type, void *arg)
{
	(void) name;
	if ((type != MUTEX_DEFAULT && type != MUTEX_DRIVER &&
	    type != MUTEX_ADAPTIVE) || arg != NULL)
		la_boot_fail("interrupt mutex before dispatcher initialization");
	*la_mutex_word(mp) = 0;
}

void
mutex_destroy(kmutex_t *mp)
{
	if (*la_mutex_word(mp) != 0)
		la_boot_fail("destroying a held early mutex");
	*la_mutex_word(mp) = (void *)6;
}

int
mutex_tryenter(kmutex_t *mp)
{
	void *expected = NULL;

	return (__atomic_compare_exchange_n(la_mutex_word(mp), &expected,
	    curthread, 0, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED));
}

void
mutex_enter(kmutex_t *mp)
{
	if (!mutex_tryenter(mp))
		la_boot_fail("mutex contention before dispatcher initialization");
}

void
mutex_exit(kmutex_t *mp)
{
	if (*la_mutex_word(mp) != curthread)
		la_boot_fail("not owner of early mutex");
	__atomic_store_n(la_mutex_word(mp), 0, __ATOMIC_RELEASE);
}

kthread_id_t
mutex_owner(const kmutex_t *mp)
{
	uintptr_t owner = (uintptr_t)__atomic_load_n(&mp->_opaque[0],
	    __ATOMIC_RELAXED);

	return ((kthread_id_t)(owner & ~(uintptr_t)(PTR24_ALIGN - 1)));
}

int
mutex_owned(const kmutex_t *mp)
{
	return (mutex_owner(mp) == curthread);
}
