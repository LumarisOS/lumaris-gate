#include <sys/atomic.h>
#include <sys/buf.h>
#include <sys/cpuvar.h>
#include <sys/debug.h>
#include <sys/la_cpu.h>
#include <sys/la_mmu.h>
#include <sys/la_platform.h>
#include <sys/machsystm.h>
#include <sys/mman.h>
#include <sys/mutex.h>
#include <sys/proc.h>
#include <sys/random.h>
#include <sys/secflags.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>
#include <sys/vmsystm.h>
#include <vm/as.h>
#include <vm/hat.h>
#include <vm/page.h>

int maxphys = PAGESIZE * 16;
int klustsize = PAGESIZE * 16;
#include <vm/seg_kmem.h>
#include <vm/vm_dep.h>

extern ulong_t get_freemem(void);

static kmutex_t la_page_list_lock;
static page_t *la_free_pages;
static page_t *la_cache_pages;
static pgcnt_t la_managed_pages;

pgcnt_t physmem;
uintptr_t hole_start = USERLIMIT;
uintptr_t hole_end = KERNELBASE;
uintptr_t forbidden_null_mapping_sz = 0x10000;
size_t aslr_max_map_skew = 256 * 1024 * 1024;

int
bp_color(struct buf *bp)
{
	(void) bp;
	return (0);
}

caddr_t
ppmapin(page_t *pp, uint_t prot, caddr_t avoid)
{
	caddr_t va = vmem_alloc(heap_arena, PAGESIZE, VM_SLEEP);

	(void) avoid;
	hat_memload(kas.a_hat, va, pp, prot | HAT_NOSYNC, HAT_LOAD_LOCK);
	return (va);
}

void
ppmapout(caddr_t va)
{
	hat_unload(kas.a_hat, va, PAGESIZE, HAT_UNLOAD_UNLOCK);
	vmem_free(heap_arena, va, PAGESIZE);
}

int
ppcopy(page_t *source, page_t *dest)
{
	ASSERT(PAGE_LOCKED(source));
	ASSERT(PAGE_LOCKED(dest));
	if (source != dest)
		bcopy(hat_kpm_mapin(source, NULL), hat_kpm_mapin(dest, NULL),
		    PAGESIZE);
	return (1);
}

void
pagezero(page_t *pp, uint_t offset, uint_t length)
{
	ASSERT(PAGE_LOCKED(pp));
	VERIFY(offset <= PAGESIZE && length <= PAGESIZE - offset);
	bzero(hat_kpm_mapin(pp, NULL) + offset, length);
}

void
pagescrub(page_t *pp, uint_t offset, uint_t length)
{
	pagezero(pp, offset, length);
}

uint_t
page_num_pagesizes(void)
{
	return (1);
}

pgcnt_t
page_get_pagecnt(uint_t szc)
{
	if (szc != 0)
		la_boot_fail("invalid page size code");
	return (1);
}

size_t
page_get_pagesize(uint_t szc)
{
	return (page_get_pagecnt(szc) * PAGESIZE);
}

size_t
page_get_user_pagesize(uint_t szc)
{
	return (page_get_pagesize(szc));
}

uint_t
page_num_user_pagesizes(int legacy)
{
	(void) legacy;
	return (page_num_pagesizes());
}

uint_t
page_get_shift(uint_t szc)
{
	VERIFY(szc == 0);
	return (PAGESHIFT);
}

int
page_szc(size_t size)
{
	return (size == PAGESIZE ? 0 : -1);
}

int
page_szc_user_filtered(size_t size)
{
	return (page_szc(size));
}

size_t
map_pgsz(int type, proc_t *proc, caddr_t addr, size_t len, int memcntl)
{
	(void) type;
	(void) proc;
	(void) addr;
	(void) len;
	(void) memcntl;
	return (PAGESIZE);
}

uint_t
map_pgszcvec(caddr_t addr, size_t len, uintptr_t off, int flags, int type,
    int memcntl)
{
	(void) addr;
	(void) len;
	(void) off;
	(void) flags;
	(void) type;
	(void) memcntl;
	return (0);
}

