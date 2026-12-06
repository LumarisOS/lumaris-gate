#include <sys/la_boot.h>
#include <sys/la_cpu.h>
#include <sys/la_mp.h>
#include <sys/machparam.h>

	.text
	.globl la_mp_entry
	.type la_mp_entry, @function
la_mp_entry:
	li.w	$t0, LA_CRMD_DA | LA_CRMD_DATF_CC | LA_CRMD_DATM_CC
	csrwr	$t0, LA_CSR_CRMD
	csrwr	$zero, LA_CSR_ECFG
	csrwr	$zero, LA_CSR_EUEN
	li.d	$t0, LA_DMW_PLV0 | LA_DMW_MAT_CC
	csrwr	$t0, LA_CSR_DMW0
	li.d	$t0, LA_DMW_CACHED | LA_DMW_PLV0 | LA_DMW_MAT_CC
	csrwr	$t0, LA_CSR_DMW1
	csrwr	$zero, LA_CSR_DMW2
	csrwr	$zero, LA_CSR_DMW3
	li.w	$t0, LA_CRMD_PG | LA_CRMD_DATF_CC | LA_CRMD_DATM_CC
	csrwr	$t0, LA_CSR_CRMD
	la.pcrel $t0, .Lmp_cached
	li.d	$t1, LA_DMW_CACHED
	or	$t0, $t0, $t1
	ibar	0
	jirl	$zero, $t0, 0
.Lmp_cached:
	li.d	$t0, LA_DMW_UNCACHED | LA_DMW_PLV0
	csrwr	$t0, LA_CSR_DMW0
	la.pcrel $t0, la_mp_boot_context
	dbar	0
	ld.d	$sp, $t0, LA_MP_STACK
	ld.d	$tp, $t0, LA_MP_THREAD
	ld.d	$t1, $t0, LA_MP_PGDL
	csrwr	$t1, LA_CSR_PGDL
	ld.d	$t1, $t0, LA_MP_PGDH
	csrwr	$t1, LA_CSR_PGDH
	ld.d	$t1, $t0, LA_MP_PWCL
	csrwr	$t1, LA_CSR_PWCL
	ld.d	$t1, $t0, LA_MP_PWCH
	csrwr	$t1, LA_CSR_PWCH
	ld.d	$t1, $t0, LA_MP_ASID
	csrwr	$t1, LA_CSR_ASID
	li.w	$t1, LA_PAGE_SHIFT
	csrwr	$t1, LA_CSR_STLBPS
	li.w	$t1, LA_PAGE_SHIFT
	csrwr	$t1, LA_CSR_TLBREHI
	la.pcrel $t1, la_refill_entry
	bstrpick.d $t1, $t1, 47, 0
	csrwr	$t1, LA_CSR_TLBRENT
	la.pcrel $t1, la_exception_entry
	csrwr	$t1, LA_CSR_EENTRY
	invtlb	0, $zero, $zero
	move	$fp, $zero
	move	$ra, $zero
	la.pcrel $t0, .Lmp_high_addresses
	ld.d	$t1, $t0, 0
	ibar	0
	jirl	$zero, $t1, 0
.Lmp_high:
	la.pcrel $t0, la_exception_entry
	csrwr	$t0, LA_CSR_EENTRY
	ibar	0
	b	la_mp_startup
	.size la_mp_entry, . - la_mp_entry

	.section .rodata
	.balign 8
.Lmp_high_addresses:
	.dword .Lmp_high
