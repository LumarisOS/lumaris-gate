#ifndef _SYS_MACHPARAM_H
#define	_SYS_MACHPARAM_H

#include <sys/la_boot.h>

#define	NCPU			64
#define	NCPU_LOG2		6
#define	NCPU_P2			(1 << NCPU_LOG2)

#define	MMU_PAGE_SIZES		1
#define	MMU_PAGE_LEVELS		4
#define	MMU_PAGESHIFT		LA_PAGE_SHIFT
#define	MMU_PAGESIZE		LA_PAGE_SIZE
#define	MMU_PAGEOFFSET		(MMU_PAGESIZE - 1)
#define	MMU_PAGEMASK		(~(MMU_PAGESIZE - 1UL))
#define	PAGESHIFT		MMU_PAGESHIFT
#define	PAGESIZE		MMU_PAGESIZE
#define	PAGEOFFSET		MMU_PAGEOFFSET
#define	PAGEMASK		MMU_PAGEMASK

#define	DATA_ALIGN		PAGESIZE
#define	DEFAULTSTKSZ		(4 * PAGESIZE)
#define	T0STKSZ			(2 * DEFAULTSTKSZ)
#define	LL_INTR_STKSZ		(8 * PAGESIZE)

#define	KERNELBASE		LA_KERNEL_BASE
#define	KERNEL_TEXT		(LA_KERNEL_BASE + LA_PAGE_SIZE)
#define	USERLIMIT		0x0000800000000000UL
#define	USERLIMIT32		0xfffff000UL
#define	HEAPTEXT_SIZE		(64 * 1024 * 1024)

#if !defined(_ASM) && !defined(__ASSEMBLER__)
#include <sys/types.h>

extern uintptr_t kernelbase, segmap_start, segmapsize;
#endif

#endif
