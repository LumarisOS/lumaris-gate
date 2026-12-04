#include <sys/auxv.h>
#include <sys/link.h>
#include <sys/syscall.h>

	.text
	.p2align 2
	.globl	_rt_boot
	.type	_rt_boot, @function
	.hidden	_rt_boot, _setup, atexit_fini, rtld_loongarch64_self_relocate
_rt_boot:
	.cfi_startproc
	.cfi_undefined 1
	ld.d	$t1, $sp, 0
	addi.d	$t0, $sp, 8
	addi.d	$sp, $sp, -EB_MAX_SIZE64
	.cfi_def_cfa_offset EB_MAX_SIZE64
	li.w	$t2, EB_ARGV
	st.d	$t2, $sp, 0
	st.d	$t0, $sp, 8
	slli.d	$t1, $t1, 3
	add.d	$t0, $t0, $t1
	addi.d	$t0, $t0, 8
	li.w	$t2, EB_ENVP
	st.d	$t2, $sp, 16
	st.d	$t0, $sp, 24
1:	ld.d	$t1, $t0, 0
	addi.d	$t0, $t0, 8
	bnez	$t1, 1b
	li.w	$t2, EB_AUXV
	st.d	$t2, $sp, 32
	st.d	$t0, $sp, 40
	li.w	$t2, AT_BASE
2:	ld.d	$t1, $t0, 0
	beqz	$t1, .Lboot_error
	beq	$t1, $t2, 3f
	addi.d	$t0, $t0, 16
	b	2b
3:	ld.d	$a0, $t0, 8
	li.w	$t2, EB_LDSO_BASE
	st.d	$t2, $sp, 48
	st.d	$a0, $sp, 56
	st.d	$zero, $sp, 64
	st.d	$zero, $sp, 72
	la.local $a1, _DYNAMIC
	bl	rtld_loongarch64_self_relocate
	beqz	$a0, .Lboot_error
	move	$a0, $sp
	la.local $a1, _DYNAMIC
	bl	_setup
	beqz	$a0, .Lboot_error
	la.local $a2, atexit_fini
	addi.d	$sp, $sp, EB_MAX_SIZE64
	.cfi_def_cfa_offset 0
	move	$fp, $zero
	move	$ra, $zero
	jr	$a0
.Lboot_error:
	li.w	$a0, 127
	li.w	$t0, SYS_exit
	syscall	0
	break	0
	.cfi_endproc
	.size	_rt_boot, . - _rt_boot

	.section .note.GNU-stack,"",@progbits
