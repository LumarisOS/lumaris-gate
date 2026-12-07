/*
 * CDDL HEADER START
 *
 * The contents of this file are subject to the terms of the
 * Common Development and Distribution License (the "License").
 * You may not use this file except in compliance with the License.
 *
 * You can obtain a copy of the license at usr/src/OPENSOLARIS.LICENSE
 * or http://www.opensolaris.org/os/licensing.
 * See the License for the specific language governing permissions
 * and limitations under the License.
 *
 * When distributing Covered Code, include this CDDL HEADER in each
 * file and include the License file at usr/src/OPENSOLARIS.LICENSE.
 * If applicable, add the following below this CDDL HEADER, with the
 * fields enclosed by brackets "[]" replaced with your own identifying
 * information: Portions Copyright [yyyy] [name of copyright owner]
 *
 * CDDL HEADER END
 */

/*
 * Copyright 2017 Hayashi Naoyuki
 * Copyright 2010 Sun Microsystems, Inc.  All rights reserved.
 * Use is subject to license terms.
 */

/*	Copyright (c) 1990, 1991 UNIX System Laboratories, Inc.	*/
/*	Copyright (c) 1984, 1986, 1987, 1988, 1989, 1990 AT&T	*/
/*	  All Rights Reserved  	*/

#include <sys/param.h>
#include <sys/time.h>
#include <sys/systm.h>
#include <sys/archsystm.h>
#include <sys/lockstat.h>

#include <sys/clock.h>
#include <sys/debug.h>
#include <sys/promif.h>
#include <sys/smp_impldefs.h>
#include <sys/rtc.h>
#include <sys/vmem.h>
#include <vm/as.h>
#include <vm/hat.h>

/*
 * This file contains all generic part of clock and timer handling.
 * Specifics are now in separate files and may be overridden by TOD
 * modules.
 */
tod_ops_t tod_ops;
char *tod_module_name;		/* Settable in /etc/system */

extern void tod_set_prev(timestruc_t);
extern void *device_arena_alloc(size_t, int);

#define	GOLDFISH_RTC_TIME_LOW	0
#define	GOLDFISH_RTC_TIME_HIGH	1

static volatile uint32_t *goldfish_rtc;

static timestruc_t
goldfish_tod_get(void)
{
	uint32_t low = goldfish_rtc[GOLDFISH_RTC_TIME_LOW];
	__asm__ __volatile__("fence i, i" ::: "memory");
	uint64_t ns = ((uint64_t)goldfish_rtc[GOLDFISH_RTC_TIME_HIGH] << 32) |
	    low;

	return ((timestruc_t){ .tv_sec = ns / NANOSEC,
	    .tv_nsec = ns % NANOSEC });
}

static void
goldfish_tod_set(timestruc_t ts)
{
	uint64_t ns = (uint64_t)ts.tv_sec * NANOSEC + ts.tv_nsec;

	goldfish_rtc[GOLDFISH_RTC_TIME_HIGH] = ns >> 32;
	__asm__ __volatile__("fence o, o" ::: "memory");
	goldfish_rtc[GOLDFISH_RTC_TIME_LOW] = (uint32_t)ns;
}

static void
goldfish_tod_probe(pnode_t node, void *arg)
{
	uint64_t *base = arg;
	uint64_t addr;
	char status[sizeof ("okay")];
	int len;

	if (*base != 0 || !prom_is_compatible(node, "google,goldfish-rtc"))
		return;
	len = prom_getproplen(node, "status");
	if (len >= 0 && (len > sizeof (status) ||
	    prom_getprop(node, "status", status) != len ||
	    !((len == sizeof ("okay") &&
	    bcmp(status, "okay", sizeof ("okay")) == 0) ||
	    (len == sizeof ("ok") && bcmp(status, "ok", sizeof ("ok")) == 0))))
		return;
	if (prom_get_reg_address(node, 0, &addr) == 0 &&
	    (addr & (sizeof (uint32_t) - 1)) == 0 &&
	    (addr & MMU_PAGEOFFSET) <= MMU_PAGESIZE - 2 * sizeof (uint32_t))
		*base = addr;
}

void
riscv_tod_init(void)
{
	uint64_t base = 0;
	caddr_t page;

	prom_walk(goldfish_tod_probe, &base);
	if (base == 0)
		return;

	page = device_arena_alloc(MMU_PAGESIZE, VM_SLEEP);
	hat_devload(kas.a_hat, page, MMU_PAGESIZE, mmu_btop(base),
	    PROT_READ | PROT_WRITE | HAT_STRICTORDER, HAT_LOAD_LOCK);
	goldfish_rtc = (volatile uint32_t *)(page + (base & MMU_PAGEOFFSET));
	tod_ops.tod_get = goldfish_tod_get;
	tod_ops.tod_set = goldfish_tod_set;
}

void
tod_set(timestruc_t ts)
{
	ASSERT(MUTEX_HELD(&tod_lock));

	if (tod_ops.tod_set) {
		tod_set_prev(ts);		/* for tod_validate() */
		TODOP_SET(tod_ops, ts);
		tod_status_set(TOD_SET_DONE);	/* TOD was modified */
	}
}

timestruc_t
tod_get(void)
{
	timestruc_t ts;

	ASSERT(MUTEX_HELD(&tod_lock));

	if (tod_ops.tod_get) {
		ts = TODOP_GET(tod_ops);
	} else {
		gethrestime(&ts);
	}
	ts.tv_sec = tod_validate(ts.tv_sec);
	return (ts);
}

int
hr_clock_lock(void)
{
	ushort_t s;

	CLOCK_LOCK(&s);
	return (s);
}

void
hr_clock_unlock(int s)
{
	CLOCK_UNLOCK(s);
}

/*
 * Support routines for horrid GMT lag handling
 */

static time_t gmt_lag;		/* offset in seconds of gmt to local time */

void
sgmtl(time_t arg)
{
	gmt_lag = arg;
}

time_t
ggmtl(void)
{
	return (gmt_lag);
}
