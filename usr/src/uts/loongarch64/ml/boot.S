#include <sys/la_boot.h>
#include <sys/la_cpu.h>
#include <sys/machparam.h>
#include <sys/privregs.h>

	.section .text.boot,"ax",@progbits
	.globl _start
	.type _start, @function
_start:
	li.w	$t0, LA_CRMD_IE
	csrxchg	$zero, $t0, LA_CSR_CRMD
	csrwr	$zero, LA_CSR_ECFG
	csrwr	$zero, LA_CSR_EUEN
	li.d	$t0, LA_DMW_PLV0 | LA_DMW_MAT_CC
	csrwr	$t0, LA_CSR_DMW0
	li.d	$t0, LA_DMW_CACHED | LA_DMW_PLV0 | LA_DMW_MAT_CC
	csrwr	$t0, LA_CSR_DMW1
	csrrd	$t0, LA_CSR_CRMD
	andi	$t0, $t0, LA_CRMD_DA
	beqz	$t0, .Lpaging
	li.w	$t0, LA_CRMD_DA | LA_CRMD_PG
	li.w	$t1, LA_CRMD_PG
	csrxchg	$t1, $t0, LA_CSR_CRMD
.Lpaging:
	la.pcrel $t0, .Lcached
	li.d	$t1, LA_DMW_CACHED
	or	$t0, $t0, $t1
	or	$a0, $a0, $t1
	ibar	0
	jirl	$zero, $t0, 0
.Lcached:
	li.d	$t0, LA_DMW_UNCACHED | LA_DMW_PLV0
	csrwr	$t0, LA_CSR_DMW0
	csrwr	$zero, LA_CSR_DMW2
	csrwr	$zero, LA_CSR_DMW3
	la.pcrel $sp, la_boot_stack_top
	move	$fp, $zero
	move	$tp, $zero
	la.pcrel $t0, la_exception_entry
	csrwr	$t0, LA_CSR_EENTRY
	la.pcrel $t0, la_refill_entry
	bstrpick.d $t0, $t0, 47, 0
	csrwr	$t0, LA_CSR_TLBRENT
	csrwr	$zero, LA_CSR_PGDL
	csrwr	$zero, LA_CSR_PGDH
	csrwr	$zero, LA_CSR_ASID
	invtlb	0, $zero, $zero
	ibar	0
	bl	la_startup
.Lhalt:
	idle	0
	b	.Lhalt
	.size _start, . - _start

	.globl la_jump_kernel
	.type la_jump_kernel, @function
la_jump_kernel:
	jirl	$zero, $a0, 0
	.size la_jump_kernel, . - la_jump_kernel

	.globl la_high_entry
	.type la_high_entry, @function
la_high_entry:
	la.pcrel $sp, la_boot_stack_top
	addi.d	$sp, $sp, -LA_REG_FRAME
	move	$a0, $sp
	move	$t0, $sp
	addi.d	$t1, $sp, LA_REG_FRAME
.Lclear_regs:
	st.d	$zero, $t0, 0
	addi.d	$t0, $t0, 8
	bne	$t0, $t1, .Lclear_regs
	move	$fp, $zero
	la.pcrel $t0, la_exception_entry
	csrwr	$t0, LA_CSR_EENTRY
	ibar	0
	b	la_kernel_startup
	.size la_high_entry, . - la_high_entry

	.bss
	.balign 16
	.globl la_boot_stack, la_boot_stack_top
la_boot_stack:
	.space T0STKSZ
la_boot_stack_top:
