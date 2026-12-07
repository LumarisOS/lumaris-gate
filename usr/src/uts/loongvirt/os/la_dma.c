#include <sys/ddi.h>
#include <sys/kmem.h>
#include <sys/la_ddi.h>
#include <sys/la_mmu.h>
#include <sys/la_platform.h>
#include <sys/sunddi.h>
#include <sys/sysmacros.h>
#include <sys/vmem.h>
#include <vm/as.h>
#include <vm/hat.h>
#include <vm/page.h>
#include <vm/seg_kmem.h>

#define	LA_DMA_POOL_SIZE	(2UL << 20)
#define	LA_DMA_QUANTUM		sizeof (uint64_t)
#define	LA_DMA_MAX_COOKIES	1024

typedef struct la_dma_handle {
	ddi_dma_impl_t ldh_impl;
	uint_t ldh_capacity;
	ddi_dma_cookie_t ldh_cookies[];
} la_dma_handle_t;

static uint64_t la_dma_base;
static vmem_t *la_dma_arena;
static uintptr_t la_dma_callbacks;

void
la_dma_boot_reserve(void)
{
	la_dma_base = la_bootmem_alloc(btop(LA_DMA_POOL_SIZE));
}

void
la_dma_init(void)
{
	la_dma_arena = vmem_create("loongvirt_dma", (void *)la_dma_base,
	    LA_DMA_POOL_SIZE, LA_DMA_QUANTUM, NULL, NULL, NULL, 0, VM_SLEEP);
}

boolean_t
i_ddi_check_cache_attr(uint_t flags)
{
	return (IOMEM_CACHE_ATTR(flags) == IOMEM_DATA_CACHED);
}

static boolean_t
la_dma_attr_valid(const ddi_dma_attr_t *attr)
{
	return (attr->dma_attr_version == DMA_ATTR_V0 &&
	    attr->dma_attr_addr_lo <= attr->dma_attr_addr_hi &&
	    attr->dma_attr_sgllen > 0 && attr->dma_attr_maxxfer > 0 &&
	    attr->dma_attr_align != 0 && ISP2(attr->dma_attr_align) &&
	    attr->dma_attr_minxfer != 0 && ISP2(attr->dma_attr_minxfer) &&
	    attr->dma_attr_granular != 0 && ISP2(attr->dma_attr_granular) &&
	    ISP2(attr->dma_attr_seg + 1));
}

int
i_ddi_mem_alloc(dev_info_t *dip, ddi_dma_attr_t *attr, size_t length,
    int cansleep, int flags, const ddi_device_acc_attr_t *accattr,
    caddr_t *addrp, size_t *real_length, ddi_acc_hdl_t *ap)
{
	uint64_t lower, upper, boundary;
	size_t align, size;
	void *pa;

	(void) dip;
	(void) accattr;
	if (ap == NULL || !la_dma_attr_valid(attr) ||
	    !i_ddi_check_cache_attr(flags) || length == 0 ||
	    length > attr->dma_attr_maxxfer ||
	    length - 1 > attr->dma_attr_count_max)
		return (DDI_FAILURE);
	align = MAX(LA_DMA_QUANTUM, MAX(attr->dma_attr_align,
	    attr->dma_attr_minxfer));
	boundary = attr->dma_attr_seg + 1;
	if (length > PAGESIZE && attr->dma_attr_addr_lo == 0 &&
	    attr->dma_attr_addr_hi >= LA_PA_MASK && align <= PAGESIZE &&
	    (boundary == 0 || boundary >= PAGESIZE) &&
	    (length - 1) / PAGESIZE <
	    (size_t)MIN(attr->dma_attr_sgllen, LA_DMA_MAX_COOKIES)) {
		*addrp = segkmem_alloc_permanent(heap_arena,
		    P2ROUNDUP(length, PAGESIZE), cansleep ? VM_SLEEP : VM_NOSLEEP);
		if (*addrp != NULL) {
			if (real_length != NULL)
				*real_length = length;
			return (DDI_SUCCESS);
		}
	}
	if (length > LA_DMA_POOL_SIZE)
		return (DDI_FAILURE);
	lower = MAX(la_dma_base, attr->dma_attr_addr_lo);
	upper = MIN(la_dma_base + LA_DMA_POOL_SIZE - 1, attr->dma_attr_addr_hi);
	if (lower > upper)
		return (DDI_FAILURE);
	size = P2ROUNDUP(length, LA_DMA_QUANTUM);
	if (boundary != 0 && (size > boundary || align > boundary))
		return (DDI_FAILURE);
	pa = vmem_xalloc(la_dma_arena, size, align, 0, boundary,
	    (void *)lower, (void *)(upper + 1), VM_NOSLEEP | VM_BESTFIT);
	if (pa == NULL)
		return (DDI_FAILURE);
	*addrp = la_direct_va((uintptr_t)pa);
	if (real_length != NULL)
		*real_length = length;
	return (DDI_SUCCESS);
}

