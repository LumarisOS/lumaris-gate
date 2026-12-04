#include <sys/cmn_err.h>
#include <sys/cpuvar.h>
#include <sys/debug.h>
#include <sys/errno.h>
#include <sys/la_cpu.h>
#include <sys/privregs.h>
#include <sys/proc.h>
#include <sys/procfs.h>
#include <sys/prsystm.h>
#include <sys/systm.h>
#include <sys/watchpoint.h>
#include <fs/proc/prdata.h>

int prnwatch;

_Static_assert(sizeof (prgregset_t) == LA_REG_PRMD, "general registers");

void
prpokethread(kthread_t *thread)
{
	ASSERT(thread->t_state != TS_ONPROC || thread->t_cpu == CPU);
}

void
prgetprregs(klwp_t *lwp, prgregset_t regs)
{
	ASSERT(MUTEX_NOT_HELD(&lwptoproc(lwp)->p_lock));
	bcopy(lwp->lwp_regs, regs, sizeof (prgregset_t));
	regs[0] = 0;
}

void
prsetprregs(klwp_t *lwp, prgregset_t regs, int initial)
{
	struct regs *frame = lwp->lwp_regs;

	ASSERT(MUTEX_NOT_HELD(&lwptoproc(lwp)->p_lock));
	bcopy(regs, frame, sizeof (prgregset_t));
	frame->r_gpr[0] = 0;
	if (initial)
		frame->r_prmd = LA_PRMD_USER | LA_CRMD_IE;
}

int
prgetrvals(klwp_t *lwp, long *rval1, long *rval2)
{
	const struct regs *frame = lwp->lwp_regs;

	if (lwp->lwp_eosys == JUSTRETURN) {
		*rval1 = 0;
		*rval2 = 0;
		return (0);
	}
	if (lwp->lwp_errno != 0)
		return (lwp->lwp_errno);
	*rval1 = frame->r_a0;
	*rval2 = frame->r_a1;
	return (0);
}

int
prhasfp(void)
{
	return (la_fpu_available());
}

void
prgetprfpregs(klwp_t *lwp, prfpregset_t *regs)
{
	*regs = lwp->lwp_pcb.pcb_fpu;
}

void
prsetprfpregs(klwp_t *lwp, prfpregset_t *regs)
{
	la_fpu_setregs(&lwp->lwp_pcb.pcb_fpu, regs);
}

int
prhasx(proc_t *proc)
{
	(void) proc;
	return (0);
}

size_t
prgetprxregsize(proc_t *proc)
{
	(void) proc;
	return (0);
}

void
prgetprxregs(klwp_t *lwp, prxregset_t *regs)
{
	(void) lwp;
	(void) regs;
}

int
prsetprxregs(klwp_t *lwp, prxregset_t *regs)
{
	(void) lwp;
	(void) regs;
	return (ENOTSUP);
}

boolean_t
prwriteminxreg(size_t *sizep)
{
	*sizep = 0;
	return (B_TRUE);
}

boolean_t
prwritesizexreg(const void *argp, size_t *sizep)
{
	(void) argp;
	*sizep = 0;
	return (B_TRUE);
}

caddr_t
prgetstackbase(proc_t *proc)
{
	return (proc->p_usrstack - proc->p_stksize);
}

caddr_t
prgetpsaddr(proc_t *proc)
{
	return ((caddr_t)proc);
}

void
prstep(klwp_t *lwp, int watchstep)
{
	(void) lwp;
	(void) watchstep;
	panic("LoongArch /proc single-step is unsupported");
}

void
prnostep(klwp_t *lwp)
{
	lwp->lwp_pcb.pcb_flags &= ~(NORMAL_STEP | WATCH_STEP | REQUEST_STEP |
	    REQUEST_NOSTEP);
}

int
prisstep(klwp_t *lwp)
{
	(void) lwp;
	return (0);
}

void
prsvaddr(klwp_t *lwp, caddr_t addr)
{
	struct regs *frame = lwp->lwp_regs;

	frame->r_pc = (uintptr_t)addr;
}

void
prstop(int why, int what)
{
	klwp_t *lwp = ttolwp(curthread);
	const struct regs *frame = lwp->lwp_regs;

	(void) why;
	(void) what;
	if (lwp->lwp_pcb.pcb_flags & PRSTOP_CALLED)
		return;

	ASSERT(lwp->lwp_nostop == 0);
	lwp->lwp_nostop = 1;
	if (copyin_nowatch((const void *)frame->r_pc, &lwp->lwp_pcb.pcb_instr,
	    sizeof (lwp->lwp_pcb.pcb_instr)) == 0) {
		lwp->lwp_pcb.pcb_flags |= INSTR_VALID;
	} else {
		lwp->lwp_pcb.pcb_instr = 0;
		lwp->lwp_pcb.pcb_flags &= ~INSTR_VALID;
	}
	(void) save_syscall_args();
	lwp->lwp_nostop = 0;
	lwp->lwp_pcb.pcb_flags |= PRSTOP_CALLED;
	aston(curthread);
}

void
prunstop(void)
{
	ttolwp(curthread)->lwp_pcb.pcb_flags &= ~PRSTOP_CALLED;
}

int
prfetchinstr(klwp_t *lwp, ulong_t *instr)
{
	*instr = lwp->lwp_pcb.pcb_instr;
	return ((lwp->lwp_pcb.pcb_flags & INSTR_VALID) != 0);
}
