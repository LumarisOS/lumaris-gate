#include <sys/bitmap.h>
#include <sys/clock.h>
#include <sys/cmn_err.h>
#include <sys/condvar_impl.h>
#include <sys/cpuvar.h>
#include <sys/dumphdr.h>
#include <sys/dtrace.h>
#include <sys/kobj.h>
#include <sys/la_cpu.h>
#include <sys/la_platform.h>
#include <sys/lgrp.h>
#include <sys/mem_cage.h>
#include <sys/memlist.h>
#include <sys/promif.h>
#include <sys/rwlock_impl.h>
#include <sys/systm.h>
#include <sys/sysmacros.h>
#include <sys/taskq.h>
#include <sys/vmsystm.h>
#include <sys/vnode.h>
#include <sys/fs/swapnode.h>
#include <vm/hat.h>
#include <vm/page.h>
#include <vm/seg_kp.h>

struct seg *segkmap;
#if !defined(LA_GATE_MAIN_PROBE)
char *volatile panicstr;
kthread_t *panic_thread;
volatile int quiesce_active;
cred_t *kcred;
int max_ncpus = 1;
int segkp_fromheap;
struct seg *segkp;
ulong_t *segkp_bitmap;
pgcnt_t nscan, desscan, minfree, needfree, throttlefree, pageout_reserve;
pgcnt_t swapfs_minfree;
vnode_t retired_pages;
int dump_timeout, dump_timeleft;
#endif

static uint64_t counter_frequency;
static uint64_t counter_start;

void
la_early_time_init(void)
{
	uint64_t base = la_cpucfg(4);
	uint32_t ratio = la_cpucfg(5);
	uint32_t divisor = ratio >> 16;

	if (divisor == 0)
		la_boot_fail("stable counter divisor is zero");
	counter_frequency = base * (ratio & 0xffff) / divisor;
	if (counter_frequency == 0 || counter_frequency > UINT32_MAX)
		la_boot_fail("unsupported stable counter frequency");
	counter_start = la_rdtime();
}

hrtime_t
gethrtime(void)
{
	uint64_t ticks = la_rdtime() - counter_start;

	return ((ticks / counter_frequency) * NANOSEC +
	    (ticks % counter_frequency) * NANOSEC / counter_frequency);
}

uint64_t
la_timer_delta_ticks(hrtime_t deadline, uint64_t limit)
{
	hrtime_t now = gethrtime();
	uint64_t remaining, seconds, ticks, fraction;

	if (deadline <= now)
		return (LA_TCFG_ALIGN);
	remaining = deadline - now;
	seconds = remaining / NANOSEC;
	if (seconds > limit / counter_frequency)
		return (limit);
	ticks = seconds * counter_frequency;
	fraction = ((remaining % NANOSEC) * counter_frequency + NANOSEC - 1) /
	    NANOSEC;
	if (fraction >= limit - ticks)
		return (limit);
	return (P2ROUNDUP(ticks + fraction, LA_TCFG_ALIGN));
}

hrtime_t
la_timer_resolution(void)
{
	return ((LA_TCFG_ALIGN * NANOSEC + counter_frequency - 1) /
	    counter_frequency);
}

hrtime_t
gethrtime_unscaled(void)
{
	return (gethrtime());
}

hrtime_t
gethrtime_waitfree(void)
{
	return (gethrtime());
}

hrtime_t
dtrace_gethrtime(void)
{
	return (gethrtime());
}

dtrace_icookie_t
dtrace_interrupt_disable(void)
{
	return (la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE) & LA_CRMD_IE);
}

void
dtrace_interrupt_enable(dtrace_icookie_t cookie)
{
	(void) la_csr_xchg(LA_CSR_CRMD, cookie, LA_CRMD_IE);
}

void
drv_usecwait(clock_t usec)
{
	hrtime_t start = gethrtime();
	uint64_t delay;

	if (usec <= 0)
		return;
	delay = usec > INT64_MAX / USEC2NSEC(1) ? INT64_MAX : USEC2NSEC(usec);
	while ((uint64_t)(gethrtime() - start) < delay)
		;
}

void
scalehrtime(hrtime_t *time)
{
	(void) time;
}

#if !defined(LA_GATE_MAIN_PROBE)
clock_t
ddi_get_lbolt(void)
{
	return (gethrtime() / (NANOSEC / hz));
}
#endif

int
getpcstack(pc_t *stack, int limit)
{
	if (limit <= 0)
		return (0);
	stack[0] = (pc_t)__builtin_return_address(0);
	return (1);
}

#if !defined(LA_GATE_MAIN_PROBE)
void
assfail(const char *expr, const char *file, int line)
{
	panic("assertion failed: %s, %s:%d", expr, file, line);
}

void
assfail3(const char *expr, uintmax_t left, const char *op, uintmax_t right,
    const char *file, int line)
{
	panic("assertion failed: %s (0x%llx %s 0x%llx), %s:%d", expr,
	    (u_longlong_t)left, op, (u_longlong_t)right, file, line);
}
#endif

void
prom_panic(const char *reason)
{
	la_boot_fail(reason);
}

void
debug_enter(char *reason)
{
	la_boot_fail(reason != NULL ? reason : "debugger is unavailable");
}

int
highbit(ulong_t value)
{
	return (value == 0 ? 0 : NBBY * sizeof (value) - __builtin_clzl(value));
}