int
valid_usr_range(caddr_t addr, size_t len, uint_t prot, struct as *as,
    caddr_t userlimit)
{
	uintptr_t start = (uintptr_t)addr;
	uintptr_t limit = MIN((uintptr_t)userlimit, USERLIMIT);

	(void) prot;
	if (start < PAGESIZE || start >= limit || len == 0 || len > limit - start)
		return (RANGE_BADADDR);
	if (start < forbidden_null_mapping_sz && as->a_proc != NULL &&
	    secflag_enabled(as->a_proc, PROC_SEC_FORBIDNULLMAP))
		return (RANGE_BADADDR);
	return (RANGE_OKAY);
}

static boolean_t
la_va_range_fits(uintptr_t lo, uintptr_t hi, size_t len, size_t align,
    size_t redzone, size_t phase)
{
	uintptr_t start;
	size_t delta = 0;

	if (lo >= hi || redzone > (hi - lo) / 2)
		return (B_FALSE);
	start = lo + redzone;
	hi -= redzone;
	if (align != 0)
		delta = (phase - start) & (align - 1);
	return (delta <= hi - start && len <= hi - start - delta);
}

int
valid_va_range_aligned(caddr_t *basep, size_t *lenp, size_t minlen, int dir,
    size_t align, size_t redzone, size_t phase)
{
	uintptr_t lo = (uintptr_t)*basep;
	uintptr_t hi = lo + MIN(*lenp, UINTPTR_MAX - lo);
	uintptr_t low_end = MIN(hi, hole_start);
	uintptr_t high_start = MAX(lo, hole_end);
	boolean_t low_ok, high_ok;

	if (align == 0 ? phase != 0 : !ISP2(align) || phase >= align)
		return (0);
	low_ok = la_va_range_fits(lo, low_end, minlen, align, redzone, phase);
	high_ok = la_va_range_fits(high_start, hi, minlen, align, redzone,
	    phase);
	if (low_ok && (!high_ok || dir == AH_LO)) {
		hi = low_end;
	} else if (high_ok) {
		lo = high_start;
	} else {
		return (0);
	}
	*basep = (caddr_t)lo;
	*lenp = hi - lo;
	return (1);
}

int
valid_va_range(caddr_t *basep, size_t *lenp, size_t minlen, int dir)
{
	return (valid_va_range_aligned(basep, lenp, minlen, dir, 0, 0, 0));
}

int
map_addr_vacalign_check(caddr_t addr, u_offset_t off)
{
	(void) addr;
	(void) off;
	return (0);
}

void
map_addr_proc(caddr_t *addrp, size_t len, offset_t off, int vacalign,
    caddr_t userlimit, proc_t *proc, uint_t flags)
{
	struct as *as = proc->p_as;
	uintptr_t stack = (uintptr_t)proc->p_usrstack;
	uintptr_t lo = MAX((uintptr_t)proc->p_brkbase, forbidden_null_mapping_sz);
	uintptr_t hi = MIN((uintptr_t)userlimit, USERLIMIT);
	uintptr_t hint = (flags & MAP_ALIGN) ? (uintptr_t)*addrp : 0;
	size_t align = 0x10000;
	size_t reserve, phase, gap, skip;
	caddr_t base;
	uintptr_t addr, low;

	(void) vacalign;
	*addrp = NULL;
	if (len == 0 || len > SIZE_MAX - PAGEOFFSET ||
	    proc->p_stk_ctl > SIZE_MAX - PAGEOFFSET)
		return;
	reserve = P2ROUNDUP(proc->p_stk_ctl, PAGESIZE);
	if (reserve >= stack)
		return;
	hi = MIN(hi, stack - reserve);
	if (flags & _MAP_LOW32)
		hi = MIN(hi, USERLIMIT32);
	if (lo >= hi)
		return;
	len = P2ROUNDUP(len, PAGESIZE);
	if (flags & MAP_ALIGN) {
		if (hint != 0 && (!ISP2(hint) || hint < PAGESIZE))
			return;
		align = MAX(align, hint);
	}
	if (len > hi - lo || align > hi - lo ||
	    len > SIZE_MAX - align - 2 * PAGESIZE || (off & PAGEOFFSET) != 0)
		return;
	phase = (uintptr_t)off & (align - 1);
	base = (caddr_t)lo;
	gap = hi - lo;
	if (as_gap_aligned(as, len, &base, &gap, AH_HI, NULL, align,
	    PAGESIZE, phase) != 0 || gap < len + 2 * PAGESIZE)
		return;
	addr = (uintptr_t)base + gap - PAGESIZE - len;
	low = (uintptr_t)base + PAGESIZE;
	skip = (addr - phase) & (align - 1);
	if (skip > addr - low)
		return;
	addr -= skip;
	if (flags & _MAP_RANDOMIZE) {
		uint64_t sample;
		size_t slots = MIN(addr - low, aslr_max_map_skew) / align + 1;

		if (random_get_pseudo_bytes((uint8_t *)&sample, sizeof (sample)) != 0)
			return;
		addr -= (sample % slots) * align;
	}
	*addrp = (caddr_t)addr;
}

