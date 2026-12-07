#include <sys/autoconf.h>
#include <sys/ddi.h>
#include <sys/la_ddi.h>
#include <sys/la_platform.h>
#include <sys/modctl.h>
#include <sys/pci.h>
#include <sys/sunddi.h>
#include <sys/sunndi.h>
#include <sys/systm.h>

#define LA_ECAM_FUNCTION_SIZE 4096
#define LA_PCI_MAX_BARS 6
#define LA_PCI_REG_CELLS (sizeof (pci_regspec_t) / sizeof (int))

static caddr_t
laecam_cfg(uint_t bdf)
{
	return ((caddr_t)(LA_DMW_UNCACHED | (LA_PCIE_ECAM_BASE +
	    (bdf >> PCI_REG_FUNC_SHIFT) * LA_ECAM_FUNCTION_SIZE)));
}

static boolean_t
laecam_reg(dev_info_t *child, uint_t number, pci_regspec_t *reg)
{
	int *cells;
	uint_t count;
	boolean_t valid;

	if (ddi_prop_lookup_int_array(DDI_DEV_T_ANY, child, DDI_PROP_DONTPASS,
	    "reg", &cells, &count) != DDI_PROP_SUCCESS)
		return (B_FALSE);
	valid = count % LA_PCI_REG_CELLS == 0 &&
	    number < count / LA_PCI_REG_CELLS;
	if (valid)
		bcopy(cells + number * LA_PCI_REG_CELLS, reg, sizeof (*reg));
	ddi_prop_free(cells);
	return (valid);
}

static int
laecam_map(dev_info_t *dip, dev_info_t *child, ddi_map_req_t *req,
    off_t offset, off_t len, caddr_t *addrp)
{
	pci_regspec_t reg;
	uint32_t space;
	uint64_t base, size;

	(void) dip;
	if (req->map_flags != DDI_MF_KERNEL_MAPPING ||
	    req->map_type != DDI_MT_RNUMBER ||
	    !laecam_reg(child, req->map_obj.rnumber, &reg))
		return (DDI_ME_UNSUPPORTED);
	space = reg.pci_phys_hi & PCI_ADDR_MASK;
	if (space == PCI_ADDR_CONFIG && PCI_REG_BUS_G(reg.pci_phys_hi) == 0) {
		base = (uintptr_t)laecam_cfg(PCI_REG_BDFR_G(reg.pci_phys_hi));
		size = LA_ECAM_FUNCTION_SIZE;
	} else if (space == PCI_ADDR_MEM32 || space == PCI_ADDR_MEM64) {
		base = (uint64_t)reg.pci_phys_mid << 32 | reg.pci_phys_low;
		size = (uint64_t)reg.pci_size_hi << 32 | reg.pci_size_low;
		if (base < LA_PCIE_MMIO_BASE || size > LA_PCIE_MMIO_SIZE ||
		    base - LA_PCIE_MMIO_BASE > LA_PCIE_MMIO_SIZE - size)
			return (DDI_ME_REGSPEC_RANGE);
		base |= LA_DMW_UNCACHED;
	} else {
		return (DDI_ME_UNSUPPORTED);
	}
	if (offset < 0 || (uint64_t)offset >= size || len < 0 ||
	    (uint64_t)len > size - offset)
		return (DDI_ME_REGSPEC_RANGE);

	switch (req->map_op) {
	case DDI_MO_MAP_LOCKED:
		*addrp = (caddr_t)(base + offset);
		return (DDI_SUCCESS);
	case DDI_MO_UNMAP:
		*addrp = NULL;
		return (DDI_SUCCESS);
	default:
		return (DDI_ME_UNSUPPORTED);
	}
}

static int
laecam_intr_op(dev_info_t *dip, dev_info_t *child, ddi_intr_op_t op,
    ddi_intr_handle_impl_t *handle, void *result)
{
	pci_regspec_t reg;
	uint_t bdf, pin, vector;
	caddr_t cfg;

	(void) dip;
	if (!laecam_reg(child, 0, &reg))
		return (DDI_FAILURE);
	bdf = PCI_REG_BDFR_G(reg.pci_phys_hi);
	cfg = laecam_cfg(bdf);
	pin = ddi_get8(NULL, (uint8_t *)cfg + PCI_CONF_IPIN);
	if (pin == 0 || pin > LA_PCIE_IRQ_COUNT) {
		if (op != DDI_INTROP_SUPPORTED_TYPES)
			return (DDI_FAILURE);
		*(int *)result = 0;
		return (DDI_SUCCESS);
	}
	vector = LA_PCIE_IRQ_BASE +
	    (PCI_REG_DEV_G(bdf) + pin - 1) % LA_PCIE_IRQ_COUNT;
	return (la_fixed_intr_op(child, op, handle, result, vector));
}

