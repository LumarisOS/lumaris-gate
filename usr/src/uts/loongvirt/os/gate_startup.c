#include <sys/autoconf.h>
#include <sys/bootvfs.h>
#include <sys/brand.h>
#include <sys/cmn_err.h>
#include <sys/contract_impl.h>
#include <sys/cpu_event.h>
#include <sys/cpupart.h>
#include <sys/cpuvar.h>
#include <sys/ddi.h>
#include <sys/ddi_implfuncs.h>
#include <sys/disp.h>
#include <sys/la_cpu.h>
#include <sys/la_ddi.h>
#include <sys/la_modstubs.h>
#include <sys/la_platform.h>
#include <sys/lgrp.h>
#include <sys/mman.h>
#include <sys/modctl.h>
#include <sys/pg.h>
#include <sys/proc.h>
#include <sys/privregs.h>
#include <sys/promif.h>
#include <sys/session.h>
#include <sys/spl.h>
#include <sys/sunddi.h>
#include <sys/sysconf.h>
#include <sys/systm.h>
#include <vm/as.h>
#include <vm/page.h>
#include <vm/seg_kp.h>
#include <vm/seg_kpm.h>
#include <vm/seg_map.h>

static struct seg la_kpseg;
static struct seg la_kmapseg;
static boolean_t la_segmap_ready;
struct seg *segkp = &la_kpseg;
struct seg *segkpm;

extern int segkp_fromheap;
extern void i_ddi_init_root(void);
extern void pg_init(void);

static void
la_segmap_init(void)
{
	struct segmap_crargs args = {
		.prot = PROT_READ | PROT_WRITE,
	};

	CTASSERT((LA_SEGMAP_START & MAXBOFFSET) == 0);
	CTASSERT((LA_SEGMAP_SIZE & MAXBOFFSET) == 0);
	kpm_enable = 0;
	segmap_kpm = 0;
	segkmap = &la_kmapseg;
	if (seg_attach(&kas, (caddr_t)LA_SEGMAP_START, LA_SEGMAP_SIZE,
	    segkmap) != 0 || segmap_create(segkmap, &args) != 0)
		panic("startup: cannot create segkmap");
	la_segmap_ready = B_TRUE;
}

boolean_t
la_segmap_fault(struct regs *regs)
{
	const uintptr_t addr = regs->r_badv;
	const uint_t code = LA_ESTAT_ECODE(regs->r_estat);
	faultcode_t error;
	uintptr_t lofault;

	if (!la_segmap_ready || addr < LA_SEGMAP_START || addr >= LA_HEAP_START ||
	    (regs->r_prmd & LA_PRMD_PIE) == 0 || servicing_interrupt() ||
	    (code != LA_ECODE_PIL && code != LA_ECODE_PIS && code != LA_ECODE_PME))
		return (B_FALSE);

	lofault = curthread->t_lofault;
	curthread->t_lofault = 0;
	(void) la_csr_xchg(LA_CSR_CRMD, LA_CRMD_IE, LA_CRMD_IE);
	error = as_fault(kas.a_hat, &kas, (caddr_t)addr, 1,
	    code == LA_ECODE_PME ? F_PROT : F_INVAL,
	    code == LA_ECODE_PIL ? S_READ : S_WRITE);
	(void) la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
	curthread->t_lofault = lofault;
	return (error == 0);
}

void
la_gate_mlsetup(void)
{
	extern struct classfuncs sys_classfuncs;
	cpu_t *cp = CPU;

	t0.t_pri = maxclsyspri - 3;
	t0.t_cpupart = &cp_default;
	t0.t_clfuncs = &sys_classfuncs.thread;
	cp->cpu_idle_thread = &t0;
	lock_set(&t0.t_lock);
	cp->cpu_dispatch_pri = t0.t_pri;
	cp->cpu_flags |= CPU_READY | CPU_ENABLE;
	boot_ncpus = boot_max_ncpus = max_ncpus = 1;
	init_mstate(&t0, LMS_SYSTEM);
	init_cpu_mstate(cp, CMS_SYSTEM);
	cpu_list_init(cp);
	pg_cpu_bootstrap(cp);
	lgrp_init(LGRP_INIT_STAGE1);
}

static void
la_proc0_init(void)
{
	proc_sched = &p0;
	p0.p_pidp = p0.p_pgidp = &pid0;
	p0.p_sessp = &session0;
	pid0.pid_pglink = pid0.pid_pgtail = &p0;
	PTOU(&p0)->u_cmask = CMASK;
	thread_init();
	pid_init();
	contract_init();
	init_pages_pp_maximum();
}

int
console_enter(int busy)
{
	(void) busy;
	return (splzs());
}

void
console_exit(int busy, int spl)
{
	(void) busy;
	splx(spl);
}

void
startup(void)
{
	param_calc(0);
	mod_setup();
	param_init();
	brand_init();
	maxmem = physmem;
	seg_init();
	la_dma_init();

	if (modload("fs", "specfs") == -1)
		panic("Can't load specfs");
	if (modload("fs", "devfs") == -1)
		panic("Can't load devfs");
	if (modload("fs", "dev") == -1)
		panic("Can't load dev");
	if (modload("fs", "procfs") == -1)
		panic("Can't load procfs");
	prom_printf("Lumaris: Gate loaded specfs, devfs, dev and procfs\n");

	dispinit();
	setup_ddi();
	prom_printf("Lumaris: Gate dispatcher and DDI initialized\n");

	AS_LOCK_ENTER(&kas, RW_WRITER);
	segkp_fromheap = 1;
	segkp->s_as = &kas;
	if (segkp_create(segkp) != 0)
		panic("startup: cannot create segkp");
	la_segmap_init();
	AS_LOCK_EXIT(&kas);
	la_proc0_init();
	cpu_intr_alloc(CPU, LOCK_LEVEL);
	(void) la_csr_xchg(LA_CSR_CRMD, LA_CRMD_IE, LA_CRMD_IE);
	cpu_event_init();
	i_ddi_init_root();
	if (ddi_name_to_major("laecam") != (major_t)-1 &&
	    i_ddi_attach_hw_nodes("laecam") != DDI_SUCCESS)
		cmn_err(CE_WARN, "cannot attach the loongvirt PCI host bridge");
}

void
post_startup(void)
{
	(void) mod_sysctl(SYS_FORCELOAD, NULL);
	maxmem = freemem;
	cpu_event_init_cpu(CPU);
	pg_init();
}

void
start_other_cpus(int cprboot)
{
	VERIFY(cprboot == 0 && CPU->cpu_id == 0 && ncpus == 1 && max_ncpus == 1);
	VERIFY((CPU->cpu_flags & CPU_READY) != 0 && CPU->cpu_cyclic != NULL);
	cpu_pause_init();
}

void
release_bootstrap(void)
{
	if (bfs_ops != NULL) {
		kobj_boot_unmountroot();
		bfs_ops = NULL;
	}
}
