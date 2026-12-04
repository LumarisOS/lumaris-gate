#ifndef _SYS_DDI_ISA_H
#define	_SYS_DDI_ISA_H

#ifdef _KERNEL
#include <sys/dditypes.h>
#include <sys/ndifm.h>

typedef struct ddi_acc_impl {
	ddi_acc_hdl_t ahi_common;
	ndi_err_t *ahi_err;
} ddi_acc_impl_t;
#endif

#endif
