#include <sys/clock.h>
#include <sys/cpuvar.h>
#include <sys/la_cpu.h>
#include <sys/la_mp.h>
#include <sys/la_platform.h>
#include <sys/la_thread.h>
#include <sys/spl.h>
#include <sys/stack.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>

#define	LA_IPI_SOFT	28
#define	LA_IPI_POKE	29
#define	LA_IPI_XCALL	30
#define	LA_IPI_TLB	31
#define	LA_IPI_SOFT_BIT	(1U << LA_IPI_SOFT)
#define	LA_IPI_POKE_BIT	(1U << LA_IPI_POKE)
#define	LA_IPI_XCALL_BIT	(1U << LA_IPI_XCALL)
#define	LA_IPI_TLB_BIT	(1U << LA_IPI_TLB)
#define	LA_IPI_MP_MASK	(LA_IPI_POKE_BIT | LA_IPI_XCALL_BIT | LA_IPI_TLB_BIT)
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
static uint64_t la_ipi_cpus;

enum { LA_XCALL_IDLE, LA_XCALL_RESERVED, LA_XCALL_PENDING, LA_XCALL_DONE };

static void
la_ipi_send(cpu_t *cp, uint32_t vector)
{
	__asm__ volatile ("dbar 0" ::: "memory");
	la_iocsr_write32(LA_IOCSR_IPI_SEND, LA_IOCSR_SEND_WAIT | vector |
	    (cp->cpu_m.mcpu_coreid << LA_IOCSR_SEND_CPU_SHIFT));
}

uint32_t
la_softint_pending(void)
{
	return (__atomic_load_n(&CPU->cpu_m.mcpu_soft_pending, __ATOMIC_ACQUIRE));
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
	const uint32_t enabled = la_iocsr_read32(LA_IOCSR_IPI_ENABLE);

	cp->cpu_m.mcpu_pri = MAX(level, cp->cpu_base_spl);
	if (cp->cpu_m.mcpu_timer_handler != NULL &&
	    cp->cpu_m.mcpu_pri < CBE_HIGH_PIL)
		mask |= LA_ESTAT_TIMER;
	if (cp->cpu_m.mcpu_softint_handler != NULL) {
		la_iocsr_write32(la_softint_eligible(cp->cpu_m.mcpu_pri) != 0 ?
		    LA_IOCSR_IPI_SET : LA_IOCSR_IPI_CLEAR, LA_IPI_SOFT_BIT);
		mask |= LA_ESTAT_IPI;
	}
	if ((enabled & LA_IPI_MP_MASK) != 0)
		mask |= LA_ESTAT_IPI;
	if (cp->cpu_id == 0 && la_device_enabled != 0 &&
	    cp->cpu_m.mcpu_pri < LA_DEVICE_PIL)
		mask |= LA_ESTAT_HWI0;
	(void) la_csr_xchg(LA_CSR_ECFG, mask, LA_INT_MASK);
}

void
la_mp_ipi_init(void)
{
	uint64_t mode = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
	uint32_t enabled = la_iocsr_read32(LA_IOCSR_IPI_ENABLE);

	la_iocsr_write32(LA_IOCSR_IPI_CLEAR, ~0U);
	la_iocsr_write32(LA_IOCSR_IPI_ENABLE,
	    (enabled & LA_IPI_SOFT_BIT) | LA_IPI_MP_MASK);
	la_set_pil(CPU, getpil());
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
}

void
la_mp_cpu_publish(cpu_t *cp)
{
	__atomic_fetch_or(&la_ipi_cpus, 1ULL << cp->cpu_id, __ATOMIC_RELEASE);
}

void
la_mp_poke(cpu_t *cp)
{
	if (cp != NULL &&
	    (__atomic_load_n(&la_ipi_cpus, __ATOMIC_ACQUIRE) &
	    (1ULL << cp->cpu_id)) != 0)
		la_ipi_send(cp, LA_IPI_POKE);
}

