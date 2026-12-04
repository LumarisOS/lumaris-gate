#include <ieeefp.h>
#include <sys/ieeefp.h>

#define	FCSR_ENABLE_MASK	0x1fU
#define	FCSR_RM_SHIFT		8
#define	FCSR_RM_MASK		0x3U
#define	FCSR_FLAGS_SHIFT	16
#define	FCSR_FLAGS_MASK		(FCSR_ENABLE_MASK << FCSR_FLAGS_SHIFT)

enum fp_direction_type _QgetRD(void);
void __fpstart(void);

#pragma weak _fpstart = __fpstart
void
__fpstart(void)
{
	__asm__ volatile ("movgr2fcsr $fcsr0, $zero" ::: "memory");
}

#pragma weak _fpgetround = fpgetround
fp_rnd
fpgetround(void)
{
	unsigned int value;

	__asm__ volatile ("movfcsr2gr %0, $fcsr3" : "=r" (value));
	return ((value >> FCSR_RM_SHIFT) & FCSR_RM_MASK);
}

#pragma weak _fpsetround = fpsetround
fp_rnd
fpsetround(fp_rnd round)
{
	fp_rnd old = fpgetround();
	unsigned int value = ((unsigned int)round & FCSR_RM_MASK) << FCSR_RM_SHIFT;

	__asm__ volatile ("movgr2fcsr $fcsr3, %0" :: "r" (value) : "memory");
	return (old);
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
	unsigned int value;

	__asm__ volatile ("movfcsr2gr %0, $fcsr1" : "=r" (value));
	return (value & FCSR_ENABLE_MASK);
}

#pragma weak _fpsetmask = fpsetmask
fp_except
fpsetmask(fp_except mask)
{
	fp_except old = fpgetmask();
	unsigned int value = (unsigned int)mask & FCSR_ENABLE_MASK;

	__asm__ volatile ("movgr2fcsr $fcsr1, %0" :: "r" (value) : "memory");
	return (old);
}

#pragma weak _fpgetsticky = fpgetsticky
fp_except
fpgetsticky(void)
{
	unsigned int value;

	__asm__ volatile ("movfcsr2gr %0, $fcsr2" : "=r" (value));
	return ((value & FCSR_FLAGS_MASK) >> FCSR_FLAGS_SHIFT);
}

#pragma weak _fpsetsticky = fpsetsticky
fp_except
fpsetsticky(fp_except sticky)
{
	unsigned int value;
	fp_except old;

	__asm__ volatile ("movfcsr2gr %0, $fcsr2" : "=r" (value));
	old = (value & FCSR_FLAGS_MASK) >> FCSR_FLAGS_SHIFT;
	value = (value & ~FCSR_FLAGS_MASK) | (((unsigned int)sticky &
	    FCSR_ENABLE_MASK) << FCSR_FLAGS_SHIFT);
	__asm__ volatile ("movgr2fcsr $fcsr2, %0" :: "r" (value) : "memory");
	return (old);
}
