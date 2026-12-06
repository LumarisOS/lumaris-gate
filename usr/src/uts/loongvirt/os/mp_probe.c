#include <sys/cmn_err.h>
#include <sys/la_cpu.h>
#include <sys/la_mmu.h>
#include <sys/la_mp_probe.h>
#include <sys/la_platform.h>
#include <sys/systm.h>

#define	ACPI_HEADER_SIZE	36
#define	ACPI_MADT_HEADER_SIZE	44
#define	ACPI_MADT_CORE_PIC	0x11
#define	ACPI_CORE_PIC_V1_SIZE	15
#define	ACPI_CORE_ENABLED	1U
#define	ACPI_MAX_TABLE_SIZE	(1U << 20)

static unsigned int boot_core;
static unsigned int num_cores;
static boolean_t cores[LA_CPUID_MASK + 1];
static uint64_t probe_entry_pa;
uint32_t la_mp_probe_state[LA_CPUID_MASK + 1];
extern void la_mp_probe_entry(void);
extern memlist_t *phys_install;

static uint32_t
la_acpi_u32(const uint8_t *data)
{
	return ((uint32_t)data[0] | (uint32_t)data[1] << 8 |
	    (uint32_t)data[2] << 16 | (uint32_t)data[3] << 24);
}

static uint64_t
la_acpi_u64(const uint8_t *data)
{
	return ((uint64_t)la_acpi_u32(data) | (uint64_t)la_acpi_u32(data + 4) << 32);
}

static boolean_t
la_acpi_checksum(const uint8_t *data, size_t size)
{
	uint8_t sum = 0;

	for (size_t index = 0; index < size; index++)
		sum += data[index];
	return (sum == 0);
}

static const uint8_t *
la_acpi_map(uint64_t address, uint32_t size)
{
	for (const memlist_t *span = phys_install; span != NULL;
	    span = span->ml_next) {
		if (address >= span->ml_address && size <= span->ml_size &&
		    address - span->ml_address <= span->ml_size - size)
			return (la_direct_va(address));
	}
	return (NULL);
}

static const uint8_t *
la_acpi_table(uint64_t address, const char *signature, uint32_t *size)
{
	const uint8_t *table = la_acpi_map(address, ACPI_HEADER_SIZE);

	if (table == NULL || strncmp((const char *)table, signature, 4) != 0)
		return (NULL);
	*size = la_acpi_u32(table + 4);
	if (*size < ACPI_HEADER_SIZE || *size > ACPI_MAX_TABLE_SIZE ||
	    la_acpi_map(address, *size) == NULL || !la_acpi_checksum(table, *size))
		la_boot_fail("invalid ACPI processor table");
	return (table);
}

void
la_boot_mp_discover(const struct la_boot_info *info)
{
	const uint8_t *rsdp, *xsdt, *madt = NULL;
	uint32_t rsdp_size, xsdt_size, madt_size;

	boot_core = la_csr_read(LA_CSR_CPUID) & LA_CPUID_MASK;
	probe_entry_pa = la_direct_pa(la_mp_probe_entry);
	if (info->bi_rsdp_pa == 0)
		return;
	rsdp = la_acpi_map(info->bi_rsdp_pa, 36);
	if (rsdp == NULL || strncmp((const char *)rsdp, "RSD PTR ", 8) != 0 ||
	    rsdp[15] < 2 ||
	    !la_acpi_checksum(rsdp, 20))
		return;
	rsdp_size = la_acpi_u32(rsdp + 20);
	if (rsdp_size < 36 || rsdp_size > LA_PAGE_SIZE ||
	    la_acpi_map(info->bi_rsdp_pa, rsdp_size) == NULL ||
	    !la_acpi_checksum(rsdp, rsdp_size))
		la_boot_fail("invalid ACPI RSDP");
	xsdt = la_acpi_table(la_acpi_u64(rsdp + 24), "XSDT", &xsdt_size);
	if (xsdt == NULL)
		return;
	if ((xsdt_size - ACPI_HEADER_SIZE) % sizeof (uint64_t) != 0)
		la_boot_fail("invalid ACPI XSDT entries");
	for (uint32_t offset = ACPI_HEADER_SIZE; offset < xsdt_size;
	    offset += sizeof (uint64_t)) {
		madt = la_acpi_table(la_acpi_u64(xsdt + offset), "APIC", &madt_size);
		if (madt != NULL)
			break;
	}
	if (madt == NULL)
		return;
	if (madt_size < ACPI_MADT_HEADER_SIZE)
		la_boot_fail("short ACPI MADT");
	for (uint32_t offset = ACPI_MADT_HEADER_SIZE; offset < madt_size; ) {
		const uint8_t *entry = madt + offset;
		unsigned int size;

		if (madt_size - offset < 2 || (size = entry[1]) < 2 ||
		    size > madt_size - offset)
			la_boot_fail("invalid ACPI MADT entry length");
		if (entry[0] == ACPI_MADT_CORE_PIC) {
			uint32_t core;

			if (size < ACPI_CORE_PIC_V1_SIZE || entry[2] != 1)
				la_boot_fail("unsupported ACPI Core PIC entry");
			core = la_acpi_u32(entry + 7);
			if ((la_acpi_u32(entry + 11) & ACPI_CORE_ENABLED) != 0) {
				if (core > LA_CPUID_MASK || cores[core])
					la_boot_fail("invalid or duplicate ACPI core ID");
				cores[core] = B_TRUE;
				num_cores++;
			}
		}
		offset += size;
	}
	if (num_cores != 0 && !cores[boot_core])
		la_boot_fail("boot CPU missing from ACPI MADT");
}

