#include <sys/clock.h>
#include <sys/cmn_err.h>
#include <sys/cpuvar.h>
#include <sys/disp.h>
#include <sys/errno.h>
#include <sys/ftrace.h>
#include <sys/kstat.h>
#include <sys/la_cpu.h>
#include <sys/la_ddi.h>
#include <sys/la_platform.h>
#include <sys/la_thread.h>
#include <sys/pool_pset.h>
#include <sys/smp_impldefs.h>
#include <sys/spl.h>
#include <sys/stack.h>
#include <sys/sunddi.h>
#include <sys/systm.h>
#include <sys/zone.h>

extern pri_t intr_pri;
int ignore_kernel_preemption;

static int
la_softlvl_to_vect(int pil)
{
	(void) pil;
	return (-1);
}

extern void av_dispatch_autovect(uint_t);

static void
la_device_autovec(int pil)
{
	(void) pil;
	for (uint32_t pending = la_device_pending(); pending != 0;
	    pending &= pending - 1)
		av_dispatch_autovect(lowbit(pending) - 1);
}

static void
la_device_dispatch(int pil)
{
	la_intr_thread(pil, la_device_autovec);
}

static int
la_nexus_intr_mask(int vector, int pil, int minimum, int maximum)
{
	(void) pil;
	(void) minimum;
	if (vector == LA_UART_IRQ || (vector >= LA_PCIE_IRQ_BASE &&
	    vector < LA_PCIE_IRQ_BASE + LA_PCIE_IRQ_COUNT))
		la_device_set_intr(vector, la_device_dispatch, maximum != 0);
	return (0);
}

int
la_fixed_intr_op(dev_info_t *child, ddi_intr_op_t op,
    ddi_intr_handle_impl_t *handle, void *result, uint_t vector)
{
	if (op == DDI_INTROP_SUPPORTED_TYPES) {
		*(int *)result = DDI_INTR_TYPE_FIXED;
		return (DDI_SUCCESS);
	}
	if (handle->ih_type != DDI_INTR_TYPE_FIXED || handle->ih_inum != 0)
		return (DDI_FAILURE);

	switch (op) {
	case DDI_INTROP_NINTRS:
	case DDI_INTROP_NAVAIL:
		*(int *)result = 1;
		return (DDI_SUCCESS);
	case DDI_INTROP_ALLOC:
		if (handle->ih_scratch1 != 1)
			return (DDI_FAILURE);
		*(int *)result = 1;
		return (DDI_SUCCESS);
	case DDI_INTROP_GETPRI:
		*(uint_t *)result = LA_DEVICE_PIL;
		return (DDI_SUCCESS);
	case DDI_INTROP_GETCAP:
		*(int *)result = DDI_INTR_FLAG_LEVEL;
		return (DDI_SUCCESS);
	case DDI_INTROP_ADDISR:
	case DDI_INTROP_REMISR:
	case DDI_INTROP_FREE:
		return (DDI_SUCCESS);
	case DDI_INTROP_ENABLE:
		return (add_avintr(handle, LA_DEVICE_PIL, handle->ih_cb_func,
		    ddi_get_name(child), vector, handle->ih_cb_arg1,
		    handle->ih_cb_arg2, NULL, child) ?
		    DDI_SUCCESS : DDI_FAILURE);
	case DDI_INTROP_DISABLE:
		rem_avintr(handle, LA_DEVICE_PIL, handle->ih_cb_func, vector);
		return (DDI_SUCCESS);
	default:
		return (DDI_FAILURE);
	}
}

int (*addintr)(void *, int, avfunc, char *, int, caddr_t, caddr_t,
    uint64_t *, dev_info_t *);
void (*remintr)(void *, int, avfunc, int);
int (*addspl)(int, int, int, int) = la_nexus_intr_mask;
int (*delspl)(int, int, int, int) = la_nexus_intr_mask;
int (*slvltovect)(int) = la_softlvl_to_vect;

