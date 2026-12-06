#include <sys/archsystm.h>
#include <sys/atomic.h>
#include <sys/avl.h>
#include <sys/copyops.h>
#include <sys/disp.h>
#include <sys/errno.h>
#include <sys/kmem.h>
#include <sys/la_cpu.h>
#include <sys/la_mmu.h>
#include <sys/la_platform.h>
#include <sys/mman.h>
#include <sys/proc.h>
#include <sys/privregs.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>
#include <sys/vmsystm.h>
#include <vm/as.h>
#include <vm/hat.h>
#include <vm/page.h>
#include <vm/seg_kmem.h>

struct hat {
	la_boot_mmu_t lh_mmu;
	kmutex_t lh_lock;
	struct as *lh_as;
	void *lh_root;
	size_t lh_mapped;
	avl_tree_t lh_mappings;
};

typedef struct la_mapping {
	avl_node_t lm_node;
	uintptr_t lm_va;
	struct hat *lm_hat;
	page_t *lm_page;
	struct la_mapping *lm_next;
	struct la_mapping *lm_prev;
	uint_t lm_attr;
	uint_t lm_locks;
	uint_t lm_access;
} la_mapping_t;

static struct hat la_kernel_hat;
static kmutex_t la_mapping_lock;

#pragma weak grow

static uint64_t la_hat_pte_prot(uint_t);

static int
la_mapping_compare(const void *left, const void *right)
{
	const la_mapping_t *first = left;
	const la_mapping_t *second = right;

	return (AVL_CMP(first->lm_va, second->lm_va));
}

static void
la_hat_lock_init(struct hat *hat)
{
	mutex_init(&hat->lh_lock, NULL, MUTEX_DEFAULT, NULL);
	avl_create(&hat->lh_mappings, la_mapping_compare, sizeof (la_mapping_t),
	    offsetof(la_mapping_t, lm_node));
}

static la_mapping_t *
la_mapping_find(struct hat *hat, uintptr_t va)
{
	la_mapping_t key = { .lm_va = P2ALIGN(va, PAGESIZE) };

	ASSERT(MUTEX_HELD(&hat->lh_lock));
	return (avl_find(&hat->lh_mappings, &key, NULL));
}

static void
la_mapping_sync(la_mapping_t *mapping)
{
	struct as *as = mapping->lm_hat->lh_as;

	hat_page_setattr(mapping->lm_page, mapping->lm_access);
	if (as->a_vbits != 0)
		hat_setstat(as, (caddr_t)mapping->lm_va, PAGESIZE,
		    mapping->lm_access);
}

static void
la_mapping_update(la_mapping_t *mapping)
{
	uint64_t pte = LA_PTE_MAT_CC | la_hat_pte_prot(mapping->lm_attr);

	if ((mapping->lm_access & P_REF) != 0)
		pte |= LA_PTE_VALID;
	if ((mapping->lm_access & P_MOD) == 0)
		pte &= ~LA_PTE_DIRTY;
	VERIFY0(la_mmu_set_leaf(&mapping->lm_hat->lh_mmu, mapping->lm_va,
	    (uint64_t)page_pptonum(mapping->lm_page) << PAGESHIFT, pte));
}

static boolean_t
la_mapping_touch(la_mapping_t *mapping, uint_t prot, boolean_t user)
{
	uint_t access = P_REF | (prot == PROT_WRITE ? P_MOD : 0);
	uint_t required = prot | (user ? PROT_USER : 0);

	if (mapping == NULL || (mapping->lm_attr & required) != required)
		return (B_FALSE);
	if ((mapping->lm_access & access) != access) {
		mapping->lm_access |= access;
		la_mapping_update(mapping);
		return (B_TRUE);
	}
	return (B_FALSE);
}

typedef enum la_user_copy_op {
	LA_COPY_IN,
	LA_COPY_OUT,
	LA_COPY_USER,
	LA_ZERO_USER
} la_user_copy_op_t;

static struct hat *
la_user_hat(void)
{
	const struct as *as = curproc->p_as;

	return (as == NULL || as == &kas ? NULL : as->a_hat);
}

boolean_t
la_hat_access_trap(struct regs *regs)
{
	const uintptr_t addr = regs->r_badv;
	const boolean_t user = (regs->r_prmd & LA_PRMD_PPLV_MASK) == LA_PRMD_USER;
	struct hat *hat;
	uint64_t mode;
	uint_t prot;
	boolean_t handled;

	switch (LA_ESTAT_ECODE(regs->r_estat)) {
	case LA_ECODE_PIL:
		prot = PROT_READ;
		break;
	case LA_ECODE_PIS:
	case LA_ECODE_PME:
		prot = PROT_WRITE;
		break;
	case LA_ECODE_PIF:
		prot = PROT_EXEC;
		break;
	default:
		return (B_FALSE);
	}
	if (addr < LA_USERLIMIT)
		hat = user ? la_user_hat() : NULL;
	else if (!user && addr >= LA_SEGMAP_START && addr < LA_HEAP_END)
		hat = kas.a_hat;
	else
		hat = NULL;
	if (hat == NULL)
		return (B_FALSE);
	mode = la_csr_xchg(LA_CSR_CRMD, regs->r_prmd & LA_PRMD_PIE, LA_CRMD_IE);
	mutex_enter(&hat->lh_lock);
	handled = la_mapping_touch(la_mapping_find(hat, addr), prot, user);
	mutex_exit(&hat->lh_lock);
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
	return (handled);
}

