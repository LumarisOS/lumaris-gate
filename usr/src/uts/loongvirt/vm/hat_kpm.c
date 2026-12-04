#include <sys/la_mmu.h>
#include <sys/la_platform.h>
#include <vm/hat.h>
#include <vm/page.h>

caddr_t
hat_kpm_mapin_pfn(pfn_t pfn)
{
	if (pfn >= LA_PA_LIMIT / LA_PAGE_SIZE)
		la_boot_fail("KPM PFN outside direct map");
	return (la_direct_va(pfn << LA_PAGE_SHIFT));
}

void
hat_kpm_mapout_pfn(pfn_t pfn)
{
	(void) pfn;
}

caddr_t
hat_kpm_mapin(page_t *pp, struct kpme *kpme)
{
	(void) kpme;
	return (hat_kpm_mapin_pfn(page_pptonum(pp)));
}

void
hat_kpm_mapout(page_t *pp, struct kpme *kpme, caddr_t addr)
{
	(void) pp;
	(void) kpme;
	(void) addr;
}

caddr_t
hat_kpm_page2va(page_t *pp, int checkswap)
{
	(void) checkswap;
	return (hat_kpm_mapin(pp, NULL));
}

page_t *
hat_kpm_vaddr2page(caddr_t addr)
{
	if (((uintptr_t)addr & ~LA_PA_MASK) != LA_DMW_CACHED)
		return (NULL);
	return (page_numtopp_nolock(la_direct_pa(addr) >> LA_PAGE_SHIFT));
}

void
hat_kpm_walk(void (*func)(void *, void *, size_t), void *arg)
{
	for (struct memseg *seg = memsegs; seg != NULL; seg = seg->next) {
		func(arg, hat_kpm_mapin_pfn(seg->pages_base),
		    (seg->pages_end - seg->pages_base) << LA_PAGE_SHIFT);
	}
}

void
hat_kpm_mseghash_clear(int entries)
{
	(void) entries;
}

void
hat_kpm_mseghash_update(pgcnt_t index, struct memseg *seg)
{
	(void) index;
	(void) seg;
}
