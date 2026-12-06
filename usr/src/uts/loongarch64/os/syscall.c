#include <sys/aio_impl.h>
#include <sys/clock.h>
#include <sys/cpuvar.h>
#include <sys/disp.h>
#include <sys/errno.h>
#include <sys/la_cpu.h>
#include <sys/la_mp.h>
#include <sys/la_platform.h>
#include <sys/la_syscall.h>
#include <sys/lgrp.h>
#include <sys/modctl.h>
#include <sys/privregs.h>
#include <sys/proc.h>
#include <sys/procfs.h>
#include <sys/prsystm.h>
#include <sys/systm.h>
#include <sys/timer.h>
#include <sys/utrap.h>
#include <sys/vnode.h>
#include <sys/zone.h>
#include <c2/audit.h>
#include <vm/as.h>

_Static_assert(MAXSYSARGS == 8, "LoongArch syscall argument registers");

uint_t
set_errno(uint_t error)
{
	ASSERT(error != 0);
	curthread->t_post_sys = 1;
	return (ttolwp(curthread)->lwp_errno = error);
}

int64_t
nosys(void)
{
	tsignal(curthread, SIGSYS);
	return (set_errno(ENOSYS));
}

int
nosys32(void)
{
	return (nosys());
}

int
install_utrap(utrap_entry_t type, utrap_handler_t handler,
    utrap_handler_t *previous)
{
	(void) type;
	(void) handler;
	(void) previous;
	return (set_errno(ENOSYS));
}

int
save_syscall_args(void)
{
	kthread_t *thread = curthread;
	klwp_t *lwp = ttolwp(thread);
	struct regs *regs = lwp->lwp_regs;

	if (!lwp->lwp_argsaved && thread->t_sysnum != 0) {
		bcopy(&regs->r_a0, lwp->lwp_arg, sizeof (lwp->lwp_arg));
		lwp->lwp_ap = lwp->lwp_arg;
		lwp->lwp_argsaved = 1;
		thread->t_post_sys = 1;
	}
	return (0);
}

void
reset_syscall_args(void)
{
	klwp_t *lwp = ttolwp(curthread);
	struct regs *regs = lwp->lwp_regs;

	lwp->lwp_ap = (long *)&regs->r_a0;
	lwp->lwp_argsaved = 0;
}

uint_t
get_syscall_args(klwp_t *lwp, long *args, int *count)
{
	kthread_t *thread = lwptot(lwp);
	uint_t code;

	thread_lock(thread);
	code = thread->t_sysnum;
	*count = code != 0 && code < NSYSCALL ? sysent[code].sy_narg : 0;
	VERIFY(*count >= 0 && *count <= MAXSYSARGS);
	if (*count != 0)
		bcopy(lwp->lwp_ap, args, *count * sizeof (*args));
	thread_unlock(thread);
	return (code);
}

int64_t
syscall_ap(void)
{
	kthread_t *thread = curthread;
	klwp_t *lwp = ttolwp(thread);
	struct regs *regs = lwp->lwp_regs;
	struct sysent *entry = &sysent[thread->t_sysnum];
	rval_t rval = { .r_v = { 0, (int)regs->r_a1 } };
	int error;

	lwp->lwp_error = 0;
	error = entry->sy_call(lwp->lwp_ap, &rval);
	return (error == 0 ? rval.r_vals : (int64_t)set_errno(error));
}

static void
la_syscall_hold(struct sysent *entry, const char *name)
{
	modctl_t *module;

	rw_enter(entry->sy_lock, RW_READER);
	while (!LOADED_SYSCALL(entry)) {
		rw_exit(entry->sy_lock);
		if (modload("sys", (char *)name) == -1) {
			rw_enter(entry->sy_lock, RW_READER);
			return;
		}
		module = mod_find_by_filename("sys", (char *)name);
		if (module == NULL) {
			rw_enter(entry->sy_lock, RW_READER);
			continue;
		}
		mutex_enter(&mod_lock);
		if (module->mod_installed) {
			rw_enter(entry->sy_lock, RW_READER);
			mutex_exit(&mod_lock);
			return;
		}
		mutex_exit(&mod_lock);
		rw_enter(entry->sy_lock, RW_READER);
	}
}

