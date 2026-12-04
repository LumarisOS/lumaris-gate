#ifndef _SYS_PROMIF_H
#define	_SYS_PROMIF_H

#include <sys/types.h>
#include <sys/obpdefs.h>
#include <sys/va_list.h>

extern pnode_t prom_childnode(pnode_t);
extern pnode_t prom_nextnode(pnode_t);
extern int prom_getproplen(pnode_t, const char *);
extern int prom_getprop(pnode_t, const char *, caddr_t);
extern pnode_t prom_finddevice(const char *);
extern pnode_t prom_alias_node(void);
extern void prom_pathname(char *);
extern char *prom_decode_composite_string(void *, size_t, char *);
#define	prom_tree_access(callback, arg, genp)	(callback)((arg), 0)

extern void prom_panic(const char *) __attribute__((noreturn));
extern int prom_getchar(void);
extern void prom_putchar(int);
extern void prom_writestr(const char *, size_t);
extern void prom_printf(const char *, ...);
extern void prom_vprintf(const char *, __va_list);

#endif