static int
laecam_ctl(dev_info_t *dip, dev_info_t *child, ddi_ctl_enum_t op,
    void *arg, void *result)
{
	pci_regspec_t reg;
	char address[sizeof ("1f,7")];
	uint_t function;
	uint16_t *command;

	switch (op) {
	case DDI_CTLOPS_INITCHILD:
		child = arg;
		if (!laecam_reg(child, 0, &reg))
			return (DDI_FAILURE);
		function = PCI_REG_FUNC_G(reg.pci_phys_hi);
		if (function == 0)
			(void) snprintf(address, sizeof (address), "%x",
			    PCI_REG_DEV_G(reg.pci_phys_hi));
		else
			(void) snprintf(address, sizeof (address), "%x,%x",
			    PCI_REG_DEV_G(reg.pci_phys_hi), function);
		ddi_set_name_addr(child, address);
		command = (uint16_t *)(laecam_cfg(PCI_REG_BDFR_G(reg.pci_phys_hi)) +
		    PCI_CONF_COMM);
		ddi_put16(NULL, command, ddi_get16(NULL, command) |
		    PCI_COMM_MAE | PCI_COMM_ME);
		return (DDI_SUCCESS);
	case DDI_CTLOPS_UNINITCHILD:
		ddi_set_name_addr(arg, NULL);
		impl_rem_dev_props(arg);
		return (DDI_SUCCESS);
	case DDI_CTLOPS_REGSIZE: {
		uint64_t size;

		if (child == NULL || !laecam_reg(child, *(int *)arg, &reg))
			return (DDI_FAILURE);
		size = (uint64_t)reg.pci_size_hi << 32 | reg.pci_size_low;
		if (size > OFF_MAX)
			return (DDI_FAILURE);
		*(off_t *)result = (off_t)size;
		return (DDI_SUCCESS);
	}
	default:
		return (ddi_ctlops(dip, child, op, arg, result));
	}
}

static uint_t
laecam_bars(caddr_t cfg, uint_t bdf, pci_regspec_t *reg)
{
	uint16_t *command = (uint16_t *)(cfg + PCI_CONF_COMM);
	uint16_t old = ddi_get16(NULL, command);
	uint_t count = 0;

	ddi_put16(NULL, command, old & ~(PCI_COMM_MAE | PCI_COMM_IO | PCI_COMM_ME));
	for (uint_t bar = 0; bar < LA_PCI_MAX_BARS; bar++) {
		uint_t offset = PCI_CONF_BASE0 + bar * sizeof (uint32_t);
		uint32_t *low = (uint32_t *)(cfg + offset);
		uint32_t flags = ddi_get32(NULL, low);
		uint32_t space, mask_low, mask_high = UINT32_MAX;
		uint64_t base, size;
		boolean_t wide;

		if ((flags & PCI_BASE_SPACE_M) != PCI_BASE_SPACE_MEM)
			continue;
		wide = (flags & PCI_BASE_TYPE_M) == PCI_BASE_TYPE_ALL;
		if (wide && ++bar == LA_PCI_MAX_BARS)
			break;
		if (!wide && (flags & PCI_BASE_TYPE_M) != PCI_BASE_TYPE_MEM)
			continue;
		base = flags & PCI_BASE_M_ADDR_M;
		if (wide)
			base |= (uint64_t)ddi_get32(NULL, low + 1) << 32;
		if (base < LA_PCIE_MMIO_BASE ||
		    base - LA_PCIE_MMIO_BASE >= LA_PCIE_MMIO_SIZE)
			continue;
		ddi_put32(NULL, low, UINT32_MAX);
		if (wide)
			ddi_put32(NULL, low + 1, UINT32_MAX);
		mask_low = ddi_get32(NULL, low) & PCI_BASE_M_ADDR_M;
		if (wide) {
			mask_high = ddi_get32(NULL, low + 1);
			ddi_put32(NULL, low + 1, base >> 32);
		}
		ddi_put32(NULL, low, flags);
		size = -((uint64_t)mask_high << 32 | mask_low);
		if (size == 0 || (size & (size - 1)) != 0 ||
		    (base & (size - 1)) != 0 ||
		    size > LA_PCIE_MMIO_SIZE - (base - LA_PCIE_MMIO_BASE))
			continue;
		space = wide ? PCI_ADDR_MEM64 : PCI_ADDR_MEM32;
		if ((flags & PCI_BASE_PREF_M) != 0)
			space |= PCI_PREFETCH_B;
		reg[count++] = (pci_regspec_t){
			.pci_phys_hi = PCI_RELOCAT_B | space | bdf | offset,
			.pci_phys_low = base,
			.pci_size_low = size
		};
	}
	ddi_put16(NULL, command, old);
	return (count);
}

