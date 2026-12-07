#include <sys/avintr.h>
#include <sys/bootconf.h>
#include <sys/bootvfs.h>
#include <sys/clock.h>
#include <sys/cmn_err.h>
#include <sys/cpuvar.h>
#include <sys/ddi.h>
#include <sys/ddi_impldefs.h>
#include <sys/ddi_implfuncs.h>
#include <sys/ddi_intr_impl.h>
#include <sys/framebuffer.h>
#include <sys/kmem.h>
#include <sys/la_platform.h>
#include <sys/modctl.h>
#include <sys/obpdefs.h>
#include <sys/ontrap.h>
#include <sys/param.h>
#include <sys/promif.h>
#include <vm/page.h>
#include <sys/ramdisk.h>
#include <sys/sunddi.h>
#include <sys/sunndi.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>

typedef struct la_acc_handle {
	ddi_acc_impl_t lah_impl;
	ndi_err_t lah_error;
	on_trap_data_t lah_ontrap;
} la_acc_handle_t;

static uintptr_t la_acc_callbacks;

extern void av_set_softint_pending(int, struct av_softinfo *);
extern boolean_t av_check_softint_pending(struct av_softinfo *, boolean_t);

int
i_ddi_add_softint(ddi_softint_hdl_impl_t *handle)
{
	return (add_avsoftintr(handle, handle->ih_pri, handle->ih_cb_func,
	    ddi_get_name(handle->ih_dip), handle->ih_cb_arg1, handle->ih_cb_arg2)
	    ? DDI_SUCCESS : DDI_FAILURE);
}

void
i_ddi_remove_softint(ddi_softint_hdl_impl_t *handle)
{
	(void) rem_avsoftintr(handle, handle->ih_pri, handle->ih_cb_func);
}

int
i_ddi_trigger_softint(ddi_softint_hdl_impl_t *handle, void *arg)
{
	if (av_check_softint_pending(handle->ih_pending, B_FALSE))
		return (DDI_EPENDING);
	update_avsoftintr_args(handle, handle->ih_pri, arg);
	av_set_softint_pending(handle->ih_pri, handle->ih_pending);
	return (DDI_SUCCESS);
}

int
i_ddi_set_softint_pri(ddi_softint_hdl_impl_t *handle, uint_t old_pri)
{
	if (av_check_softint_pending(handle->ih_pending, B_TRUE))
		return (DDI_FAILURE);
	return (av_softint_movepri(handle, old_pri) ? DDI_SUCCESS : DDI_FAILURE);
}

void
i_ddi_alloc_intr_phdl(ddi_intr_handle_impl_t *handle)
{
	handle->ih_private = NULL;
}

void
i_ddi_free_intr_phdl(ddi_intr_handle_impl_t *handle)
{
	VERIFY(handle->ih_private == NULL);
}

void
i_ddi_intr_redist_all_cpus(void)
{
	VERIFY(max_ncpus == 1);
}

int
e_ddi_copyfromdev(dev_info_t *dip, off_t offset, const void *src, void *dst,
    size_t size)
{
	(void) dip;
	(void) offset;
	for (size_t index = 0; index < size; index++)
		((uint8_t *)dst)[index] = ddi_get8(NULL, (uint8_t *)src + index);
	return (0);
}

int
e_ddi_copytodev(dev_info_t *dip, off_t offset, const void *src, void *dst,
    size_t size)
{
	(void) dip;
	(void) offset;
	for (size_t index = 0; index < size; index++)
		ddi_put8(NULL, (uint8_t *)dst + index, ((const uint8_t *)src)[index]);
	return (0);
}

ddi_acc_hdl_t *
impl_acc_hdl_get(ddi_acc_handle_t handle)
{
	return (&((la_acc_handle_t *)handle)->lah_impl.ahi_common);
}

