#include <sys/la_boot.h>
#include <sys/la_cpu.h>
#include <sys/la_mmu.h>
#include <sys/la_mp.h>
#include <sys/la_platform.h>
#include <sys/la_reloc.h>
#include <sys/atomic.h>
#include <sys/bootconf.h>
#include <sys/buf.h>
#include <sys/clock.h>
#include <sys/cmn_err.h>
#if defined(LA_GATE_MAIN_PROBE)
#include <sys/la_ddi.h>
#include <sys/boot_console.h>
#include <sys/consdev.h>
#include <sys/framebuffer.h>
#include <sys/sunddi.h>
#include "boot_console_impl.h"
#endif
#include <sys/cpuvar.h>
#include <sys/disp.h>
#include <sys/errno.h>
#include <sys/kmem.h>
#include <sys/kobj_impl.h>
#include <sys/machlock.h>
#include <sys/mman.h>
#include <sys/modctl.h>
#include <sys/ontrap.h>
#include <sys/privregs.h>
#include <sys/promif.h>
#include <sys/spl.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>
#include <sys/vmsystm.h>
#include <vm/as.h>
#include <vm/hat.h>
#include <vm/page.h>
#include <vm/seg_kmem.h>

#pragma GCC visibility push(hidden)
extern char __text_start[], __text_end[], __rodata_start[], __rodata_end[];
extern char __data_start[], __data_end[];
extern char la_reloc_fixture[], la_reloc_fixture_call[], la_reloc_fixture_end[];
extern boolean_t la_kernel_access_fault(struct regs *);
extern void la_probe_break(void);
extern void la_probe_unmapped(uintptr_t);
extern void la_probe_readonly(uintptr_t);
extern void la_high_entry(void);
extern _Noreturn void la_jump_kernel(uintptr_t);
extern int setjmp(label_t *) __attribute__((returns_twice));
extern _Noreturn void longjmp(label_t *);
#if defined(LA_GATE_MAIN_PROBE)
extern void main(void);
extern void la_gate_mlsetup(void);
extern void la_user_trap(struct regs *);
static boolean_t la_gate_active;
extern boolean_t la_segmap_fault(struct regs *);
#endif
#pragma GCC visibility pop

#define	UART_LCR	3
#define	UART_LSR	5
#define	UART_LSR_DR	(1 << 0)
#define	UART_LSR_THRE	(1 << 5)

#define	LA_PROBE_VA	0x40000000UL
#define	LA_PROBE_NO_DIRECTORY	(2 * LA_PROBE_VA)
#define	LA_PROBE_MANAGED_VA	(LA_KERNEL_BASE + (1UL << 39))
#define	LA_PROBE_PAGE_WORDS	(LA_PAGE_SIZE / sizeof (uint64_t))
#define	LA_PROBE_SOFT_PIL	5

static la_boot_mmu_t boot_mmu;
static volatile uint64_t boot_data = LA_BOOT_MAGIC;
static volatile uint64_t break_seen;
static volatile uint64_t timer_seen;
static hrtime_t timer_deadline;
static _Alignas(16) char boot_intr_stack[2 * LA_PAGE_SIZE];
static volatile uint_t softint_seen;
static volatile uint64_t unmapped_seen;
static volatile uint64_t readonly_seen;
static volatile uintptr_t fault_va;
static char *boot_symbols;
static size_t boot_symtab_size, boot_strtab_size;

#if defined(LA_GATE_MAIN_PROBE)
caddr_t econtig = __data_end;
pgcnt_t obp_pages;
int vac;

static boolean_t prom_kernel_io;
static void (*prom_pre_out)(void);
static void (*prom_post_out)(void);
static bcons_dev_t la_boot_screen;
fb_info_t fb_info;

void
prom_io_use_kernel(void)
{
	prom_kernel_io = B_TRUE;
}

void
prom_set_outfuncs(void (*before)(void), void (*after)(void))
{
	prom_pre_out = before;
	prom_post_out = after;
}
#endif

static void
uart_char(char ch)
{
	volatile uint8_t *uart = (volatile uint8_t *)(LA_DMW_UNCACHED | LA_UART_BASE);

	while ((uart[UART_LSR] & UART_LSR_THRE) == 0)
		;
	uart[0] = ch;
#if defined(LA_GATE_MAIN_PROBE)
	if (la_boot_screen.bd_putchar != NULL &&
	    (!prom_kernel_io || consmode != CONS_KFB)) {
		if (ch == '\r')
			la_boot_screen.bd_setpos(fb_info.cursor.pos.y, 0);
		else if (ch == '\n' || (uchar_t)ch >= ' ')
			la_boot_screen.bd_putchar((uchar_t)ch);
	}
#endif
}

static void
boot_puts(const char *text)
{
	for (; *text != '\0'; text++) {
		if (*text == '\n')
			uart_char('\r');
		uart_char(*text);
	}
}

static void
boot_hex(uint64_t value)
{
	static const char digits[] = "0123456789abcdef";

	boot_puts("0x");
	for (int shift = 60; shift >= 0; shift -= 4)
		uart_char(digits[(value >> shift) & 0xf]);
}

static _Noreturn void
boot_stop(void)
{
	la_csr_write(LA_CSR_ECFG, 0);
	for (;;)
		__asm__ volatile ("idle 0");
}

void
halt(char *reason)
{
	boot_puts("Lumaris: ");
	boot_puts(reason != NULL ? reason : "halted");
	boot_puts("\n");
	boot_stop();
}

_Noreturn void
la_boot_fail(const char *reason)
{
	boot_puts("Lumaris: bootstrap failed: ");
	boot_puts(reason);
	boot_puts("\n");
	boot_stop();
}

void
prom_putchar(int ch)
{
#if defined(LA_GATE_MAIN_PROBE)
	cons_polledio_t *polled = prom_kernel_io ? cons_polledio : NULL;

	if (prom_pre_out != NULL)
		prom_pre_out();
	if (polled != NULL && polled->cons_polledio_putchar != NULL)
		polled->cons_polledio_putchar(polled->cons_polledio_argument, ch);
	else
		uart_char(ch);
#else
	uart_char(ch);
#endif
#if defined(LA_GATE_MAIN_PROBE)
	if (prom_post_out != NULL)
		prom_post_out();
#endif
}

int
prom_getchar(void)
{
	volatile uint8_t *uart = (volatile uint8_t *)(LA_DMW_UNCACHED | LA_UART_BASE);

#if defined(LA_GATE_MAIN_PROBE)
	cons_polledio_t *polled = prom_kernel_io ? cons_polledio : NULL;

	if (polled != NULL && polled->cons_polledio_getchar != NULL)
		return (polled->cons_polledio_getchar(polled->cons_polledio_argument));
#endif
	while ((uart[UART_LSR] & UART_LSR_DR) == 0)
		;
	return (uart[0]);
}

void
prom_writestr(const char *text, size_t length)
{
	while (length-- != 0) {
		if (*text == '\n')
			prom_putchar('\r');
		prom_putchar(*text++);
	}
}

void
prom_vprintf(const char *format, va_list ap)
{
	char buf[512];

	(void) vsnprintf(buf, sizeof (buf), format, ap);
	boot_puts(buf);
}

void
prom_printf(const char *format, ...)
{
	va_list ap;

	va_start(ap, format);
	prom_vprintf(format, ap);
	va_end(ap);
}

void
vpanic(const char *format, va_list ap)
{
	char buf[512];

	(void) vsnprintf(buf, sizeof (buf), format, ap);
	la_boot_fail(buf);
}

#if !defined(LA_GATE_MAIN_PROBE)
void
panic(const char *format, ...)
{
	va_list ap;

	va_start(ap, format);
	vpanic(format, ap);
	va_end(ap);
}

void
vprintf(const char *format, va_list ap)
{
	prom_vprintf(format, ap);
}

void
printf(const char *format, ...)
{
	va_list ap;

	va_start(ap, format);
	prom_vprintf(format, ap);
	va_end(ap);
}

void
cmn_err(int level, const char *format, ...)
{
	char buf[512];
	va_list ap;

	if (level == CE_IGNORE)
		return;
	va_start(ap, format);
	if (level == CE_PANIC)
		vpanic(format, ap);
	(void) vsnprintf(buf, sizeof (buf), format, ap);
	va_end(ap);
	boot_puts(buf);
	if (level != CE_CONT)
		boot_puts("\n");
}

