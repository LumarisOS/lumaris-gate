#include <sys/door.h>
#include <sys/privregs.h>
#include <sys/proc.h>
#include <sys/systm.h>
#include <sys/thread.h>

int
door_finish_dispatch(caddr_t newsp)
{
	struct regs *regs = ttolwp(curthread)->lwp_regs;

	if (curthread->t_post_sys && PTOU(curproc)->u_systrap)
		(void) save_syscall_args();
	regs->r_sp = (uintptr_t)newsp;
	return (0);
}

uintptr_t
door_final_sp(uintptr_t resultsp, size_t align, int datamodel)
{
	(void) align;
	(void) datamodel;
	return (resultsp);
}
