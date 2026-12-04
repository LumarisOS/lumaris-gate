#include <sys/auxv.h>
#include <sys/elf.h>
#include <sys/errno.h>
#include <sys/elf_loongarch.h>
#include <sys/link.h>
#include <sys/mman.h>
#include <sys/termios.h>
#include "_rtld.h"
#include "_inline_phdr.h"
#include "gate_probe_syscall.h"

extern void _rt_boot(void) __attribute__((visibility("hidden")));
extern int rtld_loongarch64_self_relocate(uintptr_t, const Elf64_Dyn *)
    __attribute__((visibility("hidden")));
static const char program_name[] = "/sbin/gate-exec-probe";
static const char *volatile relocated_name = program_name;
static const struct {
	const char *path;
	Addr load_vaddr;
	uintptr_t phnum;
} probes[] = {
	{ program_name, 0, 3 },
	{ "/sbin/gate-exec-phdr-probe", 0, 4 },
	{ "/sbin/gate-exec-link-base-probe", 0x20000, 3 },
	{ "/sbin/gate-execfd-probe", 0, 0 },
};
static Addr entrypoint;
static size_t probe_index;
Lm_list lml_main;

static int
matches(const char *actual, const char *expected)
{
	while (*actual == *expected) {
		if (*expected == '\0')
			return (1);
		actual++;
		expected++;
	}
	return (0);
}

static Addr
entry(void)
{
	return (entrypoint);
}

static Addr
map_execfd(int fd)
{
	mmapobj_result_t mapping;
	uint_t count = 1;
	const Ehdr *ehdr;

	if (gate_call5(SYS_mmapobj, fd, MMOBJ_INTERPRET, (long)&mapping,
	    (long)&count, 0, NULL) != 0)
		return (0);
	if (gate_call(SYS_close, fd, 0, 0, NULL) != 0 || count != 1 ||
	    MR_GET_TYPE(mapping.mr_flags) != MR_HDR_ELF ||
	    mapping.mr_offset != 0 || mapping.mr_fsize < sizeof (*ehdr) ||
	    (mapping.mr_prot & (PROT_READ | PROT_EXEC)) != (PROT_READ | PROT_EXEC))
		return (0);

	ehdr = (const Ehdr *)mapping.mr_addr;
	if (ehdr->e_type != ET_DYN || ehdr->e_machine != EM_LOONGARCH ||
	    ehdr->e_entry < sizeof (*ehdr) || ehdr->e_entry >= mapping.mr_fsize)
		return (0);
	return ((Addr)mapping.mr_addr + ehdr->e_entry);
}

static int
check_credentials(void)
{
	long effective;
	gid_t group;

	return (gate_call(SYS_getuid, 0, 0, 0, &effective) == GATE_PROBE_UID &&
	    effective == GATE_PROBE_UID &&
	    gate_call(SYS_getgid, 0, 0, 0, &effective) == GATE_PROBE_GID &&
	    effective == GATE_PROBE_GID &&
	    gate_call(SYS_getgroups, 1, (long)&group, 0, NULL) == 1 &&
	    group == GATE_PROBE_GROUP &&
	    gate_call(SYS_setuid, 0, 0, 0, NULL) == -EPERM);
}

