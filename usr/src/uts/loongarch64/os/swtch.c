#include <sys/cpuvar.h>
#include <sys/disp.h>
#include <sys/la_cpu.h>
#include <sys/la_thread.h>
#include <sys/proc.h>
#include <sys/sdt.h>
#include <sys/spl.h>
#include <sys/systm.h>
#include <vm/as.h>
#include <vm/hat.h>

extern void reapq_add(kthread_t *);

void
thread_onproc(kthread_t *thread, cpu_t *cp)
{
	thread->t_state = TS_ONPROC;
	__atomic_store_n(&thread->t_lockp, &cp->cpu_thread_lock, __ATOMIC_RELEASE);
}

static _Noreturn void
la_resume_return(kthread_t *next)
{
	if ((next->t_flag & T_INTR_THREAD) != 0)
		next->t_intr_start = gethrtime_unscaled();
	DTRACE_SCHED(on__cpu);
	(void) spl0();
	longjmp(&next->t_pcb);
}

static _Noreturn void
la_resume_on_thread(kthread_t *prev, kthread_t *next, uint64_t unused)
{
	(void) prev;
	(void) unused;
	restorectx(next);
	restorepctx(ttoproc(next));
	la_resume_return(next);
}

static _Noreturn void
la_resume_from_idle(kthread_t *next)
{
	cpu_t *cp = CPU;
	struct as *as = ttoproc(next)->p_as;

	lock_set(&next->t_lock);
	hat_setup(as->a_hat, HAT_ALLOC);
	next->t_cpu = cp;
	cp->cpu_thread = next;
	cp->cpu_lwp = ttolwp(next);
	la_switch_stack(next, next->t_sp, la_resume_on_thread, NULL, next, 0);
}

static _Noreturn void
la_resume_release(kthread_t *prev, kthread_t *next, uint64_t unused)
{
	(void) unused;
	lock_clear(&prev->t_lock);
	la_resume_from_idle(next);
}

static _Noreturn void
la_resume_reap(kthread_t *prev, kthread_t *next, uint64_t unused)
{
	(void) unused;
	reapq_add(prev);
	la_resume_from_idle(next);
}

static _Noreturn void
la_resume_on_idle(kthread_t *prev, kthread_t *next, la_switch_func_t *func)
{
	cpu_t *cp = CPU;
	kthread_t *idle = cp->cpu_idle_thread;

	VERIFY(idle != NULL && cp->cpu_m.mcpu_switch_stack != 0 &&
	    next->t_sp != 0);
	(void) la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
	cp->cpu_thread = idle;
	cp->cpu_lwp = NULL;
	la_switch_stack(idle, cp->cpu_m.mcpu_switch_stack, func, prev, next,
	    0);
}

void
resume(kthread_t *next)
{
	kthread_t *prev = curthread;
	const uint64_t mode = la_csr_read(LA_CSR_CRMD);

	if (setjmp(&prev->t_pcb) != 0) {
		(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
		return;
	}
	DTRACE_SCHED(off__cpu);
	savectx(prev);
	savepctx(ttoproc(prev));
	la_resume_on_idle(prev, next, la_resume_release);
}

void
resume_from_zombie(kthread_t *next)
{
	DTRACE_SCHED(off__cpu);
	la_resume_on_idle(curthread, next, la_resume_reap);
}

static _Noreturn void
la_resume_interrupted(kthread_t *prev, kthread_t *next, uint64_t unused)
{
	(void) unused;
	lock_clear(&prev->t_lock);
	la_resume_return(next);
}

void
resume_from_intr(kthread_t *next)
{
	kthread_t *prev = curthread;
	const uint64_t mode = la_csr_read(LA_CSR_CRMD);

	if (setjmp(&prev->t_pcb) != 0) {
		(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
		return;
	}
	VERIFY(next->t_sp != 0 && LOCK_HELD(&next->t_lock));
	DTRACE_SCHED(off__cpu);
	(void) la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
	CPU->cpu_thread = next;
	CPU->cpu_lwp = ttolwp(next);
	la_switch_stack(next, next->t_sp, la_resume_interrupted, prev, next, 0);
}
