#ifndef _SYS_LA_CPU_H
#define	_SYS_LA_CPU_H

#define	LA_CSR_CRMD	0x0
#define	LA_CSR_PRMD	0x1
#define	LA_CSR_EUEN	0x2
#define	LA_CSR_ECFG	0x4
#define	LA_CSR_ESTAT	0x5
#define	LA_CSR_ERA	0x6
#define	LA_CSR_BADV	0x7
#define	LA_CSR_EENTRY	0xc
#define	LA_CSR_TLBIDX	0x10
#define	LA_CSR_TLBEHI	0x11
#define	LA_CSR_TLBELO0	0x12
#define	LA_CSR_TLBELO1	0x13
#define	LA_CSR_ASID	0x18
#define	LA_CSR_PGDL	0x19
#define	LA_CSR_PGDH	0x1a
#define	LA_CSR_PGD	0x1b
#define	LA_CSR_PWCL	0x1c
#define	LA_CSR_PWCH	0x1d
#define	LA_CSR_STLBPS	0x1e
#define	LA_CSR_CPUID	0x20
#define	LA_CSR_PRCFG1	0x21
#define	LA_CSR_SAVE0	0x30
#define	LA_CSR_SAVE1	0x31
#define	LA_CSR_SAVE2	0x32
#define	LA_CSR_SAVE3	0x33
#define	LA_CSR_TCFG	0x41
#define	LA_CSR_TICLR	0x44
#define	LA_CSR_TLBRENT	0x88
#define	LA_CSR_TLBRBADV	0x89
#define	LA_CSR_TLBRSAVE	0x8b
#define	LA_CSR_TLBRELO0	0x8c
#define	LA_CSR_TLBRELO1	0x8d
#define	LA_CSR_TLBREHI	0x8e
#define	LA_CSR_DMW0	0x180
#define	LA_CSR_DMW1	0x181
#define	LA_CSR_DMW2	0x182
#define	LA_CSR_DMW3	0x183

#define	LA_CRMD_IE	(1 << 2)
#define	LA_EUEN_FPE	1
#define	LA_PRMD_PPLV_MASK	3
#define	LA_PRMD_USER	3
#define	LA_PRMD_PIE	(1 << 2)
#define	LA_CRMD_DA	(1 << 3)
#define	LA_CRMD_PG	(1 << 4)
#define	LA_CRMD_DATF_CC	(1 << 5)
#define	LA_CRMD_DATM_CC	(1 << 7)
#define	LA_CPUID_MASK	0x3ff
#define	LA_ESTAT_HWI0	(1 << 2)
#define	LA_ESTAT_TIMER	(1 << 11)
#define	LA_ESTAT_IPI	(1 << 12)
#define	LA_IOCSR_IPI_STATUS	0x1000
#define	LA_IOCSR_IPI_ENABLE	0x1004
#define	LA_IOCSR_IPI_SET	0x1008
#define	LA_IOCSR_IPI_CLEAR	0x100c
#define	LA_IOCSR_IPI_SEND	0x1040
#define	LA_IOCSR_MAIL_SEND	0x1048
#define	LA_IOCSR_SEND_CPU_SHIFT	16
#define	LA_IOCSR_SEND_WAIT	(1U << 31)
#define	LA_IOCSR_MAIL_UPPER	(1 << 2)
#define	LA_IOCSR_MAIL_DATA_SHIFT	32
#define	LA_PRCFG1_TIMER_BITS(value)	((((value) >> 4) & 0xff) + 1)
#define	LA_TCFG_ENABLE	1
#define	LA_TCFG_ALIGN	4UL
#define	LA_CPUCFG1_NX	(1 << 22)
#define	LA_CPUCFG2_FP	(1 << 0)
#define	LA_CPUCFG2_FP_DP	(1 << 2)
#define	LA_TLBIDX_NE	(1UL << 31)
#define	LA_DMW_PLV0	1
#define	LA_DMW_MAT_CC	(1 << 4)

#ifndef __ASSEMBLER__
#include <sys/stdint.h>

#define	la_csr_read(reg)						\
	__extension__ ({						\
		uint64_t value;					\
		__asm__ volatile ("csrrd %0, %1" : "=r" (value) : "i" (reg)); \
		value;							\
	})

#define	la_csr_write(reg, value)					\
	do {								\
		uint64_t data = (value);				\
		__asm__ volatile ("csrwr %0, %1" : "+r" (data) :	\
		    "i" (reg) : "memory");				\
	} while (0)

#define	la_csr_xchg(reg, value, mask)				\
	__extension__ ({						\
		uint64_t data = (value), bits = (mask);			\
		__asm__ volatile ("csrxchg %0, %1, %2" : "+&r" (data) : \
		    "r" (bits), "i" (reg) : "memory");			\
		data;							\
	})

static inline uint32_t
la_cpucfg(uint32_t reg)
{
	uint32_t value;

	__asm__ volatile ("cpucfg %0, %1" : "=r" (value) : "r" (reg));
	return (value);
}

static inline int
la_fpu_available(void)
{
	const uint32_t features = LA_CPUCFG2_FP | LA_CPUCFG2_FP_DP;

	return ((la_cpucfg(2) & features) == features);
}

static inline uint64_t
la_rdtime(void)
{
	uint64_t ticks;

	__asm__ volatile ("rdtime.d %0, $zero" : "=r" (ticks));
	return (ticks);
}

static inline uint32_t
la_iocsr_read32(uint32_t reg)
{
	uint32_t value;

	__asm__ volatile ("iocsrrd.w %0, %1" : "=r" (value) : "r" (reg) :
	    "memory");
	return (value);
}

static inline void
la_iocsr_write32(uint32_t reg, uint32_t value)
{
	__asm__ volatile ("iocsrwr.w %0, %1" :: "r" (value), "r" (reg) :
	    "memory");
}

static inline void
la_iocsr_write64(uint32_t reg, uint64_t value)
{
	__asm__ volatile ("iocsrwr.d %0, %1" :: "r" (value), "r" (reg) :
	    "memory");
}
#endif

#endif
