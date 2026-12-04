#include "base_conversion.h"

#define	FCSR_ENABLE_MASK	0x1fU
#define	FCSR_ROUND_MASK		0x300U
#define	FCSR_MODE_MASK		(FCSR_ENABLE_MASK | FCSR_ROUND_MASK)
#define	FCSR_FLAGS_MASK		(FCSR_ENABLE_MASK << 16)

static inline uint32_t
read_fcsr(void)
{
	uint32_t value;

	__asm__ volatile ("movfcsr2gr %0, $fcsr0" : "=r" (value) :: "memory");
	return (value);
}

static inline void
write_fcsr(uint32_t value)
{
	__asm__ volatile ("movgr2fcsr $fcsr0, %0" :: "r" (value) : "memory");
}

void
__get_ieee_flags(__ieee_flags_type *flags)
{
	uint32_t saved = read_fcsr();

	flags->mode = saved & FCSR_MODE_MASK;
	flags->status = saved & ~FCSR_MODE_MASK;
	write_fcsr(0);
}

void
__set_ieee_flags(__ieee_flags_type *flags)
{
	write_fcsr((uint32_t)flags->mode | (uint32_t)flags->status);
}

double
__dabs(double *value)
{
	return (__builtin_fabs(*value));
}

double
__mul_set(double left, double right, int *inexact)
{
	uint32_t saved = read_fcsr();
	uint32_t flags;
	double result;

	write_fcsr(saved & FCSR_ROUND_MASK);
	__asm__ volatile ("fmul.d %0, %2, %3\n\t"
	    "movfcsr2gr %1, $fcsr0" : "=f" (result), "=r" (flags) :
	    "f" (left), "f" (right) : "memory");
	write_fcsr(saved);
	*inexact = (flags & FCSR_FLAGS_MASK) != 0;
	return (result);
}

double
__div_set(double left, double right, int *inexact)
{
	uint32_t saved = read_fcsr();
	uint32_t flags;
	double result;

	write_fcsr(saved & FCSR_ROUND_MASK);
	__asm__ volatile ("fdiv.d %0, %2, %3\n\t"
	    "movfcsr2gr %1, $fcsr0" : "=f" (result), "=r" (flags) :
	    "f" (left), "f" (right) : "memory");
	write_fcsr(saved);
	*inexact = (flags & FCSR_FLAGS_MASK) != 0;
	return (result);
}