void
kpreempt(int async)
{
	(void) async;
	la_boot_fail("unexpected preemption before dispatcher initialization");
}
#endif

static uint64_t
boot_alloc_pt(void)
{
	return (la_bootmem_alloc(1));
}

static uint64_t
boot_alloc_managed_pt(void)
{
	page_t *pp = la_bootpage_alloc();
	uint64_t *table;

	if (pp == NULL)
		return (0);
	table = (uint64_t *)hat_kpm_mapin(pp, NULL);
	for (size_t index = 0; index < LA_PT_ENTRIES; index++)
		table[index] = 0;
	return (la_direct_pa(table));
}

static void
boot_release_managed_pt(uint64_t pa)
{
	page_t *pp = page_numtopp_nolock(pa >> LA_PAGE_SHIFT);

	if (pp != NULL)
		la_bootpage_release(pp);
}

static void
boot_managed_mmu_test(void)
{
	const pgcnt_t initial = freemem;
	const uintptr_t va = LA_PROBE_MANAGED_VA;
	const uint64_t faults = unmapped_seen;
	volatile uint64_t *mapped = (volatile uint64_t *)va;
	volatile uint64_t *neighbor = (volatile uint64_t *)(va + LA_PAGE_SIZE);
	page_t *pp = la_bootpage_alloc();
	uint64_t *direct;
	uint64_t pa;

	if (pp == NULL || freemem != initial - 1 || PP_ISFREE(pp))
		la_boot_fail("managed physical page allocation");
	direct = (uint64_t *)hat_kpm_mapin(pp, NULL);
	pa = la_direct_pa(direct);
	direct[0] = LA_BOOT_MAGIC;
	boot_mmu.lbm_alloc = boot_alloc_managed_pt;
	boot_mmu.lbm_release = boot_release_managed_pt;
	if (la_boot_map(&boot_mmu, va, pa, LA_BOOT_RW) != 0 ||
	    la_boot_map(&boot_mmu, (uintptr_t)neighbor, pa, LA_BOOT_RO) != 0 ||
	    mapped[0] != LA_BOOT_MAGIC || neighbor[0] != LA_BOOT_MAGIC ||
	    freemem != initial - LA_PT_LEVELS)
		la_boot_fail("managed page-table allocation or refill");
	mapped[0] = ~LA_BOOT_MAGIC;
	__asm__ volatile ("dbar 0" ::: "memory");
	if (direct[0] != ~LA_BOOT_MAGIC || la_boot_unmap(&boot_mmu, va) != 0)
		la_boot_fail("managed page mapping or unmap");
	fault_va = va;
	la_probe_unmapped(va);
	fault_va = 0;
	if (unmapped_seen != faults + 1)
		la_boot_fail("released mapping still accessible");
	if (neighbor[0] != ~LA_BOOT_MAGIC || freemem != initial - LA_PT_LEVELS ||
	    la_boot_unmap(&boot_mmu, (uintptr_t)neighbor) != 0)
		la_boot_fail("unmap disturbed an adjacent mapping");
	if (freemem != initial - 1 || la_boot_unmap(&boot_mmu, va) == 0)
		la_boot_fail("empty page-table reclamation");
	la_bootpage_release(pp);
	if (freemem != initial || !PP_ISAGED(pp))
		la_boot_fail("managed page reclamation");
	la_page_lists_verify(freemem);
	boot_puts("Lumaris: managed page and page-table allocation/reclamation OK\n");
}

static void
boot_page_copy_test(void)
{
	const pgcnt_t initial = freemem;
	const uint64_t source_pa = la_hat_pt_alloc();
	const uint64_t dest_pa = la_hat_pt_alloc();
	page_t *source, *dest;
	uint8_t *from, *to;

	if (source_pa == 0 || dest_pa == 0 || source_pa == dest_pa)
		la_boot_fail("page copy allocation");
	source = page_numtopp_nolock(source_pa >> LA_PAGE_SHIFT);
	dest = page_numtopp_nolock(dest_pa >> LA_PAGE_SHIFT);
	if (source == NULL || dest == NULL || !PAGE_EXCL(source) ||
	    !PAGE_EXCL(dest))
		la_boot_fail("page copy metadata");
	from = la_direct_va(source_pa);
	to = la_direct_va(dest_pa);
	for (size_t index = 0; index < LA_PAGE_SIZE; index++)
		from[index] = (uint8_t)(1 + index % 251);
	if (ppcopy(source, dest) != 1)
		la_boot_fail("physical page copy");
	for (size_t index = 0; index < LA_PAGE_SIZE; index++) {
		if (from[index] != to[index])
			la_boot_fail("physical page copy data");
	}
	pagezero(dest, 3, LA_PAGE_SIZE - 8);
	for (size_t index = 0; index < LA_PAGE_SIZE; index++) {
		const uint8_t expected = index < 3 || index >= LA_PAGE_SIZE - 5 ?
		    from[index] : 0;

		if (to[index] != expected)
			la_boot_fail("partial physical page zero");
	}
	pagescrub(dest, 0, LA_PAGE_SIZE);
	for (size_t index = 0; index < LA_PAGE_SIZE; index++) {
		if (to[index] != 0 || from[index] != (uint8_t)(1 + index % 251))
			la_boot_fail("physical page scrub");
	}
	la_hat_pt_free(dest_pa);
	la_hat_pt_free(source_pa);
	if (freemem != initial)
		la_boot_fail("page copy reclamation");
	boot_puts("Lumaris: managed physical page copy and zero OK\n");
}

static void
boot_map_segment(uint64_t kernel_pa, const char *start, const char *end,
    la_boot_prot_t prot)
{
	uint64_t first = la_direct_pa(start);
	uint64_t limit = la_direct_pa(end);

	for (uint64_t pa = first; pa < limit; pa += LA_PAGE_SIZE) {
		if (la_boot_map(&boot_mmu, LA_KERNEL_BASE + (pa - kernel_pa), pa,
		    prot) != 0)
			la_boot_fail("cannot map kernel segment");
	}
}

static void
boot_mmu_test(void)
{
	volatile uint64_t *mapped = (volatile uint64_t *)LA_PROBE_VA;
	uint64_t pa = la_bootmem_alloc(2);
	volatile uint64_t *probe = la_direct_va(pa);
	const uintptr_t odd = LA_PROBE_VA + LA_PAGE_SIZE;

	if (la_boot_map(&boot_mmu, LA_PROBE_VA, pa, LA_BOOT_RW) != 0 ||
	    la_boot_map(&boot_mmu, odd, pa + LA_PAGE_SIZE, LA_BOOT_RW) != 0)
		la_boot_fail("cannot map probe pages");
	probe[0] = LA_BOOT_MAGIC;
	probe[LA_PROBE_PAGE_WORDS] = ~LA_BOOT_MAGIC;
	__asm__ volatile ("dbar 0" ::: "memory");
	if (mapped[0] != LA_BOOT_MAGIC || mapped[LA_PROBE_PAGE_WORDS] != ~LA_BOOT_MAGIC)
		la_boot_fail("4 KiB TLB refill");
	mapped[LA_PROBE_PAGE_WORDS] = 1;
	__asm__ volatile ("dbar 0" ::: "memory");
	if (probe[LA_PROBE_PAGE_WORDS] != 1)
		la_boot_fail("4 KiB mapped write");

	if (la_boot_map(&boot_mmu, odd, pa, LA_BOOT_RW) != 0 ||
	    mapped[LA_PROBE_PAGE_WORDS] != LA_BOOT_MAGIC)
		la_boot_fail("4 KiB TLB invalidation");

	if (la_boot_unmap(&boot_mmu, LA_PROBE_VA) != 0 ||
	    la_boot_unmap(&boot_mmu, odd) != 0)
		la_boot_fail("4 KiB unmap");
	fault_va = LA_PROBE_VA;
	la_probe_unmapped(LA_PROBE_VA);
	if (unmapped_seen != 1)
		la_boot_fail("4 KiB unmapped read did not fault");
	fault_va = LA_PROBE_NO_DIRECTORY;
	la_probe_unmapped(LA_PROBE_NO_DIRECTORY);
	if (unmapped_seen != 2)
		la_boot_fail("unmapped directory read did not fault");
	fault_va = 0;
	boot_puts("Lumaris: 4 KiB TLB refill, remap and unmap OK\n");
}

