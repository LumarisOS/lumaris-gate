#include <sys/clock.h>
#include <sys/cpuvar.h>
#include <sys/la_cpu.h>
#include <sys/la_platform.h>
#include <sys/la_thread.h>
#include <sys/spl.h>
#include <sys/stack.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>

#define	LA_SOFTINT_MASK	((2U << LOCK_LEVEL) - 2)
#define	LA_INT_MASK	(LA_ESTAT_TIMER | LA_ESTAT_IPI | LA_ESTAT_HWI0)
#define	LA_PCH_PIC_BASE	0x10000000UL
#define	LA_PCH_PIC_MASK	0x20
#define	LA_PCH_PIC_EDGE	0x60
#define	LA_PCH_PIC_VECTOR	0x200
#define	LA_EXTIOI_IPMAP	0x14c0
#define	LA_EXTIOI_ENABLE	0x1600
#define	LA_EXTIOI_COREISR	0x1800
#define	LA_EXTIOI_COREMAP	0x1c00

static uint32_t la_device_enabled;
static void (*la_device_handler)(int);

uint32_t
la_softint_pending(void)
{
	return (la_iocsr_read32(LA_IOCSR_IPI_STATUS) & LA_SOFTINT_MASK);
}

static uint32_t
la_softint_eligible(int pil)
{
	return (la_softint_pending() & ~((2U << pil) - 1));
}

static void
la_set_pil(cpu_t *cp, int level)
{
	uint64_t mask = 0;

	cp->cpu_m.mcpu_pri = MAX(level, cp->cpu_base_spl);
	if (cp->cpu_m.mcpu_timer_handler != NULL &&
	    cp->cpu_m.mcpu_pri < CBE_HIGH_PIL)
		mask |= LA_ESTAT_TIMER;
	if (cp->cpu_m.mcpu_softint_handler != NULL &&
	    la_softint_eligible(cp->cpu_m.mcpu_pri) != 0)
		mask |= LA_ESTAT_IPI;
	if (cp->cpu_id == 0 && la_device_enabled != 0 &&
	    cp->cpu_m.mcpu_pri < LA_DEVICE_PIL)
		mask |= LA_ESTAT_HWI0;
	(void) la_csr_xchg(LA_CSR_ECFG, mask, LA_INT_MASK);
}

void
la_device_set_intr(uint_t irq, void (*handler)(int), boolean_t enable)
{
	uint64_t mode = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
	volatile uint8_t *pic = (void *)(LA_DMW_UNCACHED | LA_PCH_PIC_BASE);
	volatile uint32_t *mask = (void *)(pic + LA_PCH_PIC_MASK);
	volatile uint32_t *edge = (void *)(pic + LA_PCH_PIC_EDGE);
	const uint_t coremap = LA_EXTIOI_COREMAP + (irq & ~3U);
	const uint_t core_shift = (irq & 3U) * NBBY;
	uint32_t bit, route;

	VERIFY(CPU->cpu_id == 0 && irq < 32);
	bit = 1U << irq;
	if (((la_device_enabled & bit) != 0) == enable) {
		(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
		return;
	}
	*mask |= bit;
	__asm__ volatile ("dbar 0" ::: "memory");
	la_iocsr_write32(LA_EXTIOI_ENABLE,
	    la_iocsr_read32(LA_EXTIOI_ENABLE) & ~bit);
	la_device_handler = handler;
	if (enable) {
		*edge &= ~bit;
		pic[LA_PCH_PIC_VECTOR + irq] = irq;
		route = la_iocsr_read32(LA_EXTIOI_IPMAP);
		la_iocsr_write32(LA_EXTIOI_IPMAP, (route & ~0xffU) | 1);
		route = la_iocsr_read32(coremap);
		la_iocsr_write32(coremap,
		    (route & ~(0xffU << core_shift)) | (1U << core_shift));
		la_iocsr_write32(LA_EXTIOI_ENABLE,
		    la_iocsr_read32(LA_EXTIOI_ENABLE) | bit);
		la_device_enabled |= bit;
		*mask &= ~bit;
		__asm__ volatile ("dbar 0" ::: "memory");
	} else {
		la_device_enabled &= ~bit;
	}
	la_set_pil(CPU, getpil());
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
}

uint32_t
la_device_pending(void)
{
	return (la_iocsr_read32(LA_EXTIOI_COREISR) & la_device_enabled);
}

void
la_device_intr(void)
{
	cpu_t *cp = CPU;
	const int previous = getpil();

	VERIFY(!interrupts_enabled() && previous < LA_DEVICE_PIL &&
	    la_device_handler != NULL);
	la_set_pil(cp, LA_DEVICE_PIL);
	la_device_handler(LA_DEVICE_PIL);
	VERIFY(cp == CPU && !interrupts_enabled());
	la_set_pil(cp, previous);
}

static int
la_spl(int level, boolean_t raise)
{
	uint64_t mode = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
	cpu_t *cp = CPU;
	int previous = cp->cpu_m.mcpu_pri;

	la_set_pil(cp, raise ? MAX(previous, level) : level);
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
	return (previous);
}

int
getpil(void)
{
	return (CPU->cpu_m.mcpu_pri);
}

int
interrupts_enabled(void)
{
	return ((la_csr_read(LA_CSR_CRMD) & LA_CRMD_IE) != 0);
}

void
splx(int level)
{
	(void) la_spl(level, B_FALSE);
}

int
splr(int level)
{
	return (la_spl(level, B_TRUE));
}

int
spl0(void)
{
	return (la_spl(0, B_FALSE));
}

int
splhigh(void)
{
	return (splr(DISP_LEVEL));
}

int
splhi(void)
{
	return (splhigh());
}

int
spl6(void)
{
	return (splhigh());
}

int
splzs(void)
{
	return (splr(12));
}

int
spl7(void)
{
	return (splr(13));
}

int
spl8(void)
{
	return (splr(PIL_MAX));
}

void
la_timer_set_handler(void (*handler)(void))
{
	uint64_t mode = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
	cpu_t *cp = CPU;

	la_csr_write(LA_CSR_TCFG, 0);
	la_csr_write(LA_CSR_TICLR, 1);
	cp->cpu_m.mcpu_timer_handler = handler;
	la_set_pil(cp, cp->cpu_m.mcpu_pri);
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
}

void
la_timer_arm(hrtime_t deadline)
{
	uint_t bits = LA_PRCFG1_TIMER_BITS(la_csr_read(LA_CSR_PRCFG1));
	uint64_t limit, mode, ticks;

	VERIFY(bits >= 3 && bits <= 64);
	limit = (UINT64_MAX >> (64 - bits)) & ~(LA_TCFG_ALIGN - 1);
	mode = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
	VERIFY(CPU->cpu_m.mcpu_timer_handler != NULL);
	la_csr_write(LA_CSR_TCFG, 0);
	la_csr_write(LA_CSR_TICLR, 1);
	ticks = la_timer_delta_ticks(deadline, limit);
	la_csr_write(LA_CSR_TCFG, ticks | LA_TCFG_ENABLE);
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
}

void
la_timer_disarm(void)
{
	uint64_t mode = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);

	la_csr_write(LA_CSR_TCFG, 0);
	la_csr_write(LA_CSR_TICLR, 1);
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
}