int64_t
loadable_syscall(long arg0, long arg1, long arg2, long arg3, long arg4,
    long arg5, long arg6, long arg7)
{
	uint_t code = curthread->t_sysnum;
	struct sysent *entry;
	char *name;
	int64_t result;

	if (code >= NSYSCALL)
		return (nosys());
	entry = &sysent[code];
	name = mod_getsysname(code);
	if (entry->sy_lock == NULL || name == NULL)
		return (nosys());

	la_syscall_hold(entry, name);
	if (!LOADED_SYSCALL(entry)) {
		rw_exit(entry->sy_lock);
		return (nosys());
	}
	ttolwp(curthread)->lwp_pcb.pcb_syscall_rval =
	    entry->sy_flags & SE_RVAL_MASK;
	if (entry->sy_flags & SE_ARGC) {
		int64_t (*call)() = (int64_t (*)())(uintptr_t)entry->sy_call;

		result = call(arg0, arg1, arg2, arg3, arg4, arg5, arg6, arg7);
	} else {
		result = syscall_ap();
	}
	rw_exit(entry->sy_lock);
	return (result);
}

static void
la_user_fpu_restore(klwp_t *lwp)
{
	if (la_fpu_available()) {
		(void) la_csr_xchg(LA_CSR_EUEN, LA_EUEN_FPE, LA_EUEN_FPE);
		la_fpu_restore(&lwp->lwp_pcb.pcb_fpu);
	}
}

static void
la_userret(void)
{
	kthread_t *thread = curthread;
	klwp_t *lwp = ttolwp(thread);
	proc_t *proc = curproc;

	for (;;) {
		if (thread->t_astflag || thread->t_sig_check ||
		    (thread->t_proc_flag & TP_EXITLWP)) {
			astoff(thread);
			thread->t_sig_check = 0;
			if (thread->t_proc_flag & TP_CHANGEBIND) {
				mutex_enter(&proc->p_lock);
				timer_lwpbind();
				thread->t_proc_flag &= ~TP_CHANGEBIND;
				mutex_exit(&proc->p_lock);
			}
			if (proc->p_aio != NULL)
				aio_cleanup(0);
			if (ISHOLD(proc) || (thread->t_proc_flag & TP_EXITLWP))
				holdlwp();
			if (ISSIG_PENDING(thread, lwp, proc) && issig(FORREAL)) {
				psig();
				thread->t_sig_check = 1;
			}
		}

		lwp->lwp_state = LWP_USER;
		if (thread->t_trapret) {
			thread->t_trapret = 0;
			thread_lock(thread);
			CL_TRAPRET(thread);
			thread_unlock(thread);
		}
		if (CPU->cpu_runrun || (thread->t_schedflag & TS_ANYWAITQ))
			preempt();
		prunstop();
		(void) la_csr_xchg(LA_CSR_CRMD, 0, LA_CRMD_IE);
		if (!thread->t_astflag)
			break;
		lwp->lwp_state = LWP_SYS;
		(void) la_csr_xchg(LA_CSR_CRMD, LA_CRMD_IE, LA_CRMD_IE);
	}
	(void) new_mstate(thread, LMS_USER);
	la_user_fpu_restore(lwp);
}

static void
la_fasttrap(struct regs *regs, klwp_t *lwp)
{
	hrtime_t runtime;
	timespec_t now;

	switch (regs->r_t0) {
	case LA_FAST_GETHRTIME:
		regs->r_a0 = gethrtime();
		break;
	case LA_FAST_GETHRVTIME:
		runtime = lwp->lwp_mstate.ms_acct[LMS_USER];
		scalehrtime(&runtime);
		regs->r_a0 = runtime;
		break;
	case LA_FAST_GETHRESTIME:
		gethrestime(&now);
		regs->r_a0 = now.tv_sec;
		regs->r_a1 = now.tv_nsec;
		break;
	case LA_FAST_GETLGRP:
		kpreempt_disable();
		regs->r_a0 = CPU->cpu_id;
		regs->r_a1 = lgrp_home_id(curthread);
		kpreempt_enable();
		break;
	}
	regs->r_t0 = 0;
}

