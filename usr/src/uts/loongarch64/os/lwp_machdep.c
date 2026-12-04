#include <sys/brand.h>
#include <sys/errno.h>
#include <sys/exec.h>
#include <sys/frame.h>
#include <sys/la_cpu.h>
#include <sys/privregs.h>
#include <sys/proc.h>
#include <sys/schedctl.h>
#include <sys/stack.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>
#include <sys/ucontext.h>
#include <sys/zone.h>
#include <vm/as.h>

_Static_assert(sizeof (gregset_t) == LA_REG_PRMD, "user register layout");
_Static_assert(offsetof(ucontext_t, uc_mcontext.gregs) == LA_UC_GREGS_OFFSET,
    "user context register offset");
_Static_assert(offsetof(fpregset_t, __fcc) == LA_FPU_FCC_OFFSET,
    "LoongArch FCC layout");
_Static_assert(offsetof(fpregset_t, __fcsr) == LA_FPU_FCSR_OFFSET,
    "LoongArch FCSR layout");

caddr_t
lwp_stk_init(klwp_t *lwp, caddr_t stack)
{
	uintptr_t top = P2ALIGN((uintptr_t)stack, STACK_ALIGN);
	struct regs *regs = (struct regs *)(top - sizeof (*regs));

	bzero(regs, sizeof (*regs));
	lwp->lwp_regs = regs;
	lwp->lwp_ap = (long *)&regs->r_a0;
	return ((caddr_t)regs - SA(MINFRAME));
}

void
lwp_stk_fini(klwp_t *lwp)
{
	lwp->lwp_regs = NULL;
	lwp->lwp_ap = NULL;
}

void
lwp_detach_brand_hdlrs(klwp_t *lwp)
{
	(void) lwp;
}

void
lwp_fp_init(klwp_t *lwp)
{
	bzero(&lwp->lwp_pcb.pcb_fpu, sizeof (lwp->lwp_pcb.pcb_fpu));
}

void
lwp_load(klwp_t *lwp, gregset_t gregs, uintptr_t compat_thrptr)
{
	struct regs *regs = lwp->lwp_regs;

	(void) compat_thrptr;
	bcopy(gregs, regs, sizeof (gregset_t));
	regs->r_gpr[0] = 0;
	regs->r_prmd = LA_PRMD_USER | LA_CRMD_IE;
	regs->r_estat = regs->r_badv = 0;
	lwp->lwp_eosys = JUSTRETURN;
	lwptot(lwp)->t_post_sys = 1;
}

void
lwp_setrval(klwp_t *lwp, int first, int second)
{
	struct regs *regs = lwp->lwp_regs;

	regs->r_a0 = first;
	regs->r_a1 = second;
	regs->r_t0 = 0;
}

greg_t
getuserpc(void)
{
	const struct regs *regs = ttolwp(curthread)->lwp_regs;

	return (regs->r_pc - (curthread->t_sysnum == 0 ? 0 : 4));
}

void
lwp_forkregs(klwp_t *parent, klwp_t *child)
{
	bcopy(parent->lwp_regs, child->lwp_regs, sizeof (struct regs));
	child->lwp_pcb.pcb_fpu = parent->lwp_pcb.pcb_fpu;
}

void
lwp_freeregs(klwp_t *lwp, int isexec)
{
	(void) isexec;
	bzero(&lwp->lwp_pcb, sizeof (lwp->lwp_pcb));
}

void
lwp_pcb_exit(void)
{
	lwp_freeregs(ttolwp(curthread), 0);
}

void
exec_set_sp(size_t size)
{
	struct regs *regs = ttolwp(curthread)->lwp_regs;

	regs->r_sp = (uintptr_t)curproc->p_usrstack - size;
}

void
setregs(uarg_t *args)
{
	klwp_t *lwp = ttolwp(curthread);
	struct regs *regs = lwp->lwp_regs;
	uintptr_t stack = regs->r_sp;

	bzero(regs, sizeof (*regs));
	regs->r_sp = stack;
	regs->r_pc = args->entry;
	regs->r_tp = args->thrptr;
	regs->r_prmd = LA_PRMD_USER | LA_CRMD_IE;
	lwp->lwp_eosys = JUSTRETURN;
	curthread->t_post_sys = 1;
	lwp_fp_init(lwp);
}

