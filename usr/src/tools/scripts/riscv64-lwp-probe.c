#define __EXTENSIONS__ 1
#include <sys/lwp.h>
#include <sys/processor.h>
#include <sys/syscall.h>
#include <sys/ucontext.h>
#include <sys/types.h>
#include <fcntl.h>

static ucontext_t context;
static unsigned char worker_stack[65536] __attribute__((aligned(16)));
static int exchange;
static int console;

static long
call(long number, long first, long second, long third, long fourth)
{
	register long arg0 __asm__("a0") = first;
	register long arg1 __asm__("a1") = second;
	register long arg2 __asm__("a2") = third;
	register long arg3 __asm__("a3") = fourth;
	register long code __asm__("t0") = number;
	register long error __asm__("t1");

	__asm__ volatile ("ecall" : "+r" (arg0), "+r" (arg1), "+r" (code),
	    "=r" (error) :
	    "r" (arg2), "r" (arg3) : "memory");
	return (code == 0 ? arg0 : -error);
}

#define MESSAGE(text) ((void) call(SYS_write, console, (long)(text), \
    sizeof (text) - 1, 0))

static void
park(void)
{
	for (;;)
		(void) call(SYS_pause, 0, 0, 0, 0);
}

static void
worker(void)
{
	processorid_t binding = PBIND_NONE;

	if (call(SYS_processor_bind, P_LWPID, P_MYID, PBIND_QUERY,
	    (long)&binding) == 0 && binding == 1 &&
	    __atomic_load_n(&exchange, __ATOMIC_ACQUIRE) == 41)
		__atomic_store_n(&exchange, 42, __ATOMIC_RELEASE);

	(void) call(SYS_lwp_exit, 0, 0, 0, 0);
	park();
}

void
_start(void)
{
	processorid_t binding = PBIND_NONE;
	id_t child = 0;
	id_t waited = 0;

	console = call(SYS_openat, AT_FDCWD, (long)"/dev/console", O_WRONLY, 0);
	if (console < 0)
		console = call(SYS_openat, AT_FDCWD,
		    (long)"/devices/pseudo/cn@0:console", O_WRONLY, 0);
	if (console < 0)
		park();
	MESSAGE("RV64 LWP test PID 1 started\n");
	if (call(SYS_processor_bind, P_LWPID, P_MYID, 0, 0) != 0 ||
	    call(SYS_processor_bind, P_LWPID, P_MYID, PBIND_QUERY,
	    (long)&binding) != 0 || binding != 0) {
		MESSAGE("RV64 LWP bind to CPU 0 failed\n");
		park();
	}

	context.uc_flags = UC_CPU;
	context.uc_stack.ss_sp = worker_stack;
	context.uc_stack.ss_size = sizeof (worker_stack);
	context.uc_mcontext.gregs[REG_PC] = (greg_t)worker;
	context.uc_mcontext.gregs[REG_SP] =
	    (greg_t)(worker_stack + sizeof (worker_stack));
	const long created = call(SYS_lwp_create, (long)&context, LWP_SUSPENDED,
	    (long)&child, 0);
	if (created <= 0 || created != child) {
		MESSAGE("RV64 suspended LWP creation failed\n");
		park();
	}

	__atomic_store_n(&exchange, 41, __ATOMIC_RELEASE);
	if (call(SYS_processor_bind, P_LWPID, child, 1, 0) != 0) {
		MESSAGE("RV64 LWP bind to CPU 1 failed\n");
		park();
	}
	if (call(SYS_lwp_continue, child, 0, 0, 0) != 0) {
		MESSAGE("RV64 LWP continue failed\n");
		park();
	}
	if (call(SYS_lwp_wait, child, (long)&waited, 0, 0) != 0 ||
	    waited != child || __atomic_load_n(&exchange, __ATOMIC_ACQUIRE) != 42) {
		MESSAGE("RV64 cross-CPU LWP exchange failed\n");
		park();
	}
	MESSAGE("RV64 cross-CPU LWP exchange and join passed\n");
	park();
}