void
la_early_trap(struct regs *regs)
{
	uint64_t status = regs->r_estat;
	uint64_t pc = regs->r_pc;
	uint_t ecode = LA_ESTAT_ECODE(status);

#if defined(LA_GATE_MAIN_PROBE)
	if (la_gate_active &&
	    (regs->r_prmd & LA_PRMD_PPLV_MASK) == LA_PRMD_USER) {
		la_user_trap(regs);
		return;
	}
#endif
	if (la_hat_access_trap(regs))
		return;
	if ((regs->r_prmd & LA_PRMD_PPLV_MASK) == LA_PRMD_USER) {
		la_boot_user_trap(regs);
		return;
	}
#if defined(LA_GATE_MAIN_PROBE)
	if (la_segmap_fault(regs))
		return;
#endif
	if (la_kernel_access_fault(regs))
		return;
	if (ecode == LA_ECODE_BREAK && pc == (uintptr_t)la_probe_break) {
		if (regs->r_sp < (uintptr_t)la_boot_stack ||
		    regs->r_sp > (uintptr_t)la_boot_stack_top ||
		    (regs->r_sp & 15) != 0 || (regs->r_prmd & 3) != 0 ||
		    regs->r_tp != (uintptr_t)curthread)
			la_boot_fail("invalid kernel exception frame");
		break_seen++;
		regs->r_pc += 4;
		return;
	}
	if (ecode == LA_ECODE_PIL && pc == (uintptr_t)la_probe_unmapped &&
	    fault_va != 0 && regs->r_badv == fault_va) {
		unmapped_seen++;
		regs->r_pc += 4;
		return;
	}
	if (ecode == LA_ECODE_PME && pc == (uintptr_t)la_probe_readonly &&
	    fault_va != 0 && regs->r_badv == fault_va) {
		readonly_seen++;
		regs->r_pc += 4;
		return;
	}
	if (ecode == 0) {
		uint64_t pending = status & la_csr_read(LA_CSR_ECFG);

		if ((pending & LA_ESTAT_IPI) != 0)
			la_mp_tlb_poll();
		if ((pending & LA_ESTAT_TIMER) != 0)
			la_timer_intr();
		else if ((pending & LA_ESTAT_HWI0) != 0)
			la_device_intr();
		else if ((pending & LA_ESTAT_IPI) != 0)
			la_softint_intr();
		else if ((regs->r_prmd & LA_PRMD_PIE) == 0)
			goto unexpected;
#if defined(LA_GATE_MAIN_PROBE)
		if (la_gate_active && CPU->cpu_kprunrun != 0 &&
		    (regs->r_prmd & LA_PRMD_PIE) != 0 && getpil() < DISP_LEVEL) {
			(void) la_csr_xchg(LA_CSR_CRMD, LA_CRMD_IE, LA_CRMD_IE);
			kpreempt(getpil());
			(void) la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
		}
#endif
		return;
	}
unexpected:
	boot_puts("Lumaris: unexpected trap status=");
	boot_hex(status);
	boot_puts(" pc=");
	boot_hex(pc);
	boot_puts(" badv=");
	boot_hex(regs->r_badv);
	boot_puts(" ra=");
	boot_hex(regs->r_ra);
	boot_puts("\n");
	boot_stop();
}

static void
boot_hat_tracking_test(void)
{
	struct hat *hat = kas.a_hat;
	const uint64_t pa = la_hat_pt_alloc();
	volatile uint64_t *mapped = (volatile uint64_t *)LA_SEGMAP_START;
	caddr_t alias = (caddr_t)mapped + PAGESIZE;
	const uint_t prot = PROT_READ | PROT_WRITE;
	page_t *pp;
	uint_t attr;
	char stats[2];
	int monitor = hat_startstat(&kas);

	VERIFY(monitor > 0);
	VERIFY(pa != 0);
	pp = page_numtopp_nolock(pa >> PAGESHIFT);
	VERIFY(pp != NULL && PAGE_EXCL(pp));
	hat_page_clrattr(pp, P_REF | P_MOD);
	hat_memload(hat, (caddr_t)mapped, pp, prot, HAT_LOAD_LOCK);
	hat_memload(hat, (caddr_t)mapped, pp, prot, HAT_LOAD_LOCK);
	hat_memload(hat, alias, pp, PROT_READ, HAT_LOAD);
	VERIFY(hat_page_getshare(pp) == 2);
	VERIFY(hat_getattr(hat, (caddr_t)mapped, &attr) == 0 && attr == prot);
	VERIFY(hat_probe(hat, alias) && hat_getpfnum(hat, alias) == page_pptonum(pp));
	VERIFY(hat_pagesync(pp, HAT_SYNC_DONTZERO) == 0);
	VERIFY(*mapped == 0);
	VERIFY(hat_pagesync(pp, HAT_SYNC_ZERORM) == P_REF);
	hat_page_clrattr(pp, P_REF | P_MOD);
	*mapped = LA_BOOT_MAGIC;
	VERIFY(*(volatile uint64_t *)alias == LA_BOOT_MAGIC);
	VERIFY(hat_pagesync(pp, HAT_SYNC_ZERORM) == (P_REF | P_MOD));
	hat_page_clrattr(pp, P_REF | P_MOD);
	hat_unlock(hat, (caddr_t)mapped, PAGESIZE);
	VERIFY(hat_pageunload(pp, HAT_ADV_PGUNLOAD) == EBUSY);
	hat_unlock(hat, (caddr_t)mapped, PAGESIZE);
	VERIFY(*mapped == LA_BOOT_MAGIC);
	VERIFY0(hat_pageunload(pp, HAT_FORCE_PGUNLOAD));
	VERIFY(hat_page_getshare(pp) == 0 &&
	    !hat_probe(hat, (caddr_t)mapped) && !hat_probe(hat, alias));
	VERIFY(hat_pagesync(pp, HAT_SYNC_DONTZERO) == P_REF);
	hat_getstat(&kas, (caddr_t)mapped, 2 * PAGESIZE, monitor, stats,
	    HAT_SYNC_ZERORM);
	VERIFY(stats[0] == (P_REF | P_MOD) && stats[1] == P_REF);
	hat_getstat(&kas, (caddr_t)mapped, 2 * PAGESIZE, monitor, stats,
	    HAT_SYNC_DONTZERO);
	VERIFY(stats[0] == 0 && stats[1] == 0);
	hat_freestat(&kas, monitor);
	la_hat_pt_free(pa);
	boot_puts("Lumaris: HAT ref/mod tracking, softlocks and reverse unload OK\n");
}

static void
boot_context_test(void)
{
	label_t cursor;
	volatile int jumped = 0;
	volatile uint32_t word = 0;
	volatile ulong_t bits = 0;
	volatile uint64_t wide = 1UL << 32;
	_Alignas(4) volatile uint16_t pair[2] = { 0x1234, 0xabcd };
	struct {
		lock_t first;
		lock_t second;
		lock_t third;
		lock_t fourth;
	} __attribute__((aligned(4))) locks = { 0, 0, 0xff, 0 };

	if (setjmp(&cursor) == 0) {
		jumped = 1;
		longjmp(&cursor);
	}
	if (jumped != 1)
		la_boot_fail("kernel nonlocal jump");
	lock_set(&locks.first);
	if (!LOCK_HELD(&locks.first) || lock_try(&locks.first) ||
	    !lock_spin_try(&locks.second) || !LOCK_HELD(&locks.first))
		la_boot_fail("kernel byte lock acquisition");
	lock_clear(&locks.first);
	lock_clear(&locks.second);
	if (LOCK_HELD(&locks.first) || LOCK_HELD(&locks.second) ||
	    locks.third != 0xff || locks.fourth != 0)
		la_boot_fail("kernel byte lock release or adjacent bytes");
	boot_puts("Lumaris: kernel context and byte locks OK\n");
	if (atomic_cas_32(&word, 0, 1) != 0 ||
	    atomic_cas_32(&word, 0, 2) != 1 ||
	    atomic_swap_32(&word, 3) != 1 ||
	    atomic_add_64_nv(&wide, -1) != UINT32_MAX ||
	    atomic_add_16_nv(&pair[0], -1) != 0x1233 || pair[1] != 0xabcd ||
	    atomic_set_long_excl(&bits, 63) != 0 ||
	    atomic_set_long_excl(&bits, 63) != -1 ||
	    atomic_clear_long_excl(&bits, 63) != 0 ||
	    atomic_clear_long_excl(&bits, 63) != -1)
		la_boot_fail("kernel atomic operations");
	membar_producer();
	membar_consumer();
	boot_puts("Lumaris: kernel atomics OK\n");
}