void
map_addr(caddr_t *addrp, size_t len, offset_t off, int vacalign, uint_t flags)
{
	proc_t *proc = curproc;

	map_addr_proc(addrp, len, off, vacalign, proc->p_as->a_userlimit, proc,
	    flags);
}

void
sync_data_memory(caddr_t addr, size_t len)
{
	(void) addr;
	(void) len;
	__asm__ volatile ("dbar 0" ::: "memory");
}

void
prefetch_page_r(void *addr)
{
	__builtin_prefetch(addr, 0, 3);
}

void
prefetch_write_many(void *addr)
{
	__builtin_prefetch(addr, 1, 3);
}

void
prefetch_smap_w(void *addr)
{
	prefetch_write_many(addr);
}

void
add_physmem_cb(page_t *pp, pfn_t pfn)
{
	pp->p_pagenum = pfn;
	pp->p_mapping = NULL;
	pp->p_embed = 0;
	pp->p_share = 0;
	pp->p_mlentry = 0;
}

void
la_page_count_adjust(pfn_t pfn, spgcnt_t count)
{
	(void) pfn;
	atomic_add_long(&la_managed_pages, count);
}

void
page_list_add(page_t *pp, int flags)
{
	page_t **list = (flags & PG_FREE_LIST) ? &la_free_pages : &la_cache_pages;
	int boot = flags & PG_LIST_ISINIT;

	(void) page_get_pagecnt(pp->p_szc);
	if (!boot)
		mutex_enter(&la_page_list_lock);
	page_add_common(list, pp);
	if (flags & PG_LIST_TAIL)
		*list = pp->p_next;
	if (!boot)
		mutex_exit(&la_page_list_lock);
}

void
page_list_add_pages(page_t *pp, int flags)
{
	page_list_add(pp, flags | PG_FREE_LIST | PG_LIST_HEAD);
}

void
page_list_sub(page_t *pp, int flags)
{
	page_t **list = (flags & PG_FREE_LIST) ? &la_free_pages : &la_cache_pages;

	(void) page_get_pagecnt(pp->p_szc);
	mutex_enter(&la_page_list_lock);
	page_sub_common(list, pp);
	mutex_exit(&la_page_list_lock);
}

static page_t *
la_page_list_take(page_t **list, uint_t flags)
{
	page_t *head;
	page_t *pp;

	if (flags & PG_NORELOC)
		return (NULL);
	mutex_enter(&la_page_list_lock);
	if ((head = *list) != NULL) {
		pp = head;
		do {
			if (page_trylock(pp, SE_EXCL)) {
				page_sub_common(list, pp);
				mutex_exit(&la_page_list_lock);
				return (pp);
			}
			pp = pp->p_next;
		} while (pp != head);
	}
	mutex_exit(&la_page_list_lock);
	return (NULL);
}