int
cpu_kstat_intrstat_update(kstat_t *kstat, int rw)
{
	kstat_named_t *entries = kstat->ks_data;
	cpu_t *cpu = kstat->ks_private;

	if (rw == KSTAT_WRITE)
		return (EACCES);
	for (int pil = 1; pil <= PIL_MAX; pil++) {
		hrtime_t elapsed = cpu->cpu_m.mcpu_intrstat[pil];
		scalehrtime(&elapsed);
		entries++->value.ui64 = elapsed;
		entries++->value.ui64 = cpu->cpu_stats.sys.intr[pil - 1];
	}
	return (0);
}

void
cpu_create_intrstat(cpu_t *cpu)
{
	zoneid_t zone = pool_pset_enabled() ? GLOBAL_ZONEID : ALL_ZONES;
	kstat_t *kstat;
	kstat_named_t *entries;
	char name[KSTAT_STRLEN];

	ASSERT(MUTEX_HELD(&cpu_lock));
	kstat = kstat_create_zone("cpu", cpu->cpu_id, "intrstat", "misc",
	    KSTAT_TYPE_NAMED, 2 * PIL_MAX, 0, zone);
	if (kstat == NULL)
		return;
	kstat->ks_update = cpu_kstat_intrstat_update;
	kstat->ks_private = cpu;
	entries = kstat->ks_data;
	for (int pil = 1; pil <= PIL_MAX; pil++) {
		(void) snprintf(name, sizeof (name), "level-%d-time", pil);
		kstat_named_init(entries++, name, KSTAT_DATA_UINT64);
		(void) snprintf(name, sizeof (name), "level-%d-count", pil);
		kstat_named_init(entries++, name, KSTAT_DATA_UINT64);
	}
	kstat_install(kstat);
}

void
cpu_delete_intrstat(cpu_t *cpu)
{
	kstat_delete_byname_zone("cpu", cpu->cpu_id, "intrstat", ALL_ZONES);
}

ftrace_icookie_t
ftrace_interrupt_disable(void)
{
	return (la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE) & LA_CRMD_IE);
}

void
ftrace_interrupt_enable(ftrace_icookie_t previous)
{
	(void) la_csr_xchg(LA_CSR_CRMD, previous, LA_CRMD_IE);
}

void
kpreempt(int asyncspl)
{
	kthread_t *thread = curthread;

	(void) asyncspl;
	while (CPU->cpu_kprunrun != 0) {
		if (ignore_kernel_preemption || thread->t_preempt != 0 ||
		    thread->t_state != TS_ONPROC ||
		    thread->t_disp_queue != CPU->cpu_disp ||
		    getpil() >= DISP_LEVEL || !interrupts_enabled()) {
			aston(CPU->cpu_dispthread);
			return;
		}
		thread->t_preempt++;
		preempt();
		thread->t_preempt--;
	}
}

void
set_base_spl(void)
{
	uint64_t mode = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
	cpu_t *cp = CPU;
	uint_t active = cp->cpu_intr_actv & ((1U << (PIL_MAX + 1)) - 1);

	cp->cpu_base_spl = active == 0 ? 0 : highbit(active) - 1;
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
}

static void
la_intr_account(cpu_t *cp, kthread_t *thread)
{
	if (thread->t_intr_start != 0) {
		hrtime_t elapsed = gethrtime_unscaled() - thread->t_intr_start;
		cp->cpu_intracct[cp->cpu_mstate] += elapsed;
		cp->cpu_m.mcpu_intrstat[thread->t_pil] += elapsed;
		thread->t_intr_start = 0;
	}
}

uint64_t
intr_get_time(void)
{
	uint64_t mode = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
	kthread_t *thread = curthread;
	const hrtime_t start = thread->t_intr_start;
	const hrtime_t now = gethrtime_unscaled();
	const hrtime_t elapsed = start == 0 ? 0 : now - start;

	VERIFY((thread->t_flag & T_INTR_THREAD) != 0);
	CPU->cpu_intracct[CPU->cpu_mstate] += elapsed;
	CPU->cpu_m.mcpu_intrstat[thread->t_pil] += elapsed;
	thread->t_intr_start = now;
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
	return (elapsed);
}

