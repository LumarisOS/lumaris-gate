#include <sys/atomic.h>

#define	LA_ATOMIC_ORDER	__ATOMIC_SEQ_CST

#define	LA_ATOMIC_ADD(name, type, delta_type)				\
type atomic_add_##name##_nv(volatile type *target, delta_type delta)	\
{										\
	return (__atomic_add_fetch(target, delta, LA_ATOMIC_ORDER));	\
}										\
void atomic_add_##name(volatile type *target, delta_type delta)		\
{										\
	(void) __atomic_fetch_add(target, delta, LA_ATOMIC_ORDER);	\
}

#define	LA_ATOMIC_OP(name, type, op)					\
type atomic_##op##_##name##_nv(volatile type *target, type bits)		\
{										\
	return (__atomic_##op##_fetch(target, bits, LA_ATOMIC_ORDER));	\
}										\
void atomic_##op##_##name(volatile type *target, type bits)		\
{										\
	(void) __atomic_fetch_##op(target, bits, LA_ATOMIC_ORDER);	\
}

#define	LA_ATOMIC_SET(name, type)					\
type atomic_cas_##name(volatile type *target, type old, type new)		\
{										\
	(void) __atomic_compare_exchange_n(target, &old, new, 0,	\
	    LA_ATOMIC_ORDER, LA_ATOMIC_ORDER);				\
	return (old);								\
}										\
type atomic_swap_##name(volatile type *target, type value)		\
{										\
	return (__atomic_exchange_n(target, value, LA_ATOMIC_ORDER));	\
}

#define	LA_ATOMIC_INT(name, type)					\
type atomic_inc_##name##_nv(volatile type *target)			\
{										\
	return (__atomic_add_fetch(target, 1, LA_ATOMIC_ORDER));		\
}										\
type atomic_dec_##name##_nv(volatile type *target)			\
{										\
	return (__atomic_sub_fetch(target, 1, LA_ATOMIC_ORDER));		\
}										\
void atomic_inc_##name(volatile type *target)				\
{										\
	(void) __atomic_fetch_add(target, 1, LA_ATOMIC_ORDER);		\
}										\
void atomic_dec_##name(volatile type *target)				\
{										\
	(void) __atomic_fetch_sub(target, 1, LA_ATOMIC_ORDER);		\
}										\
LA_ATOMIC_OP(name, type, or)						\
LA_ATOMIC_OP(name, type, and)						\
LA_ATOMIC_SET(name, type)

LA_ATOMIC_INT(8, uint8_t)
LA_ATOMIC_INT(16, uint16_t)
LA_ATOMIC_INT(32, uint32_t)
LA_ATOMIC_INT(64, uint64_t)
LA_ATOMIC_INT(uchar, uchar_t)
LA_ATOMIC_INT(ushort, ushort_t)
LA_ATOMIC_INT(uint, uint_t)
LA_ATOMIC_INT(ulong, ulong_t)

LA_ATOMIC_ADD(8, uint8_t, int8_t)
LA_ATOMIC_ADD(16, uint16_t, int16_t)
LA_ATOMIC_ADD(32, uint32_t, int32_t)
LA_ATOMIC_ADD(64, uint64_t, int64_t)
LA_ATOMIC_ADD(char, uchar_t, signed char)
LA_ATOMIC_ADD(short, ushort_t, short)
LA_ATOMIC_ADD(int, uint_t, int)
LA_ATOMIC_ADD(long, ulong_t, long)

void *
atomic_add_ptr_nv(volatile void *target, ssize_t delta)
{
	return (__atomic_add_fetch((void *volatile *)target, delta,
	    LA_ATOMIC_ORDER));
}

void
atomic_add_ptr(volatile void *target, ssize_t delta)
{
	(void) __atomic_fetch_add((void *volatile *)target, delta,
	    LA_ATOMIC_ORDER);
}

void *
atomic_cas_ptr(volatile void *target, void *old, void *new)
{
	(void) __atomic_compare_exchange_n((void *volatile *)target, &old, new,
	    0, LA_ATOMIC_ORDER, LA_ATOMIC_ORDER);
	return (old);
}

void *
atomic_swap_ptr(volatile void *target, void *value)
{
	return (__atomic_exchange_n((void *volatile *)target, value,
	    LA_ATOMIC_ORDER));
}

int
atomic_set_long_excl(volatile ulong_t *target, uint_t bit)
{
	const ulong_t mask = 1UL << bit;

	return ((__atomic_fetch_or(target, mask, LA_ATOMIC_ORDER) & mask) != 0 ?
	    -1 : 0);
}

int
atomic_clear_long_excl(volatile ulong_t *target, uint_t bit)
{
	const ulong_t mask = 1UL << bit;

	return ((__atomic_fetch_and(target, ~mask, LA_ATOMIC_ORDER) & mask) == 0 ?
	    -1 : 0);
}

#define	LA_MEMBAR(kind)							\
void membar_##kind(void)						\
{									\
	__atomic_thread_fence(LA_ATOMIC_ORDER);				\
}

LA_MEMBAR(enter)
LA_MEMBAR(exit)
LA_MEMBAR(producer)
LA_MEMBAR(consumer)
LA_MEMBAR(sync)

void
dtrace_membar_producer(void)
{
	membar_producer();
}

void
dtrace_membar_consumer(void)
{
	membar_consumer();
}
