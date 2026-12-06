#include <fenv.h>
#include <ieeefp.h>

#define	FCSR_ENV_MASK	0xffU

const fenv_t __fenv_dfl_env = { 0 };

int
fegetround(void)
{
	return (fpgetround());
}

int
fesetround(int round)
{
	if ((unsigned int)round > FE_UPWARD)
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

int
feraiseexcept(int excepts)
{
	(void) fpsetsticky(fpgetsticky() | (excepts & FE_ALL_EXCEPT));
	return (0);
}

int
fegetenv(fenv_t *env)
{
	unsigned long fcsr;

	__asm__ volatile ("frcsr %0" : "=r" (fcsr) :: "memory");
	env->__fsr = fcsr & FCSR_ENV_MASK;
	return (0);
}

int
feholdexcept(fenv_t *env)
{
	unsigned long fcsr;

	__asm__ volatile ("frcsr %0\n\tfsflags zero" :
	    "=r" (fcsr) :: "memory");
	env->__fsr = fcsr & FCSR_ENV_MASK;
	return (0);
}

int
fesetenv(const fenv_t *env)
{
	__asm__ volatile ("fscsr %0" :: "r" (env->__fsr & FCSR_ENV_MASK) :
	    "memory");
	return (0);
}

int
feupdateenv(const fenv_t *env)
{
	int excepts = fetestexcept(FE_ALL_EXCEPT);

	(void) fesetenv(env);
	return (feraiseexcept(excepts));
}