uint64_t
la_boot_tlb_entry(uintptr_t va)
{
	la_csr_write(LA_CSR_TLBEHI, va & ~(2UL * LA_PAGE_SIZE - 1));
	__asm__ volatile ("tlbsrch" ::: "memory");
	if ((la_csr_read(LA_CSR_TLBIDX) & LA_TLBIDX_NE) != 0)
		la_boot_fail("kernel mapping missing from TLB");
	__asm__ volatile ("tlbrd" ::: "memory");
	if ((va & LA_PAGE_SIZE) == 0)
		return (la_csr_read(LA_CSR_TLBELO0));
	return (la_csr_read(LA_CSR_TLBELO1));
}

static void
boot_access_fault_test(uintptr_t unmapped)
{
	label_t access_fault;
	on_trap_data_t outer, inner;
	on_trap_data_t *previous = curthread->t_ontrap;
	const uintptr_t lofault = curthread->t_lofault;

	if (on_fault(&access_fault) == 0) {
		la_probe_unmapped(unmapped);
		la_boot_fail("on_fault did not catch unmapped access");
	}
	VERIFY(curthread->t_onfault == NULL && curthread->t_lofault == lofault);
	if (on_trap(&outer, OT_DATA_ACCESS) != 0)
		la_boot_fail("outer on_trap caught inner fault");
	if (on_trap(&inner, OT_DATA_ACCESS) == 0) {
		la_probe_unmapped(unmapped);
		la_boot_fail("on_trap did not catch unmapped access");
	}
	VERIFY(curthread->t_ontrap == &inner && inner.ot_trap == OT_DATA_ACCESS);
	no_trap();
	VERIFY(curthread->t_ontrap == &outer && outer.ot_trap == 0);
	no_trap();
	VERIFY(curthread->t_ontrap == previous);
}

static void
boot_hat_test(void)
{
	const pgcnt_t before_free = freemem;
	const pgcnt_t before_avail = availrmem;
	const uint64_t faults = unmapped_seen;
	uint64_t pa = la_hat_pt_alloc();
	page_t *pp = page_numtopp_nolock(pa >> PAGESHIFT);
	volatile uint64_t *mapped = (volatile uint64_t *)LA_HEAP_START;
	volatile uint64_t *direct;
	const uint64_t rofaults = readonly_seen;
	const uintptr_t lofault = curthread->t_lofault;
	uint64_t copy = 0;
	caddr_t alias = (caddr_t)mapped + PAGESIZE;
	size_t before_mapped = hat_get_mapped_size(kas.a_hat);
#if defined(LA_GATE_MAIN_PROBE)
	int64_t peeked;
#endif

	if (pa == 0 || pp == NULL)
		la_boot_fail("cannot allocate HAT test page");
	direct = la_direct_va(pa);
	hat_memload(kas.a_hat, (caddr_t)mapped, pp,
	    PROT_READ | PROT_WRITE | HAT_NOSYNC, HAT_LOAD_LOCK | HAT_NO_KALLOC);
	*mapped = LA_BOOT_MAGIC;
#if defined(LA_GATE_MAIN_PROBE)
	VERIFY(ddi_peek64(NULL, (void *)mapped, &peeked) == DDI_SUCCESS &&
	    (uint64_t)peeked == LA_BOOT_MAGIC);
	VERIFY(ddi_poke32(NULL, (void *)mapped, 0) == DDI_SUCCESS &&
	    *mapped == (LA_BOOT_MAGIC & ~0xffffffffULL));
	VERIFY(ddi_poke64(NULL, (void *)mapped, LA_BOOT_MAGIC) == DDI_SUCCESS);
#endif
	if (*direct != LA_BOOT_MAGIC ||
	    hat_getpfnum(kas.a_hat, (caddr_t)mapped + PAGEOFFSET) != page_pptonum(pp) ||
	    !hat_page_checkshare(pp, 0) || hat_page_checkshare(pp, 1) ||
	    (la_boot_tlb_entry((uintptr_t)mapped) & LA_PTE_NX) == 0)
		la_boot_fail("HAT mapping or page accounting");
	hat_chgprot(kas.a_hat, (caddr_t)mapped, PAGESIZE, ~PROT_WRITE);
	fault_va = (uintptr_t)mapped;
	la_probe_readonly(fault_va);
	fault_va = 0;
	if (readonly_seen != rofaults + 1 || *mapped != LA_BOOT_MAGIC)
		la_boot_fail("HAT write permission revocation");
	VERIFY(kcopy((const void *)mapped, &copy, sizeof (copy)) == 0 &&
	    copy == LA_BOOT_MAGIC);
	VERIFY(kcopy(&copy, (void *)mapped, sizeof (copy)) == EFAULT &&
	    curthread->t_lofault == lofault && *mapped == LA_BOOT_MAGIC);
	VERIFY(kzero((void *)mapped, sizeof (*mapped)) == EFAULT &&
	    curthread->t_lofault == lofault && *mapped == LA_BOOT_MAGIC);
	hat_chgprot(kas.a_hat, (caddr_t)mapped, PAGESIZE, PROT_READ | PROT_WRITE);
	VERIFY(kzero((void *)mapped, sizeof (*mapped)) == 0 && *mapped == 0);
	*mapped = ~LA_BOOT_MAGIC;
	if (*direct != ~LA_BOOT_MAGIC)
		la_boot_fail("HAT write permission restoration");
	hat_devload(kas.a_hat, alias, PAGESIZE, page_pptonum(pp), PROT_READ,
	    HAT_LOAD_NOCONSIST | HAT_LOAD_LOCK);
	VERIFY(*(volatile uint64_t *)alias == ~LA_BOOT_MAGIC &&
	    (la_boot_tlb_entry((uintptr_t)alias) &
	    (LA_PTE_MAT_MASK | LA_PTE_NOCONSIST)) == LA_PTE_MAT_CC &&
	    hat_page_getshare(pp) == 1 &&
	    hat_get_mapped_size(kas.a_hat) == before_mapped + 2 * PAGESIZE);
	hat_unload(kas.a_hat, alias, PAGESIZE, HAT_UNLOAD_UNLOCK);
	VERIFY(hat_page_getshare(pp) == 1 &&
	    hat_get_mapped_size(kas.a_hat) == before_mapped + PAGESIZE);
	hat_unload(kas.a_hat, (caddr_t)mapped, PAGESIZE, HAT_UNLOAD_UNLOCK);
	fault_va = (uintptr_t)mapped;
	la_probe_unmapped(fault_va);
	fault_va = 0;
	if (unmapped_seen != faults + 1 || hat_page_checkshare(pp, 0) ||
	    hat_getpfnum(kas.a_hat, (caddr_t)mapped) != PFN_INVALID)
		la_boot_fail("HAT mapping survived unload");
	VERIFY(kcopy((const void *)mapped, &copy, sizeof (copy)) == EFAULT &&
	    curthread->t_lofault == lofault);
	boot_access_fault_test((uintptr_t)mapped);
#if defined(LA_GATE_MAIN_PROBE)
	VERIFY(ddi_peek64(NULL, (void *)mapped, &peeked) == DDI_FAILURE);
	VERIFY(ddi_poke64(NULL, (void *)mapped, LA_BOOT_MAGIC) == DDI_FAILURE);
	boot_puts("Lumaris: kernel DDI peek and poke recovery passed\n");
#endif
	boot_puts("Lumaris: kernel copy recovers from mapping faults OK\n");
	la_hat_pt_free(pa);
	if (freemem != before_free || availrmem != before_avail ||
	    hat_get_mapped_size(kas.a_hat) != before_mapped)
		la_boot_fail("HAT page accounting after unload");
	la_page_lists_verify(freemem);
	boot_puts("Lumaris: kernel HAT load, unload and page accounting OK\n");
}