void
i_ddi_mem_free(caddr_t addr, ddi_acc_hdl_t *ap)
{
	if (((uintptr_t)addr & ~LA_PA_MASK) != LA_DMW_CACHED) {
		segkmem_free(heap_arena, addr, P2ROUNDUP((size_t)ap->ah_len,
		    PAGESIZE));
		return;
	}
	vmem_xfree(la_dma_arena, (void *)la_direct_pa(addr),
	    P2ROUNDUP((size_t)ap->ah_len, LA_DMA_QUANTUM));
}

int
la_dma_allochdl(dev_info_t *dip, dev_info_t *child, ddi_dma_attr_t *attr,
    int (*waitfp)(caddr_t), caddr_t arg, ddi_dma_handle_t *handlep)
{
	la_dma_handle_t *handle;
	uint_t capacity;

	(void) dip;
	if (!la_dma_attr_valid(attr))
		return (DDI_DMA_BADATTR);
	capacity = MIN(attr->dma_attr_sgllen, LA_DMA_MAX_COOKIES);
	handle = kmem_zalloc(sizeof (*handle) + capacity *
	    sizeof (ddi_dma_cookie_t), waitfp == DDI_DMA_SLEEP ? KM_SLEEP :
	    KM_NOSLEEP);
	if (handle == NULL) {
		if (waitfp != DDI_DMA_DONTWAIT && waitfp != DDI_DMA_SLEEP)
			ddi_set_callback(waitfp, arg, &la_dma_callbacks);
		return (DDI_DMA_NORESOURCES);
	}
	handle->ldh_capacity = capacity;
	handle->ldh_impl.dmai_rdip = child;
	handle->ldh_impl.dmai_attr = *attr;
	handle->ldh_impl.dmai_burstsizes = attr->dma_attr_burstsizes;
	handle->ldh_impl.dmai_minxfer = attr->dma_attr_minxfer;
	*handlep = (ddi_dma_handle_t)handle;
	return (DDI_SUCCESS);
}

int
la_dma_freehdl(dev_info_t *dip, dev_info_t *child, ddi_dma_handle_t dma)
{
	la_dma_handle_t *handle = (la_dma_handle_t *)dma;

	(void) dip;
	(void) child;
	if (handle->ldh_impl.dmai_ncookies != 0)
		return (DDI_FAILURE);
	kmem_free(handle, sizeof (*handle) + handle->ldh_capacity *
	    sizeof (ddi_dma_cookie_t));
	if (la_dma_callbacks != 0)
		ddi_run_callback(&la_dma_callbacks);
	return (DDI_SUCCESS);
}

static int
la_dma_add_cookies(la_dma_handle_t *handle, uint64_t pa, size_t size,
    uint_t *count)
{
	ddi_dma_attr_t *attr = &handle->ldh_impl.dmai_attr;
	uint64_t max_size = attr->dma_attr_count_max == UINT64_MAX ?
	    UINT64_MAX : attr->dma_attr_count_max + 1;
	uint64_t seg = attr->dma_attr_seg;
	uint64_t align = MAX(attr->dma_attr_align, attr->dma_attr_minxfer);
	ddi_dma_cookie_t *cookie;
	size_t chunk;

	if (pa < attr->dma_attr_addr_lo || pa > attr->dma_attr_addr_hi ||
	    size - 1 > attr->dma_attr_addr_hi - pa)
		return (DDI_DMA_NOMAPPING);
	while (size != 0) {
		if (*count != 0) {
			cookie = &handle->ldh_cookies[*count - 1];
			if (cookie->dmac_laddress + cookie->dmac_size == pa &&
			    ((cookie->dmac_laddress ^ pa) & ~seg) == 0) {
				chunk = MIN(size, max_size - cookie->dmac_size);
				if (chunk != 0) {
					chunk = MIN(chunk - 1, seg - (pa & seg)) + 1;
					cookie->dmac_size += chunk;
					pa += chunk;
					size -= chunk;
					continue;
				}
			}
		}
		if (P2PHASE(pa, align) != 0)
			return (DDI_DMA_NOMAPPING);
		if (*count == handle->ldh_capacity)
			return (DDI_DMA_TOOBIG);
		chunk = MIN(size, max_size);
		chunk = MIN(chunk - 1, seg - (pa & seg)) + 1;
		cookie = &handle->ldh_cookies[(*count)++];
		*cookie = (ddi_dma_cookie_t){ .dmac_laddress = pa,
		    .dmac_size = chunk };
		pa += chunk;
		size -= chunk;
	}
	return (DDI_SUCCESS);
}

int
la_dma_bindhdl(dev_info_t *dip, dev_info_t *child, ddi_dma_handle_t dma,
    struct ddi_dma_req *req, ddi_dma_cookie_t *cookie, uint_t *countp)
{
	la_dma_handle_t *handle = (la_dma_handle_t *)dma;
	ddi_dma_impl_t *impl = &handle->ldh_impl;
	ddi_dma_obj_t *obj = &req->dmar_object;
	struct as *as = &kas;
	page_t *pages = NULL;
	page_t **shadow = NULL;
	uintptr_t addr;
	uint_t count = 0;

