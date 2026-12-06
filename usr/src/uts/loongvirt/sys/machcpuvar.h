#ifndef _SYS_MACHCPUVAR_H
#define	_SYS_MACHCPUVAR_H

#if !defined(_ASM) && !defined(__ASSEMBLER__)
#include <sys/types.h>
#include <sys/machlock.h>

struct machcpu {
	uint32_t mcpu_coreid;
	int mcpu_pri;
	uintptr_t mcpu_switch_stack;
	void (*mcpu_timer_handler)(void);
	void (*mcpu_softint_handler)(int);
	hrtime_t mcpu_intrstat[PIL_MAX + 1];
	uint32_t mcpu_periodic_pending;
	uint32_t mcpu_soft_pending;
	uint64_t mcpu_tlb_request;
	uint64_t mcpu_tlb_ack;
	void (*mcpu_xcall_func)(void *);
	void *mcpu_xcall_arg;
	uint_t mcpu_xcall_state;
};
#endif

#endif
