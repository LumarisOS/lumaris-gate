#include <sys/la_mmu.h>
#include <sys/la_platform.h>
#include <sys/memlist_impl.h>
#include <sys/null.h>
#include <sys/stdbool.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>

#define	LA_BOOT_MAX_DESCRIPTORS	512

static struct la_boot_range {
	memlist_t lbr_node;
	memlist_t lbr_installed;
	bool lbr_available;
} la_boot_ranges[LA_BOOT_MAX_DESCRIPTORS];
static memlist_t la_framebuffer_split;
static bool la_bootmem_sealed;

memlist_t *la_phys_avail;
memlist_t *phys_install;
uint64_t la_avail_pages;
struct efi_fb la_framebuffer;

static bool
la_efi_ram(uint32_t type)
{
	return ((type >= LA_EFI_LOADER_CODE && type <= LA_EFI_CONVENTIONAL_MEMORY) ||
	    type == LA_EFI_ACPI_RECLAIM_MEMORY || type == LA_EFI_ACPI_NVS_MEMORY);
}

static bool
la_boot_span_valid(uint64_t addr, uint64_t size, uint64_t limit)
{
	return (addr < limit && size != 0 && size <= limit - addr);
}

static bool
la_boot_overlaps(uint64_t base, uint64_t size, uint64_t other, uint64_t len)
{
	return (base < other + len && other < base + size);
}

static bool
la_framebuffer_valid(const struct efi_fb *fb, uint64_t limit)
{
	return (fb->fb_addr != 0 && fb->fb_addr % sizeof (uint32_t) == 0 &&
	    la_boot_span_valid(fb->fb_addr, fb->fb_size, limit) &&
	    fb->fb_width >= 16 && fb->fb_width <= UINT16_MAX &&
	    fb->fb_height >= 32 && fb->fb_height <= UINT16_MAX &&
	    fb->fb_stride >= fb->fb_width &&
	    (uint64_t)fb->fb_stride * 4 * fb->fb_height <= fb->fb_size &&
	    fb->fb_size <= UINT32_MAX && fb->fb_mask_reserved == 0xff000000 &&
	    fb->fb_mask_green == 0xff00 &&
	    ((fb->fb_mask_red == 0xff && fb->fb_mask_blue == 0xff0000) ||
	    (fb->fb_mask_red == 0xff0000 && fb->fb_mask_blue == 0xff)));
}

static void
la_reserve_framebuffer(uint64_t start, uint64_t end, memlist_t **available)
{
	for (memlist_t *node = *available; node != NULL; ) {
		memlist_t *next = node->ml_next;
		uint64_t low = MAX(start, node->ml_address);
		uint64_t high = MIN(end, node->ml_address + node->ml_size);

		if (low < high) {
			uint64_t node_end = node->ml_address + node->ml_size;

			la_avail_pages -= (high - low) / LA_PAGE_SIZE;
			if (low == node->ml_address && high == node_end) {
				memlist_del(node, available);
			} else if (low == node->ml_address) {
				node->ml_address = high;
				node->ml_size = node_end - high;
			} else {
				node->ml_size = low - node->ml_address;
				if (high < node_end) {
					la_framebuffer_split.ml_address = high;
					la_framebuffer_split.ml_size = node_end - high;
					memlist_insert(&la_framebuffer_split, available);
				}
			}
		}
		node = next;
	}
}

