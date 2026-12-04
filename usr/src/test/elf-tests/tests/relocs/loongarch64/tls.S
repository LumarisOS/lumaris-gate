	.section .tdata,"awT",@progbits
	.p2align 3
	.dword 0
	.type tls_local, @tls_object
tls_local:
	.dword 17
	.size tls_local, .-tls_local

	.globl tls_export
	.type tls_export, @tls_object
tls_export:
	.dword 29
	.size tls_export, .-tls_export

	.text
	.globl tls_references
	.type tls_references, @function
tls_references:
	la.tls.gd $a0, tls_local
	la.tls.ld $a1, tls_local
#ifdef TLS_INVALID_LD
	la.tls.ld $a2, tls_export
#else
	la.tls.gd $a2, tls_export
#endif
	la.tls.ie $a3, tls_local
	jirl $zero, $ra, 0
	.size tls_references, .-tls_references
