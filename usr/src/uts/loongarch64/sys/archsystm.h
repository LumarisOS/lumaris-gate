#ifndef _SYS_ARCHSYSTM_H
#define	_SYS_ARCHSYSTM_H

#include <sys/spl.h>

#if defined(_KERNEL) && !defined(_ASM) && !defined(__ASSEMBLER__)
#include <sys/regset.h>

extern greg_t getfp(void);
extern greg_t getuserpc(void);
extern _Noreturn void la_user_access_fault(void);
#endif

#endif