void
savecontext(ucontext_t *context, const k_sigset_t *mask)
{
	klwp_t *lwp = ttolwp(curthread);
	proc_t *proc = curproc;
	stack_t stack;

	bzero(context, sizeof (*context));
	context->uc_flags = UC_SIGMASK | UC_STACK | UC_CPU;
	context->uc_link = (ucontext_t *)lwp->lwp_oldcontext;
	if (lwp->lwp_ustack != 0 && copyin((void *)lwp->lwp_ustack, &stack,
	    sizeof (stack)) == 0 && stack.ss_size != 0) {
		context->uc_stack.ss_sp = stack.ss_sp;
		context->uc_stack.ss_size = stack.ss_size;
		context->uc_stack.ss_flags = stack.ss_flags;
	} else if (lwp->lwp_sigaltstack.ss_flags & SS_ONSTACK) {
		context->uc_stack.ss_sp = lwp->lwp_sigaltstack.ss_sp;
		context->uc_stack.ss_size = lwp->lwp_sigaltstack.ss_size;
		context->uc_stack.ss_flags = lwp->lwp_sigaltstack.ss_flags;
	} else {
		context->uc_stack.ss_sp = proc->p_usrstack - proc->p_stksize;
		context->uc_stack.ss_size = proc->p_stksize;
	}
	bcopy(lwp->lwp_regs, context->uc_mcontext.gregs, sizeof (gregset_t));
	context->uc_mcontext.gregs[0] = 0;
	if (la_fpu_available()) {
		context->uc_flags |= UC_FPU;
		context->uc_mcontext.fpregs = lwp->lwp_pcb.pcb_fpu;
	}
	sigktou(mask, &context->uc_sigmask);
}

void
restorecontext(ucontext_t *context)
{
	kthread_t *thread = curthread;
	klwp_t *lwp = ttolwp(thread);
	struct regs *regs = lwp->lwp_regs;

	lwp->lwp_oldcontext = (uintptr_t)context->uc_link;
	if (context->uc_flags & UC_STACK) {
		if (context->uc_stack.ss_flags & SS_ONSTACK)
			lwp->lwp_sigaltstack = context->uc_stack;
		else
			lwp->lwp_sigaltstack.ss_flags &= ~SS_ONSTACK;
	}
	if (context->uc_flags & UC_CPU) {
		bcopy(context->uc_mcontext.gregs, regs, sizeof (gregset_t));
		regs->r_gpr[0] = 0;
		regs->r_prmd = LA_PRMD_USER | LA_CRMD_IE;
		lwp->lwp_eosys = JUSTRETURN;
		thread->t_post_sys = 1;
		aston(thread);
	}
	if (context->uc_flags & UC_SIGMASK) {
		schedctl_finish_sigblock(thread);
		sigutok(&context->uc_sigmask, &thread->t_hold);
		if (sigcheck(ttoproc(thread), thread))
			thread->t_sig_check = 1;
	}
	if ((context->uc_flags & UC_FPU) && la_fpu_available())
		la_fpu_setregs(&lwp->lwp_pcb.pcb_fpu, &context->uc_mcontext.fpregs);
}

