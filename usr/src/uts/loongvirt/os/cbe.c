#include <sys/clock.h>
#include <sys/clock_impl.h>
#include <sys/cmn_err.h>
#include <sys/cpuvar.h>
#include <sys/cyclic.h>
#include <sys/cyclic_impl.h>
#include <sys/ddi_periodic.h>
#include <sys/la_cpu.h>
#include <sys/la_mp.h>
#include <sys/la_platform.h>
#include <sys/spl.h>
#include <sys/systm.h>

extern void softint(void);
extern int one_sec;
extern void av_dispatch_softvect(uint_t);

static boolean_t lbolt_request;
static void la_cbe_softdispatch(int);

static void
la_cbe_hres_tick(void *arg)
{
	(void) arg;
	if (la_hres_tick())
		one_sec = 1;
	dtrace_hres_tick();
}

static void
la_cbe_fire(void)
{
	cyclic_fire(CPU);
}

static void
la_cbe_softlevel(int pil)
{
	uint32_t mask = 1U << pil;
	uint32_t periodic = __atomic_fetch_and(&CPU->cpu_m.mcpu_periodic_pending,
	    ~mask, __ATOMIC_ACQUIRE);

	if (pil == CBE_LOCK_PIL) {
		cyclic_softint(CPU, CY_LOCK_LEVEL);
		if (__atomic_exchange_n(&lbolt_request, B_FALSE, __ATOMIC_ACQUIRE))
			(void) lbolt_ev_to_cyclic(NULL, NULL);
	} else if (pil == CBE_LOW_PIL) {
		cyclic_softint(CPU, CY_LOW_LEVEL);
	}
	if (periodic & mask)
		ddi_periodic_softintr(pil);
	av_dispatch_softvect(pil);
	if (pil == 1)
		softint();
}

void
lbolt_softint_add(void)
{
	VERIFY(CPU->cpu_m.mcpu_softint_handler == la_cbe_softdispatch);
}

void
lbolt_softint_post(void)
{
	__atomic_store_n(&lbolt_request, B_TRUE, __ATOMIC_RELEASE);
	la_softint_post(CBE_LOCK_PIL);
}

static void
la_cbe_softdispatch(int pil)
{
	la_intr_thread(pil, la_cbe_softlevel);
}

void
sir_on(int pil)
{
	uint64_t mode = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);

	__atomic_fetch_or(&CPU->cpu_m.mcpu_periodic_pending, 1U << pil,
	    __ATOMIC_RELEASE);
	la_softint_post(pil);
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
}

void
siron(void)
{
	la_softint_post(1);
}

void
kdi_siron(void)
{
	siron();
}

void
siron_poke_cpu(cpuset_t targets)
{
	for (int id = 0; id < max_ncpus; id++) {
		if (CPU_IN_SET(targets, id) && cpu[id] != NULL) {
			if (cpu[id] == CPU)
				siron();
			else
				la_mp_softint(cpu[id], 1);
		}
	}
}

static cyb_arg_t
la_cbe_configure(cpu_t *cp)
{
	return (cp);
}

static void
la_cbe_unconfigure(cyb_arg_t arg)
{
	cpu_t *cp = arg;

	VERIFY(cp->cpu_m.mcpu_timer_handler == NULL);
}

static void
la_cbe_reset(cyb_arg_t arg)
{
	VERIFY(arg == CPU);
	la_timer_disarm();
}

static void
la_cbe_enable(cyb_arg_t arg)
{
	VERIFY(arg == CPU);
	la_timer_set_handler(la_cbe_fire);
}

static void
la_cbe_disable(cyb_arg_t arg)
{
	VERIFY(arg == CPU);
	la_timer_set_handler(NULL);
}

static void
la_cbe_reprogram(cyb_arg_t arg, hrtime_t deadline)
{
	VERIFY(arg == CPU);
	if (deadline == CY_INFINITY)
		la_timer_disarm();
	else
		la_timer_arm(deadline);
}

static void
la_cbe_softint(cyb_arg_t arg, cyc_level_t level)
{
	VERIFY(arg == CPU && (level == CY_LOW_LEVEL || level == CY_LOCK_LEVEL));
	la_softint_post(level == CY_LOCK_LEVEL ? CBE_LOCK_PIL : CBE_LOW_PIL);
}

static cyc_cookie_t
la_cbe_set_level(cyb_arg_t arg, cyc_level_t level)
{
	VERIFY(arg == CPU);
	switch (level) {
	case CY_HIGH_LEVEL:
		return (splr(CBE_HIGH_PIL));
	case CY_LOCK_LEVEL:
		return (splr(CBE_LOCK_PIL));
	case CY_LOW_LEVEL:
		return (splr(CBE_LOW_PIL));
	default:
		panic("LoongArch cyclic: invalid level %d", level);
	}
}

static void
la_cbe_restore_level(cyb_arg_t arg, cyc_cookie_t cookie)
{
	VERIFY(arg == CPU);
	splx(cookie);
}

static void
la_cbe_xcall(cyb_arg_t arg, cpu_t *dest, cyc_func_t func, void *farg)
{
	(void) arg;
	la_mp_xcall(dest, func, farg);
}

void
cbe_init_pre(void)
{
	la_timer_disarm();
}

void
la_cbe_init_cpu(void)
{
	la_softint_set_handler(la_cbe_softdispatch);
}

void
cbe_init(void)
{
	cyc_handler_t wall_handler = {
		.cyh_func = la_cbe_hres_tick,
		.cyh_level = CY_HIGH_LEVEL
	};
	cyc_time_t wall_time = {
		.cyt_interval = nsec_per_tick
	};
	cyc_backend_t backend = {
		.cyb_configure = la_cbe_configure,
		.cyb_unconfigure = la_cbe_unconfigure,
		.cyb_enable = la_cbe_enable,
		.cyb_disable = la_cbe_disable,
		.cyb_reprogram = la_cbe_reprogram,
		.cyb_softint = la_cbe_softint,
		.cyb_set_level = la_cbe_set_level,
		.cyb_restore_level = la_cbe_restore_level,
		.cyb_xcall = la_cbe_xcall,
		.cyb_suspend = la_cbe_reset,
		.cyb_resume = la_cbe_reset
	};

	VERIFY(CPU->cpu_intr_thread != NULL);
	la_hres_init();
	la_cbe_init_cpu();
	mutex_enter(&cpu_lock);
	cyclic_init(&backend, la_timer_resolution());
	(void) cyclic_add(&wall_handler, &wall_time);
	mutex_exit(&cpu_lock);
}
