#include <sys/atomic.h>
#include <sys/clock.h>
#include <sys/cmn_err.h>
#include <sys/spl.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>

volatile timestruc_t hrestime;
hrtime_t hres_last_tick;
int64_t timedelta;
int64_t hrestime_adj;
uint_t adj_shift = ADJ_SHIFT;

static uint32_t hres_seq;

extern void tod_set_prev(timestruc_t);

int
hr_clock_lock(void)
{
	int pil = spl8();
	uint32_t seq;

	for (;;) {
		seq = __atomic_load_n(&hres_seq, __ATOMIC_RELAXED);
		if ((seq & 1) == 0 && __atomic_compare_exchange_n(&hres_seq,
		    &seq, seq + 1, B_FALSE, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
			break;
	}
	return (pil);
}

void
hr_clock_unlock(int pil)
{
	(void) __atomic_add_fetch(&hres_seq, 1, __ATOMIC_RELEASE);
	splx(pil);
}

static int64_t
la_time_adjust(hrtime_t elapsed, int64_t remaining)
{
	int64_t limit = elapsed >> adj_shift;

	return (MAX(-limit, MIN(remaining, limit)));
}

static void
la_hres_read(timespec_t *ts, boolean_t interpolate)
{
	uint32_t seq;
	int64_t nsec;

	for (;;) {
		seq = __atomic_load_n(&hres_seq, __ATOMIC_ACQUIRE);
		if ((seq & 1) != 0)
			continue;
		ts->tv_sec = hrestime.tv_sec;
		nsec = hrestime.tv_nsec;
		if (interpolate) {
			hrtime_t last = hres_last_tick;
			hrtime_t elapsed = gethrtime() - last;

			if (elapsed > 0)
				nsec += elapsed + la_time_adjust(elapsed, hrestime_adj);
		}
		membar_consumer();
		if (__atomic_load_n(&hres_seq, __ATOMIC_RELAXED) == seq)
			break;
	}
	ts->tv_sec += nsec / NANOSEC;
	ts->tv_nsec = nsec % NANOSEC;
}

void
gethrestime(timespec_t *ts)
{
	la_hres_read(ts, B_TRUE);
}

time_t
gethrestime_sec(void)
{
	timespec_t ts;

	gethrestime(&ts);
	return (ts.tv_sec);
}

void
gethrestime_lasttick(timespec_t *ts)
{
	la_hres_read(ts, B_FALSE);
}

boolean_t
la_hres_tick(void)
{
	int pil = hr_clock_lock();
	hrtime_t now = gethrtime();
	hrtime_t elapsed = now - hres_last_tick;
	int64_t adj = la_time_adjust(elapsed, timedelta);
	int64_t nsec = hrestime.tv_nsec + elapsed + adj;

	hres_last_tick = now;
	timedelta -= adj;
	hrestime_adj = timedelta;
	if (nsec >= NANOSEC)
		hrestime.tv_sec += nsec / NANOSEC;
	hrestime.tv_nsec = nsec % NANOSEC;
	hr_clock_unlock(pil);
	return (nsec >= NANOSEC);
}

void
la_hres_init(void)
{
	todinfo_t tod;
	int pil;
	time_t seconds = 0;

	mutex_enter(&tod_lock);
	if (la_rtc_read(&tod))
		seconds = tod_to_utc(tod);
	else
		cmn_err(CE_WARN, "LoongArch RTC has no valid boot time");
	pil = hr_clock_lock();
	hres_last_tick = gethrtime();
	hrestime.tv_sec = seconds;
	hrestime.tv_nsec = 0;
	hr_clock_unlock(pil);
	mutex_exit(&tod_lock);
}

timestruc_t
tod_get(void)
{
	todinfo_t tod;
	timestruc_t ts = { 0 };

	ASSERT(MUTEX_HELD(&tod_lock));
	if (la_rtc_read(&tod)) {
		ts.tv_sec = tod_to_utc(tod);
	} else {
		tod_status_set(TOD_GET_FAILED);
		gethrestime(&ts);
	}
	ts.tv_sec = tod_validate(ts.tv_sec);
	return (ts);
}

void
tod_set(timestruc_t ts)
{
	todinfo_t tod;

	ASSERT(MUTEX_HELD(&tod_lock));
	if (ts.tv_sec < 0 || ts.tv_sec >= 4102444800LL)
		return;
	tod = utc_to_tod(ts.tv_sec);
	tod_set_prev(ts);
	la_rtc_write(&tod);
	tod_status_set(TOD_SET_DONE);
}

void
plat_tod_fault(enum tod_fault_type fault)
{
	(void) fault;
}