static void
la_syscall_trap(struct regs *regs)
{
	kthread_t *thread = curthread;
	klwp_t *lwp = ttolwp(thread);
	proc_t *proc = curproc;
	user_t *user = PTOU(proc);
	uint64_t number = regs->r_t0;
	uint_t code = number < NSYSCALL ? (uint_t)number : NSYSCALL;
	struct sysent *entry = code == NSYSCALL ? &nosys_ent : &sysent[code];
	rval_t rval = { .r_vals = 0 };
	uint_t error = 0;
	long second = regs->r_a1;
	boolean_t trace_exit;

	regs->r_pc += 4;
	if (number >= LA_FAST_GETHRTIME && number <= LA_FAST_GETLGRP) {
		la_fasttrap(regs, lwp);
		return;
	}
	thread_lock(thread);
	thread->t_sysnum = code;
	reset_syscall_args();
	thread_unlock(thread);
	lwp->lwp_errno = 0;
	lwp->lwp_error = 0;
	lwp->lwp_badpriv = PRIV_NONE;
	CPU_STATS_ADDQ(CPU, sys, syscall, 1);

	if (thread->t_cred != proc->p_cred) {
		cred_t *old = thread->t_cred;

		thread->t_cred = crgetcred();
		crfree(old);
	}
	if (code < NSYSCALL && user->u_systrap &&
	    prismember(&user->u_entrymask, code)) {
		mutex_enter(&proc->p_lock);
		if (user->u_systrap && prismember(&user->u_entrymask, code))
			stop(PR_SYSENTRY, code);
		mutex_exit(&proc->p_lock);
		reset_syscall_args();
	}
	if (lwp->lwp_sysabort) {
		lwp->lwp_sysabort = 0;
		error = EINTR;
	} else if (code < NSYSCALL && audit_active == C2AUDIT_LOADED) {
		uint32_t auditing = au_zone_getstate(NULL);

		if (auditing & AU_AUDIT_MASK)
			error = audit_start(LA_ECODE_SYS, code, auditing, 0, lwp);
	}

	lwp->lwp_pcb.pcb_syscall_rval = SE_32RVAL1;
	if (error == 0) {
		long *args = lwp->lwp_ap;

		if (!LOADABLE_SYSCALL(entry))
			lwp->lwp_pcb.pcb_syscall_rval =
			    entry->sy_flags & SE_RVAL_MASK;
		rval.r_vals = entry->sy_callc(args[0], args[1], args[2], args[3],
		    args[4], args[5], args[6], args[7]);
		error = lwp->lwp_errno;
	}
	if (code < NSYSCALL && AU_AUDITING())
		audit_finish(LA_ECODE_SYS, code, error, &rval);

	trace_exit = code < NSYSCALL && user->u_systrap &&
	    prismember(&user->u_exitmask, code);
	if (trace_exit)
		(void) save_syscall_args();
	if (lwp->lwp_eosys == NORMALRETURN) {
		if (error != 0) {
			int sig = lwp->lwp_cursig;

			if (error == EINTR && thread->t_activefd.a_stale)
				error = EBADF;
			if (error == EINTR && sig != 0 &&
			    sigismember(&user->u_sigrestart, sig) &&
			    user->u_signal[sig - 1] != SIG_DFL &&
			    user->u_signal[sig - 1] != SIG_IGN)
				error = ERESTART;
			regs->r_t0 = 1;
			regs->r_t1 = error;
		} else {
			uint_t format = lwp->lwp_pcb.pcb_syscall_rval;

			regs->r_t0 = 0;
			regs->r_a0 = format == SE_64RVAL ? rval.r_vals : rval.r_val1;
			regs->r_a1 = format == SE_32RVAL2 ? rval.r_val2 : second;
		}
	}
	if (trace_exit) {
		mutex_enter(&proc->p_lock);
		if (user->u_systrap && prismember(&user->u_exitmask, code))
			stop(PR_SYSEXIT, code);
		mutex_exit(&proc->p_lock);
	}
	if (thread->t_flag & T_VFPARENT) {
		vfwait((pid_t)regs->r_a0);
		thread->t_flag &= ~T_VFPARENT;
	}
	lwp->lwp_eosys = NORMALRETURN;
	lwp->lwp_errno = 0;
	clear_stale_fd();
	thread->t_flag &= ~T_FORKALL;
	thread_lock(thread);
	thread->t_sysnum = 0;
	reset_syscall_args();
	thread_unlock(thread);
}