int
highbit64(uint64_t value)
{
	return (highbit(value));
}

int
lowbit(ulong_t value)
{
	return (value == 0 ? 0 : 1 + __builtin_ctzl(value));
}

#if !defined(LA_GATE_MAIN_PROBE)
#undef btopr
pgcnt_t
btopr(size_t size)
{
	return ((size >> PAGESHIFT) + ((size & PAGEOFFSET) != 0));
}
#endif

void *
boot_virt_alloc(void *addr, size_t size)
{
	(void) addr;
	(void) size;
	la_boot_fail("bootops virtual allocation is unavailable");
}

int
pf_is_memory(pfn_t pfn)
{
	return (pfn <= physmax && address_in_memlist(phys_install,
	    (uint64_t)pfn << PAGESHIFT, PAGESIZE));
}

void
page_boot_demote(page_t *pp)
{
	if (pp->p_szc != 0)
		la_boot_fail("large pages are not supported during bootstrap");
}

page_t *
page_get_replacement_page(page_t *pp, lgrp_t *lgrp, uint_t flags)
{
	(void) pp;
	(void) lgrp;
	(void) flags;
	la_boot_fail("page relocation is not initialized");
}

#if !defined(LA_GATE_MAIN_PROBE)
void
rw_enter(krwlock_t *lock, krw_t mode)
{
	rwlock_impl_t *rw = (rwlock_impl_t *)lock;

	if ((rw->rw_wwwh & RW_WRITE_CLAIMED) != 0 ||
	    (mode == RW_WRITER && rw->rw_wwwh != 0))
		la_boot_fail("contended RW lock before dispatcher initialization");
	if (mode == RW_WRITER)
		rw->rw_wwwh = RW_WRITE_LOCK(curthread);
	else
		rw->rw_wwwh += RW_READ_LOCK;
}

void
rw_exit(krwlock_t *lock)
{
	rwlock_impl_t *rw = (rwlock_impl_t *)lock;

	if (_RW_WRITE_HELD(lock))
		rw->rw_wwwh = 0;
	else if (rw->rw_wwwh >= RW_READ_LOCK &&
	    (rw->rw_wwwh & ~RW_READ_COUNT) == 0)
		rw->rw_wwwh -= RW_READ_LOCK;
	else
		la_boot_fail("invalid early RW lock release");
}

void
fop_dispose(vnode_t *vp, page_t *pp, int flag, int dn, cred_t *cr,
    caller_context_t *ct)
{
	(void) vp;
	(void) pp;
	(void) flag;
	(void) dn;
	(void) cr;
	(void) ct;
	la_boot_fail("VFS page disposal before VFS initialization");
}
#endif

#if !defined(LA_GATE_MAIN_PROBE)
void
dump_addpage(struct as *as, void *addr, pfn_t pfn)
{
	(void) as;
	(void) addr;
	(void) pfn;
	la_boot_fail("kernel crash dumping is not initialized");
}

void
segkp_cache_free(void)
{
	la_boot_fail("segkp is not initialized");
}

taskqid_t
taskq_dispatch(taskq_t *queue, task_func_t func, void *arg, uint_t flags)
{
	(void) queue;
	(void) func;
	(void) arg;
	(void) flags;
	la_boot_fail("taskq dispatch before dispatcher initialization");
}

void
taskq_wait(taskq_t *queue)
{
	(void) queue;
	la_boot_fail("taskq wait before dispatcher initialization");
}

void
cv_init(kcondvar_t *cvp, char *name, kcv_type_t type, void *arg)
{
	(void) name;
	(void) type;
	(void) arg;
	((condvar_impl_t *)cvp)->cv_waiters = 0;
}

void
cv_signal(kcondvar_t *cvp)
{
	if (CV_HAS_WAITERS(cvp))
		la_boot_fail("CV wakeup before dispatcher initialization");
}

void
cv_broadcast(kcondvar_t *cvp)
{
	cv_signal(cvp);
}

void
cv_destroy(kcondvar_t *cvp)
{
	if (CV_HAS_WAITERS(cvp))
		la_boot_fail("destroying CV with waiters");
}

void
cv_wait(kcondvar_t *cvp, kmutex_t *mp)
{
	(void) cvp;
	(void) mp;
	la_boot_fail("CV wait before dispatcher initialization");
}

void
delay(clock_t ticks)
{
	if (ticks > 0)
		la_boot_fail("delay before dispatcher initialization");
}

lgrp_t *
lgrp_mem_choose(struct seg *seg, caddr_t addr, size_t size)
{
	(void) seg;
	(void) addr;
	(void) size;
	return (NULL);
}
#endif

#if !defined(LA_GATE_MAIN_PROBE)
int
page_unretire_pp(page_t *pp, int flags)
{
	(void) pp;
	(void) flags;
	la_boot_fail("page retirement not initialized");
}

void
page_retire_incr_pend_count(void *data)
{
	(void) data;
	la_boot_fail("page retirement not initialized");
}

void
page_retire_decr_pend_count(void *data)
{
	(void) data;
	la_boot_fail("page retirement not initialized");
}

void
page_settoxic(page_t *pp, uchar_t flags)
{
	(void) pp;
	(void) flags;
	la_boot_fail("page retirement not initialized");
}

void
page_clrtoxic(page_t *pp, uchar_t flags)
{
	(void) pp;
	(void) flags;
	la_boot_fail("page retirement not initialized");
}
#endif
