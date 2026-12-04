#include <stddef.h>
#include <sys/cmn_err.h>
#include <sys/la_thread.h>
#include <sys/proc.h>
#include <sys/stack.h>
#include <sys/systm.h>

typedef struct la_thread_frame {
	caddr_t arg;
	size_t len;
	void (*proc)();
	uintptr_t pad;
} la_thread_frame_t;

_Static_assert(offsetof(la_thread_frame_t, arg) == LA_THREAD_ARG, "arg");
_Static_assert(offsetof(la_thread_frame_t, len) == LA_THREAD_LEN, "len");
_Static_assert(offsetof(la_thread_frame_t, proc) == LA_THREAD_PROC, "proc");
_Static_assert(sizeof (la_thread_frame_t) == LA_THREAD_FRAME_SIZE, "frame");
_Static_assert(LA_THREAD_FRAME_SIZE % STACK_ALIGN == 0, "stack alignment");

extern void la_thread_start(void);

caddr_t
thread_stk_init(caddr_t stack)
{
	ASSERT(((uintptr_t)stack & (STACK_ALIGN - 1)) == 0);
	return (stack - SA(MINFRAME));
}

void
thread_load(kthread_t *thread, void (*proc)(), caddr_t arg, size_t len)
{
	uintptr_t top = (uintptr_t)thread->t_stk;
	uintptr_t base = (uintptr_t)thread->t_stkbase;
	size_t space;
	la_thread_frame_t *frame;

	if ((top & (STACK_ALIGN - 1)) != 0 || top < base ||
	    top - base < sizeof (*frame))
		panic("thread_load: invalid LoongArch kernel stack");
	space = top - base - sizeof (*frame);
	if (len != 0) {
		if (arg == NULL || len > (space & ~(STACK_ALIGN - 1UL)))
			panic("thread_load: argument does not fit on kernel stack");
		top -= SA(len);
		bcopy(arg, (void *)top, len);
		arg = (caddr_t)top;
	}
	frame = (la_thread_frame_t *)(top - sizeof (*frame));
	*frame = (la_thread_frame_t){ .arg = arg, .len = len, .proc = proc };
	bzero(&thread->t_pcb, sizeof (thread->t_pcb));
	thread->t_sp = (uintptr_t)frame;
	thread->t_pc = (uintptr_t)la_thread_start;
}
