#include <sys/cmn_err.h>
#include <sys/cpuvar.h>
#include <sys/errno.h>
#include <sys/la_cpu.h>
#include <sys/la_mmu.h>
#include <sys/la_platform.h>
#include <sys/mman.h>
#include <sys/privregs.h>
#include <sys/proc.h>
#include <sys/promif.h>
#include <sys/stack.h>
#include <sys/systm.h>
#include <sys/vmsystm.h>
#include <vm/as.h>
#include <vm/hat.h>
#include <vm/page.h>

#define	LA_USER_CODE	(4UL * PAGESIZE)
#define	LA_USER_DATA	(LA_USER_CODE + PAGESIZE)
#define	LA_USER_PRIVATE	(LA_USER_DATA + PAGESIZE)
#define	LA_USER_SP	(LA_USER_DATA + PAGESIZE - 16)
#define	LA_USER_TP	0x1234
#define	LA_USER_WORD	0x56abUL
#define	LA_USER_RESULT	0x12345678UL

extern const char la_user_fixture[], la_user_fixture_end[];
extern int setjmp(label_t *) __attribute__((returns_twice));
extern _Noreturn void longjmp(label_t *);

static label_t user_return;
static _Alignas(STACK_ALIGN) char user_trap_stack[2 * PAGESIZE];

static enum {
	LA_USER_INACTIVE, LA_USER_SYSCALL, LA_USER_READ, LA_USER_RETURN, LA_USER_DONE
} user_stage;

void
la_boot_user_trap(struct regs *regs)
{
	uint_t ecode = LA_ESTAT_ECODE(regs->r_estat);

	VERIFY(curthread == &t0 && regs == ttolwp(curthread)->lwp_regs &&
	    regs->r_sp == LA_USER_SP && regs->r_tp == LA_USER_TP &&
	    la_csr_read(LA_CSR_SAVE1) == (uintptr_t)(regs + 1));
	switch (user_stage) {
	case LA_USER_SYSCALL:
		VERIFY(ecode == LA_ECODE_SYS && regs->r_pc == LA_USER_CODE + 4 &&
		    regs->r_a0 == LA_USER_WORD);
		regs->r_a0 = LA_USER_RESULT;
		regs->r_pc += 4;
		user_stage = LA_USER_READ;
		return;
	case LA_USER_READ:
		VERIFY(ecode == LA_ECODE_PPI && regs->r_pc == LA_USER_CODE + 12 &&
		    regs->r_badv == LA_USER_PRIVATE);
		regs->r_pc += 4;
		user_stage = LA_USER_RETURN;
		return;
	case LA_USER_RETURN:
		VERIFY(ecode == LA_ECODE_SYS && regs->r_pc == LA_USER_CODE + 16 &&
		    regs->r_a0 == LA_USER_RESULT);
		user_stage = LA_USER_DONE;
		longjmp(&user_return);
	default:
		la_boot_fail("unexpected PLV3 trap");
	}
}

static void
la_user_load(struct hat *hat, uintptr_t va, uint64_t pa, uint_t prot)
{
	page_t *pp = page_numtopp_nolock(pa >> PAGESHIFT);
	caddr_t interior = (caddr_t)(va + PAGEOFFSET);
	uint_t attr = 0;

	VERIFY(pa != 0 && pp != NULL);
	hat_memload(hat, (caddr_t)va, pp, prot | PROT_USER | HAT_NOSYNC,
	    HAT_LOAD_LOCK);
	VERIFY(hat_getpfnum(hat, (caddr_t)va) == pa >> PAGESHIFT);
	VERIFY(hat_getpagesize(hat, interior) == PAGESIZE);
	VERIFY(hat_getattr(hat, interior, &attr) == 0 &&
	    attr == (prot | PROT_USER | HAT_NOSYNC));
}

static void
la_user_range_test(void)
{
	const uintptr_t lo = LA_USERLIMIT - PAGESIZE;
	const size_t span = (uintptr_t)LA_KERNEL_BASE - lo + 4 * PAGESIZE;
	caddr_t base = (caddr_t)lo;
	size_t len = span;

	VERIFY(valid_va_range(&base, &len, PAGESIZE, AH_LO));
	VERIFY((uintptr_t)base == lo && len == PAGESIZE);
	base = (caddr_t)lo;
	len = span;
	VERIFY(valid_va_range(&base, &len, PAGESIZE, AH_HI));
	VERIFY((uintptr_t)base == LA_KERNEL_BASE && len == 4 * PAGESIZE);
	base = (caddr_t)lo;
	len = span;
	VERIFY(valid_va_range_aligned(&base, &len, PAGESIZE, AH_LO,
	    4 * PAGESIZE, PAGESIZE, PAGESIZE));
	VERIFY((uintptr_t)base == LA_KERNEL_BASE && len == 4 * PAGESIZE);
	base = (caddr_t)LA_USERLIMIT;
	len = PAGESIZE;
	VERIFY(!valid_va_range(&base, &len, PAGESIZE, AH_LO));
	VERIFY((uintptr_t)base == LA_USERLIMIT && len == PAGESIZE);
	base = (caddr_t)(UINTPTR_MAX - PAGESIZE);
	len = 2 * PAGESIZE;
	VERIFY(valid_va_range(&base, &len, PAGESIZE, AH_HI) && len == PAGESIZE);
	VERIFY(!valid_va_range_aligned(&base, &len, PAGESIZE, AH_HI, PAGESIZE,
	    SIZE_MAX, 0));
	prom_printf("Lumaris: virtual address hole, alignment and redzones OK\n");
}