unsigned int
la_mp_cpu_count(void)
{
	return (num_cores == 0 ? 1 : num_cores);
}

unsigned int
la_mp_core_id(unsigned int id)
{
	if (id == 0)
		return (boot_core);
	for (unsigned int core = 0; core <= LA_CPUID_MASK; core++) {
		if (cores[core] && core != boot_core && --id == 0)
			return (core);
	}
	la_boot_fail("logical CPU missing from ACPI MADT");
}

void
la_mp_wake(unsigned int core, uint64_t entry_pa)
{
	uint32_t route = (core << LA_IOCSR_SEND_CPU_SHIFT) | LA_IOCSR_SEND_WAIT;

	__asm__ volatile ("dbar 0" ::: "memory");
	la_iocsr_write64(LA_IOCSR_MAIL_SEND, route | LA_IOCSR_MAIL_UPPER |
	    (entry_pa & 0xffffffff00000000ULL));
	la_iocsr_write64(LA_IOCSR_MAIL_SEND, route |
	    (entry_pa << LA_IOCSR_MAIL_DATA_SHIFT));
	la_iocsr_write32(LA_IOCSR_IPI_SEND, route | LA_MP_WAKE_VECTOR);
}

static void
la_mp_wait(unsigned int core, uint32_t state)
{
	hrtime_t deadline = gethrtime() + NANOSEC;

	while (__atomic_load_n(&la_mp_probe_state[core], __ATOMIC_ACQUIRE) != state) {
		if (gethrtime() >= deadline) {
			printf("Lumaris: secondary CPU %u did not reach state %u\n",
			    core, state);
			la_boot_fail("secondary CPU wakeup or IPI timed out");
		}
	}
}

void
la_boot_mp_probe(void)
{
	if (num_cores == 0)
		return;

	for (unsigned int core = 0; core <= LA_CPUID_MASK; core++) {
		if (!cores[core] || core == boot_core)
			continue;
		la_mp_wake(core, probe_entry_pa);
		la_mp_wait(core, LA_MP_READY);
	}
	for (unsigned int core = 0; core <= LA_CPUID_MASK; core++) {
		if (cores[core] && core != boot_core)
			la_iocsr_write32(LA_IOCSR_IPI_SEND,
			    (core << LA_IOCSR_SEND_CPU_SHIFT) | LA_IOCSR_SEND_WAIT |
			    LA_MP_TEST_VECTOR);
	}
	for (unsigned int core = 0; core <= LA_CPUID_MASK; core++) {
		if (cores[core] && core != boot_core)
			la_mp_wait(core, LA_MP_ACK);
	}
	printf("Lumaris: ACPI found %u CPUs; %u secondary CPUs handled a remote IPI\n",
	    num_cores, num_cores - 1);
}
