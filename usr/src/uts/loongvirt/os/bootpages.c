#include <sys/la_mmu.h>
#include <sys/la_platform.h>
#include <sys/memlist_impl.h>
#include <sys/swap.h>
#include <sys/systm.h>
#include <sys/sysmacros.h>
#include <vm/hat.h>
#include <vm/page.h>
#include <vm/vm_dep.h>

long page_hashsz;
unsigned int page_hashsz_shift;
page_t **page_hash;
pad_mutex_t *pse_mutex;
size_t pse_table_size;
int pse_shift;
extern int size_pse_array(pgcnt_t, int);
extern void set_max_page_get(pgcnt_t);

static void
la_page_hash_init(void)
{
	page_hashsz_shift = AN_VPSHIFT + VNODE_ALIGN_LOG2;
	while ((1UL << page_hashsz_shift) < la_avail_pages / PAGE_HASHAVELEN)
		page_hashsz_shift++;
	page_hashsz = 1UL << page_hashsz_shift;
	page_hash = la_direct_va(la_bootmem_alloc(btopr(page_hashsz *
	    sizeof (*page_hash))));
	pse_shift = size_pse_array(la_avail_pages, NCPU);
	pse_table_size = 1UL << pse_shift;
	pse_mutex = la_direct_va(la_bootmem_alloc(btopr(pse_table_size *
	    sizeof (*pse_mutex))));
	page_lock_init();
}

void
la_bootpages_init(void)
{
	la_page_hash_init();
	const size_t maxspans = memlist_count(la_phys_avail);
	const size_t segbytes = maxspans * sizeof (struct memseg);
	const size_t pageoff = P2ROUNDUP(segbytes, _Alignof(page_t));
	const size_t bytes = pageoff + la_avail_pages * sizeof (page_t);
	const size_t pages = P2ROUNDUP(bytes, LA_PAGE_SIZE) / LA_PAGE_SIZE;
	const uint64_t meta_pa = la_bootmem_alloc(pages);
	const uint64_t meta_end = meta_pa + pages * LA_PAGE_SIZE;
	struct memseg *segs = la_direct_va(meta_pa);
	struct memseg *slot = segs;
	page_t *pp = la_direct_va(meta_pa + pageoff);
	struct memseg *prev = NULL;
	pgcnt_t count = 0;

	la_bootmem_seal();
	for (const memlist_t *span = la_phys_avail; span != NULL;
	    span = span->ml_next, slot++) {
		const pfn_t pfn = span->ml_address >> LA_PAGE_SHIFT;
		const pgcnt_t num = span->ml_size >> LA_PAGE_SHIFT;

		if ((span->ml_address < meta_end &&
		    span->ml_address + span->ml_size > meta_pa) ||
		    (prev != NULL && prev->pages_end > pfn))
			la_boot_fail("overlapping physical page metadata or spans");
		slot->pages = pp;
		slot->epages = pp + num;
		slot->pages_base = pfn;
		slot->pages_end = pfn + num;
		if (prev != NULL)
			prev->next = slot;
		prev = slot;
		count += num;
		pp += num;
	}
	if (count == 0 || count != la_avail_pages)
		la_boot_fail("physical page metadata count");

	memsegs = segs;
	for (struct memseg *seg = memsegs; seg != NULL; seg = seg->next) {
		add_physmem(seg->pages, seg->pages_end - seg->pages_base,
		    seg->pages_base);
		if (page_pptonum(seg->pages) != seg->pages_base ||
		    page_pptonum(seg->epages - 1) != seg->pages_end - 1)
			la_boot_fail("PFN metadata endpoints");
	}
	if (total_pages != count || freemem != count)
		la_boot_fail("Gate physical page accounting");
	physmem = count;
	set_max_page_get(count);
	availrmem_initial = availrmem = freemem;
	la_page_lists_verify(count);
	if (physmax < N_MEM_SLOTS - 1)
		la_boot_fail("installed memory is too small for the PFN hash");
	build_pfn_hash();
	if (mhash_per_slot == 0)
		la_boot_fail("empty PFN hash");
	for (struct memseg *seg = memsegs; seg != NULL; seg = seg->next) {
		caddr_t start = hat_kpm_mapin(seg->pages, NULL);
		caddr_t end = hat_kpm_mapin(seg->epages - 1, NULL);

		if (la_direct_pa(start) != seg->pages_base * LA_PAGE_SIZE ||
		    la_direct_pa(end) != (seg->pages_end - 1) * LA_PAGE_SIZE ||
		    hat_kpm_vaddr2page(start) != seg->pages ||
		    hat_kpm_vaddr2page(end + LA_PAGE_SIZE - 1) != seg->epages - 1)
			la_boot_fail("direct physical map or PFN lookup");
	}
	if (page_numtopp_nolock(meta_pa >> LA_PAGE_SHIFT) != NULL ||
	    page_numtopp_nolock((meta_end - 1) >> LA_PAGE_SHIFT) != NULL)
		la_boot_fail("reserved metadata exposed as managed pages");
}
