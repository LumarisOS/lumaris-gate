#ifndef _SYS_LA_THREAD_H
#define	_SYS_LA_THREAD_H

#define	LA_THREAD_ARG		0
#define	LA_THREAD_LEN		8
#define	LA_THREAD_PROC		16
#define	LA_THREAD_FRAME_SIZE	32

#if defined(_KERNEL) && !defined(_ASM) && !defined(__ASSEMBLER__)
#include <sys/types.h>

struct _kthread;
typedef void la_switch_func_t(struct _kthread *, struct _kthread *, uint64_t);

extern _Noreturn void la_switch_stack(struct _kthread *, uintptr_t,
    la_switch_func_t *, struct _kthread *, struct _kthread *, uint64_t);
extern void la_call_on_stack(uintptr_t, void (*)(void));
#endif

#endif
