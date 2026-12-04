#ifndef _VM_DEP_H
#define	_VM_DEP_H

#include <sys/la_cpu.h>
#include <sys/types.h>

typedef struct {
	struct memseg *vc_pnum_memseg;
	struct memseg *vc_pnext_memseg;
} vm_cpu_data_t;

#define	PFN_BASE(pfn, szc)	((pfn) & ~(page_get_pagecnt(szc) - 1))
#define	PP_GROUPLEADER(pp, szc)	((pp) - ((pp)->p_pagenum & \
	    (page_get_pagecnt(szc) - 1)))
#define	PP_PAGEROOT(pp)		PP_GROUPLEADER((pp), (pp)->p_szc)

extern u_longlong_t randtick(void);

extern void la_page_count_adjust(pfn_t, spgcnt_t);
#define	PLCNT_MODIFY_MAX(pfn, count)	la_page_count_adjust((pfn), (count))
#define	PLCNT_XFER_NORELOC(pp)		((void)(pp))

#endif