void
la_timer_intr(void)
{
	cpu_t *cp = CPU;
	int previous = cp->cpu_m.mcpu_pri;
	int base = cp->cpu_base_spl;

	if (previous >= CBE_HIGH_PIL || cp->cpu_m.mcpu_timer_handler == NULL)
		la_boot_fail("unexpected local timer interrupt");
	la_csr_write(LA_CSR_TICLR, 1);
	cp->cpu_intr_actv |= 1U << CBE_HIGH_PIL;
	cp->cpu_base_spl = CBE_HIGH_PIL;
	la_set_pil(cp, CBE_HIGH_PIL);
	if (cp->cpu_intr_stack != NULL)
		la_call_on_stack(P2ALIGN((uintptr_t)cp->cpu_intr_stack,
		    STACK_ALIGN), cp->cpu_m.mcpu_timer_handler);
	else
		cp->cpu_m.mcpu_timer_handler();
	cp->cpu_base_spl = base;
	cp->cpu_intr_actv &= ~(1U << CBE_HIGH_PIL);
	la_set_pil(cp, previous);
}

void
la_softint_set_handler(void (*handler)(int))
{
	uint64_t mode = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
	cpu_t *cp = CPU;
	uint32_t enabled = la_iocsr_read32(LA_IOCSR_IPI_ENABLE);

	la_iocsr_write32(LA_IOCSR_IPI_CLEAR, LA_SOFTINT_MASK);
	la_iocsr_write32(LA_IOCSR_IPI_ENABLE, handler != NULL ?
	    enabled | LA_SOFTINT_MASK : enabled & ~LA_SOFTINT_MASK);
	cp->cpu_m.mcpu_softint_handler = handler;
	la_set_pil(cp, cp->cpu_m.mcpu_pri);
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
}

void
la_softint_post(int pil)
{
	uint64_t mode;
	cpu_t *cp;

	VERIFY(pil > 0 && pil <= LOCK_LEVEL);
	mode = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
	cp = CPU;
	VERIFY(cp->cpu_m.mcpu_softint_handler != NULL);
	la_iocsr_write32(LA_IOCSR_IPI_SET, 1U << pil);
	la_set_pil(cp, cp->cpu_m.mcpu_pri);
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
}

void
la_softint_intr(void)
{
	cpu_t *cp = CPU;
	int previous = cp->cpu_m.mcpu_pri;
	uint32_t pending = la_softint_eligible(previous);
	int pil;

	VERIFY(!interrupts_enabled() && pending != 0);
	pil = highbit(pending) - 1;
	VERIFY(previous < pil && cp->cpu_m.mcpu_softint_handler != NULL);
	la_iocsr_write32(LA_IOCSR_IPI_CLEAR, 1U << pil);
	la_set_pil(cp, pil);
	cp->cpu_m.mcpu_softint_handler(pil);
	VERIFY(!interrupts_enabled() && cp == CPU);
	la_set_pil(cp, previous);
}