static void
boot_hat_physical_test(void)
{
	const uintptr_t window = LA_HEAP_START + 2 * 1024 * 1024 - PAGESIZE;
	const size_t before = hat_get_mapped_size(kas.a_hat);
	const size_t uart_offset = (LA_UART_BASE & PAGEOFFSET) + UART_LCR;
	volatile const uint8_t *uart = (volatile const uint8_t *)
	    (LA_DMW_UNCACHED | (LA_UART_BASE + UART_LCR));
	volatile const uint8_t *mapped_uart = (volatile const uint8_t *)
	    (window + uart_offset);
	const pfn_t uart_pfn = btop(LA_UART_BASE);
	uint64_t pa, size;
	uint8_t copy;

	hat_devload(kas.a_hat, (caddr_t)window, PAGESIZE, uart_pfn,
	    PROT_READ | PROT_WRITE, HAT_LOAD_NOCONSIST | HAT_LOAD_LOCK);
	hat_chgprot(kas.a_hat, (caddr_t)window, PAGESIZE, PROT_READ);
	VERIFY(*mapped_uart == *uart &&
	    hat_getpfnum(kas.a_hat, (caddr_t)mapped_uart) == uart_pfn &&
	    (la_boot_tlb_entry(window) & (LA_PTE_VALID | LA_PTE_DIRTY |
	    LA_PTE_MAT_MASK | LA_PTE_NOCONSIST | LA_PTE_NX)) ==
	    (LA_PTE_VALID | LA_PTE_NX | LA_PTE_MAT_SUC));
	hat_unload(kas.a_hat, (caddr_t)window, PAGESIZE, HAT_UNLOAD_UNLOCK);
	VERIFY(hat_get_mapped_size(kas.a_hat) == before &&
	    kcopy((const void *)mapped_uart, &copy, sizeof (copy)) == EFAULT);
	boot_puts("Lumaris: physical HAT MMIO mapping and unload OK\n");

	if (la_boot_archive_range(&pa, &size)) {
		const size_t length = MIN(size, 2 * PAGESIZE);
		const size_t span = P2ROUNDUP(length, PAGESIZE);
		const uint8_t *mapped = (const uint8_t *)window;
		const uint8_t *direct = la_direct_va(pa);

		hat_devload(kas.a_hat, (caddr_t)window, span, btop(pa),
		    PROT_READ | PROT_WRITE, HAT_LOAD_NOCONSIST | HAT_LOAD_LOCK);
		VERIFY(bcmp(mapped, direct, length) == 0 &&
		    hat_get_mapped_size(kas.a_hat) == before + span);
		for (size_t off = 0; off < span; off += PAGESIZE) {
			VERIFY(hat_getpfnum(kas.a_hat, (caddr_t)(window + off)) ==
			    btop(pa + off) && (la_boot_tlb_entry(window + off) &
			    LA_PTE_MAT_MASK) == LA_PTE_MAT_CC);
		}
		hat_unload(kas.a_hat, (caddr_t)window, span, HAT_UNLOAD_UNLOCK);
		VERIFY(hat_get_mapped_size(kas.a_hat) == before &&
		    kcopy(mapped, &copy, sizeof (copy)) == EFAULT &&
		    kcopy(mapped + span - 1, &copy, sizeof (copy)) == EFAULT);
		boot_puts("Lumaris: physical HAT EFI archive mapping and unload OK\n");
	}
}

static void
boot_heap_init(void)
{
	caddr_t base = (caddr_t)LA_HEAP_START;

	kernelheap_init(base, (caddr_t)LA_HEAP_END, base + PAGESIZE, NULL, NULL);
	as_avlinit(&kas);
	AS_LOCK_ENTER(&kas, RW_WRITER);
	if (seg_attach(&kas, base, (size_t)(ekernelheap - base), &kvseg) != 0 ||
	    segkmem_create(&kvseg) != 0 || as_segat(&kas, base) != &kvseg)
		la_boot_fail("cannot attach kernel heap segment");
	AS_LOCK_EXIT(&kas);
}

static void
boot_heap_test(void)
{
	const pgcnt_t before_free = freemem;
	const pgcnt_t before_avail = availrmem;
	const size_t size = 2 * PAGESIZE;
	const uint64_t faults = unmapped_seen;
	volatile uint64_t *allocation;
	page_t *pages[2];

	allocation = segkmem_alloc(heap_arena, size, VM_NOSLEEP);
	if (allocation == NULL || (uintptr_t)allocation < LA_HEAP_START + PAGESIZE ||
	    (uintptr_t)allocation > (uintptr_t)ekernelheap - size)
		la_boot_fail("segkmem heap allocation");
	for (size_t index = 0; index < 2; index++) {
		caddr_t va = (caddr_t)allocation + index * PAGESIZE;
		volatile uint64_t *word = (volatile uint64_t *)va;
		page_t *pp = page_lookup(&kvp, (u_offset_t)(uintptr_t)va, SE_SHARED);

		if (pp == NULL || page_pptonum(pp) != hat_getpfnum(kas.a_hat, va) ||
		    hat_page_getshare(pp) != 1 || pp->p_lckcnt != 1)
			la_boot_fail("segkmem vnode page identity");
		pages[index] = pp;
		*word = LA_BOOT_MAGIC + index;
		if (*(volatile uint64_t *)hat_kpm_mapin(pp, NULL) != LA_BOOT_MAGIC + index)
			la_boot_fail("segkmem heap backing page");
		page_unlock(pp);
	}
	if (pages[0] == pages[1])
		la_boot_fail("aliased segkmem pages");
	segkmem_free(heap_arena, (void *)allocation, size);
	for (size_t index = 0; index < 2; index++) {
		caddr_t va = (caddr_t)allocation + index * PAGESIZE;

		if (page_lookup(&kvp, (u_offset_t)(uintptr_t)va, SE_SHARED) != NULL ||
		    hat_getpfnum(kas.a_hat, va) != PFN_INVALID ||
		    !PP_ISFREE(pages[index]) || hat_page_is_mapped(pages[index]))
			la_boot_fail("segkmem page reclamation");
		fault_va = (uintptr_t)va;
		la_probe_unmapped(fault_va);
		fault_va = 0;
	}
	if (unmapped_seen != faults + 2 || freemem != before_free ||
	    availrmem != before_avail)
		la_boot_fail("segkmem allocation accounting");
	boot_puts("Lumaris: vmem and segkmem kernel heap allocation/reclamation OK\n");
}

#if !defined(LA_GATE_MAIN_PROBE)
static void
boot_kmem_test(void)
{
	const size_t small_size = 96;
	const size_t large_size = 17 * PAGESIZE;
	const pgcnt_t before_initial = availrmem_initial;
	kmem_cache_t *cache;
	uint8_t *first, *second, *large;
	void *object;

	first = kmem_zalloc(small_size, KM_SLEEP);
	second = kmem_alloc(small_size, KM_SLEEP);
	if (first == NULL || second == NULL || first == second)
		la_boot_fail("kmem small allocation");
	for (size_t index = 0; index < small_size; index++) {
		if (first[index] != 0)
			la_boot_fail("kmem_zalloc returned nonzero bytes");
		first[index] = (uint8_t)index;
		second[index] = (uint8_t)~index;
	}
	for (size_t index = 0; index < small_size; index++) {
		if (first[index] != (uint8_t)index || second[index] != (uint8_t)~index)
			la_boot_fail("kmem small allocations overlap");
	}
	kmem_free(second, small_size);
	kmem_free(first, small_size);

	large = kmem_alloc(large_size, KM_SLEEP);
	if (large == NULL || ((uintptr_t)large & PAGEOFFSET) != 0)
		la_boot_fail("kmem oversize allocation");
	for (size_t offset = 0; offset < large_size; offset += PAGESIZE) {
		if (!hat_probe(kas.a_hat, (caddr_t)large + offset))
			la_boot_fail("kmem oversize allocation lacks backing");
		large[offset] = (uint8_t)(offset >> PAGESHIFT);
	}
	for (size_t offset = 0; offset < large_size; offset += PAGESIZE) {
		if (large[offset] != (uint8_t)(offset >> PAGESHIFT))
			la_boot_fail("kmem oversize pages overlap");
	}
	kmem_free(large, large_size);
	if (hat_probe(kas.a_hat, (caddr_t)large))
		la_boot_fail("kmem oversize mapping survived free");

	cache = kmem_cache_create("la_boot_test", 128, 64,
	    NULL, NULL, NULL, NULL, NULL, 0);
	object = kmem_cache_alloc(cache, KM_SLEEP);
	if (object == NULL || ((uintptr_t)object & 63) != 0)
		la_boot_fail("kmem cache alignment");
	kmem_cache_free(cache, object);
	kmem_cache_destroy(cache);
	if (availrmem_initial != before_initial || availrmem > availrmem_initial)
		la_boot_fail("kmem resident page accounting");
	la_page_lists_verify(freemem);
	boot_puts("Lumaris: Gate early kmem slab, oversize and cache allocation OK\n");
}
#endif