page_t *
page_get_freelist(struct vnode *vp, u_offset_t off, struct seg *seg,
    caddr_t addr, size_t size, uint_t flags, struct lgrp *lgrp)
{
	(void) vp;
	(void) off;
	(void) seg;
	(void) addr;
	(void) lgrp;
	if (size != PAGESIZE)
		return (NULL);
	return (la_page_list_take(&la_free_pages, flags));
}

page_t *
page_get_cachelist(struct vnode *vp, u_offset_t off, struct seg *seg,
    caddr_t addr, uint_t flags, struct lgrp *lgrp)
{
	(void) vp;
	(void) off;
	(void) seg;
	(void) addr;
	(void) lgrp;
	return (la_page_list_take(&la_cache_pages, flags));
}

uint64_t
la_hat_pt_alloc(void)
{
	page_t *pp;
	uint64_t *table;

	if (!page_resv(1, KM_NOSLEEP))
		return (0);
	if (!page_create_wait(1, 0)) {
		page_unresv(1);
		return (0);
	}
	pp = la_page_list_take(&la_free_pages, 0);
	if (pp == NULL) {
		page_create_putback(1);
		page_unresv(1);
		return (0);
	}
	PP_CLRFREE(pp);
	PP_CLRAGED(pp);
	table = (uint64_t *)hat_kpm_mapin(pp, NULL);
	for (size_t index = 0; index < LA_PT_ENTRIES; index++)
		table[index] = 0;
	return (page_pptonum(pp) << LA_PAGE_SHIFT);
}

void
la_hat_pt_free(uint64_t pa)
{
	page_t *pp = page_numtopp_nolock(pa >> LA_PAGE_SHIFT);

	if (pp == NULL || !PAGE_EXCL(pp) || PP_ISFREE(pp) || pp->p_vnode != NULL)
		la_boot_fail("invalid HAT page-table page");
	page_free(pp, 1);
	page_unresv(1);
}

static void
la_bootpage_check(void)
{
	if (curthread != &t0 || curthread->t_preempt == 0 ||
	    (la_csr_read(LA_CSR_CRMD) & LA_CRMD_IE) != 0)
		la_boot_fail("startup-only physical page allocator context");
}

page_t *
la_bootpage_alloc(void)
{
	page_t *pp = la_free_pages;

	la_bootpage_check();
	if (pp == NULL || availrmem == 0)
		return (NULL);
	if (!page_reserve_at_startup(pp))
		la_boot_fail("cannot reserve startup page");
	availrmem--;
	availrmem_initial--;
	return (pp);
}

void
la_bootpage_release(page_t *pp)
{
	la_bootpage_check();
	if (PP_ISFREE(pp) || pp->p_szc != 0 || pp->p_vnode != NULL ||
	    pp->p_selock != 0 || pp->p_next != pp || pp->p_prev != pp)
		la_boot_fail("cannot reclaim startup page");
	PP_SETFREE(pp);
	PP_SETAGED(pp);
	page_free_at_startup(pp);
	availrmem++;
	availrmem_initial++;
}

void
la_page_lists_verify(pgcnt_t count)
{
	page_t *pp = la_free_pages;

	if (pp == NULL || la_cache_pages != NULL || la_managed_pages != physmem ||
	    freemem != count || get_freemem() != count)
		la_boot_fail("page list accounting");
	for (pgcnt_t index = 0; index < count; index++, pp = pp->p_next) {
		if ((index != 0 && pp == la_free_pages) || !PP_ISFREE(pp) ||
		    !PP_ISAGED(pp) || pp->p_szc != 0 || pp->p_vnode != NULL ||
		    pp->p_next->p_prev != pp || pp->p_prev->p_next != pp)
			la_boot_fail("invalid page on the boot free list");
	}
	if (pp != la_free_pages)
		la_boot_fail("boot free list length");
}
u_longlong_t
randtick(void)
{
	return (la_rdtime());
}

void
page_promote_size(page_t *pp, uint_t szc)
{
	VERIFY(pp->p_szc == 0 && szc == 0);
}
