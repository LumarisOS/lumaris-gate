#include <sys/cpuvar.h>
#include <sys/cmn_err.h>
#include <sys/disp.h>
#include <sys/la_platform.h>
#include <sys/promif.h>
#include <sys/proc.h>
#include <sys/spl.h>
#include <sys/stack.h>
#include <sys/systm.h>

static _Alignas(STACK_ALIGN) char worker_stack[2 * LA_PAGE_SIZE];
static _Alignas(STACK_ALIGN) char idle_stack[2 * LA_PAGE_SIZE];
static _Alignas(PTR24_ALIGN) kthread_t worker;
static _Alignas(PTR24_ALIGN) kthread_t idle;
static kthread_t *initial;
static unsigned runs;
static unsigned idle_runs;
static int initial_ie;

static _Noreturn void
switch_test_idle(void)
{
	volatile uintptr_t sentinel = (uintptr_t)&idle;
	uintptr_t stack = (uintptr_t)&sentinel;

	for (unsigned count = 1; count <= 2; count++) {
		if (curthread != &idle || CPU->cpu_thread != &idle ||
		    CPU->cpu_lwp != NULL || !LOCK_HELD(&idle.t_lock) ||
		    LOCK_HELD(&initial->t_lock) || LOCK_HELD(&worker.t_lock) ||
		    getpil() != 0 || interrupts_enabled() != initial_ie ||
		    stack < (uintptr_t)idle_stack ||
		    stack >= (uintptr_t)(idle_stack + sizeof (idle_stack)) ||
		    sentinel != (uintptr_t)&idle)
			la_boot_fail("resume onto idle thread stack");
		idle_runs++;
		(void) splhigh();
		resume(&worker);
		if (curthread != &idle || !LOCK_HELD(&idle.t_lock) ||
		    LOCK_HELD(&worker.t_lock) || sentinel != (uintptr_t)&idle ||
		    runs != count)
			la_boot_fail("resume back to the idle thread");
		(void) splhigh();
		resume(initial);
	}
	la_boot_fail("resume restarted retired idle test");
}

static _Noreturn void
switch_test_worker(void)
{
	volatile uintptr_t sentinel = (uintptr_t)&worker;
	uintptr_t stack = (uintptr_t)&sentinel;

	for (unsigned count = 0; count != 2; count++) {
		if (curthread != &worker || CPU->cpu_thread != &worker ||
		    CPU->cpu_lwp != NULL || !LOCK_HELD(&worker.t_lock) ||
		    LOCK_HELD(&initial->t_lock) || LOCK_HELD(&idle.t_lock) ||
		    getpil() != 0 ||
		    interrupts_enabled() != initial_ie ||
		    stack < (uintptr_t)worker_stack ||
		    stack >= (uintptr_t)(worker_stack + sizeof (worker_stack)) ||
		    sentinel != (uintptr_t)&worker)
			la_boot_fail("resume onto worker stack");
		runs++;
		(void) splhigh();
		resume(&idle);
	}
	la_boot_fail("resume restarted retired switch test");
}

void
la_boot_switch_test(void)
{
	cpu_t *cp = CPU;
	klwp_t *lwp = cp->cpu_lwp;
	kthread_t *saved_idle = cp->cpu_idle_thread;
	int saved_pil = getpil();
	label_t saved_context;
	boolean_t held;

	initial = curthread;
	saved_context = initial->t_pcb;
	held = LOCK_HELD(&initial->t_lock);
	initial_ie = interrupts_enabled();
	idle.t_cpu = worker.t_cpu = cp;
	idle.t_procp = worker.t_procp = ttoproc(initial);
	idle.t_sp = (uintptr_t)(idle_stack + sizeof (idle_stack));
	idle.t_pc = (uintptr_t)switch_test_idle;
	worker.t_sp = (uintptr_t)(worker_stack + sizeof (worker_stack));
	worker.t_pc = (uintptr_t)switch_test_worker;
	cp->cpu_idle_thread = &idle;
	if (!held)
		lock_set(&initial->t_lock);
	for (unsigned count = 1; count <= 2; count++) {
		(void) splhigh();
		resume(&idle);
		if (runs != count || idle_runs != count || curthread != initial ||
		    cp->cpu_thread != initial || cp->cpu_lwp != lwp ||
		    !LOCK_HELD(&initial->t_lock) || LOCK_HELD(&worker.t_lock) ||
		    LOCK_HELD(&idle.t_lock) ||
		    getpil() != 0 || interrupts_enabled() != initial_ie)
			la_boot_fail("resume back to the boot thread");
	}
	if (!held)
		lock_clear(&initial->t_lock);
	cp->cpu_idle_thread = saved_idle;
	initial->t_pcb = saved_context;
	splx(saved_pil);
	prom_printf("Lumaris: kernel resume across worker and idle stacks OK\n");
}
