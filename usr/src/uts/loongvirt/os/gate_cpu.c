#include <sys/cap_util.h>
#include <sys/cpu_pm.h>
#include <sys/cpuvar.h>
#include <sys/disp.h>
#include <sys/errno.h>
#include <sys/pghw.h>
#include <sys/sysmacros.h>
#include <sys/systm.h>

uint_t cp_haltset_fanout;

void
cmp_set_nosteal_interval(void)
{
	nosteal_nsec = 0;
}

int
pg_plat_hw_shared(cpu_t *cpu, pghw_type_t hw)
{
	(void) cpu;
	(void) hw;
	return (0);
}

int
pg_plat_cpus_share(cpu_t *first, cpu_t *second, pghw_type_t hw)
{
	(void) first;
	(void) second;
	(void) hw;
	return (-1);
}

id_t
pg_plat_hw_instance_id(cpu_t *cpu, pghw_type_t hw)
{
	(void) cpu;
	(void) hw;
	return (-1);
}

pghw_type_t
pg_plat_hw_rank(pghw_type_t first, pghw_type_t second)
{
	return (MIN(first, second));
}

pg_cmt_policy_t
pg_plat_cmt_policy(pghw_type_t hw)
{
	(void) hw;
	return (CMT_NO_POLICY);
}

id_t
pg_plat_get_core_id(cpu_t *cpu)
{
	return (cpu->cpu_m.mcpu_coreid);
}

id_t
cpupm_plat_domain_id(cpu_t *cpu, cpupm_dtype_t type)
{
	(void) cpu;
	(void) type;
	return (CPUPM_NO_DOMAIN);
}

uint_t
cpupm_plat_state_enumerate(cpu_t *cpu, cpupm_dtype_t type, cpupm_state_t *states)
{
	(void) cpu;
	(void) type;
	(void) states;
	return (0);
}

int
cpupm_plat_change_state(cpu_t *cpu, cpupm_state_t *state)
{
	(void) cpu;
	(void) state;
	return (-1);
}

int
cpu_disable_intr(cpu_t *cpu)
{
	VERIFY(cpu->cpu_id == 0);
	return (EBUSY);
}

void
cpu_enable_intr(cpu_t *cpu)
{
	VERIFY(cpu->cpu_id == 0);
	cpu->cpu_flags |= CPU_ENABLE;
}

int
mp_cpu_poweron(cpu_t *cpu)
{
	(void) cpu;
	return (ENOTSUP);
}

int
mp_cpu_start(cpu_t *cpu)
{
	return (cpu->cpu_id == 0 ? 0 : ENOTSUP);
}

int
mp_cpu_stop(cpu_t *cpu)
{
	VERIFY(cpu->cpu_id == 0);
	return (EBUSY);
}

void
mp_cpu_faulted_enter(cpu_t *cpu)
{
	VERIFY(cpu->cpu_id == 0);
}

void
mp_cpu_faulted_exit(cpu_t *cpu)
{
	VERIFY(cpu->cpu_id == 0);
}

void
mach_cpu_pause(volatile char *safe)
{
	__atomic_store_n(safe, PAUSE_WAIT, __ATOMIC_RELEASE);
	while (__atomic_load_n(safe, __ATOMIC_ACQUIRE) != PAUSE_IDLE)
		;
}

void
poke_cpu(int cpuid)
{
	VERIFY(cpuid == CPU->cpu_id);
}

void
set_idle_cpu(int cpuid)
{
	VERIFY(cpuid == CPU->cpu_id);
}

void
unset_idle_cpu(int cpuid)
{
	VERIFY(cpuid == CPU->cpu_id);
}

void
cu_init(void)
{
}

void
cu_pg_update(pghw_t *pg)
{
	(void) pg;
}

void
kcpc_passivate(void)
{
	VERIFY(curthread->t_cpc_ctx == NULL && curthread->t_cpc_set == NULL);
}

void
get_cpu_mstate(cpu_t *cpu, hrtime_t *times)
{
	hrtime_t intr[NCMSTATES];
	hrtime_t now = gethrtime_unscaled();
	uint16_t generation = cpu->cpu_mstate_gen;
	hrtime_t start;
	uint16_t state;

	membar_consumer();
	start = cpu->cpu_mstate_start;
	state = cpu->cpu_mstate;
	for (int index = 0; index < NCMSTATES; index++) {
		times[index] = cpu->cpu_acct[index];
		intr[index] = cpu->cpu_intracct[index];
	}
	membar_consumer();
	if (generation != 0 && generation == cpu->cpu_mstate_gen && now > start)
		times[state] += now - start;

	for (int index = 0; index < NCMSTATES; index++) {
		if (index == CMS_SYSTEM)
			continue;
		hrtime_t charged = MIN(times[index], intr[index]);

		times[index] -= charged;
		times[CMS_SYSTEM] += charged;
	}
	for (int index = 0; index < NCMSTATES; index++)
		scalehrtime(&times[index]);
}
