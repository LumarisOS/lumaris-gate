#include <sys/lgrp.h>
#include <sys/memlist.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>

struct lgrp_stats lgrp_stats[1];
int max_mem_nodes = 1;

void
lgrp_plat_init(lgrp_init_stages_t stage)
{
	if (stage == LGRP_INIT_STAGE3)
		lgrp_config(LGRP_CONFIG_MEM_ADD, 0, LGRP_DEFAULT_HANDLE);
}

lgrp_t *
lgrp_plat_alloc(lgrp_id_t id)
{
	(void) id;
	return (NULL);
}

void
lgrp_plat_config(lgrp_config_flag_t flag, uintptr_t arg)
{
	(void) flag;
	(void) arg;
}

lgrp_handle_t
lgrp_plat_cpu_to_hand(processorid_t id)
{
	(void) id;
	return (LGRP_DEFAULT_HANDLE);
}

lgrp_handle_t
lgrp_plat_pfn_to_hand(pfn_t pfn)
{
	(void) pfn;
	return (LGRP_DEFAULT_HANDLE);
}

int
lgrp_plat_max_lgrps(void)
{
	return (1);
}

pgcnt_t
lgrp_plat_mem_size(lgrp_handle_t handle, lgrp_mem_query_t query)
{
	extern struct memlist *phys_install;
	pgcnt_t installed = 0;

	if (handle != LGRP_DEFAULT_HANDLE)
		return (0);

	switch (query) {
	case LGRP_MEM_SIZE_FREE:
		return (freemem);
	case LGRP_MEM_SIZE_AVAIL:
		return (physmem);
	case LGRP_MEM_SIZE_INSTALL:
		for (const struct memlist *span = phys_install; span != NULL;
		    span = span->ml_next)
			installed += btop(span->ml_size);
		return (installed);
	default:
		return (0);
	}
}

int
lgrp_plat_latency(lgrp_handle_t from, lgrp_handle_t to)
{
	(void) from;
	(void) to;
	return (0);
}

lgrp_handle_t
lgrp_plat_root_hand(void)
{
	return (LGRP_DEFAULT_HANDLE);
}