void
la_mp_softint(cpu_t *cp, int pil)
{
	VERIFY(pil > 0 && pil <= LOCK_LEVEL);
	__atomic_fetch_or(&cp->cpu_m.mcpu_soft_pending, 1U << pil,
	    __ATOMIC_RELEASE);
	la_mp_poke(cp);
}

void
la_mp_tlb_poll(void)
{
	uint64_t mode, request;
	struct machcpu *mp;

	if ((la_iocsr_read32(LA_IOCSR_IPI_STATUS) & LA_IPI_TLB_BIT) == 0)
		return;
	mode = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
	mp = &CPU->cpu_m;
	la_iocsr_write32(LA_IOCSR_IPI_CLEAR, LA_IPI_TLB_BIT);
	request = __atomic_load_n(&mp->mcpu_tlb_request, __ATOMIC_ACQUIRE);
	if (request != __atomic_load_n(&mp->mcpu_tlb_ack, __ATOMIC_RELAXED)) {
		__asm__ volatile ("dbar 0; invtlb 0, $zero, $zero; ibar 0" :::
		    "memory");
		__atomic_store_n(&mp->mcpu_tlb_ack, request, __ATOMIC_RELEASE);
	}
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
}

void
la_tlb_shootdown(uint64_t asid, uintptr_t va)
{
	uint64_t mode = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
	uint64_t targets = __atomic_load_n(&la_ipi_cpus, __ATOMIC_ACQUIRE);
	uint64_t tickets[NCPU];

	__asm__ volatile ("dbar 0; invtlb 5, %0, %1; ibar 0" ::
	    "r" (asid), "r" (va) : "memory");
	if (targets != 0) {
		targets &= ~(1ULL << CPU->cpu_id);
		for (uint64_t pending = targets; pending != 0; pending &= pending - 1) {
			int id = __builtin_ctzll(pending);
			cpu_t *cp = cpu[id];

			tickets[id] = __atomic_add_fetch(&cp->cpu_m.mcpu_tlb_request,
			    1, __ATOMIC_ACQ_REL);
			la_ipi_send(cp, LA_IPI_TLB);
		}
		for (; targets != 0; targets &= targets - 1) {
			int id = __builtin_ctzll(targets);
			struct machcpu *remote = &cpu[id]->cpu_m;

			while (__atomic_load_n(&remote->mcpu_tlb_ack,
			    __ATOMIC_ACQUIRE) < tickets[id])
				la_mp_tlb_poll();
		}
	}
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
}

static void
la_mp_xcall_intr(void)
{
	struct machcpu *mp = &CPU->cpu_m;

	la_iocsr_write32(LA_IOCSR_IPI_CLEAR, LA_IPI_XCALL_BIT);
	if (__atomic_load_n(&mp->mcpu_xcall_state, __ATOMIC_ACQUIRE) ==
	    LA_XCALL_PENDING) {
		int previous = splr(CBE_HIGH_PIL);

		mp->mcpu_xcall_func(mp->mcpu_xcall_arg);
		splx(previous);
		__atomic_store_n(&mp->mcpu_xcall_state, LA_XCALL_DONE,
		    __ATOMIC_RELEASE);
	}
}

void
la_mp_xcall(cpu_t *dest, void (*func)(void *), void *arg)
{
	struct machcpu *mp = &dest->cpu_m;
	uint_t expected;
	uint64_t mode;

	kpreempt_disable();
	if (dest == CPU) {
		func(arg);
		kpreempt_enable();
		return;
	}
	VERIFY((__atomic_load_n(&la_ipi_cpus, __ATOMIC_ACQUIRE) &
	    (1ULL << dest->cpu_id)) != 0);
	mode = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
	do {
		expected = LA_XCALL_IDLE;
		la_mp_tlb_poll();
		if ((la_iocsr_read32(LA_IOCSR_IPI_STATUS) & LA_IPI_XCALL_BIT) != 0)
			la_mp_xcall_intr();
	} while (!__atomic_compare_exchange_n(&mp->mcpu_xcall_state, &expected,
	    LA_XCALL_RESERVED, B_FALSE, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED));
	mp->mcpu_xcall_func = func;
	mp->mcpu_xcall_arg = arg;
	__atomic_store_n(&mp->mcpu_xcall_state, LA_XCALL_PENDING, __ATOMIC_RELEASE);
	la_ipi_send(dest, LA_IPI_XCALL);
	while (__atomic_load_n(&mp->mcpu_xcall_state, __ATOMIC_ACQUIRE) !=
	    LA_XCALL_DONE) {
		la_mp_tlb_poll();
		if ((la_iocsr_read32(LA_IOCSR_IPI_STATUS) & LA_IPI_XCALL_BIT) != 0)
			la_mp_xcall_intr();
	}
	__atomic_store_n(&mp->mcpu_xcall_state, LA_XCALL_IDLE, __ATOMIC_RELEASE);
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
	kpreempt_enable();
}