void
la_bootmem_init(const struct la_boot_info *info, uint64_t pa_limit)
{
	const uint64_t stride = info->bi_memdesc_size;
	const uint64_t map_pa = info->bi_memmap_pa;
	const uint64_t map_size = info->bi_memmap_size;
	const uint64_t kernel_pa = info->bi_kernel_pa;
	const uint64_t kernel_size = info->bi_kernel_size;
	const uint64_t rsdp = info->bi_rsdp_pa;
	const uint64_t archive_pa = info->bi_archive_pa;
	const uint64_t archive_size = info->bi_archive_size;
	uint64_t archive_span = 0;
	uint64_t fb_start = 0, fb_end = 0;
	bool archive_reserved = false;
	bool fb_valid = false;
	memlist_t *descriptors = NULL;
	memlist_t *node;
	size_t count;

	if (!la_boot_span_valid(kernel_pa, kernel_size, pa_limit) ||
	    kernel_pa % LA_PAGE_SIZE != 0 || kernel_size % LA_PAGE_SIZE != 0)
		la_boot_fail("invalid kernel reservation");
	if (info->bi_memdesc_version != LA_EFI_MEMDESC_VERSION ||
	    stride < sizeof (struct la_efi_memdesc) || stride % 8 != 0 ||
	    map_pa == 0 || map_pa % 8 != 0 ||
	    !la_boot_span_valid(map_pa, map_size, pa_limit) || map_size % stride != 0 ||
	    map_size / stride > LA_BOOT_MAX_DESCRIPTORS || rsdp >= pa_limit ||
	    la_boot_overlaps(map_pa, map_size, kernel_pa, kernel_size))
		la_boot_fail("invalid UEFI memory map");
	if (archive_pa != 0 || archive_size != 0) {
		if (archive_pa == 0 || archive_pa % LA_PAGE_SIZE != 0 ||
		    archive_size == 0 || archive_size > LA_BOOT_MAX_ARCHIVE)
			la_boot_fail("invalid boot archive reservation");
		archive_span = P2ROUNDUP(archive_size, LA_PAGE_SIZE);
		if (!la_boot_span_valid(archive_pa, archive_span, pa_limit) ||
		    la_boot_overlaps(archive_pa, archive_span, kernel_pa, kernel_size) ||
		    la_boot_overlaps(archive_pa, archive_span, map_pa, map_size) ||
		    (rsdp != 0 && la_boot_overlaps(archive_pa, archive_span, rsdp, 1)))
			la_boot_fail("boot archive overlaps other boot data");
	}
	if (info->bi_version == LA_BOOT_VERSION &&
	    la_framebuffer_valid(&info->bi_framebuffer, pa_limit)) {
		const struct efi_fb *fb = &info->bi_framebuffer;
		fb_start = P2ALIGN(fb->fb_addr, LA_PAGE_SIZE);
		fb_end = P2ROUNDUP(fb->fb_addr + fb->fb_size, LA_PAGE_SIZE);
		fb_valid = !la_boot_overlaps(fb_start, fb_end - fb_start,
		    kernel_pa, kernel_size) &&
		    !la_boot_overlaps(fb_start, fb_end - fb_start, map_pa, map_size) &&
		    (archive_span == 0 || !la_boot_overlaps(fb_start,
		    fb_end - fb_start, archive_pa, archive_span)) &&
		    (rsdp == 0 || !la_boot_overlaps(fb_start, fb_end - fb_start,
		    rsdp, 1));
	}

	count = map_size / stride;
	for (size_t index = 0; index < count; index++) {
		const struct la_efi_memdesc *desc = la_direct_va(map_pa + index * stride);
		struct la_boot_range *range = &la_boot_ranges[index];
		const uint64_t addr = desc->md_phys;
		uint64_t size;

		if (desc->md_pages == 0)
			continue;
		if (addr % LA_PAGE_SIZE != 0 || desc->md_pages > pa_limit / LA_PAGE_SIZE)
			la_boot_fail("invalid UEFI descriptor");
		size = desc->md_pages * LA_PAGE_SIZE;
		if (!la_boot_span_valid(addr, size, pa_limit))
			la_boot_fail("UEFI descriptor outside physical address space");

		range->lbr_available = desc->md_type == LA_EFI_CONVENTIONAL_MEMORY &&
		    (desc->md_attributes & LA_EFI_MEMORY_RUNTIME) == 0;
		if (fb_valid && la_boot_overlaps(addr, size, fb_start,
		    fb_end - fb_start) &&
		    ((desc->md_attributes & LA_EFI_MEMORY_RUNTIME) != 0 ||
		    (desc->md_type != LA_EFI_LOADER_DATA &&
		    desc->md_type != LA_EFI_BOOT_SERVICES_DATA &&
		    desc->md_type != LA_EFI_CONVENTIONAL_MEMORY &&
		    desc->md_type != LA_EFI_MEMORY_MAPPED_IO &&
		    !(desc->md_type == LA_EFI_RESERVED_MEMORY &&
		    addr <= fb_start && fb_end <= addr + size))))
			fb_valid = false;
		if (range->lbr_available &&
		    (la_boot_overlaps(addr, size, kernel_pa, kernel_size) ||
		    la_boot_overlaps(addr, size, map_pa, map_size) ||
		    (rsdp != 0 && la_boot_overlaps(addr, size, rsdp, 1))))
			la_boot_fail("UEFI conventional memory overlaps boot data");
		if (archive_span != 0 &&
		    la_boot_overlaps(addr, size, archive_pa, archive_span)) {
			if (desc->md_type != LA_EFI_LOADER_DATA ||
			    (desc->md_attributes & LA_EFI_MEMORY_RUNTIME) != 0 ||
			    addr > archive_pa || archive_pa + archive_span > addr + size)
				la_boot_fail("boot archive is not reserved in the EFI map");
			archive_reserved = true;
		}

		range->lbr_node.ml_address = addr;
		range->lbr_node.ml_size = size;
		memlist_insert(&range->lbr_node, &descriptors);
		if (la_efi_ram(desc->md_type)) {
			range->lbr_installed.ml_address = addr;
			range->lbr_installed.ml_size = size;
			memlist_insert(&range->lbr_installed, &phys_install);
		}
	}
	if (archive_span != 0 && !archive_reserved)
		la_boot_fail("boot archive is missing from the EFI map");
	la_bootops_init(archive_pa, archive_size);

	for (node = phys_install; node != NULL; node = node->ml_next) {
		physinstalled += node->ml_size >> LA_PAGE_SHIFT;
		physmax = ((node->ml_address + node->ml_size) >> LA_PAGE_SHIFT) - 1;
	}

	for (node = descriptors; node != NULL; ) {
		struct la_boot_range *range = (struct la_boot_range *)node;
		memlist_t *next = node->ml_next;

		if (node->ml_address == 0 && range->lbr_available) {
			node->ml_address += LA_PAGE_SIZE;
			node->ml_size -= LA_PAGE_SIZE;
		}
		if (!range->lbr_available || node->ml_size == 0) {
			memlist_del(node, &descriptors);
		} else if (node->ml_prev != NULL && node->ml_prev->ml_address +
		    node->ml_prev->ml_size == node->ml_address) {
			node->ml_prev->ml_size += node->ml_size;
			la_avail_pages += node->ml_size / LA_PAGE_SIZE;
			memlist_del(node, &descriptors);
		} else {
			la_avail_pages += node->ml_size / LA_PAGE_SIZE;
		}
		node = next;
	}
	if (fb_valid) {
		la_reserve_framebuffer(fb_start, fb_end, &descriptors);
		la_framebuffer = info->bi_framebuffer;
	}
	la_phys_avail = descriptors;
	if (la_phys_avail == NULL)
		la_boot_fail("no conventional UEFI memory");
}

uint64_t
la_bootmem_alloc(size_t pages)
{
	const uint64_t size = (uint64_t)pages * LA_PAGE_SIZE;
	memlist_t *range;
	uint64_t pa;
	uint64_t *ptr;

	if (la_bootmem_sealed)
		la_boot_fail("bootstrap allocation after physical page handoff");
	if (pages == 0 || pages > LA_PA_LIMIT / LA_PAGE_SIZE ||
	    memlist_find_span(la_phys_avail, size, LA_PAGE_SIZE, &pa) != MEML_SPANOP_OK)
		la_boot_fail("out of bootstrap memory");
	range = memlist_find(la_phys_avail, pa);
	if (range == NULL || range->ml_address != pa)
		la_boot_fail("unaligned bootstrap memory list");
	if (range->ml_size == size) {
		memlist_del(range, &la_phys_avail);
	} else {
		range->ml_address += size;
		range->ml_size -= size;
	}
	la_avail_pages -= pages;
	ptr = la_direct_va(pa);
	for (uint64_t index = 0; index < size / sizeof (*ptr); index++)
		ptr[index] = 0;
	return (pa);
}

void
la_bootmem_seal(void)
{
	la_bootmem_sealed = true;
}
