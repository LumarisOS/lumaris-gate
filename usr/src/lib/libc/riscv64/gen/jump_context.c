#include <setjmp.h>
#include <upanic.h>
#include "thr_uberdata.h"

extern void __riscv64_longjmp(jmp_buf, int) __NORETURN;
extern int __riscv64_setjmp_finish(jmp_buf);
extern int __riscv64_sigsetjmp_finish(sigjmp_buf, int, greg_t);
extern int __riscv64_getcontext_finish(ucontext_t *, greg_t);
extern int __riscv64_swapcontext_finish(ucontext_t *, const ucontext_t *,
    greg_t);
extern void _longjmp(jmp_buf, int) __NORETURN;
extern void _siglongjmp(sigjmp_buf, int) __NORETURN;

_Static_assert(sizeof (jmp_buf) == 28 * sizeof (greg_t),
    "jmp_buf must match the saved register layout");
_Static_assert(sizeof (ucontext_t) <= sizeof (sigjmp_buf),
    "sigjmp_buf must hold ucontext_t");

int
__riscv64_setjmp_finish(jmp_buf env)
{
	ulwp_t *self = curthread;

	env[_JBLEN - 1] = self == NULL ? 0 : (long)self->ul_siglink;
	return (0);
}

#pragma weak _longjmp = longjmp
void
longjmp(jmp_buf env, int value)
{
	ulwp_t *self = curthread;

	if (self != NULL)
		self->ul_siglink = (ucontext_t *)env[_JBLEN - 1];
	__riscv64_longjmp(env, value == 0 ? 1 : value);
}

int
__riscv64_getcontext_finish(ucontext_t *context, greg_t pc)
{
	context->uc_mcontext.gregs[REG_PC] = pc;
	context->uc_mcontext.gregs[REG_A0] = 0;
	return (0);
}

int
__riscv64_swapcontext_finish(ucontext_t *context, const ucontext_t *next,
    greg_t pc)
{
	(void) __riscv64_getcontext_finish(context, pc);
	return (setcontext(next));
}

int
__riscv64_sigsetjmp_finish(sigjmp_buf env, int savemask, greg_t pc)
{
	ucontext_t *context = (ucontext_t *)env;
	ulwp_t *self = curthread;

	(void) __riscv64_getcontext_finish(context, pc);
	if (!savemask)
		context->uc_flags &= ~UC_SIGMASK;
	if (self != NULL) {
		context->uc_link = self->ul_siglink;
		if (savemask) {
			enter_critical(self);
			context->uc_sigmask = self->ul_sigmask;
			exit_critical(self);
		}
	}
	return (0);
}

#pragma weak _siglongjmp = siglongjmp
void
siglongjmp(sigjmp_buf env, int value)
{
	static const char message[] = "siglongjmp(): setcontext() returned";
	ucontext_t *context = (ucontext_t *)env;

	context->uc_mcontext.gregs[REG_A0] = value == 0 ? 1 : value;
	(void) setcontext(context);
	upanic(message, sizeof (message));
}
