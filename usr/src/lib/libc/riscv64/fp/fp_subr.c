#include <ieeefp.h>
#include "base_conversion.h"

#define	FFLAGS_MASK	0x1fU
#define	FRM_MASK	0xe0U

void __fpstart(void);

#pragma weak _fpstart = __fpstart
void
__fpstart(void)
{
	__asm__ volatile ("fscsr zero" ::: "memory");
}

#pragma weak _fpgetround = fpgetround
fp_rnd
fpgetround(void)
{
	uint32_t value;

	__asm__ volatile ("frrm %0" : "=r" (value));
	return ((fp_rnd)value);
}

#pragma weak _fpsetround = fpsetround
fp_rnd
fpsetround(fp_rnd mode)
{
	uint32_t old;

	if ((unsigned int)mode > FP_RP)
		return (fpgetround());
	__asm__ volatile ("fsrm %0, %1" : "=r" (old) : "r" (mode) : "memory");
	return ((fp_rnd)old);
}

enum fp_direction_type
_QgetRD(void)
{
	return ((enum fp_direction_type)fpgetround());
}

#pragma weak _fpgetmask = fpgetmask
fp_except
fpgetmask(void)
{
	return (0);
}

#pragma weak _fpsetmask = fpsetmask
fp_except
fpsetmask(fp_except mask __unused)
{
	return (0);
}

#pragma weak _fpgetsticky = fpgetsticky
fp_except
fpgetsticky(void)
{
	uint32_t value;

	__asm__ volatile ("frflags %0" : "=r" (value));
	return (value);
}

#pragma weak _fpsetsticky = fpsetsticky
fp_except
fpsetsticky(fp_except sticky)
{
	uint32_t old;

	__asm__ volatile ("fsflags %0, %1" : "=r" (old) :
	    "r" (sticky & FFLAGS_MASK) : "memory");
	return (old);
}

void
__get_ieee_flags(__ieee_flags_type *flags)
{
	uint32_t saved;

	__asm__ volatile ("fscsr %0, zero" : "=r" (saved) :: "memory");
	flags->mode = saved & FRM_MASK;
	flags->status = saved & FFLAGS_MASK;
}

void
__set_ieee_flags(__ieee_flags_type *flags)
{
	uint32_t value = flags->mode | flags->status;

	__asm__ volatile ("fscsr %0" :: "r" (value) : "memory");
}

double
__dabs(double *value)
{
	return (__builtin_fabs(*value));
}

double
__mul_set(double left, double right, int *inexact)
{
	uint32_t saved, flags;
	double result;

	__asm__ volatile ("fsflags %0, zero\n\t"
	    "fmul.d %2, %3, %4\n\t"
	    "fsflags %1, %0" : "=&r" (saved), "=r" (flags), "=f" (result) :
	    "f" (left), "f" (right) : "memory");
	*inexact = flags != 0;
	return (result);
}

double
__div_set(double left, double right, int *inexact)
{
	uint32_t saved, flags;
	double result;

	__asm__ volatile ("fsflags %0, zero\n\t"
	    "fdiv.d %2, %3, %4\n\t"
	    "fsflags %1, %0" : "=&r" (saved), "=r" (flags), "=f" (result) :
	    "f" (left), "f" (right) : "memory");
	*inexact = flags != 0;
	return (result);
}