void
cpu_intr_swtch_enter(kthread_t *thread)
{
	uint64_t mode = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);

	la_intr_account(CPU, thread);
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
}

void
cpu_intr_swtch_exit(kthread_t *thread)
{
	uint64_t mode = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);

	thread->t_intr_start = gethrtime_unscaled();
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
}

int
intr_passivate(kthread_t *intr, kthread_t *pinned)
{
	VERIFY(intr == curthread && pinned->t_sp != 0);
	return (intr->t_pil);
}

static _Noreturn void
la_intr_return(kthread_t *intr, kthread_t *pinned, uint64_t unused)
{
	(void) unused;
	lock_clear(&intr->t_lock);
	if ((pinned->t_flag & T_INTR_THREAD) != 0)
		pinned->t_intr_start = gethrtime_unscaled();
	longjmp(&pinned->t_pcb);
}

static _Noreturn void
la_intr_run(kthread_t *intr, kthread_t *unused, uint64_t handler_address)
{
	void (*handler)(int) = (void (*)(int))(uintptr_t)handler_address;
	kthread_t *pinned;
	int pil = intr->t_pil;
	cpu_t *cp = CPU;

	(void) unused;
	(void) la_csr_xchg(LA_CSR_CRMD, LA_CRMD_IE, LA_CRMD_IE);
	handler(pil);
	(void) la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
	VERIFY(curthread == intr && CPU == cp);
	pinned = intr->t_intr;
	la_intr_account(cp, intr);
	cp->cpu_stats.sys.intr[pil - 1]++;
	cp->cpu_intr_actv &= ~(1U << pil);
	intr->t_intr = NULL;
	intr->t_lwp = NULL;
	THREAD_FREEINTR(intr, cp);
	intr->t_link = cp->cpu_intr_thread;
	cp->cpu_intr_thread = intr;

	if (pinned != NULL) {
		cp->cpu_thread = pinned;
		cp->cpu_lwp = pinned->t_lwp;
		la_switch_stack(pinned, pinned->t_sp, la_intr_return, intr,
		    pinned, 0);
	}

	set_base_spl();
	(void) splhigh();
	(void) la_csr_xchg(LA_CSR_CRMD, LA_CRMD_IE, LA_CRMD_IE);
	swtch();
	panic("LoongArch interrupt thread resumed after completion");
}

void
la_intr_thread(int pil, void (*handler)(int))
{
	cpu_t *cp = CPU;
	kthread_t *pinned = curthread;
	kthread_t *intr = cp->cpu_intr_thread;
	label_t previous_context = pinned->t_pcb;

	VERIFY(!interrupts_enabled() && getpil() == pil &&
	    pil > 0 && pil <= LOCK_LEVEL && intr != NULL &&
	    (cp->cpu_intr_actv & (1U << pil)) == 0);
	if (setjmp(&pinned->t_pcb) != 0) {
		pinned->t_pcb = previous_context;
		return;
	}

	cp->cpu_intr_thread = intr->t_link;
	intr->t_link = NULL;
	intr->t_intr = pinned;
	intr->t_lwp = pinned->t_lwp;
	intr->t_pil = pil;
	intr->t_pri = intr_pri + pil;
	if ((pinned->t_flag & T_INTR_THREAD) != 0)
		la_intr_account(cp, pinned);
	intr->t_intr_start = gethrtime_unscaled();
	VERIFY(!LOCK_HELD(&intr->t_lock));
	lock_set(&intr->t_lock);
	THREAD_ONPROC(intr, cp);
	cp->cpu_intr_actv |= 1U << pil;
	cp->cpu_thread = intr;
	la_switch_stack(intr, SA((uintptr_t)intr->t_stk), la_intr_run,
	    intr, NULL, (uintptr_t)handler);
}