static void
boot_buf_test(void)
{
	const size_t offset = PAGESIZE - sizeof (uint64_t);
	uint64_t first_pa = la_hat_pt_alloc();
	uint64_t second_pa = la_hat_pt_alloc();
	page_t *first = page_numtopp_nolock(btop(first_pa));
	page_t *second = page_numtopp_nolock(btop(second_pa));
	uint64_t *tail = (uint64_t *)((caddr_t)la_direct_va(first_pa) + offset);
	uint64_t *head = la_direct_va(second_pa);
	page_t *pages = NULL;
	uint64_t *mapped;
	uint_t attr;
	struct buf buf = { 0 };

	VERIFY(first_pa != 0 && second_pa != 0 && first != NULL && second != NULL);
	page_add_common(&pages, second);
	page_add_common(&pages, first);
	*tail = LA_BOOT_MAGIC;
	*head = ~LA_BOOT_MAGIC;
	buf.b_flags = B_PAGEIO | B_READ;
	buf.b_pages = pages;
	buf.b_un.b_addr = (caddr_t)offset;
	buf.b_bcount = 2 * sizeof (uint64_t);
	bp_mapin(&buf);
	mapped = (uint64_t *)buf.b_un.b_addr;
	VERIFY((buf.b_flags & B_REMAPPED) != 0 && mapped[0] == *tail &&
	    mapped[1] == *head && hat_page_getshare(first) == 1 &&
	    hat_page_getshare(second) == 1);
	mapped[1] = LA_BOOT_MAGIC;
	VERIFY(*head == LA_BOOT_MAGIC);
	bp_mapout(&buf);
	VERIFY((buf.b_flags & B_REMAPPED) == 0 &&
	    buf.b_un.b_addr == (caddr_t)offset &&
	    !hat_probe(kas.a_hat, (caddr_t)mapped) &&
	    !hat_probe(kas.a_hat, (caddr_t)(mapped + 1)) &&
	    hat_page_getshare(first) == 0 && hat_page_getshare(second) == 0);
	mapped = (uint64_t *)ppmapin(second, PROT_READ, NULL);
	VERIFY(*mapped == LA_BOOT_MAGIC && hat_page_getshare(second) == 1 &&
	    hat_getattr(kas.a_hat, (caddr_t)mapped, &attr) == 0 &&
	    attr == (PROT_READ | HAT_NOSYNC));
	ppmapout((caddr_t)mapped);
	VERIFY(!hat_probe(kas.a_hat, (caddr_t)mapped) &&
	    hat_page_getshare(second) == 0);
	boot_puts("Lumaris: Gate temporary page mapping and unload OK\n");
	page_sub(&pages, second);
	page_sub(&pages, first);
	la_hat_pt_free(second_pa);
	la_hat_pt_free(first_pa);
	boot_puts("Lumaris: Gate buffer mapping across pages and unload OK\n");
}

static uintptr_t
boot_reloc_target(uintptr_t arg)
{
	return (arg ^ LA_BOOT_MAGIC);
}

static void
boot_reloc_test(void)
{
	const size_t size = la_reloc_fixture_end - la_reloc_fixture;
	const size_t call = la_reloc_fixture_call - la_reloc_fixture;
	const uintptr_t target = LA_KERNEL_BASE + 0x8a0;
	const pgcnt_t before_free = freemem;
	const uint64_t faults = readonly_seen;
	const Elf64_Rela relocs[] = {
		{ 0, ELF64_R_INFO(1, R_LARCH_PCALA_HI20), 0 },
		{ 4, ELF64_R_INFO(1, R_LARCH_PCALA_LO12), 0 },
		{ 8, ELF64_R_INFO(1, R_LARCH_PCALA64_LO20), 0 },
		{ 12, ELF64_R_INFO(1, R_LARCH_PCALA64_HI12), 0 }
	};
	Elf64_Rela branch = { call, ELF64_R_INFO(2, R_LARCH_CALL36), 0 };
	Elf64_Rela pointer = { size + 1, ELF64_R_INFO(1, R_LARCH_64), -4 };
	caddr_t code = segkmem_alloc(heap_arena, PAGESIZE, VM_SLEEP);
	uintptr_t va = (uintptr_t)code;
	uintptr_t value;
	uintptr_t (*address)(void);
	uintptr_t (*invoke)(uintptr_t);

	if (code == NULL || size + 1 + sizeof (value) > PAGESIZE)
		la_boot_fail("module relocation test allocation");
	address = (void *)code;
	invoke = (void *)(code + call);
	bcopy(la_reloc_fixture, code, size);
	if ((la_boot_tlb_entry(va) & (LA_PTE_DIRTY | LA_PTE_NX)) !=
	    (LA_PTE_DIRTY | LA_PTE_NX))
		la_boot_fail("module relocation mapping is not RW/NX");
	for (size_t index = 0; index < sizeof (relocs) / sizeof (relocs[0]);
	    index++) {
		if (la_elf_relocate(code, size, va, &relocs[index], target) != 0)
			la_boot_fail("module PCALA64 relocation");
	}
	if (la_elf_relocate(code, size, va, &branch, va + (1ULL << 37)) == 0 ||
	    la_elf_relocate(code, size - 4, va, &branch,
	    (uintptr_t)boot_reloc_target) == 0 ||
	    la_elf_relocate(code, size, va, &branch,
	    (uintptr_t)boot_reloc_target + 1) == 0 ||
	    la_elf_relocate(code, size, va, &branch,
	    (uintptr_t)boot_reloc_target) != 0 ||
	    la_elf_relocate(code, PAGESIZE, va, &pointer, target) != 0)
		la_boot_fail("module CALL36 or absolute relocation");
	bcopy(code + pointer.r_offset, &value, sizeof (value));
	if (value != target - 4)
		la_boot_fail("module absolute relocation value");
	if (as_setprot(&kas, code, PAGESIZE, PROT_READ | PROT_EXEC) != 0)
		la_boot_fail("module text mapping protection");
	kobj_sync_instruction_memory(code, PAGESIZE);
	fault_va = va;
	la_probe_readonly(va);
	fault_va = 0;
	if (readonly_seen != faults + 1 || address() != target ||
	    invoke(va) != (va ^ LA_BOOT_MAGIC))
		la_boot_fail("relocated module text execution");
	segkmem_free(heap_arena, code, PAGESIZE);
	if (hat_probe(kas.a_hat, code) || freemem != before_free)
		la_boot_fail("module relocation test reclamation");
	boot_puts("Lumaris: LoongArch RELA and RW/NX to RX module text OK\n");
}

static void
boot_timer_tick(void)
{
	uintptr_t stack = (uintptr_t)&stack;

	if (getpil() != CBE_HIGH_PIL || interrupts_enabled() ||
	    !CPU_ON_INTR(CPU) || spl0() != CBE_HIGH_PIL ||
	    getpil() != CBE_HIGH_PIL || stack < (uintptr_t)boot_intr_stack ||
	    stack >= (uintptr_t)(boot_intr_stack + sizeof (boot_intr_stack)))
		la_boot_fail("invalid timer interrupt priority");
	if (gethrtime() < timer_deadline)
		la_boot_fail("premature timer interrupt");
	(void) la_hres_tick();
	timer_seen++;
}

static void
boot_timer_wait_pending(void)
{
	hrtime_t limit = gethrtime() + NANOSEC;

	while ((la_csr_read(LA_CSR_ESTAT) & LA_ESTAT_TIMER) == 0 &&
	    gethrtime() < limit)
		;
	if ((la_csr_read(LA_CSR_ESTAT) & LA_ESTAT_TIMER) == 0)
		la_boot_fail("timer must pend at raised PIL");
}

