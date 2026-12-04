#ifndef _SYS_LA_DDI_H
#define	_SYS_LA_DDI_H

#include <sys/ddi.h>
#include <sys/sunddi.h>
#include <sys/ddi_intr.h>
#include <sys/ddi_intr_impl.h>

extern int la_fixed_intr_op(dev_info_t *, ddi_intr_op_t,
    ddi_intr_handle_impl_t *, void *, uint_t);
extern void la_dma_boot_reserve(void);
extern void la_dma_init(void);
extern int la_dma_allochdl(dev_info_t *, dev_info_t *, ddi_dma_attr_t *,
    int (*)(caddr_t), caddr_t, ddi_dma_handle_t *);
extern int la_dma_freehdl(dev_info_t *, dev_info_t *, ddi_dma_handle_t);
extern int la_dma_bindhdl(dev_info_t *, dev_info_t *, ddi_dma_handle_t,
    struct ddi_dma_req *, ddi_dma_cookie_t *, uint_t *);
extern int la_dma_unbindhdl(dev_info_t *, dev_info_t *, ddi_dma_handle_t);
extern int la_dma_sync(dev_info_t *, dev_info_t *, ddi_dma_handle_t, off_t,
    size_t, uint_t);
extern int la_dma_win(dev_info_t *, dev_info_t *, ddi_dma_handle_t, uint_t,
    off_t *, size_t *, ddi_dma_cookie_t *, uint_t *);

#endif