void
la_user_trap(struct regs *regs)
{
	kthread_t *thread = curthread;
	klwp_t *lwp = ttolwp(thread);
	uint_t code = LA_ESTAT_ECODE(regs->r_estat);

	VERIFY(lwp != NULL && lwp->lwp_regs == regs);
	if ((la_csr_read(LA_CSR_EUEN) & LA_EUEN_FPE) != 0) {
		la_fpu_save(&lwp->lwp_pcb.pcb_fpu);
		(void) la_csr_xchg(LA_CSR_EUEN, 0, LA_EUEN_FPE);
	}
	if (la_hat_access_trap(regs)) {
		la_user_fpu_restore(lwp);
		return;
	}
	lwp->lwp_state = LWP_SYS;
	(void) new_mstate(thread, code == LA_ECODE_SYS ? LMS_SYSTEM : LMS_TRAP);
	if (code == 0) {
		uint64_t pending = regs->r_estat & la_csr_read(LA_CSR_ECFG);

		if ((pending & LA_ESTAT_IPI) != 0)
			la_mp_tlb_poll();
		if ((pending & LA_ESTAT_TIMER) != 0)
			la_timer_intr();
		if ((pending & LA_ESTAT_HWI0) != 0)
			la_device_intr();
		if ((pending & LA_ESTAT_IPI) != 0)
			la_softint_intr();
	}
	(void) la_csr_xchg(LA_CSR_CRMD, LA_CRMD_IE, LA_CRMD_IE);
	if (code == LA_ECODE_SYS) {
		la_syscall_trap(regs);
	} else if (code != 0) {
		k_siginfo_t info = { 0 };
		uint_t fault = FLTILL;

		info.si_signo = SIGILL;
		info.si_code = ILL_ILLTRP;
		info.si_addr = (caddr_t)regs->r_pc;
		info.si_trapno = code;
		if (code >= LA_ECODE_PIL && code <= LA_ECODE_PPI) {
			struct as *as = curproc->p_as;
			caddr_t addr = (caddr_t)regs->r_badv;
			enum seg_rw access = code == LA_ECODE_PIF ? S_EXEC :
			    code == LA_ECODE_PIS || code == LA_ECODE_PME ?
			    S_WRITE : S_READ;
			faultcode_t result = FC_NOMAP;

			if ((uintptr_t)addr < (uintptr_t)as->a_userlimit) {
				enum fault_type type = hat_probe(as->a_hat, addr) ?
				    F_PROT : F_INVAL;

				result = as_fault(as->a_hat, as, addr, 1, type, access);
				if (result == FC_NOMAP && addr < curproc->p_usrstack &&
				    access != S_EXEC && grow(addr))
					result = 0;
			}
			info.si_addr = addr;
			info.si_signo = result == 0 ? 0 : SIGSEGV;
			info.si_code = result == FC_PROT ? SEGV_ACCERR : SEGV_MAPERR;
			fault = result == 0 ? FLTPAGE :
			    result == FC_PROT ? FLTACCESS : FLTBOUNDS;
		} else if (code == LA_ECODE_BREAK) {
			info.si_signo = SIGTRAP;
			info.si_code = TRAP_BRKPT;
			fault = FLTBPT;
		}
		lwp->lwp_lastfault = fault;
		lwp->lwp_lastfaddr = info.si_addr;
		if (prismember(&curproc->p_fltmask, fault) &&
		    stop_on_fault(fault, &info) == 0)
			info.si_signo = 0;
		if (info.si_signo != 0)
			trapsig(&info, 1);
	}
	la_userret();
}