static int
check_self_relocations(void)
{
	struct reloc_image {
		Elf64_Addr data;
		Elf64_Addr slot;
		Elf64_Rela rela[2];
	} image = {
		.rela = {
			{ offsetof(struct reloc_image, data),
			    ELF64_R_INFO(STN_UNDEF, R_LARCH_RELATIVE), 0x1000 },
			{ offsetof(struct reloc_image, slot),
			    ELF64_R_INFO(1, R_LARCH_JUMP_SLOT), 0 },
		},
	};
	Elf64_Dyn dynamic[] = {
		{ DT_RELA, { offsetof(struct reloc_image, rela) } },
		{ DT_RELASZ, { sizeof (image.rela) } },
		{ DT_RELAENT, { sizeof (Elf64_Rela) } },
		{ DT_JMPREL, { offsetof(struct reloc_image, rela[1]) } },
		{ DT_PLTRELSZ, { sizeof (Elf64_Rela) } },
		{ DT_PLTREL, { DT_RELA } },
		{ DT_NULL, { 0 } },
	};
	uintptr_t base = (uintptr_t)&image;

	image.slot = 0x2000;
	if (!rtld_loongarch64_self_relocate(base, dynamic) ||
	    image.data != base + 0x1000 || image.slot != base + 0x2000)
		return (0);

	dynamic[1].d_un.d_val = sizeof (Elf64_Rela);
	image.data = 0;
	image.slot = 0x2000;
	if (!rtld_loongarch64_self_relocate(base, dynamic) ||
	    image.data != base + 0x1000 || image.slot != base + 0x2000)
		return (0);

	dynamic[0].d_tag = DT_SONAME;
	dynamic[1].d_tag = DT_STRSZ;
	image.data = 0;
	image.slot = 0x2000;
	if (!rtld_loongarch64_self_relocate(base, dynamic) ||
	    image.data != 0 || image.slot != base + 0x2000)
		return (0);

	dynamic[5].d_un.d_val = DT_REL;
	if (rtld_loongarch64_self_relocate(base, dynamic))
		return (0);

	dynamic[5].d_un.d_val = DT_RELA;
	image.rela[1].r_info = ELF64_R_INFO(STN_UNDEF, R_LARCH_RELATIVE);
	return (!rtld_loongarch64_self_relocate(base, dynamic));
}

Rt_map *
setup(char **envp, auxv_t *auxv, Word flags, char *platform, int pagesize,
    char *name, ulong_t base, ulong_t interp_base, int fd, Phdr *phdr,
    char *execname, char **argv, uid_t uid, uid_t euid, gid_t gid, gid_t egid,
    int auxflags, uint_t *hwcap)
{
	static const char bad_phdr[] =
	    "Lumaris: Gate AT_PHDR does not address the mapped program headers\n";
	static Fct fct = { .fct_entry_pt = entry };
	static Rt_map map = { .rt_fct = &fct };
	const uintptr_t *stack = (const uintptr_t *)argv - 1;
	const char *expected_path;
	unsigned int fcsr, fcc;
	uint64_t fpr;
	uintptr_t phent = 0, phnum = 0, prog_base;
	const Elf64_Ehdr *interp, *program;
	const Elf64_Phdr *load = NULL;
	int explicit_phdr = 0;
	Addr load_bias;
	pid_t sid;

	(void) flags;
	(void) uid;
	(void) euid;
	(void) gid;
	(void) egid;
	(void) hwcap;
	if (execname == NULL || !check_self_relocations())
		return (NULL);
	for (probe_index = 0; probe_index < sizeof (probes) / sizeof (probes[0]);
	    probe_index++) {
		if (matches(execname, probes[probe_index].path))
			break;
	}
	if (probe_index == sizeof (probes) / sizeof (probes[0]))
		return (NULL);
	expected_path = probes[probe_index].path;
	if (relocated_name != program_name || base == 0 || interp_base != base ||
	    pagesize <= 0 || platform == NULL || auxflags == -1 ||
	    (fd >= 0) != (probes[probe_index].phnum == 0) ||
	    !matches(name, "/sbin/gate-interp-probe"))
		return (NULL);
	__asm__ volatile ("movfr2gr.d %0, $fa0\n\t"
	    "movcf2gr %1, $fcc0\n\t"
	    "movfcsr2gr %2, $fcsr0" : "=r" (fpr), "=r" (fcc), "=r" (fcsr));
	if (fpr != 0 || fcc != 0 || fcsr != 0 || stack[0] != 2 ||
	    !matches((const char *)stack[1], expected_path) ||
	    !matches((const char *)stack[2], "illumos") || stack[3] != 0 ||
	    !matches((const char *)stack[4], "GATE_PROBE=1") || stack[5] != 0 ||
	    (uintptr_t)envp != (uintptr_t)(stack + 4) ||
	    (uintptr_t)auxv != (uintptr_t)(stack + 6))
		return (NULL);
	for (const auxv_t *aux = auxv; aux->a_type != AT_NULL; aux++) {
		switch (aux->a_type) {
		case AT_ENTRY:
			entrypoint = aux->a_un.a_val;
			break;
		case AT_PHENT:
			phent = aux->a_un.a_val;
			break;
		case AT_PHNUM:
			phnum = aux->a_un.a_val;
			break;
		}
	}
	interp = (const Elf64_Ehdr *)base;
	if (interp->e_type != ET_DYN || interp->e_entry + base !=
	    (uintptr_t)_rt_boot ||
	    gate_call(SYS_ioctl, 0, TIOCGSID, (long)&sid, NULL) != 0 ||
	    gate_call(SYS_getpid, 0, 0, 0, NULL) != sid || !check_credentials())
		return (NULL);

	if (fd >= 0) {
		if (phdr != NULL || entrypoint != 0 || phent != 0 || phnum != 0)
			return (NULL);
		entrypoint = map_execfd(fd);
		return (entrypoint != 0 ? &map : NULL);
	}

	if (entrypoint == 0 || phdr == NULL || phent != sizeof (Elf64_Phdr) ||
	    phnum != probes[probe_index].phnum)
		return (NULL);
	prog_base = entrypoint - (entrypoint % (uintptr_t)pagesize);
	program = (const Elf64_Ehdr *)prog_base;
	if ((uintptr_t)phdr != prog_base + program->e_phoff) {
		(void) gate_call(SYS_write, 0, (long)bad_phdr,
		    sizeof (bad_phdr) - 1, NULL);
		return (NULL);
	}
	for (uintptr_t index = 0; index < phnum; index++) {
		if (phdr[index].p_type == PT_LOAD && load == NULL)
			load = &phdr[index];
		if (phdr[index].p_type == PT_PHDR)
			explicit_phdr = 1;
	}
	if (program->e_type != ET_DYN || program->e_phnum != phnum ||
	    explicit_phdr != (probes[probe_index].phnum == 4) ||
	    exec_phdr(auxv, phdr, &load_bias) != program ||
	    program->e_entry + load_bias != entrypoint || load == NULL ||
	    load->p_offset != 0 || load->p_vaddr != probes[probe_index].load_vaddr ||
	    load->p_vaddr + load_bias != prog_base ||
	    (load->p_flags & PF_X) == 0 || entrypoint - prog_base >= load->p_memsz)
		return (NULL);
	return (&map);
}

