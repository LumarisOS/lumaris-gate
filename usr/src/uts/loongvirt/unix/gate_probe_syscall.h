#ifndef _GATE_PROBE_SYSCALL_H
#define _GATE_PROBE_SYSCALL_H

#include <sys/syscall.h>

#define	GATE_PROBE_UID	1001
#define	GATE_PROBE_GID	1002
#define	GATE_PROBE_GROUP	1003

static inline long
gate_call5(long number, long arg0, long arg1, long arg2, long arg3,
    long arg4, long *result2)
{
	register long first __asm__("$a0") = arg0;
	register long second __asm__("$a1") = arg1;
	register long third __asm__("$a2") = arg2;
	register long fourth __asm__("$a3") = arg3;
	register long fifth __asm__("$a4") = arg4;
	register long status __asm__("$t0") = number;
	register long error __asm__("$t1");

	__asm__ volatile ("syscall 0" : "+r" (first), "+r" (second),
	    "+r" (status), "=r" (error) : "r" (third), "r" (fourth),
	    "r" (fifth) : "memory");
	if (result2 != 0)
		*result2 = second;
	return (status == 0 ? first : -error);
}

static inline long
gate_call4(long number, long arg0, long arg1, long arg2, long arg3,
    long *result2)
{
	return (gate_call5(number, arg0, arg1, arg2, arg3, 0, result2));
}

static inline long
gate_call(long number, long arg0, long arg1, long arg2, long *result2)
{
	return (gate_call4(number, arg0, arg1, arg2, 0, result2));
}

#endif
