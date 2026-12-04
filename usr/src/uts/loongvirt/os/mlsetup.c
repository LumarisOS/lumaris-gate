#include <sys/cpuvar.h>
#include <sys/la_cpu.h>
#include <sys/la_platform.h>
#include <sys/klwp.h>
#include <sys/lgrp.h>
#include <sys/privregs.h>
#include <sys/proc.h>
#include <sys/processor.h>
#include <sys/pset.h>
#include <sys/stack.h>
#include <vm/vm_dep.h>
#include <vm/as.h>
#include <vm/seg_kmem.h>

_Alignas(PTR24_ALIGN) kthread_t t0;
cpu_t cpu0;
cpu_t *cpu[NCPU];
#if defined(LA_GATE_MAIN_PROBE)
extern disp_t cpu0_disp;
#else
static disp_t cpu0_disp;
#endif
static vm_cpu_data_t cpu0_vm_data;
static _Alignas(STACK_ALIGN) char cpu0_switch_stack[2 * LA_PAGE_SIZE];

void
la_mlsetup(struct regs *rp)
{
	cpu0.cpu_id = 0;
	cpu0.cpu_seqid = 0;
	cpu0.cpu_self = &cpu0;
	cpu0.cpu_thread = &t0;
	cpu0.cpu_lwp = &lwp0;
	cpu0.cpu_dispthread = &t0;
	cpu0.cpu_disp = &cpu0_disp;
	cpu0.cpu_vm_data = &cpu0_vm_data;
	cpu0.cpu_flags = CPU_EXISTS | CPU_RUNNING;
	cpu0.cpu_m.mcpu_coreid = la_csr_read(LA_CSR_CPUID);
	cpu0.cpu_m.mcpu_switch_stack = (uintptr_t)(cpu0_switch_stack +
	    sizeof (cpu0_switch_stack));
	cpu0_disp.disp_cpu = &cpu0;
	cpu[0] = &cpu0;

	t0.t_stk = (caddr_t)rp;
	t0.t_stkbase = la_boot_stack;
	t0.t_procp = &p0;
	t0.t_plockp = &p0lock.pl_lock;
	t0.t_lwp = &lwp0;
	t0.t_schedflag = TS_LOAD | TS_DONT_SWAP;
	t0.t_forw = &t0;
	t0.t_back = &t0;
	t0.t_next = &t0;
	t0.t_prev = &t0;
	t0.t_cpu = &cpu0;
	t0.t_disp_queue = &cpu0_disp;
	t0.t_bind_cpu = PBIND_NONE;
	t0.t_bind_pset = PS_NONE;
	t0.t_preempt = 1;
	t0.t_tid = 1;
	lwp0.lwp_thread = &t0;
	lwp0.lwp_procp = &p0;
	lwp0.lwp_regs = rp;
	p0.p_stat = SRUN;
	p0.p_flag = SSYS;
	p0.p_tlist = &t0;
	p0.p_as = &kas;
	p0.p_lockp = &p0lock;
	p0.p_lwpcnt = p0.p_lwprcnt = p0.p_lwpid = 1;
	p0.p_t1_lgrpid = p0.p_tr_lgrpid = LGRP_NONE;
	rp->r_sp = (uintptr_t)la_boot_stack_top;
	rp->r_tp = (uintptr_t)&t0;
	THREAD_ONPROC(&t0, &cpu0);
	__asm__ volatile ("move $tp, %0" :: "r" (&t0) : "tp", "memory");
	if (curthread != &t0 || CPU != cpu[0] || CPU->cpu_thread != curthread ||
	    CPU->cpu_lwp != &lwp0 ||
	    ttoproc(curthread) != &p0 || ttolwp(curthread)->lwp_regs != rp)
		la_boot_fail("boot CPU/thread/process binding");
}
