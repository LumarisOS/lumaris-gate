#ifndef _SYS_SMT_H
#define	_SYS_SMT_H

#include <sys/errno.h>
#include <sys/types.h>

#define	smt_init()		((void)0)
#define	smt_late_init()		((void)0)
#define	smt_disable()		(ENOTSUP)
#define	smt_can_enable(c, f)	(B_FALSE)
#define	smt_force_enabled()	((void)0)
#define	smt_should_run(t, c)	(B_TRUE)
#define	smt_adjust_cpu_score(t, c, p)	(p)
#define	smt_begin_unsafe()	((void)0)
#define	smt_end_unsafe()		((void)0)
#define	smt_end_intr()		((void)0)

#endif
