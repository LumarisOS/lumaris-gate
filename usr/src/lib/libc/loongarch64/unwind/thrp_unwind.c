#include "thr_uberdata.h"
#include <dlfcn.h>
#include <unwind.h>

typedef struct loongarch_unwind {
	struct _Unwind_Exception exception;
	_Unwind_Word (*get_cfa)(struct _Unwind_Context *);
} loongarch_unwind_t;

static void __NORETURN
finish_unwind(void)
{
	ulwp_t *self = curthread;
	__cleanup_t *head;

	while ((head = self->ul_clnup_hdr) != NULL) {
		self->ul_clnup_hdr = head->next;
		head->func(head->arg);
	}
	_thrp_exit();
	thr_panic("_thrp_unwind(): _thrp_exit() returned");
}

static void
unwind_caught(_Unwind_Reason_Code reason __unused,
    struct _Unwind_Exception *exception __unused)
{
	thr_panic("pthread cancellation unwind was caught");
}

static _Unwind_Reason_Code
unwind_stop(int version __unused, _Unwind_Action actions,
    _Unwind_Exception_Class class __unused,
    struct _Unwind_Exception *exception __unused,
    struct _Unwind_Context *context, void *arg)
{
	loongarch_unwind_t *state = arg;
	ulwp_t *self = curthread;
	__cleanup_t *head;
	uintptr_t cfa;

	if (actions & _UA_END_OF_STACK) {
		free(state);
		finish_unwind();
	}
	cfa = state->get_cfa(context);
	while ((head = self->ul_clnup_hdr) != NULL && (uintptr_t)head < cfa) {
		self->ul_clnup_hdr = head->next;
		head->func(head->arg);
	}
	return (_URC_NO_REASON);
}

void
_thrp_unwind(void *arg __unused)
{
	_Unwind_Reason_Code (*force_unwind)(struct _Unwind_Exception *,
	    _Unwind_Stop_Fn, void *);
	_Unwind_Word (*get_cfa)(struct _Unwind_Context *);
	loongarch_unwind_t *state;

	if (curthread->ul_unwind &&
	    (force_unwind = dlsym(RTLD_PROBE, "_Unwind_ForcedUnwind")) != NULL &&
	    (get_cfa = dlsym(RTLD_PROBE, "_Unwind_GetCFA")) != NULL &&
	    (state = calloc(1, sizeof (*state))) != NULL) {
		state->exception.exception_cleanup = unwind_caught;
		state->get_cfa = get_cfa;
		(void) force_unwind(&state->exception, unwind_stop, state);
		free(state);
	}
	finish_unwind();
}
