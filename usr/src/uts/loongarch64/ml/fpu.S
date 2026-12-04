#include <sys/pcb.h>

	.text
	.globl la_fpu_save
	.type la_fpu_save, @function
la_fpu_save:
	.irp fr,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
	fst.d	$f\fr, $a0, (8 * \fr)
	.endr
	.irp cc,0,1,2,3,4,5,6,7
	movcf2gr $t0, $fcc\cc
	st.b	$t0, $a0, (LA_FPU_FCC_OFFSET + \cc)
	.endr
	movfcsr2gr $t0, $fcsr0
	st.w	$t0, $a0, LA_FPU_FCSR_OFFSET
	ret
	.size la_fpu_save, . - la_fpu_save

	.globl la_fpu_restore
	.type la_fpu_restore, @function
la_fpu_restore:
	.irp fr,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30,31
	fld.d	$f\fr, $a0, (8 * \fr)
	.endr
	.irp cc,0,1,2,3,4,5,6,7
	ld.bu	$t0, $a0, (LA_FPU_FCC_OFFSET + \cc)
	movgr2cf $fcc\cc, $t0
	.endr
	ld.w	$t0, $a0, LA_FPU_FCSR_OFFSET
	movgr2fcsr $fcsr0, $t0
	ret
	.size la_fpu_restore, . - la_fpu_restore
