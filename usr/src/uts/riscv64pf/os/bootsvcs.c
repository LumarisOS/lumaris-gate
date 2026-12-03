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
 */

#include <sys/types.h>
#include <sys/bootsvcs.h>
#include <sys/consdev.h>
#include <sys/csr.h>
#include <sys/sbi.h>
#include <sys/vnode.h>
#include <sys/sunddi.h>
#include <sys/sunldi.h>
#include <sys/consconfig_dacf.h>

static int pending_input = -1;

static int
_getchar(void)
{
	int character = pending_input;

	if (character < 0)
		return (sbi_console_getchar());
	pending_input = -1;
	return (character);
}

static void _putchar(int c)
{
	sbi_console_putchar(c);
}

static int
_ischar(void)
{
	if (pending_input < 0)
		pending_input = sbi_console_getchar();
	return (pending_input >= 0);
}

static void _reset(bool poff) __NORETURN;
static void _reset(bool poff)
{
	if (poff)
		sbi_system_reset(SBI_SRST_RESET_TYPE_SHUTDOWN, SBI_SRST_RESET_REASON_NONE);
	else
		sbi_system_reset(SBI_SRST_RESET_TYPE_COLD_REBOOT, SBI_SRST_RESET_REASON_NONE);
	for (;;) {}
}

static struct boot_syscalls _sysp =
{
	.bsvc_getchar = _getchar,
	.bsvc_putchar = _putchar,
	.bsvc_ischar = _ischar,
	.bsvc_reset = _reset,
};

struct boot_syscalls *sysp = &_sysp;

static int
console_getchar(void)
{
	cons_polledio_t *console = cons_polledio;
	uint64_t status = csr_read_clear_sstatus(SSR_SIE);
	int character = console->cons_polledio_getchar(
	    console->cons_polledio_argument);

	if (status & SSR_SIE)
		csr_set_sstatus(SSR_SIE);
	return (character);
}

static void
console_putchar(int character)
{
	cons_polledio_t *console = cons_polledio;
	uint64_t status = csr_read_clear_sstatus(SSR_SIE);

	console->cons_polledio_putchar(console->cons_polledio_argument,
	    character);
	if (status & SSR_SIE)
		csr_set_sstatus(SSR_SIE);
}

static int
console_ischar(void)
{
	cons_polledio_t *console = cons_polledio;
	uint64_t status = csr_read_clear_sstatus(SSR_SIE);
	boolean_t available = console->cons_polledio_ischar(
	    console->cons_polledio_argument);

	if (status & SSR_SIE)
		csr_set_sstatus(SSR_SIE);
	return (available);
}

void
prom_io_use_kernel(void)
{
	static struct boot_syscalls kernel_services;
	cons_polledio_t *console = cons_polledio;

	if (console == NULL)
		return;

	kernel_services = _sysp;
	if (console->cons_polledio_getchar != NULL &&
	    console->cons_polledio_ischar != NULL) {
		kernel_services.bsvc_getchar = console_getchar;
		kernel_services.bsvc_ischar = console_ischar;
	}
	if (console->cons_polledio_putchar != NULL)
		kernel_services.bsvc_putchar = console_putchar;
	sysp = &kernel_services;
}

