#include <sys/la_cpu.h>
#include <sys/la_mmu.h>

#define	LA_INVTLB_ASID_VA	5
#define	LA_PT_SHIFT(level)	(LA_PAGE_SHIFT + (level) * LA_PT_INDEX_BITS)

_Static_assert(LA_PT_ENTRIES * sizeof (uint64_t) == LA_PAGE_SIZE,
    "page table fits one page");

struct la_pt_path {
	uint64_t *lpp_parent[LA_PT_LEVELS - 1];
	unsigned int lpp_depth;
};

static uint64_t *
la_boot_pte(const la_boot_mmu_t *mmu, uintptr_t va, int create,
    struct la_pt_path *path)
{
	uint64_t pa = va < LA_USERLIMIT ? mmu->lbm_pgdl : mmu->lbm_pgdh;
	uint64_t *table = la_direct_va(pa);

	if (pa == 0 || va % LA_PAGE_SIZE != 0 ||
	    (va >= LA_USERLIMIT && va < LA_KERNEL_BASE))
		return (0);

	for (int level = LA_PT_LEVELS - 1; level > 0; level--) {
		uint64_t *slot = &table[(va >> LA_PT_SHIFT(level)) & (LA_PT_ENTRIES - 1)];

		pa = *slot;
		if (pa == 0) {
			if (!create)
				return (0);
			pa = mmu->lbm_alloc();
			if (pa == 0)
				return (0);
			__asm__ volatile ("dbar 0" ::: "memory");
			*slot = pa;
		}
		path->lpp_parent[path->lpp_depth++] = slot;
		table = la_direct_va(pa);
	}
	return (&table[(va >> LA_PAGE_SHIFT) & (LA_PT_ENTRIES - 1)]);
}

static void
la_boot_prune(const la_boot_mmu_t *mmu, struct la_pt_path *path)
{
	if (mmu->lbm_release == 0)
		return;
	while (path->lpp_depth != 0) {
		uint64_t *parent = path->lpp_parent[--path->lpp_depth];
		uint64_t pa = *parent;
		const uint64_t *table = la_direct_va(pa);

		for (unsigned int index = 0; index < LA_PT_ENTRIES; index++) {
			if (table[index] != 0)
				return;
		}
		*parent = 0;
		__asm__ volatile ("dbar 0" ::: "memory");
		mmu->lbm_release(pa);
	}
}

static void
la_boot_invalidate(uint64_t asid, uintptr_t va)
{
	__asm__ volatile ("dbar 0; invtlb %0, %1, %2; ibar 0" ::
	    "i" (LA_INVTLB_ASID_VA), "r" (asid), "r" (va) : "memory");
}

void
la_boot_mmu_init(la_boot_mmu_t *mmu, la_pt_alloc_t alloc)
{
	mmu->lbm_pgdl = alloc();
	mmu->lbm_pgdh = alloc();
	mmu->lbm_asid = 1;
	mmu->lbm_alloc = alloc;
	mmu->lbm_release = 0;
}

void
la_boot_mmu_enable(const la_boot_mmu_t *mmu)
{
	la_csr_write(LA_CSR_PWCL, LA_PT_SHIFT(0) | (LA_PT_INDEX_BITS << 5) |
	    (LA_PT_SHIFT(1) << 10) | (LA_PT_INDEX_BITS << 15) |
	    (LA_PT_SHIFT(2) << 20) | (LA_PT_INDEX_BITS << 25));
	la_csr_write(LA_CSR_PWCH, LA_PT_SHIFT(3) | (LA_PT_INDEX_BITS << 6));
	la_csr_write(LA_CSR_STLBPS, LA_PAGE_SHIFT);
	la_csr_write(LA_CSR_TLBREHI, LA_PAGE_SHIFT);
	la_csr_write(LA_CSR_PGDL, mmu->lbm_pgdl);
	la_csr_write(LA_CSR_PGDH, mmu->lbm_pgdh);
	la_csr_write(LA_CSR_ASID, mmu->lbm_asid);
	__asm__ volatile ("dbar 0; invtlb 0, $zero, $zero; ibar 0" ::: "memory");
}

void
la_mmu_switch_user(const la_boot_mmu_t *mmu)
{
	uint64_t status = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);

	if (la_csr_read(LA_CSR_PGDL) != mmu->lbm_pgdl) {
		la_csr_write(LA_CSR_PGDL, mmu->lbm_pgdl);
		__asm__ volatile ("dbar 0; invtlb 0, $zero, $zero; ibar 0" :::
		    "memory");
	}
	(void) la_csr_xchg(LA_CSR_CRMD, status, LA_CRMD_IE);
}

int
la_mmu_set_leaf(const la_boot_mmu_t *mmu, uintptr_t va, uint64_t pa,
    uint64_t prot)
{
	uint64_t *pte;
	struct la_pt_path path;

	if ((pa & ~LA_PTE_PA_MASK) != 0 ||
	    (prot & ~(LA_PTE_DIRTY | LA_PTE_NR | LA_PTE_NX | LA_PTE_PLV_USER |
	    LA_PTE_MAT_CC | LA_PTE_NOCONSIST | LA_PTE_VALID)) != 0 ||
	    (pa | prot) == 0 ||
	    ((prot & LA_PTE_PLV_USER) != 0 &&
	    ((prot & LA_PTE_PLV_USER) != LA_PTE_PLV_USER || va >= LA_USERLIMIT)))
		return (-1);
	path.lpp_depth = 0;
	pte = la_boot_pte(mmu, va, 1, &path);
	if (pte == 0) {
		la_boot_prune(mmu, &path);
		return (-1);
	}
	*pte = pa | prot;
	la_boot_invalidate(mmu->lbm_asid, va);
	return (0);
}

int
la_mmu_map(const la_boot_mmu_t *mmu, uintptr_t va, uint64_t pa, uint64_t prot)
{
	return (la_mmu_set_leaf(mmu, va, pa, prot | LA_PTE_VALID));
}

int
la_boot_map(const la_boot_mmu_t *mmu, uintptr_t va, uint64_t pa,
    la_boot_prot_t prot)
{
	switch (prot) {
	case LA_BOOT_RO:
		return (la_mmu_map(mmu, va, pa, LA_PTE_MAT_CC | LA_PTE_NX));
	case LA_BOOT_RW:
		return (la_mmu_map(mmu, va, pa,
		    LA_PTE_MAT_CC | LA_PTE_DIRTY | LA_PTE_NX));
	case LA_BOOT_RX:
		return (la_mmu_map(mmu, va, pa, LA_PTE_MAT_CC));
	default:
		return (-1);
	}
}

uint64_t
la_mmu_lookup(const la_boot_mmu_t *mmu, uintptr_t va)
{
	struct la_pt_path path = { .lpp_depth = 0 };
	uint64_t *pte = la_boot_pte(mmu, va & ~(LA_PAGE_SIZE - 1UL), 0, &path);

	return (pte != 0 ? *pte : 0);
}

int
la_boot_unmap(const la_boot_mmu_t *mmu, uintptr_t va)
{
	struct la_pt_path path;
	uint64_t *pte;

	path.lpp_depth = 0;
	pte = la_boot_pte(mmu, va, 0, &path);
	if (pte == 0 || *pte == 0)
		return (-1);
	*pte = 0;
	la_boot_invalidate(mmu->lbm_asid, va);
	la_boot_prune(mmu, &path);
	return (0);
}