static void
boot_timer(void)
{
	_Alignas(4) lock_t lock = 0;
	ushort_t pil;
	uint64_t mode;
	hrtime_t limit;
	timespec_t before, at_tick, after;
	int initial = spl0();

	la_hres_init();
	gethrestime(&before);
	CPU->cpu_intr_stack = boot_intr_stack + sizeof (boot_intr_stack);
	la_timer_set_handler(boot_timer_tick);
	lock_set_spl(&lock, CBE_HIGH_PIL, &pil);
	if (!LOCK_HELD(&lock) || pil != 0 || getpil() != CBE_HIGH_PIL ||
	    interrupts_enabled() || splr(0) != CBE_HIGH_PIL ||
	    getpil() != CBE_HIGH_PIL)
		la_boot_fail("timer PIL lock acquisition");
	mode = la_csr_xchg(LA_CSR_CRMD, LA_CRMD_IE, LA_CRMD_IE);
	la_timer_arm(gethrtime() - 1);
	boot_timer_wait_pending();
	if (timer_seen != 0)
		la_boot_fail("timer delivered at raised PIL");
	lock_clear_splx(&lock, pil);
	limit = gethrtime() + NANOSEC;
	while (timer_seen == 0 && gethrtime() < limit)
		;
	if (timer_seen != 1 || LOCK_HELD(&lock) || getpil() != pil ||
	    CPU_ON_INTR(CPU) || !interrupts_enabled() ||
	    (la_csr_read(LA_CSR_ESTAT) & LA_ESTAT_TIMER) != 0)
		la_boot_fail("one-shot timer interrupt");

	if (la_timer_delta_ticks(INT64_MAX, LA_TCFG_ALIGN) != LA_TCFG_ALIGN)
		la_boot_fail("timer interval saturation");
	(void) splr(CBE_HIGH_PIL);
	la_timer_arm(gethrtime() - 1);
	boot_timer_wait_pending();
	timer_deadline = gethrtime() + MSEC2NSEC(25);
	la_timer_arm(timer_deadline);
	if ((la_csr_read(LA_CSR_ESTAT) & LA_ESTAT_TIMER) != 0 &&
	    gethrtime() < timer_deadline)
		la_boot_fail("timer rearm left a stale interrupt pending");
	splx(pil);
	limit = gethrtime() + NANOSEC;
	while (timer_seen == 1 && gethrtime() < limit)
		;
	if (timer_seen != 2 || CPU_ON_INTR(CPU) ||
	    (la_csr_read(LA_CSR_ESTAT) & LA_ESTAT_TIMER) != 0)
		la_boot_fail("rearmed one-shot timer interrupt");
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
	la_timer_set_handler(NULL);
	splx(initial);
	gethrestime_lasttick(&at_tick);
	gethrestime(&after);
	if (before.tv_sec <= 0 || ts2hrt(&before) >= ts2hrt(&at_tick) ||
	    ts2hrt(&at_tick) > ts2hrt(&after) || after.tv_nsec >= NANOSEC)
		la_boot_fail("LoongVirt RTC wall clock does not advance");
	boot_puts("Lumaris: LoongVirt RTC calendar and wall clock OK\n");
	boot_puts("Lumaris: one-shot timer interrupt OK\n");
	boot_puts("Lumaris: Gate PIL masks and releases pending timer interrupt OK\n");
	boot_puts("Lumaris: monotonic timer deadline and pending rearm OK\n");
	boot_puts("Lumaris: high-PIL timer uses dedicated interrupt stack OK\n");
}

static void
boot_softint_handler(int pil)
{
	VERIFY(pil == getpil() && !interrupts_enabled());
	VERIFY((softint_seen == 0 && pil == CBE_LOCK_PIL) ||
	    (softint_seen == 1 && pil == LA_PROBE_SOFT_PIL) ||
	    (softint_seen == 2 && pil == CBE_LOW_PIL) ||
	    (softint_seen == 3 && pil == CBE_LOCK_PIL));
	softint_seen++;
	if (softint_seen == 3)
		la_softint_post(CBE_LOCK_PIL);
}

static void
boot_softint_wait(uint_t target)
{
	hrtime_t limit = gethrtime() + NANOSEC;

	while (softint_seen < target && gethrtime() < limit)
		;
	VERIFY(softint_seen == target);
}

static void
boot_softint(void)
{
	int original = splr(CBE_LOCK_PIL);
	uint64_t mode = la_csr_xchg(LA_CSR_CRMD, LA_CRMD_IE, LA_CRMD_IE);

	la_softint_set_handler(boot_softint_handler);
	la_softint_post(CBE_LOW_PIL);
	la_softint_post(LA_PROBE_SOFT_PIL);
	la_softint_post(CBE_LOCK_PIL);
	la_softint_post(CBE_LOCK_PIL);
	VERIFY(softint_seen == 0 && la_softint_pending() ==
	    ((1U << CBE_LOW_PIL) | (1U << LA_PROBE_SOFT_PIL) | (1U << CBE_LOCK_PIL)));
	splx(CBE_LOW_PIL);
	boot_softint_wait(2);
	VERIFY(getpil() == CBE_LOW_PIL &&
	    la_softint_pending() == (1U << CBE_LOW_PIL));
	(void) spl0();
	boot_softint_wait(4);
	VERIFY(getpil() == 0 && la_softint_pending() == 0);
	la_softint_set_handler(NULL);
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
	splx(original);
	boot_puts("Lumaris: IOCSR softint PIL order, coalescing and repost OK\n");
}

static void
boot_primary_init(void)
{
	static Shdr symtab, strtab;
	static struct module primary;
	const uint64_t mask = LA_PTE_VALID | LA_PTE_DIRTY | LA_PTE_NX;
	Sym *function, *data;
	char *name;
	ulong_t offset;

	symtab.sh_type = SHT_SYMTAB;
	symtab.sh_size = boot_symtab_size;
	symtab.sh_entsize = sizeof (Sym);
	strtab.sh_type = SHT_STRTAB;
	strtab.sh_size = boot_strtab_size;
	primary.symhdr = &symtab;
	primary.strhdr = &strtab;
	primary.symtbl = boot_symbols;
	primary.strings = boot_symbols + boot_symtab_size;
	primary.nsyms = boot_symtab_size / sizeof (Sym);
	primary.text = __text_start;
	primary.text_size = __rodata_end - __text_start;
	primary.data = __data_start;
	primary.data_size = __data_end - __data_start;
	if (kobj_init_static_primary(bootops, LA_PLATFORM_KERNEL_PATH,
	    &primary) != 0)
		la_boot_fail("invalid primary symbols");
	if (modules.mod_mp != &primary || !modules.mod_prim ||
	    modules.mod_next != &modules || modules.mod_prev != &modules)
		la_boot_fail("Gate primary module list");
	function = kobj_lookup_kernel("kmem_alloc");
	data = kobj_lookup_kernel("freemem");
	if (function == NULL || function->st_value != (uintptr_t)kmem_alloc ||
	    data == NULL || data->st_value != (uintptr_t)&freemem ||
	    kobj_lookup_kernel("la_no_such_kernel_symbol") != NULL)
		la_boot_fail("Gate primary symbol lookup");
	name = kobj_getsymname((uintptr_t)kmem_alloc + sizeof (uint32_t), &offset);
	if (name == NULL || strcmp(name, "kmem_alloc") != 0 ||
	    offset != sizeof (uint32_t))
		la_boot_fail("Gate primary address symbolization");
	(void) *(volatile char *)boot_symbols;
	if ((la_boot_tlb_entry((uintptr_t)boot_symbols) & mask) !=
	    (LA_PTE_VALID | LA_PTE_NX))
		la_boot_fail("primary symbol mapping is not read-only/NX");
	boot_puts("Lumaris: Gate krtld registered running unix primary symbols\n");
}