static void *
la_user_map_locked(struct hat *hat, uintptr_t addr, boolean_t write)
{
	const uint64_t required = LA_PTE_VALID | LA_PTE_PLV_USER |
	    (write ? LA_PTE_DIRTY : 0);
	const uint64_t mask = required | (write ? 0 : LA_PTE_NR);
	uint64_t pte;

	(void) la_mapping_touch(la_mapping_find(hat, addr),
	    write ? PROT_WRITE : PROT_READ, B_TRUE);
	pte = la_mmu_lookup(&hat->lh_mmu, addr);

	if ((pte & mask) != required || (pte & LA_PTE_MAT_MASK) != LA_PTE_MAT_CC)
		return (NULL);
	return (la_direct_va((pte & LA_PTE_PA_MASK) + (addr & PAGEOFFSET)));
}

static boolean_t
la_user_fault(struct hat *hat, uintptr_t addr, boolean_t write)
{
	struct as *as = curproc->p_as;
	enum fault_type type;
	faultcode_t result;

	if (!interrupts_enabled() || servicing_interrupt())
		return (B_FALSE);

	type = hat_probe(hat, (caddr_t)addr) ? F_PROT : F_INVAL;
	result = as_fault(hat, as, (caddr_t)addr, 1, type,
	    write ? S_WRITE : S_READ);
	return (result == 0 || (result == FC_NOMAP && grow != NULL &&
	    addr < (uintptr_t)curproc->p_usrstack && grow((caddr_t)addr)));
}

static int
la_user_copy(const void *src, void *dst, size_t size, la_user_copy_op_t op,
    boolean_t string, size_t *copied)
{
	const boolean_t from_user = op == LA_COPY_IN || op == LA_COPY_USER;
	const boolean_t to_user = op != LA_COPY_IN;
	struct hat *hat = la_user_hat();
	uintptr_t input_addr = (uintptr_t)src;
	uintptr_t output_addr = (uintptr_t)dst;
	size_t done = 0;

	if ((from_user && (input_addr >= LA_USERLIMIT ||
	    (!string && size > LA_USERLIMIT - input_addr))) ||
	    (to_user && (output_addr >= LA_USERLIMIT ||
	    (!string && size > LA_USERLIMIT - output_addr))))
		return (EFAULT);
	if (size != 0 && hat == NULL)
		return (EFAULT);

	while (done < size) {
		size_t count = size - done;
		const char *input = (const char *)input_addr;
		char *output = (char *)output_addr;
		boolean_t read_fault = B_FALSE, write_fault = B_FALSE;

		if ((from_user && input_addr >= LA_USERLIMIT) ||
		    (to_user && output_addr >= LA_USERLIMIT))
			return (EFAULT);
		if (from_user)
			count = MIN(count, PAGESIZE - (input_addr & PAGEOFFSET));
		if (to_user)
			count = MIN(count, PAGESIZE - (output_addr & PAGEOFFSET));
	retry:
		mutex_enter(&hat->lh_lock);
		if (from_user &&
		    (input = la_user_map_locked(hat, input_addr, B_FALSE)) == NULL) {
			mutex_exit(&hat->lh_lock);
			if (read_fault || !la_user_fault(hat, input_addr, B_FALSE))
				return (EFAULT);
			read_fault = B_TRUE;
			goto retry;
		}
		if (to_user &&
		    (output = la_user_map_locked(hat, output_addr, B_TRUE)) == NULL) {
			mutex_exit(&hat->lh_lock);
			if (write_fault || !la_user_fault(hat, output_addr, B_TRUE))
				return (EFAULT);
			write_fault = B_TRUE;
			goto retry;
		}
		if (string) {
			for (size_t index = 0; index < count; index++) {
				char byte = input[index];

				output[index] = byte;
				if (byte == '\0') {
					mutex_exit(&hat->lh_lock);
					if (copied != NULL)
						*copied = done + index + 1;
					return (0);
				}
			}
		} else if (op == LA_ZERO_USER) {
			bzero(output, count);
		} else if (from_user && to_user) {
			for (size_t index = 0; index < count; index++)
				output[index] = input[index];
		} else {
			bcopy(input, output, count);
		}
		mutex_exit(&hat->lh_lock);
		done += count;
		input_addr += count;
		output_addr += count;
	}
	if (op == LA_COPY_USER && string && copied != NULL)
		*copied = done;
	return (string ? ENAMETOOLONG : 0);
}

int
copyin(const void *src, void *dst, size_t size)
{
	if (la_user_copy(src, dst, size, LA_COPY_IN, B_FALSE, NULL) == 0)
		return (0);
	if (curthread->t_copyops != NULL)
		return (curthread->t_copyops->cp_copyin(src, dst, size));
	return (-1);
}

int
copyout(const void *src, void *dst, size_t size)
{
	if (la_user_copy(src, dst, size, LA_COPY_OUT, B_FALSE, NULL) == 0)
		return (0);
	if (curthread->t_copyops != NULL)
		return (curthread->t_copyops->cp_copyout(src, dst, size));
	return (-1);
}

int
copyinstr(const char *src, char *dst, size_t size, size_t *copied)
{
	int error = la_user_copy(src, dst, size, LA_COPY_IN, B_TRUE, copied);

	if (error == EFAULT && curthread->t_copyops != NULL)
		return (curthread->t_copyops->cp_copyinstr(src, dst, size, copied));
	return (error);
}

int
copyoutstr(const char *src, char *dst, size_t size, size_t *copied)
{
	int error = la_user_copy(src, dst, size, LA_COPY_OUT, B_TRUE, copied);

	if (error == EFAULT && curthread->t_copyops != NULL)
		return (curthread->t_copyops->cp_copyoutstr(src, dst, size, copied));
	return (error);
}

int
xcopyin(const void *src, void *dst, size_t size)
{
	int error = la_user_copy(src, dst, size, LA_COPY_IN, B_FALSE, NULL);

	if (error != 0 && curthread->t_copyops != NULL)
		return (curthread->t_copyops->cp_xcopyin(src, dst, size));
	return (error);
}

