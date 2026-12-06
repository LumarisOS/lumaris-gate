#ifndef _SYS_ASM_LINKAGE_H
#define	_SYS_ASM_LINKAGE_H

#include <sys/stack.h>

#ifdef _ASM

#define	CPTRSHIFT	3
#define	CLONGSHIFT	3
#define	CPTRSIZE	(1 << CPTRSHIFT)
#define	CLONGSIZE	(1 << CLONGSHIFT)
#define	CPTRMASK	(CPTRSIZE - 1)
#define	CLONGMASK	(CLONGSIZE - 1)

#define	ANSI_PRAGMA_WEAK(sym, stype)	ANSI_PRAGMA_WEAK2(_##sym, sym, stype)
#define	ANSI_PRAGMA_WEAK2(alias, sym, stype)	\
	.weak	alias;				\
	.type	alias, @stype;			\
	.set	alias, sym

#define	ALTENTRY(name)		\
	.globl	name;		\
	.type	name, @function;	\
name:

#define	ENTRY(name)		\
	.text;			\
	.p2align 2;		\
	ALTENTRY(name)

#define	ENTRY_NP(name)		ENTRY(name)
#define	ENTRY2(first, second)	ENTRY(first); ALTENTRY(second)
#define	SET_SIZE(name)		.size name, . - name

#endif
#endif
