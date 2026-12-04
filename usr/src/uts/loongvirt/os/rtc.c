#include <sys/clock.h>
#include <sys/la_boot.h>

#define	LA_RTC_BASE	0x100d0100UL
#define	LA_TOY_WRITE0	0x24
#define	LA_TOY_WRITE1	0x28
#define	LA_TOY_READ0	0x2c
#define	LA_TOY_READ1	0x30
#define	LA_RTC_CTRL	0x40
#define	LA_TOY_ENABLE	((1U << 11) | (1U << 8))

static volatile uint32_t *const la_rtc =
    (volatile uint32_t *)(LA_DMW_UNCACHED | LA_RTC_BASE);

static void
la_rtc_enable(void)
{
	uint32_t ctrl = la_rtc[LA_RTC_CTRL / sizeof (uint32_t)];

	if ((ctrl & LA_TOY_ENABLE) != LA_TOY_ENABLE)
		la_rtc[LA_RTC_CTRL / sizeof (uint32_t)] = ctrl | LA_TOY_ENABLE;
}

boolean_t
la_rtc_read(todinfo_t *tod)
{
	static const uint8_t month_days[] = {
		31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31
	};
	uint32_t year, date, days;

	la_rtc_enable();
	for (uint_t attempt = 0; attempt < 3; attempt++) {
		year = la_rtc[LA_TOY_READ1 / sizeof (uint32_t)];
		date = la_rtc[LA_TOY_READ0 / sizeof (uint32_t)];
		if (year != la_rtc[LA_TOY_READ1 / sizeof (uint32_t)])
			continue;
		tod->tod_year = year;
		tod->tod_month = date >> 26;
		tod->tod_day = (date >> 21) & 0x1f;
		tod->tod_hour = (date >> 16) & 0x1f;
		tod->tod_min = (date >> 10) & 0x3f;
		tod->tod_sec = (date >> 4) & 0x3f;
		tod->tod_dow = 0;
		if (year < 70 || year > 199 || tod->tod_month < 1 ||
		    tod->tod_month > 12 || tod->tod_hour > 23 ||
		    tod->tod_min > 59 || tod->tod_sec > 59)
			return (B_FALSE);
		days = month_days[tod->tod_month - 1];
		if (tod->tod_month == 2 && year % 4 == 0)
			days++;
		return (tod->tod_day >= 1 && (uint_t)tod->tod_day <= days);
	}
	return (B_FALSE);
}

void
la_rtc_write(const todinfo_t *tod)
{
	uint32_t date = ((uint32_t)tod->tod_month << 26) |
	    ((uint32_t)tod->tod_day << 21) | ((uint32_t)tod->tod_hour << 16) |
	    ((uint32_t)tod->tod_min << 10) | ((uint32_t)tod->tod_sec << 4);

	la_rtc_enable();
	la_rtc[LA_TOY_WRITE0 / sizeof (uint32_t)] = date;
	la_rtc[LA_TOY_WRITE1 / sizeof (uint32_t)] = tod->tod_year;
}
