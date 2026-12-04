#include <sys/la_platform.h>
#include <sys/systm.h>

int callout_init_done;

timeout_id_t
timeout(void (*func)(void *), void *arg, clock_t ticks)
{
	(void) func;
	(void) arg;
	(void) ticks;
	la_boot_fail("timeout before callout initialization");
}