int
xcopyout(const void *src, void *dst, size_t size)
{
	int error = la_user_copy(src, dst, size, LA_COPY_OUT, B_FALSE, NULL);

	if (error != 0 && curthread->t_copyops != NULL)
		return (curthread->t_copyops->cp_xcopyout(src, dst, size));
	return (error);
}

int
xcopyin_nta(const void *src, void *dst, size_t size, int copy_cached)
{
	(void) copy_cached;
	return (xcopyin(src, dst, size));
}

int
xcopyout_nta(const void *src, void *dst, size_t size, int copy_cached)
{
	(void) copy_cached;
	return (xcopyout(src, dst, size));
}

void
copyin_noerr(const void *src, void *dst, size_t size)
{
	if (la_user_copy(src, dst, size, LA_COPY_IN, B_FALSE, NULL) != 0)
		la_user_access_fault();
}

void
copyout_noerr(const void *src, void *dst, size_t size)
{
	if (la_user_copy(src, dst, size, LA_COPY_OUT, B_FALSE, NULL) != 0)
		la_user_access_fault();
}

int
copyinstr_noerr(const char *src, char *dst, size_t size, size_t *copied)
{
	return (la_user_copy(src, dst, size, LA_COPY_IN, B_TRUE, copied));
}

int
copyoutstr_noerr(const char *src, char *dst, size_t size, size_t *copied)
{
	return (la_user_copy(src, dst, size, LA_COPY_OUT, B_TRUE, copied));
}

void
ucopy(const void *src, void *dst, size_t size)
{
	if (la_user_copy(src, dst, size, LA_COPY_USER, B_FALSE, NULL) != 0)
		la_user_access_fault();
}

void
ucopystr(const char *src, char *dst, size_t size, size_t *copied)
{
	if (la_user_copy(src, dst, size, LA_COPY_USER, B_TRUE, copied) == EFAULT)
		la_user_access_fault();
}

void
uzero(void *dst, size_t size)
{
	if (la_user_copy(NULL, dst, size, LA_ZERO_USER, B_FALSE, NULL) != 0)
		la_user_access_fault();
}

static void *
la_user_scalar_enter(struct hat *hat, const void *ptr, size_t size,
    boolean_t write)
{
	uintptr_t addr = (uintptr_t)ptr;
	void *mapped;

	if (hat == NULL || addr >= LA_USERLIMIT || (addr & (size - 1)) != 0)
		return (NULL);
	mutex_enter(&hat->lh_lock);
	mapped = la_user_map_locked(hat, addr, write);
	if (mapped != NULL)
		return (mapped);
	mutex_exit(&hat->lh_lock);
	if (!la_user_fault(hat, addr, write))
		return (NULL);
	mutex_enter(&hat->lh_lock);
	mapped = la_user_map_locked(hat, addr, write);
	if (mapped == NULL)
		mutex_exit(&hat->lh_lock);
	return (mapped);
}

