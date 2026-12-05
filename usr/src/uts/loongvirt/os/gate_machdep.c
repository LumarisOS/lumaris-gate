#include <sys/atomic.h>
#include <sys/bootprops.h>
#include <sys/cpuvar.h>
#include <sys/dditypes.h>
#include <vm/page.h>
#include <sys/ddidevmap.h>
#include <sys/debug.h>
#include <sys/errno.h>
#include <sys/hold_page.h>
#include <sys/mem.h>
#include <sys/memlist.h>
#include <sys/panic.h>
#include <sys/privregs.h>
#include <sys/promif.h>
#include <sys/spl.h>
#include <sys/systm.h>
#include <sys/uadmin.h>
#include <sys/vnode.h>
#include <sys/sunldi.h>

_Alignas(8) char panicbuf[PANICBUFSIZE];
uint_t dump_plat_mincpu_default;
char *platform_module_list[] = { NULL };

int
plat_mem_do_mmio(struct uio *uio, enum uio_rw rw)
{
	(void) uio;
	(void) rw;
	return (ENOTSUP);
}

pfn_t
impl_obmem_pfnum(pfn_t pfn)
{
	return (pfn);
}

pgcnt_t
num_phys_pages(void)
{
	pgcnt_t pages = 0;

	for (struct memlist *range = phys_install; range != NULL;
	    range = range->ml_next)
		pages += range->ml_size >> PAGESHIFT;
	return (pages);
}

int
plat_hold_page(pfn_t pfn, int lock, page_t **result)
{
	page_t *page = page_numtopp_nolock(pfn);

	if (page == NULL)
		return (PLAT_HOLD_FAIL);
	if (lock == PLAT_HOLD_LOCK) {
		ASSERT(result != NULL);
		if (!page_trylock(page, SE_SHARED))
			return (PLAT_HOLD_FAIL);
		*result = page;
	}
	return (PLAT_HOLD_OK);
}

void
plat_release_page(page_t *page)
{
	ASSERT(page != NULL && PAGE_LOCKED(page));
	page_unlock(page);
}

int
mach_sysconfig(int which)
{
	(void) which;
	return (set_errno(EINVAL));
}

void
nodename_set(void)
{
}

void
ld_ib_prop(void)
{
}

void
mdpreboot(int cmd, int fcn, char *args)
{
	(void) cmd;
	(void) fcn;
	(void) args;
}

void
mdboot(int cmd, int fcn, char *args, boolean_t invoke_cb)
{
	(void) cmd;
	(void) fcn;
	(void) args;
	(void) invoke_cb;
	halt("halted by Gate");
}

void
abort_sequence_enter(char *msg)
{
	(void) msg;
}

void
progressbar_key_abort(ldi_ident_t ident)
{
	(void) ident;
}

int
panic_trigger(int *trigger)
{
	return (atomic_swap_uint((uint_t *)trigger, 1) == 0);
}

void
panic_enter_hw(int spl)
{
	(void) spl;
}

void
panic_quiesce_hw(panic_data_t *data)
{
	(void) data;
}

void
panic_dump_hw(int spl)
{
	(void) spl;
}

void
panic_stopcpus(cpu_t *cpu, kthread_t *thread, int spl)
{
	(void) cpu;
	(void) thread;
	(void) spl;
}

void
panic_saveregs(panic_data_t *data, struct regs *regs)
{
	panic_nv_t *entry = PANICNVGET(data);

	PANICNVADD(entry, "pc", regs->r_pc);
	PANICNVADD(entry, "sp", regs->r_sp);
	PANICNVADD(entry, "ra", regs->r_ra);
	PANICNVADD(entry, "prmd", regs->r_prmd);
	PANICNVSET(data, entry);
}

void
panic_savetrap(panic_data_t *data, struct panic_trap_info *trap)
{
	(void) data;
	(void) trap;
}

void
panic_showtrap(struct panic_trap_info *trap)
{
	(void) trap;
}