	(void) dip;
	(void) child;
	if (impl->dmai_ncookies != 0)
		return (DDI_DMA_INUSE);
	if (obj->dmao_size == 0 || req->dmar_flags & DDI_DMA_REDZONE ||
	    obj->dmao_size % impl->dmai_attr.dma_attr_granular != 0)
		return (DDI_DMA_NOMAPPING);
	if (obj->dmao_size > impl->dmai_attr.dma_attr_maxxfer)
		return (DDI_DMA_TOOBIG);
	switch (obj->dmao_type) {
	case DMA_OTYP_PAGES:
		pages = obj->dmao_obj.pp_obj.pp_pp;
		if (pages == NULL)
			return (DDI_DMA_NOMAPPING);
		addr = obj->dmao_obj.pp_obj.pp_offset;
		break;
	case DMA_OTYP_VADDR:
	case DMA_OTYP_BUFVADDR:
		if (obj->dmao_obj.virt_obj.v_as != NULL)
			as = obj->dmao_obj.virt_obj.v_as;
		shadow = obj->dmao_obj.virt_obj.v_priv;
		addr = (uintptr_t)obj->dmao_obj.virt_obj.v_addr;
		break;
	default:
		return (DDI_DMA_NOMAPPING);
	}
	if (addr > UINTPTR_MAX - obj->dmao_size)
		return (DDI_DMA_NOMAPPING);
	for (size_t remaining = obj->dmao_size; remaining != 0; ) {
		size_t offset = addr & PAGEOFFSET;
		size_t size = MIN(remaining, PAGESIZE - offset);
		pfn_t pfn;
		int error;

		if (pages != NULL) {
			pfn = page_pptonum(pages);
			pages = pages->p_next;
		} else if (shadow != NULL) {
			pfn = page_pptonum(*shadow++);
		} else {
			pfn = hat_getpfnum(as->a_hat, (caddr_t)addr);
		}
		if (pfn == PFN_INVALID)
			return (DDI_DMA_NOMAPPING);
		error = la_dma_add_cookies(handle, ptob(pfn) + offset, size,
		    &count);
		if (error != DDI_SUCCESS)
			return (error);
		remaining -= size;
		addr += size;
	}
	__asm__ volatile ("dbar 0" ::: "memory");
	impl->dmai_object = *obj;
	impl->dmai_cookie = handle->ldh_cookies + 1;
	impl->dmai_curcookie = 1;
	impl->dmai_ncookies = count;
	impl->dmai_nwin = 1;
	impl->dmai_rflags = req->dmar_flags & ~DDI_DMA_PARTIAL;
	*cookie = handle->ldh_cookies[0];
	*countp = count;
	return (DDI_DMA_MAPPED);
}

int
la_dma_unbindhdl(dev_info_t *dip, dev_info_t *child, ddi_dma_handle_t dma)
{
	ddi_dma_impl_t *impl = (ddi_dma_impl_t *)dma;

	(void) dip;
	(void) child;
	if (impl->dmai_ncookies == 0)
		return (DDI_FAILURE);
	__asm__ volatile ("dbar 0" ::: "memory");
	impl->dmai_cookie = NULL;
	impl->dmai_curcookie = 0;
	impl->dmai_ncookies = 0;
	impl->dmai_nwin = 0;
	impl->dmai_rflags = 0;
	return (DDI_SUCCESS);
}

int
la_dma_sync(dev_info_t *dip, dev_info_t *child, ddi_dma_handle_t dma,
    off_t offset, size_t length, uint_t whom)
{
	ddi_dma_impl_t *impl = (ddi_dma_impl_t *)dma;
	size_t size = impl->dmai_object.dmao_size;

	(void) dip;
	(void) child;
	(void) whom;
	if (impl->dmai_ncookies == 0 || offset < 0 || (uint64_t)offset > size ||
	    length > size - offset)
		return (DDI_FAILURE);
	__asm__ volatile ("dbar 0" ::: "memory");
	return (DDI_SUCCESS);
}

int
la_dma_win(dev_info_t *dip, dev_info_t *child, ddi_dma_handle_t dma,
    uint_t window, off_t *offset, size_t *length, ddi_dma_cookie_t *cookie,
    uint_t *count)
{
	la_dma_handle_t *handle = (la_dma_handle_t *)dma;
	ddi_dma_impl_t *impl = &handle->ldh_impl;

	(void) dip;
	(void) child;
	if (window != 0 || impl->dmai_ncookies == 0)
		return (DDI_FAILURE);
	*offset = 0;
	*length = impl->dmai_object.dmao_size;
	*cookie = handle->ldh_cookies[0];
	*count = impl->dmai_ncookies;
	impl->dmai_cookie = handle->ldh_cookies + 1;
	impl->dmai_curcookie = 1;
	return (DDI_SUCCESS);
}
