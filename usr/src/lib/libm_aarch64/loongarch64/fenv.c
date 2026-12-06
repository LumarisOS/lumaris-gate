#include <fenv.h>
#include <float.h>
#include <ieeefp.h>
#include <stdint.h>

#define	FCSR_ROUND_MASK	(3U << 8)
#define	FCSR_FLAGS_MASK	((uint32_t)FE_ALL_EXCEPT << 16)
#define	FCSR_CAUSE_MASK	((uint32_t)FE_ALL_EXCEPT << 24)
#define	FCSR_ENV_MASK	(FE_ALL_EXCEPT | FCSR_ROUND_MASK | FCSR_FLAGS_MASK | \
	FCSR_CAUSE_MASK)

const fenv_t __fenv_dfl_env = { 0 };

static uint32_t
read_fcsr(void)
{
	uint32_t value;

	__asm__ volatile ("movfcsr2gr %0, $fcsr0" : "=r" (value));
	return (value);
}

static void
write_fcsr(uint32_t value)
{
	__asm__ volatile ("movgr2fcsr $fcsr0, %0" :: "r" (value) : "memory");
}

int
fegetround(void)
{
	return (fpgetround());
}

int
fesetround(int round)
{
	if ((unsigned int)round > FE_DOWNWARD)
		return (-1);
	(void) fpsetround(round);
	return (0);
}

int
fetestexcept(int excepts)
{
	return (fpgetsticky() & excepts & FE_ALL_EXCEPT);
}

int
fegetexceptflag(fexcept_t *flag, int excepts)
{
	*flag = fetestexcept(excepts);
	return (0);
}

int
fesetexceptflag(const fexcept_t *flag, int excepts)
{
	excepts &= FE_ALL_EXCEPT;
	(void) fpsetsticky((fpgetsticky() & ~excepts) | (*flag & excepts));
	return (0);
}

int
feclearexcept(int excepts)
{
	const fexcept_t clear = 0;

	return (fesetexceptflag(&clear, excepts));
}

static void
fp_divide(double numerator, double denominator)
{
	double result;

	__asm__ volatile ("fdiv.d %0, %1, %2" : "=f" (result) :
	    "f" (numerator), "f" (denominator));
}

int
feraiseexcept(int excepts)
{
	excepts &= FE_ALL_EXCEPT;
	if ((fpgetmask() & excepts) != 0) {
		if (excepts & FE_INVALID)
			fp_divide(0.0, 0.0);
		if (excepts & FE_DIVBYZERO)
			fp_divide(1.0, 0.0);
		if (excepts & FE_OVERFLOW)
			fp_divide(DBL_MAX, 0.5);
		if (excepts & FE_UNDERFLOW)
			fp_divide(DBL_MIN, 3.0);
		if (excepts & FE_INEXACT)
			fp_divide(2.0, 3.0);
	} else {
		(void) fpsetsticky(fpgetsticky() | excepts);
	}
	return (0);
}

int
fegetenv(fenv_t *env)
{
	*env = (fenv_t){ .__fsr = read_fcsr() & FCSR_ENV_MASK };
	return (0);
}

int
feholdexcept(fenv_t *env)
{
	(void) fegetenv(env);
	write_fcsr(env->__fsr & FCSR_ROUND_MASK);
	return (0);
}

int
fesetenv(const fenv_t *env)
{
	write_fcsr(env->__fsr & FCSR_ENV_MASK);
	return (0);
}

int
feupdateenv(const fenv_t *env)
{
	int excepts = fetestexcept(FE_ALL_EXCEPT);

	(void) fesetenv(env);
	return (feraiseexcept(excepts));
}
