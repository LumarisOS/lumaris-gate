#include <sys/la_cpu.h>
#include <sys/la_mmu.h>
#include <sys/privregs.h>

	.text
	.balign 4096
	.globl la_exception_entry
	.type la_exception_entry, @function
la_exception_entry:
	csrwr	$t0, LA_CSR_SAVE2
	csrrd	$t0, LA_CSR_PRMD
	andi	$t0, $t0, LA_PRMD_PPLV_MASK
	beqz	$t0, .Lkernel_trap
	csrwr	$sp, LA_CSR_SAVE1
	addi.d	$sp, $sp, -LA_REG_FRAME
	csrrd	$t0, LA_CSR_SAVE1
	st.d	$t0, $sp, LA_REG_OFF(3)
	addi.d	$t0, $sp, LA_REG_FRAME
	csrwr	$t0, LA_CSR_SAVE1
	st.d	$tp, $sp, LA_REG_OFF(2)
	csrrd	$tp, LA_CSR_SAVE3
	b	.Ltrap_save
.Lkernel_trap:
	addi.d	$sp, $sp, -LA_REG_FRAME
	st.d	$tp, $sp, LA_REG_OFF(2)
	addi.d	$t0, $sp, LA_REG_FRAME
	st.d	$t0, $sp, LA_REG_OFF(3)
.Ltrap_save:
	csrrd	$t0, LA_CSR_SAVE2
	.irp gpr,0,1,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
	st.d	$r\gpr, $sp, LA_REG_OFF(\gpr)
	.endr
	csrrd	$t0, LA_CSR_ERA
	st.d	$t0, $sp, LA_REG_PC
	csrrd	$t0, LA_CSR_PRMD
	st.d	$t0, $sp, LA_REG_PRMD
	csrrd	$t0, LA_CSR_ESTAT
	st.d	$t0, $sp, LA_REG_ESTAT
	csrrd	$t0, LA_CSR_BADV
	st.d	$t0, $sp, LA_REG_BADV
	move	$a0, $sp
	bl	la_early_trap
.Ltrap_return:
	ld.d	$t0, $sp, LA_REG_PRMD
	andi	$t0, $t0, LA_PRMD_PPLV_MASK
	beqz	$t0, .Lrestore_regs
	addi.d	$t0, $sp, LA_REG_FRAME
	csrwr	$t0, LA_CSR_SAVE1
	move	$t0, $tp
	csrwr	$t0, LA_CSR_SAVE3
.Lrestore_regs:
	ld.d	$t0, $sp, LA_REG_PC
	csrwr	$t0, LA_CSR_ERA
	ld.d	$t0, $sp, LA_REG_PRMD
	csrwr	$t0, LA_CSR_PRMD
	.irp gpr,1,2,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
	ld.d	$r\gpr, $sp, LA_REG_OFF(\gpr)
	.endr
	ld.d	$sp, $sp, LA_REG_OFF(3)
	ertn
	.size la_exception_entry, . - la_exception_entry

	.globl la_user_enter
	.type la_user_enter, @function
la_user_enter:
	li.w	$t0, LA_CRMD_IE
	csrxchg	$zero, $t0, LA_CSR_CRMD
	move	$sp, $a0
	b	.Ltrap_return
	.size la_user_enter, . - la_user_enter

	.globl la_user_fixture
	.globl la_user_fixture_end
	.type la_user_fixture, @function
la_user_fixture:
	ld.d	$a0, $sp, 0
	syscall	0
	st.d	$a0, $sp, 0
	ld.d	$a0, $a1, 0
	syscall	0
la_user_fixture_end:
	.size la_user_fixture, . - la_user_fixture

	.globl la_probe_break
	.type la_probe_break, @function
la_probe_break:
	break	0
	ret
	.size la_probe_break, . - la_probe_break

	.globl la_probe_unmapped
	.type la_probe_unmapped, @function
la_probe_unmapped:
	ld.d	$a0, $a0, 0
	ret
	.size la_probe_unmapped, . - la_probe_unmapped

	.globl la_probe_readonly
	.type la_probe_readonly, @function
la_probe_readonly:
	st.d	$zero, $a0, 0
	ret
	.size la_probe_readonly, . - la_probe_readonly

	.balign 4096
	.globl la_refill_entry
	.type la_refill_entry, @function
la_refill_entry:
	csrwr	$t0, LA_CSR_TLBRSAVE
	csrwr	$t1, LA_CSR_SAVE0
	csrrd	$t0, LA_CSR_PGD
	beqz	$t0, .Lmissing
	lddir	$t0, $t0, 3
	beqz	$t0, .Lmissing
	lddir	$t0, $t0, 2
	beqz	$t0, .Lmissing
	lddir	$t0, $t0, 1
	beqz	$t0, .Lmissing
	csrrd	$t1, LA_CSR_TLBRBADV
	srli.d	$t1, $t1, LA_PAGE_SHIFT
	andi	$t1, $t1, LA_PT_PAIR_MASK
	alsl.d	$t0, $t1, $t0, 3
	ld.d	$t1, $t0, 0
	bstrins.d $t1, $zero, LA_PTE_NOCONSIST_BIT, LA_PTE_NOCONSIST_BIT
	csrwr	$t1, LA_CSR_TLBRELO0
	ld.d	$t1, $t0, 8
	bstrins.d $t1, $zero, LA_PTE_NOCONSIST_BIT, LA_PTE_NOCONSIST_BIT
	csrwr	$t1, LA_CSR_TLBRELO1
.Lfill:
	tlbfill
	csrrd	$t1, LA_CSR_SAVE0
	csrrd	$t0, LA_CSR_TLBRSAVE
	ertn
.Lmissing:
	csrwr	$zero, LA_CSR_TLBRELO0
	csrwr	$zero, LA_CSR_TLBRELO1
	b	.Lfill
	.size la_refill_entry, . - la_refill_entry
