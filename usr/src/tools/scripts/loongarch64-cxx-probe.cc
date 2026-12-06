#include <fenv.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

#include <stdexcept>
#include <vector>

static bool
check_math()
{
	volatile double argument = 1.75;
	volatile long double square = 9.0L;
	fenv_t original, held;
	fexcept_t saved;

	return (fegetenv(&original) == 0 && fesetenv(FE_DFL_ENV) == 0 &&
	    fegetround() == FE_TONEAREST && fesetround(-1) != 0 &&
	    fesetround(FE_DOWNWARD) == 0 && fegetround() == FE_DOWNWARD &&
	    nearbyint(argument) == 1.0 && fetestexcept(FE_INEXACT) == 0 &&
	    fesetround(FE_UPWARD) == 0 && nearbyint(argument) == 2.0 &&
	    feraiseexcept(FE_INVALID) == 0 &&
	    fegetexceptflag(&saved, FE_ALL_EXCEPT) == 0 && saved == FE_INVALID &&
	    feholdexcept(&held) == 0 && fetestexcept(FE_ALL_EXCEPT) == 0 &&
	    fegetround() == FE_UPWARD && feraiseexcept(FE_DIVBYZERO) == 0 &&
	    feupdateenv(&held) == 0 &&
	    fetestexcept(FE_ALL_EXCEPT) == (FE_INVALID | FE_DIVBYZERO) &&
	    feclearexcept(FE_ALL_EXCEPT) == 0 &&
	    fesetexceptflag(&saved, FE_ALL_EXCEPT) == 0 &&
	    fetestexcept(FE_ALL_EXCEPT) == FE_INVALID &&
	    fesetenv(&original) == 0 && sqrtl(square) == 3.0L);
}

static bool
check_exception()
{
	try {
		std::vector<int> values{1, 2, 3};
		(void) values.at(3);
	} catch (const std::out_of_range &) {
		return (true);
	}
	return (false);
}

static int
check_runtime()
{
	if (!check_math()) {
		(void) puts("LOONGARCH64_LIBM_FENV_LD128_FAILED");
		return (1);
	}
	(void) puts("LOONGARCH64_LIBM_FENV_LD128_OK");
	if (!check_exception()) {
		(void) puts("LOONGARCH64_DYNAMIC_CXX_EXCEPTION_FAILED");
		return (1);
	}
	(void) puts("LOONGARCH64_DYNAMIC_CXX_EXCEPTION_OK");
	return (0);
}

int
main()
{
	if (getpid() != 1)
		return (check_runtime());

	int console = open("/dev/console", O_WRONLY | O_NOCTTY);
	if (console >= 0) {
		(void) dup2(console, STDOUT_FILENO);
		(void) dup2(console, STDERR_FILENO);
		if (console > STDERR_FILENO)
			(void) close(console);
	}
	(void) setvbuf(stdout, NULL, _IONBF, 0);
	if (check_runtime() == 0) {
		pid_t child = fork();
		if (child == 0) {
			if (setenv("LD_DEBUG", "files,detail", 1) == 0)
				(void) execl("/sbin/init", "init", (char *)NULL);
			perror("LD_DEBUG probe");
			_exit(127);
		}
		int status;
		if (child > 0 && waitpid(child, &status, 0) == child) {
			if (WIFEXITED(status) && WEXITSTATUS(status) == 0)
				(void) puts("LOONGARCH64_LD_DEBUG_CHILD_OK");
			else
				(void) printf("LOONGARCH64_LD_DEBUG_WAIT_STATUS 0x%x\n",
				    status);
		} else {
			perror("LD_DEBUG child");
		}
	}
	for (;;)
		(void) pause();
}