static int
laecam_attach(dev_info_t *dip, ddi_attach_cmd_t cmd)
{
	if (cmd != DDI_ATTACH)
		return (DDI_FAILURE);
	for (uint_t device = 0; device < 32; device++) {
		uint_t functions = 1;

		for (uint_t function = 0; function < functions; function++) {
			uint_t bdf = PCI_REG_MAKE_BDFR(0, device, function, 0);
			caddr_t cfg = laecam_cfg(bdf);
			uint32_t id = ddi_get32(NULL, (uint32_t *)cfg);
			uint8_t header;
			pci_regspec_t regs[1 + LA_PCI_MAX_BARS] = { 0 };
			uint_t bars;
			dev_info_t *child;
			char name[sizeof ("pciffff,ffff")];

			if ((id & 0xffff) == 0xffff)
				continue;
			header = ddi_get8(NULL, (uint8_t *)cfg + PCI_CONF_HEADER);
			if (function == 0 && (header & PCI_HEADER_MULTI) != 0)
				functions = 8;
			if ((header & ~PCI_HEADER_MULTI) != PCI_HEADER_ZERO)
				continue;
			regs[0].pci_phys_hi = bdf;
			regs[0].pci_size_low = LA_ECAM_FUNCTION_SIZE;
			bars = laecam_bars(cfg, bdf, regs + 1);
			(void) snprintf(name, sizeof (name), "pci%x,%x",
			    id & 0xffff, id >> 16);
			ndi_devi_alloc_sleep(dip, name, DEVI_SID_NODEID, &child);
			if (ndi_prop_update_int_array(DDI_DEV_T_NONE, child, "reg",
			    (int *)regs, (bars + 1) * LA_PCI_REG_CELLS) !=
			    DDI_PROP_SUCCESS) {
				(void) ndi_devi_free(child);
				continue;
			}
			cmn_err(CE_CONT, "loongvirt PCI %x,%x %s: %u MMIO BARs\n",
			    device, function, name, bars);
			(void) ndi_devi_bind_driver(child, 0);
		}
	}
	return (DDI_SUCCESS);
}

static struct bus_ops laecam_bus_ops = {
	.busops_rev = BUSO_REV,
	.bus_map = laecam_map,
	.bus_dma_map = ddi_no_dma_map,
	.bus_dma_allochdl = la_dma_allochdl,
	.bus_dma_freehdl = la_dma_freehdl,
	.bus_dma_bindhdl = la_dma_bindhdl,
	.bus_dma_unbindhdl = la_dma_unbindhdl,
	.bus_dma_flush = la_dma_sync,
	.bus_dma_win = la_dma_win,
	.bus_ctl = laecam_ctl,
	.bus_prop_op = ddi_bus_prop_op,
	.bus_intr_op = laecam_intr_op,
};

static struct dev_ops laecam_ops = {
	.devo_rev = DEVO_REV,
	.devo_getinfo = ddi_no_info,
	.devo_identify = nulldev,
	.devo_probe = nulldev,
	.devo_attach = laecam_attach,
	.devo_detach = nodev,
	.devo_reset = nodev,
	.devo_bus_ops = &laecam_bus_ops,
	.devo_quiesce = ddi_quiesce_not_needed,
};

static struct modldrv laecam_drv = {
	&mod_driverops, "LoongVirt PCI Express nexus", &laecam_ops
};

static struct modlinkage laecam_linkage = {
	MODREV_1, { &laecam_drv, NULL }
};

int
_init(void)
{
	return (mod_install(&laecam_linkage));
}

int
_fini(void)
{
	return (mod_remove(&laecam_linkage));
}

int
_info(struct modinfo *info)
{
	return (mod_info(&laecam_linkage, info));
}