int
sendsig(int sig, k_siginfo_t *info, void (*handler)())
{
	proc_t *proc = curproc;
	kthread_t *thread = curthread;
	klwp_t *lwp = ttolwp(thread);
	struct regs *regs = lwp->lwp_regs;
	stack_t altstack = lwp->lwp_sigaltstack;
	boolean_t on_altstack = sigismember(&PTOU(proc)->u_sigonstack, sig) &&
	    !(altstack.ss_flags & (SS_ONSTACK | SS_DISABLE));
	uintptr_t limit = (uintptr_t)proc->p_as->a_userlimit;
	uintptr_t top = regs->r_sp;
	uintptr_t size = sizeof (la_sigframe_t) + SA(sizeof (ucontext_t));
	la_sigframe_t sigframe = {
		.lsf_frame = { regs->r_fp, -1 },
		.lsf_signo = sig
	};
	ucontext_t context;
	siginfo_t siginfo = { 0 };
	siginfo_t *user_info = NULL;
	ucontext_t *user_context;
	uintptr_t sp;

	if (on_altstack) {
		uintptr_t base = (uintptr_t)altstack.ss_sp;

		if (base >= limit || altstack.ss_size > limit - base)
			return (0);
		top = base + altstack.ss_size;
	}
	if (info != NULL)
		size += SA(sizeof (siginfo_t));
	top = P2ALIGN(top, STACK_ALIGN);
	if (top > limit || top < size ||
	    (on_altstack && top - size < (uintptr_t)altstack.ss_sp))
		return (0);
	sp = top - size;
	user_context = (ucontext_t *)(sp + sizeof (sigframe));
	savecontext(&context, &lwp->lwp_sigoldmask);
	if (copyout(&sigframe, (void *)sp, sizeof (sigframe)) != 0 ||
	    copyout(&context, user_context, sizeof (context)) != 0)
		return (0);
	if (info != NULL) {
		user_info = (siginfo_t *)((uintptr_t)user_context +
		    SA(sizeof (context)));
		bcopy(info, &siginfo, sizeof (*info));
		if (SI_FROMUSER(info) && !INGLOBALZONE(proc) &&
		    proc->p_zone->zone_id != info->si_zoneid) {
			siginfo.si_pid = proc->p_zone->zone_zsched->p_pid;
			siginfo.si_uid = 0;
			siginfo.si_ctid = -1;
			siginfo.si_zoneid = proc->p_zone->zone_id;
		}
		if (sig == SIGPROF && thread->t_rprof != NULL &&
		    thread->t_rprof->rp_anystate) {
			for (int arg = 0; arg < MIN(info->si_nsysarg, MAXSYSARGS);
			    arg++)
				siginfo.si_sysarg[arg] = lwp->lwp_arg[arg];
			bcopy(thread->t_rprof->rp_state, siginfo.si_mstate,
			    sizeof (siginfo.si_mstate));
		}
		if (copyout(&siginfo, user_info, sizeof (siginfo)) != 0)
			return (0);
	}
	if (on_altstack) {
		altstack.ss_flags |= SS_ONSTACK;
		if (lwp->lwp_ustack != 0 && copyout(&altstack,
		    (void *)lwp->lwp_ustack, sizeof (altstack)) != 0)
			return (0);
		lwp->lwp_sigaltstack = altstack;
	}
	lwp->lwp_oldcontext = (uintptr_t)user_context;
	regs->r_ra = 0;
	regs->r_sp = sp;
	regs->r_fp = sp + sizeof (struct frame);
	regs->r_pc = (uintptr_t)handler;
	regs->r_a0 = sig;
	regs->r_a1 = (uintptr_t)user_info;
	regs->r_a2 = (uintptr_t)user_context;
	return (1);
}

int
getsetcontext(int flag, void *arg)
{
	klwp_t *lwp = ttolwp(curthread);
	ucontext_t context;
	stack_t stack;

	switch (flag) {
	case GETCONTEXT:
	case GETCONTEXT_EXTD:
		schedctl_finish_sigblock(curthread);
		savecontext(&context, &curthread->t_hold);
		SIGSET_NATIVE_TO_BRAND(&context.uc_sigmask);
		if (copyout(&context, arg, sizeof (context)) != 0)
			return (set_errno(EFAULT));
		return (0);
	case SETCONTEXT:
		if (arg == NULL)
			exit(CLD_EXITED, 0);
		if (copyin(arg, &context, offsetof(ucontext_t,
		    uc_mcontext.fpregs)) != 0)
			return (set_errno(EFAULT));
		if (context.uc_flags & UC_FPU) {
			const size_t offset = offsetof(ucontext_t, uc_mcontext.fpregs);

			if (!la_fpu_available())
				return (set_errno(ENOTSUP));
			if (copyin((char *)arg + offset, &context.uc_mcontext.fpregs,
			    sizeof (fpregset_t)) != 0)
				return (set_errno(EFAULT));
		}
		if (context.uc_flags & UC_SIGMASK)
			SIGSET_BRAND_TO_NATIVE(&context.uc_sigmask);
		restorecontext(&context);
		if ((context.uc_flags & UC_STACK) && lwp->lwp_ustack != 0)
			(void) copyout(&context.uc_stack, (void *)lwp->lwp_ustack,
			    sizeof (context.uc_stack));
		return (0);
	case GETUSTACK:
		if (copyout(&lwp->lwp_ustack, arg, sizeof (lwp->lwp_ustack)) != 0)
			return (set_errno(EFAULT));
		return (0);
	case SETUSTACK:
		if (copyin(arg, &stack, sizeof (stack)) != 0)
			return (set_errno(EFAULT));
		lwp->lwp_ustack = (uintptr_t)arg;
		return (0);
	default:
		return (set_errno(EINVAL));
	}
}
