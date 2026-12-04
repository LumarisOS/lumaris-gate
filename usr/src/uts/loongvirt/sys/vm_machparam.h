#ifndef _SYS_VM_MACHPARAM_H
#define	_SYS_VM_MACHPARAM_H

#include <sys/machparam.h>

#define	USRTEXT		(MMU_PAGESIZE * 16)
#define	DSIZE_LIMIT	(USERLIMIT - USRTEXT)
#define	SSIZE_LIMIT	USERLIMIT
#define	DFLSSIZ		(8 * 1024 * 1024)
#define	MAXSSIZ		(USERLIMIT - USRTEXT)
#define	MAXSSIZ32	0
#define	DISKRPM		60
#define	PGTHRESH	(280 * 1024)
#define	MAXSLP		20
#define	MAXHANDSPREADPAGES	((64 * 1024 * 1024) / PAGESIZE)

#endif
