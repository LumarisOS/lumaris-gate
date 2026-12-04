#include <sys/archsystm.h>
#include <sys/cmn_err.h>
#include <sys/ontrap.h>
#include <sys/privregs.h>
#include <sys/systm.h>
#include <sys/thread.h>

extern _Noreturn void longjmp(label_t *);
extern const char la_kcopy_access_start[], la_kcopy_access_end[];
extern const char la_kzero_access_start[], la_kzero_access_end[];

static _Noreturn void
la_on_fault_trampoline(void)
{
	label_t *label = curthread->t_onfault;

	no_fault();
	longjmp(label);
}

void
la_user_access_fault(void)
{
	if (curthread->t_onfault == NULL ||
	    curthread->t_lofault != (uintptr_t)la_on_fault_trampoline)
		panic("LoongArch user access fault without an on_fault handler");
	la_on_fault_trampoline();
}

label_t *
la_on_fault_prepare(label_t *label)
{
	curthread->t_onfault = label;
	curthread->t_lofault = (uintptr_t)la_on_fault_trampoline;
	return (label);
}

void
no_fault(void)
{
	curthread->t_lofault = 0;
	curthread->t_onfault = NULL;
}

void
on_trap_trampoline(void)
{
	longjmp(&curthread->t_ontrap->ot_jmpbuf);
}

label_t *
la_on_trap_prepare(on_trap_data_t *trap, uint_t protection)
{
	trap->ot_prot = protection;
	trap->ot_trap = 0;
	trap->ot_trampoline = (uintptr_t)on_trap_trampoline;
	trap->ot_handle = trap->ot_pad1 = NULL;
	if (trap != curthread->t_ontrap) {
		trap->ot_prev = curthread->t_ontrap;
		curthread->t_ontrap = trap;
	}
	return (&trap->ot_jmpbuf);
}

boolean_t
la_kernel_access_fault(struct regs *regs)
{
	uint_t code = LA_ESTAT_ECODE(regs->r_estat);
	uintptr_t pc = regs->r_pc;
	on_trap_data_t *trap;
	uintptr_t lofault;

	if (code != LA_ECODE_PIL && code != LA_ECODE_PIS &&
	    code != LA_ECODE_PME && code != LA_ECODE_PNR && code != LA_ECODE_PPI)
		return (B_FALSE);
	lofault = curthread->t_lofault;
	if (lofault != 0 &&
	    ((pc >= (uintptr_t)la_kcopy_access_start &&
	    pc < (uintptr_t)la_kcopy_access_end) ||
	    (pc >= (uintptr_t)la_kzero_access_start &&
	    pc < (uintptr_t)la_kzero_access_end))) {
		regs->r_pc = lofault;
		return (B_TRUE);
	}
	trap = curthread->t_ontrap;
	if (trap != NULL && (trap->ot_prot & OT_DATA_ACCESS) != 0) {
		trap->ot_trap = OT_DATA_ACCESS;
		regs->r_pc = trap->ot_trampoline;
		return (B_TRUE);
	}
	if (lofault == (uintptr_t)la_on_fault_trampoline) {
		regs->r_pc = lofault;
		return (B_TRUE);
	}
	return (B_FALSE);
}