struct la_device_route {
	uint_t irq;
	void (*handler)(int);
	boolean_t enable;
};

static void
la_device_route(void *arg)
{
	struct la_device_route *route = arg;

	la_device_set_intr(route->irq, route->handler, route->enable);
}

void
la_device_set_intr(uint_t irq, void (*handler)(int), boolean_t enable)
{
	if (CPU->cpu_id != 0) {
		struct la_device_route route = { irq, handler, enable };

		la_mp_xcall(cpu[0], la_device_route, &route);
		return;
	}
	uint64_t mode = la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
	volatile uint8_t *pic = (void *)(LA_DMW_UNCACHED | LA_PCH_PIC_BASE);
	volatile uint32_t *mask = (void *)(pic + LA_PCH_PIC_MASK);
	volatile uint32_t *edge = (void *)(pic + LA_PCH_PIC_EDGE);
	const uint_t coremap = LA_EXTIOI_COREMAP + (irq & ~3U);
	const uint_t core_shift = (irq & 3U) * NBBY;
	uint32_t bit, route;

	VERIFY(irq < 32 && CPU->cpu_m.mcpu_coreid < NBBY);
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
		    (route & ~(0xffU << core_shift)) |
		    (1U << (core_shift + CPU->cpu_m.mcpu_coreid)));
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

	la_iocsr_write32(LA_IOCSR_IPI_CLEAR, LA_IPI_SOFT_BIT);
	__atomic_store_n(&cp->cpu_m.mcpu_soft_pending, 0, __ATOMIC_RELAXED);
	la_iocsr_write32(LA_IOCSR_IPI_ENABLE, handler != NULL ?
	    enabled | LA_IPI_SOFT_BIT : enabled & ~LA_IPI_SOFT_BIT);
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
	__atomic_fetch_or(&cp->cpu_m.mcpu_soft_pending, 1U << pil,
	    __ATOMIC_RELEASE);
	la_set_pil(cp, cp->cpu_m.mcpu_pri);
	(void) la_csr_xchg(LA_CSR_CRMD, mode, LA_CRMD_IE);
}

void
la_softint_intr(void)
{
	cpu_t *cp = CPU;
	int previous = cp->cpu_m.mcpu_pri;
	uint32_t vectors = la_iocsr_read32(LA_IOCSR_IPI_STATUS);
	uint32_t pending;
	int pil;

	VERIFY(!interrupts_enabled());
	if (vectors & LA_IPI_TLB_BIT)
		la_mp_tlb_poll();
	la_iocsr_write32(LA_IOCSR_IPI_CLEAR, vectors & LA_IPI_POKE_BIT);
	if (vectors & LA_IPI_XCALL_BIT)
		la_mp_xcall_intr();
	pending = la_softint_eligible(previous);
	if (pending == 0) {
		la_set_pil(cp, previous);
		return;
	}
	pil = highbit(pending) - 1;
	VERIFY(previous < pil && cp->cpu_m.mcpu_softint_handler != NULL);
	__atomic_fetch_and(&cp->cpu_m.mcpu_soft_pending, ~(1U << pil),
	    __ATOMIC_ACQ_REL);
	la_set_pil(cp, pil);
	cp->cpu_m.mcpu_softint_handler(pil);
	VERIFY(!interrupts_enabled() && cp == CPU);
	la_set_pil(cp, previous);
}