static void
la_user_access_test(char *data, const char *readonly)
{
	const uintptr_t lofault = curthread->t_lofault;
	const ulong_t word = 0x0123456789abcdefUL;
	ulong_t value;
	uint8_t byte;
	label_t label;
	size_t copied;
	char buf[8];

	VERIFY(sulword(data, word) == 0 && fulword(data, &value) == 0 &&
	    value == word);
	VERIFY(fulword(data + 1, &value) == -1);
	VERIFY(sulword((void *)readonly, word) == -1);
	VERIFY(xcopyout_nta("abc", data, 4, 0) == 0);
	VERIFY(xcopyin_nta(data, buf, 4, 0) == 0 && strcmp(buf, "abc") == 0);
	VERIFY(xcopyout_nta("abc", (void *)readonly, 4, 0) == EFAULT);
	VERIFY(copyinstr_noerr(readonly + PAGESIZE, buf, 1, NULL) == EFAULT);
	ucopy(data, data + 8, 4);
	ucopystr(data + 8, data + 16, 4, &copied);
	VERIFY(copied == 4 && copyin(data + 16, buf, 4) == 0 &&
	    strcmp(buf, "abc") == 0);
	uzero(data, 24);
	VERIFY(fulword(data + 16, &value) == 0 && value == 0);
	VERIFY(ulock_try((lock_t *)data) && !ulock_try((lock_t *)data));
	VERIFY(fuword8(data, &byte) == 0 && byte == 1);
	ulock_clear((lock_t *)data);
	VERIFY(fuword8(data, &byte) == 0 && byte == 0);

	if (on_fault(&label) == 0) {
		copyout_noerr(buf, (void *)readonly, 1);
		VERIFY(0);
	}
	VERIFY(curthread->t_onfault == NULL && curthread->t_lofault == lofault);
	VERIFY(copyin(data, buf, 1) == 0 && buf[0] == '\0');
}

static void
la_user_copy_test(struct as *as)
{
	struct as *previous = curproc->p_as;
	char *data = (char *)LA_USER_DATA;
	char *end = (char *)LA_USER_PRIVATE - 2;
	char buf[8];
	size_t copied;
	uint_t attr = 0;

	curproc->p_as = as;
	VERIFY(copyoutstr("z", data, sizeof (buf), &copied) == 0 && copied == 2);
	VERIFY(copyout("xy", end, 2) == 0);
	VERIFY(copyinstr(end, buf, sizeof (buf), &copied) == 0 && copied == 4 &&
	    strcmp(buf, "xyz") == 0);
	VERIFY(copyinstr(end, buf, 3, NULL) == ENAMETOOLONG);
	VERIFY(copyin(end, buf, 4) == 0 && strcmp(buf, "xyz") == 0);
	VERIFY(copyout("q", (void *)LA_USER_PRIVATE, 1) == -1);
	VERIFY(copyoutstr("q", (void *)LA_USER_PRIVATE, 2, NULL) == EFAULT);
	VERIFY(copyin((void *)(LA_USER_PRIVATE + PAGESIZE), buf, 1) == -1);
	VERIFY(copyout(buf, (void *)LA_USERLIMIT, 1) == -1);
	VERIFY(copyin((void *)(LA_USERLIMIT - 1), buf, SIZE_MAX) == -1);
	VERIFY(copyin(buf, buf, 1) == -1);
	VERIFY(copyout("", data, 1) == 0);
	la_user_access_test(data, (const char *)LA_USER_PRIVATE);
	hat_chgprot(as->a_hat, (caddr_t)LA_USER_PRIVATE, PAGESIZE, ~PROT_USER);
	VERIFY(copyinstr((const char *)LA_USER_PRIVATE, buf, 1, NULL) == EFAULT);
	VERIFY(hat_getattr(as->a_hat, (caddr_t)LA_USER_PRIVATE, &attr) == 0 &&
	    attr == (PROT_READ | HAT_NOSYNC));
	curproc->p_as = previous;
	prom_printf("Lumaris: user copy across pages and protection checks OK\n");
}

