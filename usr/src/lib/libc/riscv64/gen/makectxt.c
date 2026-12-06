#include <sys/stack.h>
#include <errno.h>
#include <stdarg.h>
#include <stdlib.h>
#include <ucontext.h>
#include <upanic.h>

#pragma weak _makecontext = makecontext

static void __NORETURN
resume_context(void)
{
	static const char message[] = "makecontext(): cannot resume uc_link";
	ucontext_t context;

	if (getcontext(&context) == 0)
		(void) setcontext(context.uc_link);
	upanic(message, sizeof (message) - 1);
}

void
makecontext(ucontext_t *context, void (*func)(void), int argc, ...)
{
	greg_t *regs = context->uc_mcontext.gregs;
	uintptr_t base = (uintptr_t)context->uc_stack.ss_sp;
	size_t size = context->uc_stack.ss_size;
	size_t extra = argc > 8 ? (size_t)argc - 8 : 0;
	uintptr_t stack;
	va_list args;

	if (argc < 0 || size > UINTPTR_MAX - base ||
	    extra > size / sizeof (long))
		return;
	stack = (base + size - extra * sizeof (long)) & ~(STACK_ALIGN - 1UL);
	if (stack <= base)
		return;

	regs[REG_PC] = (greg_t)func;
	regs[REG_RA] = (greg_t)resume_context;
	regs[REG_SP] = (greg_t)stack;
	regs[REG_S0] = 0;

	va_start(args, argc);
	for (int index = 0; index < argc; index++) {
		long value = va_arg(args, long);

		if (index < 8)
			regs[REG_A0 + index] = value;
		else
			((long *)stack)[index - 8] = value;
	}
	va_end(args);
}

ucontext_t *
ucontext_alloc(uint32_t flags)
{
	if (flags != 0) {
		errno = EINVAL;
		return (NULL);
	}
	return (calloc(1, sizeof (ucontext_t)));
}

void
ucontext_free(ucontext_t *context)
{
	free(context);
}