#if !defined(LA_GATE_MAIN_PROBE)
static void
boot_primary_sync_test(void)
{
	extern int standalone;
	struct module *primary = modules.mod_mp;
	char *const original = primary->symtbl;
	ulong_t offset;
	const char *name;
	const Sym *symbol;

	kobj_sync();
	if (standalone || (primary->flags & KOBJ_EXPORTED) == 0 ||
	    primary->symtbl == original || primary->symspace == NULL)
		la_boot_fail("Gate primary symbol export");
	symbol = kobj_lookup_kernel("kmem_alloc");
	name = kobj_getsymname((uintptr_t)kmem_alloc + sizeof (uint32_t), &offset);
	if (symbol == NULL || symbol->st_value != (uintptr_t)kmem_alloc ||
	    name == NULL || strcmp(name, "kmem_alloc") != 0 ||
	    offset != sizeof (uint32_t) || modules.mod_mp != primary)
		la_boot_fail("Gate runtime primary symbol lookup");
	boot_puts("Lumaris: Gate kobj_sync exported unix to runtime ksyms\n");
}
#endif

_Noreturn void
la_startup(const struct la_boot_info *info)
{
	const uint32_t cpu = la_cpucfg(1);
	const uint32_t palen = ((cpu >> 4) & 0xff) + 1;
	const uint32_t valen = ((cpu >> 12) & 0xff) + 1;
	uint64_t kernel_pa, sym_pa, sym_span;

	boot_puts("Lumaris: loongarch64 unix startup\n");
	kernel_pa = la_direct_pa(__text_start) - LA_PAGE_SIZE;
	if (info->bi_magic != LA_BOOT_MAGIC ||
	    !((info->bi_version == LA_BOOT_VERSION &&
	    info->bi_size == sizeof (*info)) ||
	    (info->bi_version == LA_BOOT_VERSION_LEGACY &&
	    info->bi_size == offsetof(struct la_boot_info, bi_framebuffer))) ||
	    info->bi_kernel_pa != kernel_pa ||
	    la_direct_pa(info) != la_direct_pa(__data_end) ||
	    boot_data != LA_BOOT_MAGIC ||
	    break_seen != 0 || timer_seen != 0 || unmapped_seen != 0)
		la_boot_fail("boot info or initialized segments");
	if (valen != LA_VA_BITS || palen <= LA_PAGE_SHIFT ||
	    (cpu & LA_CPUCFG1_NX) == 0)
		la_boot_fail("unsupported address width or missing NX");
	if (info->bi_symtab_size < 2 * sizeof (Sym) ||
	    info->bi_symtab_size >= LA_BOOT_MAX_SYMBOLS ||
	    info->bi_symtab_size % sizeof (Sym) != 0 ||
	    info->bi_strtab_size == 0 ||
	    info->bi_strtab_size > LA_BOOT_MAX_SYMBOLS - info->bi_symtab_size)
		la_boot_fail("invalid primary symbol handoff");
	sym_pa = la_direct_pa(info) + LA_PAGE_SIZE;
	sym_span = P2ROUNDUP(info->bi_symtab_size + info->bi_strtab_size,
	    LA_PAGE_SIZE);
	if (info->bi_kernel_size != sym_pa - kernel_pa + sym_span)
		la_boot_fail("primary symbol reservation does not match kernel image");
	boot_symbols = (char *)(LA_KERNEL_BASE + (sym_pa - kernel_pa));
	boot_symtab_size = info->bi_symtab_size;
	boot_strtab_size = info->bi_strtab_size;

	boot_puts("Lumaris: CPUCFG0=");
	boot_hex(la_cpucfg(0));
	boot_puts(" boot CPU=");
	boot_hex(la_csr_read(LA_CSR_CPUID));
	boot_puts("\n");
	la_bootmem_init(info, 1ULL << (palen < LA_PA_BITS ? palen : LA_PA_BITS));
	la_boot_mp_discover(info);
#if defined(LA_GATE_MAIN_PROBE)
	extern uint64_t la_mp_entry_pa;
	extern void la_mp_entry(void);
	la_mp_entry_pa = la_direct_pa(la_mp_entry);
#endif
	boot_puts("Lumaris: UEFI phys_avail spans=");
	boot_hex(memlist_count(la_phys_avail));
	boot_puts(" pages=");
	boot_hex(la_avail_pages);
	boot_puts(" ACPI RSDP=");
	boot_hex(info->bi_rsdp_pa);
	boot_puts("\n");
	la_boot_mmu_init(&boot_mmu, boot_alloc_pt);
	boot_map_segment(kernel_pa, __text_start, __text_end, LA_BOOT_RX);
	boot_map_segment(kernel_pa, __rodata_start, __rodata_end, LA_BOOT_RO);
	boot_map_segment(kernel_pa, __data_start, __data_end, LA_BOOT_RW);
	boot_map_segment(kernel_pa, la_direct_va(sym_pa),
	    la_direct_va(sym_pa + sym_span), LA_BOOT_RO);
	la_boot_mmu_enable(&boot_mmu);
	la_jump_kernel(LA_KERNEL_BASE + la_direct_pa(la_high_entry) - kernel_pa);
}

_Noreturn void
la_kernel_startup(struct regs *rp)
{
	uintptr_t stack;

	__asm__ volatile ("move %0, $sp" : "=r" (stack));
	if ((uintptr_t)la_kernel_startup < LA_KERNEL_BASE || stack < LA_KERNEL_BASE ||
	    la_csr_read(LA_CSR_EENTRY) < LA_KERNEL_BASE)
		la_boot_fail("kernel did not switch to PGDH");
#if defined(LA_GATE_MAIN_PROBE)
	if (la_framebuffer.fb_addr != 0 &&
	    boot_fb_configure(&la_framebuffer, &la_boot_screen)) {
		fb_info.fg_color = CONS_COLOR;
		boot_fb_init_mapped((uint8_t *)(uintptr_t)(LA_DMW_UNCACHED |
		    la_framebuffer.fb_addr), B_TRUE);
	}
#endif
	boot_puts("Lumaris: high-half kernel entry OK\n");
	la_mlsetup(rp);
	boot_puts("Lumaris: boot CPU, t0, p0 and lwp0 bound OK\n");

	la_probe_break();
	if (break_seen != 1)
		la_boot_fail("breakpoint return");
	boot_puts("Lumaris: breakpoint exception OK\n");
	boot_context_test();
	fault_va = (uintptr_t)__rodata_start;
	la_probe_readonly(fault_va);
	if (readonly_seen != 1)
		la_boot_fail("kernel rodata is writable");
	fault_va = 0;
	if (boot_data != LA_BOOT_MAGIC ||
	    (la_boot_tlb_entry((uintptr_t)&boot_data) &
	    (LA_PTE_VALID | LA_PTE_NX)) !=
	    (LA_PTE_VALID | LA_PTE_NX))
		la_boot_fail("kernel data NX TLB bit missing");
	boot_puts("Lumaris: kernel rodata read-only and data NX OK\n");
	boot_mmu_test();
	la_early_time_init();
	boot_timer();
	boot_softint();
#if defined(LA_GATE_MAIN_PROBE)
	la_dma_boot_reserve();
#endif
	la_bootpages_init();
	boot_puts("Lumaris: Gate physical pages on free list; pages=");
	boot_hex(freemem);
	boot_puts("\n");
	boot_managed_mmu_test();
	boot_page_copy_test();
	la_hat_init(&boot_mmu);
	boot_hat_test();
	boot_hat_physical_test();
	boot_heap_init();
	boot_heap_test();
#if defined(LA_GATE_MAIN_PROBE)
	boot_primary_init();
	if (!la_boot_archive_mount())
		la_boot_fail("Gate main requires a boot archive");
	kmem_init();
#else
	kmem_init_early();
	boot_kmem_test();
#endif
	hat_init();
	boot_hat_tracking_test();
	bp_init(PAGESIZE, HAT_STRICTORDER);
	boot_buf_test();
	la_boot_user_test();
	la_boot_switch_test();
#if !defined(LA_GATE_MAIN_PROBE)
	boot_primary_init();
#endif
	boot_reloc_test();
	la_boot_krtld_test();
#if defined(LA_GATE_MAIN_PROBE)
	la_gate_mlsetup();
	la_gate_active = B_TRUE;
	boot_puts("Lumaris: entering Gate main\n");
	main();
	la_boot_fail("Gate main returned");
#else
	la_boot_archive_check();
	boot_primary_sync_test();
	la_boot_mp_probe();
	boot_puts("Lumaris: loongarch64 bootstrap complete\n");
	boot_stop();
#endif
}
