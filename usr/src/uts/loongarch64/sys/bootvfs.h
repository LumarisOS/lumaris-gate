#ifndef _SYS_BOOTVFS_H
#define	_SYS_BOOTVFS_H

#include <sys/bootstat.h>
#include <sys/dirent.h>

#ifdef __cplusplus
extern "C" {
#endif

#define	SEEK_SET	0
#define	SEEK_CUR	1
#define	SEEK_END	2
#define	SYSTEM_BOOT_PATH	"/system/boot"
#define	BFD_F_SYSTEM_BOOT	0x40000000

struct boot_fs_ops {
	char *fsw_name;
	int (*fsw_mountroot)(char *);
	int (*fsw_unmountroot)(void);
	int (*fsw_open)(char *, int);
	int (*fsw_close)(int);
	ssize_t (*fsw_read)(int, caddr_t, size_t);
	off_t (*fsw_lseek)(int, off_t, int);
	int (*fsw_fstat)(int, struct bootstat *);
	void (*fsw_closeall)(int);
	int (*fsw_getdents)(int, struct dirent *, unsigned);
};

struct bootops;
extern struct boot_fs_ops *bfs_ops;

extern int kobj_boot_mountroot(struct bootops *);
extern void kobj_boot_unmountroot(void);
extern int BRD_MOUNTROOT(struct boot_fs_ops *, char *);
extern int BRD_UNMOUNTROOT(struct boot_fs_ops *);
extern int BRD_OPEN(struct boot_fs_ops *, char *, int);
extern int BRD_CLOSE(struct boot_fs_ops *, int);
extern ssize_t BRD_READ(struct boot_fs_ops *, int, caddr_t, size_t);
extern off_t BRD_SEEK(struct boot_fs_ops *, int, off_t, int);
extern int BRD_FSTAT(struct boot_fs_ops *, int, struct bootstat *);

#ifdef __cplusplus
}
#endif

#endif
