#ifndef _SYS_SMP_IMPLDEFS_H
#define	_SYS_SMP_IMPLDEFS_H

#include <sys/avintr.h>

extern int (*addintr)(void *, int, avfunc, char *, int, caddr_t, caddr_t,
    uint64_t *, dev_info_t *);
extern void (*remintr)(void *, int, avfunc, int);
extern int (*addspl)(int, int, int, int);
extern int (*delspl)(int, int, int, int);
extern int (*slvltovect)(int);

struct av_softinfo;
extern void kdi_av_set_softint_pending(int, struct av_softinfo *);

#endif
