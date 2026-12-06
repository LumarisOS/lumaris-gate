#include <sys/clock.h>
#include <sys/cmn_err.h>
#include <sys/cmt.h>
#include <sys/cpuvar.h>
#include <sys/cpu_event.h>
#include <sys/cyclic_impl.h>
#include <sys/disp.h>
#include <sys/kmem.h>
#include <sys/la_cpu.h>
#include <sys/la_mmu.h>
#include <sys/la_mp.h>
#include <sys/la_mp_probe.h>
#include <sys/pg.h>
#include <sys/pghw.h>
#include <sys/proc.h>
#include <sys/spl.h>
#include <sys/stack.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>
#include <vm/vm_dep.h>

uint64_t la_mp_boot_context[LA_MP_ASID / sizeof (uint64_t) + 1];
uint64_t la_mp_entry_pa;

static processorid_t la_mp_started;

extern void idle(void);
extern void la_cbe_init_cpu(void);

static void
la_mp_cpu_info(cpu_t *cp)
{
	(void) strlcpy(cp->cpu_type_info.pi_processor_type, "LoongArch",
	    sizeof (cp->cpu_type_info.pi_processor_type));
	(void) strlcpy(cp->cpu_type_info.pi_fputypes, "LoongArch",
	    sizeof (cp->cpu_type_info.pi_fputypes));
}

static cpu_t *
la_mp_cpu_setup(processorid_t id)
{
	cpu_t *cp = kmem_zalloc(sizeof (*cp), KM_SLEEP);
	kthread_t *start, *idle_thread;
	void *stack = kmem_alloc(2 * PAGESIZE, KM_SLEEP);

	cp->cpu_id = id;
	cp->cpu_self = cp;
	cp->cpu_vm_data = kmem_zalloc(sizeof (vm_cpu_data_t), KM_SLEEP);
	cp->cpu_m.mcpu_coreid = la_mp_core_id(id);
	cp->cpu_m.mcpu_switch_stack = P2ALIGN((uintptr_t)stack + 2 * PAGESIZE,
	    STACK_ALIGN);
	cp->cpu_flags = CPU_OFFLINE | CPU_QUIESCED | CPU_POWEROFF;
	disp_cpu_init(cp);
	start = thread_create(NULL, 0, NULL, NULL, 0, &p0, TS_STOPPED,
	    maxclsyspri);
	start->t_preempt = 1;
	start->t_bound_cpu = cp;
	start->t_affinitycnt = 1;
	start->t_cpu = cp;
	start->t_disp_queue = cp->cpu_disp;
	THREAD_ONPROC(start, cp);
	lock_set(&start->t_lock);
	cp->cpu_thread = cp->cpu_dispthread = start;
	cp->cpu_dispatch_pri = DISP_PRIO(start);

	idle_thread = thread_create(NULL, PAGESIZE, idle, NULL, 0, &p0,
	    TS_ONPROC, -1);
	idle_thread->t_preempt = 1;
	idle_thread->t_bound_cpu = cp;
	idle_thread->t_affinitycnt = 1;
	idle_thread->t_cpu = cp;
	idle_thread->t_disp_queue = cp->cpu_disp;
	cp->cpu_idle_thread = idle_thread;

	pg_cpu_bootstrap(cp);
	pghw_physid_create(cp);
	cpu_intr_alloc(cp, LOCK_LEVEL);
	la_mp_cpu_info(cp);
	mutex_enter(&cpu_lock);
	cpu_add_unit(cp);
	(void) pg_cpu_init(cp, B_FALSE);
	cpu_set_state(cp);
	cpu_state_change_notify(id, CPU_CONFIG);
	mutex_exit(&cpu_lock);
	return (cp);
}

_Noreturn void
la_mp_startup(void)
{
	cpu_t *cp = CPU;

	VERIFY((la_csr_read(LA_CSR_CPUID) & LA_CPUID_MASK) ==
	    cp->cpu_m.mcpu_coreid);
	la_timer_disarm();
	la_mp_ipi_init();
	la_cbe_init_cpu();
	(void) spl0();
	(void) la_csr_xchg(LA_CSR_CRMD, LA_CRMD_IE, LA_CRMD_IE);
	la_mp_cpu_publish(cp);
	cp->cpu_flags = CPU_RUNNING | CPU_READY | CPU_EXISTS | CPU_OFFLINE;
	cpu_event_init_cpu(cp);
	pg_cmt_cpu_startup(cp);
	curthread->t_preempt = 0;

	mutex_enter(&cpu_lock);
	cp->cpu_flags &= ~CPU_OFFLINE;
	cpu_enable_intr(cp);
	cpu_add_active(cp);
	mutex_exit(&cpu_lock);
	cmn_err(CE_CONT, "?cpu%d: LoongArch core %u online\n", cp->cpu_id,
	    cp->cpu_m.mcpu_coreid);
	__atomic_store_n(&la_mp_started, cp->cpu_id, __ATOMIC_RELEASE);
	thread_exit();
	panic("LoongArch CPU startup thread returned");
}

void
start_other_cpus(int cprboot)
{
	hrtime_t deadline;

	VERIFY(cprboot == 0 && CPU->cpu_id == 0);
	VERIFY((CPU->cpu_flags & CPU_READY) != 0 && CPU->cpu_cyclic != NULL);
	la_mp_cpu_info(CPU);
	cpu_pause_init();
	cyclic_mp_init();
	la_mp_ipi_init();
	la_mp_cpu_publish(CPU);
	if (max_ncpus == 1)
		return;

	affinity_set(CPU_CURRENT);
	la_mp_boot_context[LA_MP_PGDL / 8] = la_csr_read(LA_CSR_PGDL);
	la_mp_boot_context[LA_MP_PGDH / 8] = la_csr_read(LA_CSR_PGDH);
	la_mp_boot_context[LA_MP_PWCL / 8] = la_csr_read(LA_CSR_PWCL);
	la_mp_boot_context[LA_MP_PWCH / 8] = la_csr_read(LA_CSR_PWCH);
	la_mp_boot_context[LA_MP_ASID / 8] = la_csr_read(LA_CSR_ASID);

	for (int id = 1; id < max_ncpus; id++) {
		cpu_t *cp = la_mp_cpu_setup(id);
		kthread_t *start = cp->cpu_thread;

		la_mp_boot_context[LA_MP_THREAD / 8] = (uintptr_t)start;
		la_mp_boot_context[LA_MP_STACK / 8] =
		    P2ALIGN((uintptr_t)start->t_stk - MINFRAME, STACK_ALIGN);
		la_mp_wake(cp->cpu_m.mcpu_coreid, la_mp_entry_pa);
		deadline = gethrtime() + 5 * NANOSEC;
		while (__atomic_load_n(&la_mp_started, __ATOMIC_ACQUIRE) != id) {
			if (gethrtime() >= deadline)
				panic("LoongArch core %u (CPU %d) did not start",
				    cp->cpu_m.mcpu_coreid, id);
			delay(1);
		}

		mutex_enter(&cpu_lock);
		cyclic_online(cp);
		cpu_state_change_notify(id, CPU_SETUP);
		mutex_exit(&cpu_lock);
	}
	affinity_clear();
}
