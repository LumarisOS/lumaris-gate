#include "thr_uberdata.h"
#include <procfs.h>
#include <sys/stack.h>

extern int getlwpstatus(thread_t, lwpstatus_t *);
extern int putlwpregs(thread_t, prgregset_t);

void
set_curthread(void *thread)
{
	ulwp_t *self = thread;
	void *thread_pointer = self == NULL ? NULL : self + 1;

	__asm__ volatile ("move $tp, %0" :: "r" (thread_pointer) : "memory");
}

void *
setup_top_frame(void *stack, size_t size, ulwp_t *thread)
{
	uintptr_t base = (uintptr_t)stack;
	uintptr_t top;

	(void) thread;
	if (size > UINTPTR_MAX - base)
		return (NULL);
	top = P2ALIGN(base + size, STACK_ALIGN);
	if (top <= base)
		return (NULL);
	return ((void *)top);
}

int
setup_context(ucontext_t *context, void *(*start)(ulwp_t *), ulwp_t *thread,
    caddr_t stack, size_t size)
{
	void *top = setup_top_frame(stack, size, thread);

	if (top == NULL)
		return (ENOMEM);
	(void) memset(context, 0, sizeof (*context));
	context->uc_flags = UC_CPU;
	context->uc_mcontext.gregs[REG_PC] = (greg_t)start;
	context->uc_mcontext.gregs[REG_SP] = (greg_t)top;
	context->uc_mcontext.gregs[REG_A0] = (greg_t)thread;
	context->uc_mcontext.gregs[REG_TP] = (greg_t)(thread + 1);
	context->uc_mcontext.gregs[REG_RA] = (greg_t)_lwp_start;
	return (0);
}

void
getgregs(ulwp_t *thread, gregset_t regs)
{
	lwpstatus_t status;

	if (getlwpstatus(thread->ul_lwpid, &status) != 0) {
		(void) memset(regs, 0, sizeof (gregset_t));
		return;
	}
	regs[REG_RA] = status.pr_reg[REG_RA];
	regs[REG_SP] = status.pr_reg[REG_SP];
	for (int reg = REG_FP; reg <= REG_S8; reg++)
		regs[reg] = status.pr_reg[reg];
	regs[REG_PC] = status.pr_reg[REG_PC];
}

void
setgregs(ulwp_t *thread, gregset_t regs)
{
	lwpstatus_t status;

	if (getlwpstatus(thread->ul_lwpid, &status) != 0)
		return;
	status.pr_reg[REG_RA] = regs[REG_RA];
	status.pr_reg[REG_SP] = regs[REG_SP];
	for (int reg = REG_FP; reg <= REG_S8; reg++)
		status.pr_reg[reg] = regs[reg];
	status.pr_reg[REG_PC] = regs[REG_PC];
	putlwpregs(thread->ul_lwpid, status.pr_reg);
}

void
smt_pause(void)
{
	__asm__ volatile ("nop");
}

void
_fpinherit(ulwp_t *thread)
{
	__asm__ volatile ("movfcsr2gr %0, $fcsr0" : "=r" (thread->ul_fpuenv.fcsr));
}

void *
_thrp_setup(ulwp_t *self)
{
	__asm__ volatile ("movgr2fcsr $fcsr0, %0" ::
	    "r" (self->ul_fpuenv.fcsr) : "memory");
	self->ul_ustack.ss_sp = (void *)(self->ul_stktop - self->ul_stksiz);
	self->ul_ustack.ss_size = self->ul_stksiz;
	self->ul_ustack.ss_flags = 0;
	(void) setustack(&self->ul_ustack);

	update_sched(self);
	tls_setup();
	sigon(self);

	if (self->ul_cancel_pending == 2 && !self->ul_cancel_disabled)
		return (NULL);
	return (self->ul_startpc(self->ul_startarg));
}
