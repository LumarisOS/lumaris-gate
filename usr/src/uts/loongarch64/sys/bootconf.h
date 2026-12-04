#ifndef _SYS_BOOTCONF_H
#define	_SYS_BOOTCONF_H

#include <sys/types.h>
#include <sys/varargs.h>

#define	BO_NO_ALIGN	0x00002000

typedef struct bootops {
	uint_t bsys_version;
	uintptr_t bsys_ptbl;
	caddr_t (*bsys_alloc)(struct bootops *, caddr_t, size_t, int);
	int (*bsys_getproplen)(struct bootops *, const char *);
	int (*bsys_getprop)(struct bootops *, const char *, void *);
} bootops_t;

#define	BOP_ALLOC(bop, addr, size, align)	\
	((bop)->bsys_alloc((bop), (addr), (size), (align)))
#define	BOP_GETPROPLEN(bop, name)	((bop)->bsys_getproplen((bop), (name)))
#define	BOP_GETPROP(bop, name, buf)	((bop)->bsys_getprop((bop), (name), (buf)))

#if defined(_KERNEL) && !defined(_BOOT)
#define	BO_MAXFSNAME	16
#define	BO_MAXOBJNAME	256
#define	BO_VALID	0x01
#define	BO_BUSY		0x02

struct bootobj {
	char bo_fstype[BO_MAXFSNAME];
	char bo_name[BO_MAXOBJNAME];
	int bo_flags;
	int bo_size;
	struct vnode *bo_vp;
	char bo_devname[BO_MAXOBJNAME];
	char bo_ifname[BO_MAXOBJNAME];
	int bo_ppa;
};

extern struct bootobj rootfs;
extern struct bootobj swapfile;
extern int modrootloaded;
extern int netboot;
extern int loadrootmodules(void);
extern dev_t getrootdev(void);
extern struct bootops *bootops;
extern char *default_path;
extern char kern_bootargs[];
extern char kern_bootfile[];
extern void bop_printf(void *, const char *, ...) __KPRINTFLIKE(2);
extern void vbop_printf(void *, const char *, va_list) __KVPRINTFLIKE(2);
extern void bop_panic(const char *, ...) __KPRINTFLIKE(1);
extern void read_bootenvrc(void);
extern int do_bsys_getproplen(bootops_t *, const char *);
extern int do_bsys_getprop(bootops_t *, const char *, void *);
extern void release_bootstrap(void);
extern int strplumb(void);
extern int strplumb_load(void);
extern char *strplumb_get_netdev_path(void);
extern char *dhcack;
extern int dhcacklen;
extern char dhcifname[];
extern char *netdev_path;
extern void consconfig(void);
#endif

#endif
