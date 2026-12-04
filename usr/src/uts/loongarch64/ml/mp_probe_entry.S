#include <sys/la_cpu.h>
#include <sys/la_mp_probe.h>

	.section .text.la_mp_probe_entry,"ax",@progbits
	.globl la_mp_probe_entry
	.type la_mp_probe_entry, @function
la_mp_probe_entry:
	li.w	$t0, LA_CRMD_DA | LA_CRMD_DATF_CC | LA_CRMD_DATM_CC
	csrwr	$t0, LA_CSR_CRMD
	csrwr	$zero, LA_CSR_ECFG
	la.pcrel $t0, .Lprobe_ipi
	csrwr	$t0, LA_CSR_EENTRY
	li.w	$t0, LA_IOCSR_IPI_CLEAR
	li.w	$t1, -1
	iocsrwr.w $t1, $t0
	li.w	$t0, LA_IOCSR_IPI_ENABLE
	li.w	$t1, LA_MP_TEST_BIT
	iocsrwr.w $t1, $t0
	li.w	$t0, LA_ESTAT_IPI
	csrwr	$t0, LA_CSR_ECFG
	ibar	0
	csrrd	$t0, LA_CSR_CPUID
	andi	$t0, $t0, LA_CPUID_MASK
	la.pcrel $t1, la_mp_probe_state
	alsl.d	$t1, $t0, $t1, 2
	li.w	$t0, LA_MP_READY
	dbar	0
	st.w	$t0, $t1, 0
	li.w	$t0, LA_CRMD_IE
	csrxchg	$t0, $t0, LA_CSR_CRMD
.Lprobe_park:
	idle	0
	b	.Lprobe_park

	.balign 4096
.Lprobe_ipi:
	csrrd	$t0, LA_CSR_ESTAT
	li.w	$t1, LA_ESTAT_IPI
	and	$t0, $t0, $t1
	beqz	$t0, .Lprobe_park
	li.w	$t0, LA_IOCSR_IPI_STATUS
	iocsrrd.w $t1, $t0
	andi	$t1, $t1, LA_MP_TEST_BIT
	beqz	$t1, .Lprobe_park
	li.w	$t0, LA_IOCSR_IPI_CLEAR
	iocsrwr.w $t1, $t0
	li.w	$t0, LA_IOCSR_IPI_ENABLE
	iocsrwr.w $zero, $t0
	csrwr	$zero, LA_CSR_ECFG
	csrrd	$t0, LA_CSR_CPUID
	andi	$t0, $t0, LA_CPUID_MASK
	la.pcrel $t1, la_mp_probe_state
	alsl.d	$t1, $t0, $t1, 2
	li.w	$t0, LA_MP_ACK
	dbar	0
	st.w	$t0, $t1, 0
	b	.Lprobe_park
	.size la_mp_probe_entry, . - la_mp_probe_entry
