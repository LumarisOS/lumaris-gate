#include <sys/autoconf.h>
#include <sys/conf.h>
#include <sys/ddi.h>
#include <sys/ddi_impldefs.h>
#include <sys/ddi_implfuncs.h>
#include <sys/la_ddi.h>
#include <sys/la_platform.h>
#include <sys/modctl.h>
#include <sys/param.h>
#include <sys/sunddi.h>
#include <sys/sunndi.h>
#include <sys/systm.h>

extern int impl_ddi_sunbus_initchild(dev_info_t *);

static boolean_t
rootnex_is_uart(dev_info_t *child)
{
	int *reg;
	uint_t count;
	boolean_t uart;

	if (strcmp(ddi_node_name(child), "asy") != 0 ||
	    !ndi_dev_is_persistent_node(child) ||
	    ddi_prop_lookup_int_array(DDI_DEV_T_ANY, child, DDI_PROP_DONTPASS,
	    "reg", &reg, &count) != DDI_PROP_SUCCESS)
		return (B_FALSE);
	uart = count == 3 && reg[0] == 0 && reg[1] == LA_UART_BASE &&
	    reg[2] == LA_UART_SIZE;
	ddi_prop_free(reg);
	return (uart);
}

static int
rootnex_map(dev_info_t *dip, dev_info_t *child, ddi_map_req_t *req,
    off_t offset, off_t len, caddr_t *addrp)
{
	(void) dip;
	if (req->map_flags != DDI_MF_KERNEL_MAPPING ||
	    req->map_type != DDI_MT_RNUMBER || !rootnex_is_uart(child))
		return (DDI_ME_UNSUPPORTED);
	if (req->map_obj.rnumber != 0)
		return (DDI_ME_RNUMBER_RANGE);
	if (offset < 0 || offset >= LA_UART_SIZE || len < 0 ||
	    len > LA_UART_SIZE - offset)
		return (DDI_ME_REGSPEC_RANGE);
	switch (req->map_op) {
	case DDI_MO_MAP_LOCKED:
		*addrp = (caddr_t)(LA_DMW_UNCACHED | (LA_UART_BASE + offset));
		return (DDI_SUCCESS);
	case DDI_MO_UNMAP:
		*addrp = NULL;
		return (DDI_SUCCESS);
	default:
		return (DDI_ME_UNSUPPORTED);
	}
}

static int
rootnex_intr_op(dev_info_t *dip, dev_info_t *child, ddi_intr_op_t op,
    ddi_intr_handle_impl_t *handle, void *result)
{
	(void) dip;
	if (!rootnex_is_uart(child))
		return (DDI_FAILURE);
	return (la_fixed_intr_op(child, op, handle, result, LA_UART_IRQ));
}

static int
rootnex_ctl(dev_info_t *dip, dev_info_t *child, ddi_ctl_enum_t op, void *arg,
    void *result)
{
	(void) dip;

	switch (op) {
	case DDI_CTLOPS_INITCHILD:
		return (impl_ddi_sunbus_initchild(arg));
	case DDI_CTLOPS_UNINITCHILD:
		ddi_set_name_addr(arg, NULL);
		impl_rem_dev_props(arg);
		return (DDI_SUCCESS);
	case DDI_CTLOPS_REPORTDEV:
	case DDI_CTLOPS_IOMIN:
		return (DDI_SUCCESS);
	case DDI_CTLOPS_SIDDEV:
		return (ndi_dev_is_persistent_node(child) ? DDI_SUCCESS :
		    DDI_FAILURE);
	case DDI_CTLOPS_BTOP:
		*(ulong_t *)result = btop(*(ulong_t *)arg);
		return (DDI_SUCCESS);
	case DDI_CTLOPS_BTOPR:
		*(ulong_t *)result = btopr(*(ulong_t *)arg);
		return (DDI_SUCCESS);
	case DDI_CTLOPS_PTOB:
		*(ulong_t *)result = ptob(*(ulong_t *)arg);
		return (DDI_SUCCESS);
	default:
		return (DDI_FAILURE);
	}
}

static int
rootnex_attach(dev_info_t *dip, ddi_attach_cmd_t cmd)
{
	if (cmd != DDI_ATTACH)
		return (DDI_FAILURE);

	i_ddi_rootnex_init_events(dip);
	return (DDI_SUCCESS);
}

static struct bus_ops rootnex_bus_ops = {
	.busops_rev = BUSO_REV,
	.bus_map = rootnex_map,
	.bus_dma_map = ddi_no_dma_map,
	.bus_dma_allochdl = ddi_no_dma_allochdl,
	.bus_ctl = rootnex_ctl,
	.bus_prop_op = ddi_bus_prop_op,
	.bus_get_eventcookie = i_ddi_rootnex_get_eventcookie,
	.bus_add_eventcall = i_ddi_rootnex_add_eventcall,
	.bus_remove_eventcall = i_ddi_rootnex_remove_eventcall,
	.bus_post_event = i_ddi_rootnex_post_event,
	.bus_intr_op = rootnex_intr_op,
};

static struct dev_ops rootnex_ops = {
	.devo_rev = DEVO_REV,
	.devo_getinfo = ddi_no_info,
	.devo_identify = nulldev,
	.devo_probe = nulldev,
	.devo_attach = rootnex_attach,
	.devo_detach = nodev,
	.devo_reset = nodev,
	.devo_bus_ops = &rootnex_bus_ops,
	.devo_quiesce = ddi_quiesce_not_needed,
};

static struct modldrv rootnex_modldrv = {
	&mod_driverops,
	"LoongVirt root nexus",
	&rootnex_ops
};

static struct modlinkage rootnex_modlinkage = {
	MODREV_1,
	{ &rootnex_modldrv, NULL }
};

int
_init(void)
{
	return (mod_install(&rootnex_modlinkage));
}

int
_fini(void)
{
	return (mod_remove(&rootnex_modlinkage));
}

int
_info(struct modinfo *info)
{
	return (mod_info(&rootnex_modlinkage, info));
}