void
rtldexit(Lm_list *list, int status)
{
	static const char fail[] = "Lumaris: Gate ELF interpreter probe failed\n";

	(void) list;
	(void) gate_call(SYS_write, 0, (long)fail, sizeof (fail) - 1, NULL);
	(void) gate_call(SYS_exit, status, 0, 0, NULL);
}

void
atexit_fini(void)
{
	static const char pass[] = "Lumaris: Gate ELF interpreter probe passed "
	    "(implicit, explicit and nonzero-base AT_PHDR)\n";
	static const char credentials_pass[] =
	    "Lumaris: Gate non-root exec credentials probe passed\n";
	static const char execfd_pass[] =
	    "Lumaris: Gate AT_EXECFD and mmapobj probe passed\n";
	static const char *const envp[] = { "GATE_PROBE=1", NULL };

	if (probes[probe_index].phnum != 0) {
		const char *next_path = probes[probe_index + 1].path;
		const char *const argv[] = { next_path, "illumos", NULL };

		if (probes[probe_index + 1].phnum == 0)
			(void) gate_call(SYS_write, 0, (long)pass,
			    sizeof (pass) - 1, NULL);
		(void) gate_call(SYS_execve, (long)next_path, (long)argv,
		    (long)envp, NULL);
		rtldexit(&lml_main, 1);
	}

	(void) gate_call(SYS_write, 0, (long)execfd_pass,
	    sizeof (execfd_pass) - 1, NULL);
	(void) gate_call(SYS_write, 0, (long)credentials_pass,
	    sizeof (credentials_pass) - 1, NULL);
	(void) gate_call(SYS_exit, 0, 0, 0, NULL);
	for (;;)
		__asm__ volatile ("nop");
}
