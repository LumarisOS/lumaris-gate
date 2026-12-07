#ifndef _SYS_OBPDEFS_H
#define	_SYS_OBPDEFS_H

typedef int ihandle_t;
typedef int phandle_t;
typedef phandle_t pnode_t;

#define	OBP_NONODE	((pnode_t)0)
#define	OBP_BADNODE	((pnode_t)-1)
#define	OBP_MAXDRVNAME	32
#define	OBP_MAXPROPNAME	32
#define	OBP_NAME	"name"
#define	OBP_DEVICETYPE	"device_type"

#endif