ddi_acc_handle_t
impl_acc_hdl_alloc(int (*waitfp)(caddr_t), caddr_t arg)
{
	const boolean_t sleep = waitfp == (int (*)(caddr_t))KM_SLEEP;
	la_acc_handle_t *handle = kmem_zalloc(sizeof (*handle),
	    sleep ? KM_SLEEP : KM_NOSLEEP);

	if (handle == NULL) {
		if (!sleep && waitfp != (int (*)(caddr_t))KM_NOSLEEP)
			ddi_set_callback(waitfp, arg, &la_acc_callbacks);
		return (NULL);
	}
	handle->lah_impl.ahi_common.ah_platform_private = &handle->lah_impl;
	handle->lah_impl.ahi_err = &handle->lah_error;
	handle->lah_error.err_ontrap = &handle->lah_ontrap;
	return ((ddi_acc_handle_t)handle);
}

void
impl_acc_hdl_free(ddi_acc_handle_t handle)
{
	if (handle == NULL)
		return;
	kmem_free(handle, sizeof (la_acc_handle_t));
	if (la_acc_callbacks != 0)
		ddi_run_callback(&la_acc_callbacks);
}

#define LA_DDI_ACCESS(width) \
uint##width##_t \
ddi_get##width(ddi_acc_handle_t handle, uint##width##_t *addr) \
{ \
	uint##width##_t value; \
	(void) handle; \
	__asm__ volatile ("dbar 0" ::: "memory"); \
	value = *(volatile uint##width##_t *)addr; \
	__asm__ volatile ("dbar 0" ::: "memory"); \
	return (value); \
} \
void \
ddi_put##width(ddi_acc_handle_t handle, uint##width##_t *addr, \
    uint##width##_t value) \
{ \
	(void) handle; \
	__asm__ volatile ("dbar 0" ::: "memory"); \
	*(volatile uint##width##_t *)addr = value; \
	__asm__ volatile ("dbar 0" ::: "memory"); \
}

LA_DDI_ACCESS(8)
LA_DDI_ACCESS(16)
LA_DDI_ACCESS(32)
LA_DDI_ACCESS(64)
#undef LA_DDI_ACCESS

int
peekpoke_mem(ddi_ctl_enum_t cmd, peekpoke_ctlops_t *args)
{
	on_trap_data_t trap;
	const size_t size = args->size;
	const boolean_t peek = cmd == DDI_CTLOPS_PEEK;
	void *device = (void *)args->dev_addr;
	void *host = (void *)args->host_addr;

	if (!peek && cmd != DDI_CTLOPS_POKE)
		return (DDI_FAILURE);
	if (size != sizeof (uint8_t) && size != sizeof (uint16_t) &&
	    size != sizeof (uint32_t) && size != sizeof (uint64_t))
		return (DDI_FAILURE);
	if (((args->dev_addr | args->host_addr) & (size - 1)) != 0)
		return (DDI_FAILURE);
	if (on_trap(&trap, OT_DATA_ACCESS) != 0) {
		no_trap();
		return (DDI_FAILURE);
	}

	switch (size) {
	case sizeof (uint8_t):
		if (peek)
			*(uint8_t *)host = ddi_get8(NULL, device);
		else
			ddi_put8(NULL, device, *(const uint8_t *)host);
		break;
	case sizeof (uint16_t):
		if (peek)
			*(uint16_t *)host = ddi_get16(NULL, device);
		else
			ddi_put16(NULL, device, *(const uint16_t *)host);
		break;
	case sizeof (uint32_t):
		if (peek)
			*(uint32_t *)host = ddi_get32(NULL, device);
		else
			ddi_put32(NULL, device, *(const uint32_t *)host);
		break;
	case sizeof (uint64_t):
		if (peek)
			*(uint64_t *)host = ddi_get64(NULL, device);
		else
			ddi_put64(NULL, device, *(const uint64_t *)host);
		break;
	}

	no_trap();
	return (DDI_SUCCESS);
}

int
i_ddi_map_fault(dev_info_t *dip, dev_info_t *rdip, struct hat *hat,
    struct seg *seg, caddr_t addr, struct devpage *dp, pfn_t pfn, uint_t prot,
    uint_t lock)
{
	dev_info_t *parent;
	struct bus_ops *ops;

	if (dip == NULL || (parent =
	    (dev_info_t *)DEVI(dip)->devi_bus_map_fault) == NULL)
		return (DDI_FAILURE);
	ops = DEVI(parent)->devi_ops->devo_bus_ops;
	if (ops == NULL || ops->bus_map_fault == NULL)
		return (DDI_FAILURE);
	return (ops->bus_map_fault(parent, rdip, hat, seg, addr, dp, pfn, prot,
	    lock));
}

int
i_ddi_intr_ops(dev_info_t *dip, dev_info_t *rdip, ddi_intr_op_t op,
    ddi_intr_handle_impl_t *handle, void *result)
{
	dev_info_t *parent = ddi_get_parent(dip);

	if (parent == NULL || !NEXUS_HAS_INTR_OP(parent))
		return (DDI_FAILURE);
	return (DEVI(parent)->devi_ops->devo_bus_ops->bus_intr_op(parent,
	    rdip, op, handle, result));
}

pnode_t
prom_childnode(pnode_t node)
{
	(void) node;
	return (OBP_NONODE);
}

pnode_t
prom_nextnode(pnode_t node)
{
	(void) node;
	return (OBP_NONODE);
}

int
prom_getproplen(pnode_t node, const char *name)
{
	(void) node;
	(void) name;
	return (-1);
}

int
prom_getprop(pnode_t node, const char *name, caddr_t value)
{
	(void) value;
	return (prom_getproplen(node, name));
}

pnode_t
prom_finddevice(const char *path)
{
	(void) path;
	return (OBP_BADNODE);
}

pnode_t
prom_alias_node(void)
{
	return (OBP_BADNODE);
}

char *
prom_decode_composite_string(void *buf, size_t len, char *previous)
{
	char *entry = buf;

	if (entry == NULL || len == 0 || len == (size_t)-1)
		return (NULL);
	if (previous != NULL) {
		uintptr_t offset = (uintptr_t)previous - (uintptr_t)buf;
		char *terminator;

		if (offset >= len ||
		    (terminator = memchr(previous, '\0', len - offset)) == NULL)
			return (NULL);
		entry = terminator + 1;
		len -= entry - (char *)buf;
	}
	return (memchr(entry, '\0', len) != NULL ? entry : NULL);
}

int
check_status(int id, char *name, dev_info_t *parent)
{
	(void) id;
	(void) name;
	(void) parent;
	return (DDI_FAILURE);
}

int
impl_ddi_prop_int_from_prom(uchar_t *bytes, int len)
{
	uint_t value = 0;

	ASSERT(len > 0 && len <= sizeof (value));
	while (len-- > 0)
		value = (value << NBBY) | *bytes++;
	return ((int)value);
}

void
impl_fix_props(dev_info_t *dip, dev_info_t *child, char *name, int len,
    caddr_t value)
{
	(void) dip;
	(void) child;
	(void) name;
	(void) len;
	(void) value;
}

uint_t
impl_assign_instance(dev_info_t *dip)
{
	(void) dip;
	return ((uint_t)-1);
}

int
impl_keep_instance(dev_info_t *dip)
{
	(void) dip;
	return (DDI_FAILURE);
}

int
impl_free_instance(dev_info_t *dip)
{
	(void) dip;
	return (DDI_FAILURE);
}

dev_t
getrootdev(void)
{
	if (rootfs.bo_name[0] == '\0')
		return (NODEV);
	return (ddi_pathname_to_dev_t(rootfs.bo_name));
}

void
prom_pathname(char *path)
{
	(void) path;
}

void
plat_ioaliases_init(void)
{
}

void
ka_init(void)
{
}

int
impl_ddi_sunbus_initchild(dev_info_t *child)
{
	int *reg;
	uint_t count;
	char address[sizeof (uint32_t) * 2 + 1];

	if (ddi_prop_lookup_int_array(DDI_DEV_T_ANY, child, DDI_PROP_DONTPASS,
	    "reg", &reg, &count) != DDI_PROP_SUCCESS) {
		ddi_set_name_addr(child, "");
		return (DDI_SUCCESS);
	}
	if (count != 3 || reg[0] != 0 || reg[2] <= 0) {
		ddi_prop_free(reg);
		return (DDI_FAILURE);
	}
	(void) snprintf(address, sizeof (address), "%x", (uint_t)reg[1]);
	ddi_prop_free(reg);
	ddi_set_name_addr(child, address);
	return (DDI_SUCCESS);
}

static void
publish_bootenv(dev_info_t *root, boolean_t zfs_root)
{
	static char *const properties[] = {
		"zfs-bootfs", "zfs-bootpool", "zfs-bootvdev", "zfs-rootdisk-path",
		"diskdevid", "console"
	};
	static const char whitespace[] = " \t\r";
	const size_t capacity = 16 * 1024;
	char *contents, *cursor, *line;
	ssize_t size;
	int fd;

	if (bfs_ops == NULL ||
	    (fd = BRD_OPEN(bfs_ops, "/boot/solaris/bootenv.rc", 0)) < 0)
		return;
	contents = kmem_alloc(capacity, KM_SLEEP);
	size = BRD_READ(bfs_ops, fd, contents, capacity);
	(void) BRD_CLOSE(bfs_ops, fd);
	if (size < 0 || (size_t)size == capacity)
		panic("cannot read boot properties from bootenv.rc");
	contents[size] = '\0';
	cursor = contents;
	while ((line = strsep(&cursor, "\n")) != NULL) {
		char *command, *name, *value, *end;

		line += strspn(line, whitespace);
		command = strsep(&line, whitespace);
		if (strcmp(command, "setprop") != 0 || line == NULL)
			continue;
		line += strspn(line, whitespace);
		name = strsep(&line, whitespace);
		for (size_t index = 0; index < ARRAY_SIZE(properties); index++) {
			if (strcmp(name, properties[index]) != 0)
				continue;
			if (!zfs_root && strcmp(name, "console") != 0)
				break;
			if (line == NULL)
				panic("missing boot property value: %s", name);
			value = line + strspn(line, whitespace);
			if (*value == '\'' || *value == '"') {
				end = strchr(value + 1, *value);
				if (end == NULL)
					panic("unterminated boot property value: %s", name);
				value++;
			} else {
				end = strpbrk(value, whitespace);
			}
			if (end != NULL)
				*end = '\0';
			if (*value == '\0' || strlen(value) >= MAXPATHLEN ||
			    ndi_prop_update_string(DDI_DEV_T_NONE, root, name,
			    value) != DDI_PROP_SUCCESS)
				panic("invalid boot property: %s", name);
			break;
		}
	}
	kmem_free(contents, capacity);
}

void
impl_setup_ddi(void)
{
	static char *const properties[] = {
		"mfg-name", "impl-arch-name", "boot-file", "bootargs", "module-path"
	};
	dev_info_t *root = ddi_root_node();
	dev_info_t *uart;
	dev_info_t *archive;
	int uart_reg[] = { 0, LA_UART_BASE, LA_UART_SIZE };
	rd_existing_t range;
	char buf[MAXPATHLEN];

	for (size_t index = 0; index < ARRAY_SIZE(properties); index++) {
		char *name = properties[index];
		int size = BOP_GETPROPLEN(bootops, name);


		if (size <= 0 || (size_t)size > sizeof (buf) ||
		    BOP_GETPROP(bootops, name, buf) != 0 || buf[size - 1] != '\0')
			panic("invalid boot property: %s", name);
		if (ndi_prop_update_string(DDI_DEV_T_NONE, root, name, buf) !=
		    DDI_PROP_SUCCESS)
			panic("cannot publish boot property: %s", name);
	}
	publish_bootenv(root, strcmp(rootfs.bo_fstype, "zfs") == 0);

	if (ddi_name_to_major("asy") != (major_t)-1) {
		ndi_devi_alloc_sleep(root, "asy", DEVI_SID_NODEID, &uart);
		if (ndi_prop_update_int_array(DDI_DEV_T_NONE, uart, "reg",
		    uart_reg, ARRAY_SIZE(uart_reg)) != DDI_PROP_SUCCESS ||
		    ndi_prop_update_string(DDI_DEV_T_NONE, uart, "bus-type",
		    "mmio") != DDI_PROP_SUCCESS ||
		    ndi_prop_create_boolean(DDI_DEV_T_NONE, uart, "ignore-cd") !=
		    DDI_PROP_SUCCESS || ndi_devi_bind_driver(uart, 0) != NDI_SUCCESS)
			panic("cannot bind the loongvirt UART");
	}
	if (ddi_name_to_major("laecam") != (major_t)-1) {
		dev_info_t *pci;
		int reg[] = { 0, LA_PCIE_ECAM_BASE, LA_PCIE_ROOT_BUS_SIZE };

		ndi_devi_alloc_sleep(root, "pci", DEVI_SID_NODEID, &pci);
		if (ndi_prop_update_int_array(DDI_DEV_T_NONE, pci, "reg", reg,
		    ARRAY_SIZE(reg)) != DDI_PROP_SUCCESS ||
		    ndi_prop_update_string(DDI_DEV_T_NONE, pci, "compatible",
		    "laecam") != DDI_PROP_SUCCESS ||
		    ndi_devi_bind_driver(pci, 0) != NDI_SUCCESS)
			panic("cannot bind the loongvirt PCI host bridge");
	}
	if (fb_info.paddr != 0 && ddi_name_to_major("efifb") != (major_t)-1) {
		dev_info_t *display;

		ndi_devi_alloc_sleep(root, "efifb", DEVI_SID_NODEID, &display);
		if (ndi_prop_update_string(DDI_DEV_T_NONE, display, OBP_DEVICETYPE,
		    "display") != DDI_PROP_SUCCESS ||
		    ndi_devi_bind_driver(display, 0) != NDI_SUCCESS)
			(void) ndi_devi_free(display);
	}

	if (!la_boot_archive_range(&range.phys, &range.size))
		return;

	ndi_devi_alloc_sleep(root, "ramdisk", DEVI_SID_NODEID, &archive);
	if (ndi_prop_update_byte_array(DDI_DEV_T_NONE, archive,
	    RD_EXISTING_PROP_NAME, (uchar_t *)&range, sizeof (range)) !=
	    DDI_PROP_SUCCESS || ndi_devi_bind_driver(archive, 0) != NDI_SUCCESS) {
		(void) ndi_devi_free(archive);
		panic("cannot bind the EFI boot archive ramdisk");
	}

	if (bfs_ops != NULL && strcmp(bfs_ops->fsw_name, "boot_hsfs") == 0 &&
	    (rootfs.bo_flags & BO_VALID) == 0 && rootfs.bo_fstype[0] == '\0') {
		if (ndi_prop_update_string(DDI_DEV_T_NONE, root, "fstype", "hsfs") !=
		    DDI_PROP_SUCCESS || ndi_prop_update_string(DDI_DEV_T_NONE, root,
		    "bootpath", "/ramdisk:a") != DDI_PROP_SUCCESS)
			panic("cannot publish the EFI boot archive root path");
		setbootpath("/ramdisk:a");
	} else if (rootfs.bo_name[0] != '\0' &&
	    ndi_prop_update_string(DDI_DEV_T_NONE, root, "bootpath",
	    rootfs.bo_name) != DDI_PROP_SUCCESS) {
		panic("cannot publish the configured root path");
	}
}