void
la_boot_user_test(void)
{
	struct as first = { 0 }, second = { 0 };
	struct regs *entry = (struct regs *)(user_trap_stack +
	    sizeof (user_trap_stack)) - 1;
	klwp_t *lwp = ttolwp(curthread);
	struct regs *saved_regs = lwp->lwp_regs;
	uint64_t code_pa = la_hat_pt_alloc();
	uint64_t data_pa = la_hat_pt_alloc();
	uint64_t other_pa = la_hat_pt_alloc();
	uint_t attr = 0;
	uint64_t *data = la_direct_va(data_pa);
	uint64_t *other = la_direct_va(other_pa);
	const size_t stack_word = (LA_USER_SP - LA_USER_DATA) / sizeof (*data);
	volatile uint64_t *stack = (volatile uint64_t *)LA_USER_SP;
	volatile uint64_t *private = (volatile uint64_t *)LA_USER_PRIVATE;
	pgcnt_t before_free;

	VERIFY(code_pa != 0 && data_pa != 0 && other_pa != 0);
	VERIFY((la_csr_read(LA_CSR_CRMD) & LA_CRMD_IE) == 0);
	la_user_range_test();
	bcopy(la_user_fixture, la_direct_va(code_pa),
	    la_user_fixture_end - la_user_fixture);
	data[stack_word] = LA_USER_WORD;
	other[stack_word] = ~LA_USER_WORD;
	__asm__ volatile ("dbar 0; ibar 0" ::: "memory");

	AS_LOCK_ENTER(&first, RW_WRITER);
	first.a_hat = hat_alloc(&first);
	AS_LOCK_EXIT(&first);
	AS_LOCK_ENTER(&second, RW_WRITER);
	second.a_hat = hat_alloc(&second);
	AS_LOCK_EXIT(&second);
	before_free = freemem;

	la_user_load(first.a_hat, LA_USER_CODE, code_pa, PROT_READ | PROT_EXEC);
	la_user_load(first.a_hat, LA_USER_DATA, data_pa, PROT_READ | PROT_WRITE);
	la_user_load(first.a_hat, LA_USER_PRIVATE, data_pa, PROT_READ);
	la_user_load(second.a_hat, LA_USER_DATA, other_pa, PROT_READ);
	VERIFY(hat_get_mapped_size(first.a_hat) == 3 * PAGESIZE &&
	    hat_get_mapped_size(second.a_hat) == PAGESIZE);

	hat_setup(first.a_hat, HAT_ALLOC);
	VERIFY(*stack == LA_USER_WORD);
	VERIFY((la_boot_tlb_entry(LA_USER_SP) & (LA_PTE_VALID | LA_PTE_NX |
	    LA_PTE_PLV_USER)) == (LA_PTE_VALID | LA_PTE_NX | LA_PTE_PLV_USER));
	hat_setup(second.a_hat, HAT_ALLOC);
	VERIFY(*stack == ~LA_USER_WORD);
	hat_setup(first.a_hat, HAT_ALLOC);
	VERIFY(*stack == LA_USER_WORD);
	VERIFY(*private == 0 && (la_boot_tlb_entry(LA_USER_PRIVATE) &
	    LA_PTE_PLV_USER) == LA_PTE_PLV_USER);
	la_user_copy_test(&first);

	*entry = (struct regs){ .r_pc = LA_USER_CODE, .r_prmd = LA_PRMD_USER,
	    .r_sp = LA_USER_SP, .r_tp = LA_USER_TP, .r_a1 = LA_USER_PRIVATE };
	lwp->lwp_regs = entry;
	user_stage = LA_USER_SYSCALL;
	if (setjmp(&user_return) == 0)
		la_user_enter(entry);
	lwp->lwp_regs = saved_regs;
	VERIFY(user_stage == LA_USER_DONE && data[stack_word] == LA_USER_RESULT);
	user_stage = LA_USER_INACTIVE;
	hat_setup(kas.a_hat, HAT_ALLOC);
	VERIFY(hat_getpfnum(kas.a_hat, (caddr_t)LA_USER_DATA) == PFN_INVALID);
	hat_unload(first.a_hat, (caddr_t)LA_USER_CODE, 3 * PAGESIZE,
	    HAT_UNLOAD_UNLOCK);
	hat_unload(second.a_hat, (caddr_t)LA_USER_DATA, PAGESIZE, HAT_UNLOAD_UNLOCK);
	VERIFY(hat_getattr(first.a_hat, (caddr_t)LA_USER_CODE, &attr) != 0 &&
	    hat_getpagesize(first.a_hat, (caddr_t)LA_USER_CODE) == -1 && attr == 0);
	VERIFY(hat_getattr(first.a_hat, (caddr_t)LA_KERNEL_BASE, &attr) != 0 &&
	    hat_getpagesize(kas.a_hat, (caddr_t)LA_USER_CODE) == -1);
	prom_printf("Lumaris: HAT mapping attributes and page size checks OK\n");
	VERIFY(freemem == before_free && hat_get_mapped_size(first.a_hat) == 0 &&
	    hat_get_mapped_size(second.a_hat) == 0);
	hat_free_end(second.a_hat);
	hat_free_end(first.a_hat);
	la_hat_pt_free(other_pa);
	la_hat_pt_free(data_pa);
	la_hat_pt_free(code_pa);
	prom_printf("Lumaris: PLV3 syscall trap, user protection and PGDL isolation OK\n");
}