void
lwp_rtt(void)
{
	klwp_t *lwp = ttolwp(curthread);
	struct regs *regs = lwp->lwp_regs;

	VERIFY(lwp != NULL && (regs->r_prmd & LA_PRMD_PPLV_MASK) == LA_PRMD_USER);
	lwp->lwp_state = LWP_SYS;
	lwp->lwp_eosys = NORMALRETURN;
	(void) la_csr_xchg(LA_CSR_CRMD, LA_CRMD_IE, LA_CRMD_IE);
	la_userret();
	la_user_enter(regs);
}

void
lwp_rtt_initial(void)
{
	lwp_rtt();
}

static void
la_proc_set_sys(proc_t *proc, boolean_t pre)
{
	kthread_t *head = proc->p_tlist;
	kthread_t *thread = head;

	ASSERT(MUTEX_HELD(&proc->p_lock));
	if (head == NULL)
		return;
	do {
		if (pre)
			thread->t_pre_sys = 1;
		thread->t_post_sys = 1;
	} while ((thread = thread->t_forw) != head);
}

void
set_proc_post_sys(proc_t *proc)
{
	la_proc_set_sys(proc, B_FALSE);
}

void
set_proc_sys(proc_t *proc)
{
	la_proc_set_sys(proc, B_TRUE);
}

void
set_all_zone_usr_proc_sys(zoneid_t zoneid)
{
	proc_t *proc;

	mutex_enter(&pidlock);
	for (proc = practive; proc != NULL; proc = proc->p_next) {
		mutex_enter(&proc->p_lock);
		if (proc->p_exec != NULLVP && proc->p_as != &kas &&
		    proc->p_stat != SIDL && proc->p_stat != SZOMB &&
		    !(proc->p_flag & (SSYS | SEXITING | SEXITLWPS)) &&
		    (zoneid == ALL_ZONES || proc->p_zone->zone_id == zoneid))
			set_proc_sys(proc);
		mutex_exit(&proc->p_lock);
	}
	mutex_exit(&pidlock);
}

void
set_proc_ast(proc_t *proc)
{
	kthread_t *head = proc->p_tlist;
	kthread_t *thread = head;

	ASSERT(MUTEX_HELD(&proc->p_lock));
	if (head == NULL)
		return;
	do {
		aston(thread);
	} while ((thread = thread->t_forw) != head);
}

void
dtrace_safe_synchronous_signal(void)
{
	kthread_t *thread = curthread;
	struct regs *regs = ttolwp(thread)->lwp_regs;
	size_t length = thread->t_dtrace_npc - thread->t_dtrace_pc;

	ASSERT(thread->t_dtrace_on);
	if (regs->r_pc == thread->t_dtrace_scrpc ||
	    regs->r_pc == thread->t_dtrace_astpc) {
		regs->r_pc = thread->t_dtrace_pc;
		thread->t_dtrace_ft = 0;
	} else if (regs->r_pc < thread->t_dtrace_scrpc ||
	    regs->r_pc > thread->t_dtrace_astpc + length) {
		thread->t_dtrace_ft = 0;
	}
}

int
dtrace_safe_defer_signal(void)
{
	kthread_t *thread = curthread;
	struct regs *regs = ttolwp(thread)->lwp_regs;
	size_t length = thread->t_dtrace_npc - thread->t_dtrace_pc;

	ASSERT(thread->t_dtrace_on);
	if (regs->r_pc < thread->t_dtrace_scrpc ||
	    regs->r_pc > thread->t_dtrace_astpc + length) {
		thread->t_dtrace_ft = 0;
		return (0);
	}
	if (regs->r_pc > thread->t_dtrace_scrpc + length &&
	    regs->r_pc < thread->t_dtrace_astpc) {
		regs->r_pc = thread->t_dtrace_npc;
		thread->t_dtrace_ft = 0;
		return (0);
	}
	if (!thread->t_dtrace_step) {
		ASSERT(regs->r_pc < thread->t_dtrace_astpc);
		regs->r_pc += thread->t_dtrace_astpc - thread->t_dtrace_scrpc;
		thread->t_dtrace_step = 1;
	}
	thread->t_dtrace_ast = 1;
	return (1);
}
