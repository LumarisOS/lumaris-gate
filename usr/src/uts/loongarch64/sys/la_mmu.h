#ifndef _SYS_LA_MMU_H
#define	_SYS_LA_MMU_H

#include <sys/la_boot.h>

#define	LA_VA_BITS		48
#define	LA_PT_INDEX_BITS	9
#define	LA_PT_ENTRIES		(1 << LA_PT_INDEX_BITS)
#define	LA_PT_PAIR_MASK		(LA_PT_ENTRIES - 2)
#define	LA_PT_LEVELS		4
#define	LA_PTE_NOCONSIST_BIT	7
#ifndef __ASSEMBLER__
#define	LA_USERLIMIT		(1UL << (LA_VA_BITS - 1))
#define	LA_PA_LIMIT		(1ULL << LA_PA_BITS)
#define	LA_PA_MASK		(LA_PA_LIMIT - 1)

#define	LA_PTE_VALID		(1ULL << 0)
#define	LA_PTE_DIRTY		(1ULL << 1)
#define	LA_PTE_PLV_USER		(3ULL << 2)
#define	LA_PTE_MAT_MASK		(3ULL << 4)
#define	LA_PTE_MAT_SUC		(0ULL << 4)
#define	LA_PTE_MAT_CC		(1ULL << 4)
#define	LA_PTE_NOCONSIST	(1ULL << LA_PTE_NOCONSIST_BIT)
#define	LA_PTE_NR		(1ULL << 61)
#define	LA_PTE_NX		(1ULL << 62)
#define	LA_PTE_PA_MASK		(LA_PA_MASK & ~(LA_PAGE_SIZE - 1UL))

typedef enum la_boot_prot {
	LA_BOOT_RO,
	LA_BOOT_RW,
	LA_BOOT_RX,
} la_boot_prot_t;

typedef uint64_t (*la_pt_alloc_t)(void);
typedef void (*la_pt_release_t)(uint64_t);

typedef struct la_boot_mmu {
	uint64_t lbm_pgdl;
	uint64_t lbm_pgdh;
	uint64_t lbm_asid;
	la_pt_alloc_t lbm_alloc;
	la_pt_release_t lbm_release;
} la_boot_mmu_t;

static inline uint64_t
la_direct_pa(const void *addr)
{
	return ((uintptr_t)addr & LA_PA_MASK);
}

static inline void *
la_direct_va(uint64_t pa)
{
	return ((void *)(LA_DMW_CACHED | pa));
}

extern void la_boot_mmu_init(la_boot_mmu_t *, la_pt_alloc_t);
extern void la_boot_mmu_enable(const la_boot_mmu_t *);
extern void la_mmu_switch_user(const la_boot_mmu_t *);
extern int la_boot_map(const la_boot_mmu_t *, uintptr_t, uint64_t, la_boot_prot_t);
extern int la_boot_unmap(const la_boot_mmu_t *, uintptr_t);
extern uint64_t la_mmu_lookup(const la_boot_mmu_t *, uintptr_t);
extern int la_mmu_map(const la_boot_mmu_t *, uintptr_t, uint64_t, uint64_t);
extern int la_mmu_set_leaf(const la_boot_mmu_t *, uintptr_t, uint64_t, uint64_t);

#endif
#endif