#define	LA_USER_WORD(bits, type) \
static int \
la_fuword##bits(const void *src, type *dst) \
{ \
	struct hat *hat = la_user_hat(); \
	const type *mapped = la_user_scalar_enter(hat, src, sizeof (type), \
	    B_FALSE); \
	type value; \
\
	if (mapped == NULL) \
		return (-1); \
	value = __atomic_load_n(mapped, __ATOMIC_RELAXED); \
	mutex_exit(&hat->lh_lock); \
	*dst = value; \
	return (0); \
} \
\
static int \
la_suword##bits(void *dst, type value) \
{ \
	struct hat *hat = la_user_hat(); \
	type *mapped = la_user_scalar_enter(hat, dst, sizeof (type), B_TRUE); \
\
	if (mapped == NULL) \
		return (-1); \
	__atomic_store_n(mapped, value, __ATOMIC_RELAXED); \
	mutex_exit(&hat->lh_lock); \
	return (0); \
} \
\
int \
fuword##bits(const void *src, type *dst) \
{ \
	int error = la_fuword##bits(src, dst); \
\
	if (error != 0 && curthread->t_copyops != NULL) \
		return (curthread->t_copyops->cp_fuword##bits(src, dst)); \
	return (error); \
} \
\
int \
suword##bits(void *dst, type value) \
{ \
	int error = la_suword##bits(dst, value); \
\
	if (error != 0 && curthread->t_copyops != NULL) \
		return (curthread->t_copyops->cp_suword##bits(dst, value)); \
	return (error); \
} \
\
void \
fuword##bits##_noerr(const void *src, type *dst) \
{ \
	if (la_fuword##bits(src, dst) != 0) \
		la_user_access_fault(); \
} \
\
void \
suword##bits##_noerr(void *dst, type value) \
{ \
	if (la_suword##bits(dst, value) != 0) \
		la_user_access_fault(); \
}

LA_USER_WORD(8, uint8_t)
LA_USER_WORD(16, uint16_t)
LA_USER_WORD(32, uint32_t)
LA_USER_WORD(64, uint64_t)

extern __typeof__(fuword64) fulword __attribute__((alias("fuword64")));
extern __typeof__(suword64) sulword __attribute__((alias("suword64")));
extern __typeof__(suword8) subyte __attribute__((alias("suword8")));
extern __typeof__(fuword64_noerr) fulword_noerr
    __attribute__((alias("fuword64_noerr")));
extern __typeof__(suword64_noerr) sulword_noerr
    __attribute__((alias("suword64_noerr")));
extern __typeof__(suword8_noerr) subyte_noerr
    __attribute__((alias("suword8_noerr")));

int
ulock_try(lock_t *lock)
{
	struct hat *hat = la_user_hat();
	lock_t *mapped = la_user_scalar_enter(hat, lock, sizeof (*lock), B_TRUE);
	lock_t expected = 0;
	int acquired;

	if (mapped == NULL)
		la_user_access_fault();
	acquired = __atomic_compare_exchange_n(mapped, &expected, 1, 0,
	    __ATOMIC_ACQUIRE, __ATOMIC_RELAXED);
	mutex_exit(&hat->lh_lock);
	return (acquired);
}

void
ulock_clear(lock_t *lock)
{
	struct hat *hat = la_user_hat();
	lock_t *mapped = la_user_scalar_enter(hat, lock, sizeof (*lock), B_TRUE);

	if (mapped == NULL)
		la_user_access_fault();
	__atomic_store_n(mapped, 0, __ATOMIC_RELEASE);
	mutex_exit(&hat->lh_lock);
}

static uint64_t
la_hat_pte_prot(uint_t attr)
{
	uint64_t prot = 0;

	if ((attr & PROT_READ) == 0)
		prot |= LA_PTE_NR;
	if (attr & PROT_WRITE)
		prot |= LA_PTE_DIRTY;
	if (attr & PROT_USER)
		prot |= LA_PTE_PLV_USER;
	if ((attr & PROT_EXEC) == 0)
		prot |= LA_PTE_NX;
	return (prot);
}

void
la_hat_init(la_boot_mmu_t *mmu)
{
	mutex_init(&la_mapping_lock, NULL, MUTEX_DEFAULT, NULL);
	la_hat_lock_init(&la_kernel_hat);
	mmu->lbm_alloc = la_hat_pt_alloc;
	mmu->lbm_release = la_hat_pt_free;
	la_kernel_hat.lh_mmu = *mmu;
	la_kernel_hat.lh_as = &kas;
	kas.a_hat = &la_kernel_hat;
}

void
hat_init(void)
{
	hrm_hashtab = kmem_zalloc(HRM_HASHSIZE * sizeof (*hrm_hashtab), KM_SLEEP);
}

void
hat_enter(struct hat *hat)
{
	mutex_enter(&hat->lh_lock);
}

void
hat_exit(struct hat *hat)
{
	mutex_exit(&hat->lh_lock);
}

int
hat_stats_enable(struct hat *hat)
{
	(void) hat;
	return (1);
}

void
hat_stats_disable(struct hat *hat)
{
	(void) hat;
}

struct hat *
hat_alloc(struct as *as)
{
	struct hat *hat;
	pfn_t pfn;

	VERIFY(as != &kas);
	ASSERT(AS_WRITE_HELD(as));
	hat = kmem_zalloc(sizeof (*hat), KM_SLEEP);
	la_hat_lock_init(hat);
	hat->lh_as = as;
	hat->lh_root = segkmem_alloc(heap_arena, PAGESIZE, VM_SLEEP);
	pfn = hat_getpfnum(kas.a_hat, hat->lh_root);
	VERIFY(pfn != PFN_INVALID);
	bzero(hat->lh_root, PAGESIZE);
	hat->lh_mmu = la_kernel_hat.lh_mmu;
	hat->lh_mmu.lbm_pgdl = pfn << PAGESHIFT;
	return (hat);
}

void
hat_free_start(struct hat *hat)
{
	VERIFY(hat != &la_kernel_hat &&
	    la_csr_read(LA_CSR_PGDL) != hat->lh_mmu.lbm_pgdl);
}

void
hat_free_end(struct hat *hat)
{
	uint64_t *root = hat->lh_root;

	hat_free_start(hat);
	for (size_t index = 0; index < LA_PT_ENTRIES; index++)
		VERIFY(root[index] == 0);
	if (hat->lh_as->a_vbits != 0)
		hat_freestat(hat->lh_as, 0);
	segkmem_free(heap_arena, root, PAGESIZE);
	avl_destroy(&hat->lh_mappings);
	mutex_destroy(&hat->lh_lock);
	kmem_free(hat, sizeof (*hat));
}

int
hat_dup(struct hat *old, struct hat *new, caddr_t addr, size_t len, uint_t flags)
{
	VERIFY(old != kas.a_hat && new != kas.a_hat && addr == NULL && len == 0);
	return (flags == HAT_DUP_ALL || flags == HAT_DUP_SRD ? 0 : ENOTSUP);
}

void
hat_setup(struct hat *hat, int flags)
{
	(void) flags;
	la_mmu_switch_user(&hat->lh_mmu);
}

void
hat_thread_exit(kthread_t *thread)
{
	VERIFY(ttoproc(thread)->p_as == &kas);
	hat_setup(kas.a_hat, HAT_ALLOC);
}

size_t
hat_get_mapped_size(struct hat *hat)
{
	size_t size;

	mutex_enter(&hat->lh_lock);
	size = hat->lh_mapped;
	mutex_exit(&hat->lh_lock);
	return (size);
}

static void
la_hat_check(struct hat *hat, uintptr_t addr, size_t len)
{
	uintptr_t start = hat == &la_kernel_hat ? LA_SEGMAP_START : PAGESIZE;
	uintptr_t end = hat == &la_kernel_hat ? LA_HEAP_END : LA_USERLIMIT;

	if (addr < start || addr >= end ||
	    (addr & PAGEOFFSET) != 0 || (len & PAGEOFFSET) != 0 ||
	    len > end - addr)
		la_boot_fail("unsupported LoongArch HAT range");
}

void
hat_map(struct hat *hat, caddr_t addr, size_t len, uint_t flags)
{
	VERIFY(flags == HAT_MAP);
	la_hat_check(hat, (uintptr_t)addr, len);
}

void
hat_memload_array(struct hat *hat, caddr_t addr, size_t len, page_t **pages,
    uint_t attr, uint_t flags)
{
	la_hat_check(hat, (uintptr_t)addr, len);
	for (size_t off = 0; off < len; off += PAGESIZE)
		hat_memload(hat, addr + off, *pages++, attr, flags);
}

void
hat_memload_region(struct hat *hat, caddr_t addr, page_t *page, uint_t attr,
    uint_t flags, hat_region_cookie_t cookie)
{
	VERIFY(!HAT_IS_REGION_COOKIE_VALID(cookie));
	hat_memload(hat, addr, page, attr, flags);
}

void
hat_memload_array_region(struct hat *hat, caddr_t addr, size_t len,
    page_t **pages, uint_t attr, uint_t flags, hat_region_cookie_t cookie)
{
	VERIFY(!HAT_IS_REGION_COOKIE_VALID(cookie));
	hat_memload_array(hat, addr, len, pages, attr, flags);
}

void
hat_join_srd(struct hat *hat, vnode_t *vnode)
{
	(void) hat;
	(void) vnode;
}

hat_region_cookie_t
hat_join_region(struct hat *hat, caddr_t addr, size_t len, void *object,
    u_offset_t offset, uchar_t prot, uchar_t size, hat_rgn_cb_func_t callback,
    uint_t flags)
{
	(void) hat;
	(void) addr;
	(void) len;
	(void) object;
	(void) offset;
	(void) prot;
	(void) size;
	(void) callback;
	(void) flags;
	return (HAT_INVALID_REGION_COOKIE);
}

void
hat_leave_region(struct hat *hat, hat_region_cookie_t cookie, uint_t flags)
{
	(void) hat;
	(void) flags;
	VERIFY(!HAT_IS_REGION_COOKIE_VALID(cookie));
}

void
hat_dup_region(struct hat *hat, hat_region_cookie_t cookie)
{
	(void) hat;
	VERIFY(!HAT_IS_REGION_COOKIE_VALID(cookie));
}

void
hat_unlock_region(struct hat *hat, caddr_t addr, size_t len,
    hat_region_cookie_t cookie)
{
	VERIFY(!HAT_IS_REGION_COOKIE_VALID(cookie));
	hat_unlock(hat, addr, len);
}

static void
la_hat_load_locked(struct hat *hat, uintptr_t va, pfn_t pfn, uint64_t prot,
    page_t *pp)
{
	if (la_mmu_lookup(&hat->lh_mmu, va) != 0 ||
	    la_mmu_map(&hat->lh_mmu, va, (uint64_t)pfn << PAGESHIFT, prot) != 0)
		la_boot_fail("cannot load LoongArch HAT mapping");
	if (pp != NULL)
		atomic_inc_uint(&pp->p_share);
	hat->lh_mapped += PAGESIZE;
}

void
hat_memload(struct hat *hat, caddr_t addr, page_t *pp, uint_t attr,
    uint_t flags)
{
	const uintptr_t va = (uintptr_t)addr;
	la_mapping_t *mapping, *new;

	la_hat_check(hat, va, PAGESIZE);
	if ((flags & ~(HAT_LOAD_LOCK | HAT_NO_KALLOC | HAT_LOAD_TEXT |
	    HAT_LOAD_ADV)) != 0 ||
	    (attr & ~(PROT_READ | PROT_WRITE | PROT_EXEC | PROT_USER |
	    HAT_NOSYNC)) != 0 || (hat == &la_kernel_hat && (attr & PROT_USER)) ||
	    !PAGE_LOCKED(pp) || PP_ISFREE(pp))
		la_boot_fail("unsupported LoongArch HAT mapping");
	if ((attr & HAT_NOSYNC) != 0) {
		VERIFY((flags & HAT_LOAD_LOCK) != 0);
		mutex_enter(&hat->lh_lock);
		la_hat_load_locked(hat, va, page_pptonum(pp),
		    LA_PTE_MAT_CC | la_hat_pte_prot(attr), pp);
		mutex_exit(&hat->lh_lock);
		return;
	}
	VERIFY((flags & HAT_NO_KALLOC) == 0);

	new = kmem_zalloc(sizeof (*new),
	    (flags & HAT_LOAD_ADV) != 0 ? KM_NOSLEEP : KM_SLEEP);
	mutex_enter(&la_mapping_lock);
	mutex_enter(&hat->lh_lock);
	mapping = la_mapping_find(hat, va);
	if (mapping == NULL) {
		if (new == NULL) {
			mutex_exit(&hat->lh_lock);
			mutex_exit(&la_mapping_lock);
			return;
		}
		VERIFY0(la_mmu_lookup(&hat->lh_mmu, va));
		mapping = new;
		new = NULL;
		mapping->lm_va = va;
		mapping->lm_hat = hat;
		mapping->lm_page = pp;
		mapping->lm_next = pp->p_mapping;
		if (mapping->lm_next != NULL)
			mapping->lm_next->lm_prev = mapping;
		pp->p_mapping = mapping;
		avl_add(&hat->lh_mappings, mapping);
		atomic_inc_uint(&pp->p_share);
		hat->lh_mapped += PAGESIZE;
	}
	VERIFY(mapping->lm_page == pp);
	if ((flags & HAT_LOAD_LOCK) != 0) {
		VERIFY(mapping->lm_locks != UINT_MAX);
		mapping->lm_locks++;
	}
	mapping->lm_attr = attr;
	la_mapping_update(mapping);
	mutex_exit(&hat->lh_lock);
	mutex_exit(&la_mapping_lock);
	if (new != NULL)
		kmem_free(new, sizeof (*new));
}

void
hat_devload(struct hat *hat, caddr_t addr, size_t len, pfn_t pfn, uint_t attr,
    int flags)
{
	uintptr_t va = (uintptr_t)addr;
	const pfn_t limit = LA_PA_LIMIT >> PAGESHIFT;
	const uint64_t prot = la_hat_pte_prot(attr);

	la_hat_check(hat, va, len);
	if (hat != &la_kernel_hat || pfn >= limit || btop(len) > limit - pfn ||
	    (flags & ~HAT_LOAD_NOCONSIST) != HAT_LOAD_LOCK ||
	    (attr & ~(PROT_READ | PROT_WRITE | HAT_NOSYNC)) != 0)
		la_boot_fail("unsupported LoongArch HAT physical mapping");

	mutex_enter(&hat->lh_lock);
	for (const uintptr_t end = va + len; va < end; va += PAGESIZE, pfn++) {
		boolean_t ram = pf_is_memory(pfn);
		uint64_t mat = ram ? LA_PTE_MAT_CC : LA_PTE_MAT_SUC;
		page_t *pp = NULL;

		if (ram && (flags & HAT_LOAD_NOCONSIST) == 0) {
			pp = page_numtopp_nolock(pfn);
			if ((attr & HAT_NOSYNC) == 0 || pp == NULL ||
			    !PAGE_LOCKED(pp) || PP_ISFREE(pp))
				la_boot_fail("unsupported LoongArch HAT managed PFN");
		}
		la_hat_load_locked(hat, va, pfn, prot | mat |
		    (pp == NULL ? LA_PTE_NOCONSIST : 0), pp);
	}
	mutex_exit(&hat->lh_lock);
}

static void
la_mapping_remove(la_mapping_t *mapping, uint_t flags)
{
	struct hat *hat = mapping->lm_hat;
	page_t *pp = mapping->lm_page;

	ASSERT(MUTEX_HELD(&la_mapping_lock));
	ASSERT(MUTEX_HELD(&hat->lh_lock));
	VERIFY(mapping->lm_locks == ((flags & HAT_UNLOAD_UNLOCK) != 0));
	if ((flags & HAT_UNLOAD_NOSYNC) == 0)
		la_mapping_sync(mapping);
	VERIFY0(la_boot_unmap(&hat->lh_mmu, mapping->lm_va));
	avl_remove(&hat->lh_mappings, mapping);
	if (mapping->lm_prev == NULL)
		pp->p_mapping = mapping->lm_next;
	else
		mapping->lm_prev->lm_next = mapping->lm_next;
	if (mapping->lm_next != NULL)
		mapping->lm_next->lm_prev = mapping->lm_prev;
	atomic_dec_uint(&pp->p_share);
	hat->lh_mapped -= PAGESIZE;
}

void
hat_swapout(struct hat *hat)
{
	la_mapping_t *mapping, *next;
	la_mapping_t *removed = NULL;

	ASSERT(AS_LOCK_HELD(hat->lh_as));
	VERIFY(hat != &la_kernel_hat);
	mutex_enter(&la_mapping_lock);
	mutex_enter(&hat->lh_lock);
	for (mapping = avl_first(&hat->lh_mappings); mapping != NULL;
	    mapping = next) {
		next = AVL_NEXT(&hat->lh_mappings, mapping);
		if (mapping->lm_locks == 0) {
			la_mapping_remove(mapping, HAT_UNLOAD);
			mapping->lm_next = removed;
			removed = mapping;
		}
	}
	mutex_exit(&hat->lh_lock);
	mutex_exit(&la_mapping_lock);
	while ((mapping = removed) != NULL) {
		removed = mapping->lm_next;
		kmem_free(mapping, sizeof (*mapping));
	}
}

void
hat_unlock(struct hat *hat, caddr_t addr, size_t len)
{
	uintptr_t va = (uintptr_t)addr;

	la_hat_check(hat, va, len);
	mutex_enter(&la_mapping_lock);
	mutex_enter(&hat->lh_lock);
	for (const uintptr_t end = va + len; va < end; va += PAGESIZE) {
		la_mapping_t *mapping = la_mapping_find(hat, va);

		VERIFY(mapping != NULL && mapping->lm_locks != 0);
		mapping->lm_locks--;
	}
	mutex_exit(&hat->lh_lock);
	mutex_exit(&la_mapping_lock);
}

void
hat_unload_callback(struct hat *hat, caddr_t addr, size_t len, uint_t flags,
    hat_callback_t *callback)
{
	uintptr_t va = (uintptr_t)addr;
	la_mapping_t *removed = NULL;

	la_hat_check(hat, va, len);
	if ((flags & ~(HAT_UNLOAD_UNLOCK | HAT_UNLOAD_NOSYNC |
	    HAT_UNLOAD_UNMAP)) != 0)
		la_boot_fail("unsupported LoongArch HAT unload");
	mutex_enter(&la_mapping_lock);
	mutex_enter(&hat->lh_lock);
	for (const uintptr_t end = va + len; va < end; va += PAGESIZE) {
		uint64_t pte = la_mmu_lookup(&hat->lh_mmu, va);
		la_mapping_t *mapping;
		page_t *pp = NULL;

		if (pte == 0)
			continue;
		if ((mapping = la_mapping_find(hat, va)) != NULL) {
			la_mapping_remove(mapping, flags);
			mapping->lm_next = removed;
			removed = mapping;
			continue;
		}
		VERIFY(callback == NULL);
		VERIFY((flags & HAT_UNLOAD_UNLOCK) != 0);
		if ((pte & LA_PTE_NOCONSIST) == 0) {
			pp = page_numtopp_nolock((pte & LA_PTE_PA_MASK) >> PAGESHIFT);
			if (pp == NULL || pp->p_share == 0)
				la_boot_fail("invalid LoongArch HAT page accounting");
		}
		if (la_boot_unmap(&hat->lh_mmu, va) != 0)
			la_boot_fail("cannot unload LoongArch HAT mapping");
		if (pp != NULL)
			atomic_dec_uint(&pp->p_share);
		hat->lh_mapped -= PAGESIZE;
	}
	mutex_exit(&hat->lh_lock);
	mutex_exit(&la_mapping_lock);
	while (removed != NULL) {
		uintptr_t past = removed->lm_va + PAGESIZE;
		uintptr_t first;

		do {
			la_mapping_t *mapping = removed;

			first = mapping->lm_va;
			removed = mapping->lm_next;
			kmem_free(mapping, sizeof (*mapping));
		} while (removed != NULL && removed->lm_va + PAGESIZE == first);
		if (callback != NULL) {
			callback->hcb_start_addr = (caddr_t)first;
			callback->hcb_end_addr = (caddr_t)past;
			callback->hcb_function(callback);
		}
	}
}

void
hat_unload(struct hat *hat, caddr_t addr, size_t len, uint_t flags)
{
	hat_unload_callback(hat, addr, len, flags, NULL);
}

static uint64_t
la_hat_lookup(struct hat *hat, uintptr_t addr)
{
	uint64_t pte;

	if (hat == &la_kernel_hat ? addr < LA_KERNEL_BASE : addr >= LA_USERLIMIT)
		return (0);
	mutex_enter(&hat->lh_lock);
	pte = la_mmu_lookup(&hat->lh_mmu, addr);
	mutex_exit(&hat->lh_lock);
	return (pte);
}

pfn_t
hat_getpfnum(struct hat *hat, caddr_t addr)
{
	uint64_t pte;

	if (hat == &la_kernel_hat &&
	    ((uintptr_t)addr & ~LA_PA_MASK) == LA_DMW_CACHED)
		return (la_direct_pa(addr) >> PAGESHIFT);
	pte = la_hat_lookup(hat, (uintptr_t)addr);
	return (pte != 0 ?
	    (pte & LA_PTE_PA_MASK) >> PAGESHIFT : PFN_INVALID);
}

uint_t
hat_getattr(struct hat *hat, caddr_t addr, uint_t *attr)
{
	uint64_t pte;
	la_mapping_t *mapping;
	uint_t prot = HAT_NOSYNC;

	if (hat == &la_kernel_hat ? (uintptr_t)addr < LA_KERNEL_BASE :
	    (uintptr_t)addr >= LA_USERLIMIT)
		return ((uint_t)-1);
	mutex_enter(&hat->lh_lock);
	if ((mapping = la_mapping_find(hat, (uintptr_t)addr)) != NULL) {
		*attr = mapping->lm_attr;
		mutex_exit(&hat->lh_lock);
		return (0);
	}
	pte = la_mmu_lookup(&hat->lh_mmu, (uintptr_t)addr);
	mutex_exit(&hat->lh_lock);
	if (!(pte & LA_PTE_VALID))
		return ((uint_t)-1);
	if (!(pte & LA_PTE_NR))
		prot |= PROT_READ;
	if (pte & LA_PTE_DIRTY)
		prot |= PROT_WRITE;
	if (!(pte & LA_PTE_NX))
		prot |= PROT_EXEC;
	if ((pte & LA_PTE_PLV_USER) == LA_PTE_PLV_USER)
		prot |= PROT_USER;
	*attr = prot;
	return (0);
}

ssize_t
hat_getpagesize(struct hat *hat, caddr_t addr)
{
	return (la_hat_lookup(hat, (uintptr_t)addr) != 0 ?
	    (ssize_t)PAGESIZE : -1);
}

pfn_t
va_to_pfn(void *addr)
{
	return (hat_getpfnum(kas.a_hat, addr));
}

int
hat_probe(struct hat *hat, caddr_t addr)
{
	return (hat_getpfnum(hat, addr) != PFN_INVALID);
}

static void
la_hat_protect(struct hat *hat, caddr_t addr, size_t len, uint_t keep,
    uint_t set)
{
	uintptr_t va = (uintptr_t)addr;

	la_hat_check(hat, va, len);
	if ((set & ~(PROT_READ | PROT_WRITE | PROT_EXEC |
	    (hat == &la_kernel_hat ? 0 : PROT_USER))) != 0)
		la_boot_fail("unsupported LoongArch HAT protection");
	mutex_enter(&hat->lh_lock);
	for (const uintptr_t end = va + len; va < end; va += PAGESIZE) {
		la_mapping_t *mapping = la_mapping_find(hat, va);
		uint64_t pte = la_mmu_lookup(&hat->lh_mmu, va);
		uint_t attr = 0;

		if (mapping != NULL) {
			mapping->lm_attr = (mapping->lm_attr & keep) | set;
			la_mapping_update(mapping);
			continue;
		}
		if ((pte & LA_PTE_VALID) == 0)
			continue;
		if ((pte & LA_PTE_NR) == 0)
			attr |= PROT_READ;
		if ((pte & LA_PTE_NX) == 0)
			attr |= PROT_EXEC;
		if ((pte & LA_PTE_DIRTY) != 0)
			attr |= PROT_WRITE;
		if ((pte & LA_PTE_PLV_USER) == LA_PTE_PLV_USER)
			attr |= PROT_USER;
		VERIFY0(la_mmu_map(&hat->lh_mmu, va, pte & LA_PTE_PA_MASK,
		    la_hat_pte_prot((attr & keep) | set) |
		    (pte & (LA_PTE_MAT_MASK | LA_PTE_NOCONSIST))));
	}
	mutex_exit(&hat->lh_lock);
}

void
hat_chgprot(struct hat *hat, caddr_t addr, size_t len, uint_t prot)
{
	if (prot == (uint_t)~PROT_WRITE || prot == (uint_t)~PROT_USER)
		la_hat_protect(hat, addr, len, prot, 0);
	else
		la_hat_protect(hat, addr, len, ~HAT_PROT_MASK, prot);
}

void
hat_chgattr(struct hat *hat, caddr_t addr, size_t len, uint_t attr)
{
	la_hat_protect(hat, addr, len, ~HAT_PROT_MASK, attr);
}

void
hat_clrattr(struct hat *hat, caddr_t addr, size_t len, uint_t attr)
{
	VERIFY((attr & ~HAT_PROT_MASK) == 0);
	la_hat_protect(hat, addr, len, ~attr, 0);
}

void
hat_reserve(struct as *as, caddr_t addr, size_t len)
{
	(void) as;
	(void) addr;
	(void) len;
	la_boot_fail("LoongArch HAT translation reservation is not implemented");
}

size_t
hat_page_getshare(page_t *pp)
{
	return (__atomic_load_n(&pp->p_share, __ATOMIC_RELAXED));
}

int
hat_page_checkshare(page_t *pp, ulong_t threshold)
{
	return (hat_page_getshare(pp) > threshold);
}

uint_t
hat_pagesync(page_t *pp, uint_t flags)
{
	VERIFY(PAGE_LOCKED(pp));
	mutex_enter(&la_mapping_lock);
	for (la_mapping_t *mapping = pp->p_mapping; mapping != NULL;
	    mapping = mapping->lm_next) {
		struct hat *hat = mapping->lm_hat;

		mutex_enter(&hat->lh_lock);
		la_mapping_sync(mapping);
		if ((flags & HAT_SYNC_ZERORM) != 0 && mapping->lm_access != 0) {
			mapping->lm_access = 0;
			la_mapping_update(mapping);
		}
		mutex_exit(&hat->lh_lock);
	}
	mutex_exit(&la_mapping_lock);
	return (hat_page_getattr(pp, P_MOD | P_REF | P_RO));
}

void
hat_sync(struct hat *hat, caddr_t addr, size_t len, uint_t flags)
{
	la_mapping_t key = { .lm_va = (uintptr_t)addr };
	avl_index_t where;
	la_mapping_t *mapping;

	la_hat_check(hat, key.lm_va, len);
	mutex_enter(&hat->lh_lock);
	mapping = avl_find(&hat->lh_mappings, &key, &where);
	if (mapping == NULL)
		mapping = avl_nearest(&hat->lh_mappings, where, AVL_AFTER);
	for (; mapping != NULL && mapping->lm_va < key.lm_va + len;
	    mapping = AVL_NEXT(&hat->lh_mappings, mapping)) {
		la_mapping_sync(mapping);
		if ((flags & HAT_SYNC_ZERORM) != 0 && mapping->lm_access != 0) {
			mapping->lm_access = 0;
			la_mapping_update(mapping);
		}
	}
	mutex_exit(&hat->lh_lock);
}

int
hat_share(struct hat *dst, caddr_t addr, struct hat *src, caddr_t srcaddr,
    size_t size, uint_t szc)
{
	(void) dst;
	(void) addr;
	(void) src;
	(void) srcaddr;
	(void) size;
	(void) szc;
	return (ENOTSUP);
}

void
hat_unshare(struct hat *hat, caddr_t addr, size_t size, uint_t szc)
{
	(void) hat;
	(void) addr;
	(void) size;
	(void) szc;
	la_boot_fail("LoongArch HAT does not create shared page tables");
}

int
hat_supported(enum hat_features feature, void *arg)
{
	(void) arg;
	switch (feature) {
	case HAT_SHARED_PT:
	case HAT_DYNAMIC_ISM_UNMAP:
	case HAT_VMODSORT:
	case HAT_SHARED_REGIONS:
		return (0);
	}
	la_boot_fail("unknown LoongArch HAT feature");
}

uint_t
hat_page_getattr(page_t *pp, uint_t flags)
{
	return (__atomic_load_n(&pp->p_nrm, __ATOMIC_RELAXED) & flags);
}

void
hat_page_clrattr(page_t *pp, uint_t flags)
{
	(void) __atomic_fetch_and(&pp->p_nrm, ~flags, __ATOMIC_RELAXED);
}

void
hat_page_setattr(page_t *pp, uint_t flags)
{
	(void) __atomic_fetch_or(&pp->p_nrm, flags & (P_MOD | P_REF | P_RO),
	    __ATOMIC_RELAXED);
}

int
hat_pageunload(page_t *pp, uint_t flags)
{
	la_mapping_t *mapping, *removed = NULL;
	uint_t count = 0;
	int result = 0;

	mutex_enter(&la_mapping_lock);
	for (mapping = pp->p_mapping; mapping != NULL; mapping = mapping->lm_next) {
		mutex_enter(&mapping->lm_hat->lh_lock);
		count += mapping->lm_locks == 0;
		mutex_exit(&mapping->lm_hat->lh_lock);
	}
	if (count != hat_page_getshare(pp)) {
		VERIFY((flags & HAT_FORCE_PGUNLOAD) == 0);
		result = EBUSY;
	}
	while (result == 0 && (mapping = pp->p_mapping) != NULL) {
		struct hat *hat = mapping->lm_hat;

		mutex_enter(&hat->lh_lock);
		la_mapping_remove(mapping, HAT_UNLOAD);
		mutex_exit(&hat->lh_lock);
		mapping->lm_next = removed;
		removed = mapping;
	}
	mutex_exit(&la_mapping_lock);
	while (removed != NULL) {
		mapping = removed;
		removed = mapping->lm_next;
		kmem_free(mapping, sizeof (*mapping));
	}
	return (result);
}

void
hat_page_demote(page_t *pp)
{
	if (pp->p_szc != 0)
		la_boot_fail("HAT large page demotion not supported");
}
