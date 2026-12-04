#include <sys/auxv.h>
#include <sys/elf.h>
#include <sys/link.h>
#include <sys/termios.h>
#include "_rtld.h"
#include "gate_probe_syscall.h"

extern void _rt_boot(void) __attribute__((visibility("hidden")));
static const char program_name[] = "/sbin/gate-exec-probe";
static const char *volatile relocated_name = program_name;
static Addr entrypoint;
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

Rt_map *
setup(char **envp, auxv_t *auxv, Word flags, char *platform, int pagesize,
    char *name, ulong_t base, ulong_t interp_base, int fd, Phdr *phdr,
    char *execname, char **argv, uid_t uid, uid_t euid, gid_t gid, gid_t egid,
    int auxflags, uint_t *hwcap)
{
	static Fct fct = { .fct_entry_pt = entry };
	static Rt_map map = { .rt_fct = &fct };
	const uintptr_t *stack = (const uintptr_t *)argv - 1;
	unsigned int fcsr, fcc;
	uint64_t fpr;
	uintptr_t phent = 0, phnum = 0, prog_base;
	const Elf64_Ehdr *interp, *program;
	pid_t sid;

	(void) flags;
	(void) uid;
	(void) euid;
	(void) gid;
	(void) egid;
	(void) hwcap;
	if (relocated_name != program_name || base == 0 || interp_base != base ||
	    fd != -1 || pagesize <= 0 || platform == NULL || auxflags == -1 ||
	    !matches(name, "/sbin/gate-interp-probe"))
		return (NULL);
	__asm__ volatile ("movfr2gr.d %0, $fa0\n\t"
	    "movcf2gr %1, $fcc0\n\t"
	    "movfcsr2gr %2, $fcsr0" : "=r" (fpr), "=r" (fcc), "=r" (fcsr));
	if (fpr != 0 || fcc != 0 || fcsr != 0 || stack[0] != 2 ||
	    !matches((const char *)stack[1], program_name) ||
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
	if (entrypoint == 0 || phdr == NULL ||
	    phent != sizeof (Elf64_Phdr) || phnum != 3 ||
	    execname == NULL || !matches(execname, program_name))
		return (NULL);
	interp = (const Elf64_Ehdr *)base;
	prog_base = (uintptr_t)phdr - sizeof (Elf64_Ehdr);
	program = (const Elf64_Ehdr *)prog_base;
	if (interp->e_type != ET_DYN || interp->e_entry + base !=
	    (uintptr_t)_rt_boot || program->e_type != ET_DYN ||
	    program->e_phoff != sizeof (*program) ||
	    program->e_entry + prog_base != entrypoint ||
	    phdr[0].p_type != PT_INTERP || phdr[1].p_type != PT_LOAD ||
	    phdr[1].p_vaddr != 0 || (phdr[1].p_flags & PF_X) == 0 ||
	    entrypoint - prog_base >= phdr[1].p_memsz ||
	    phdr[2].p_type != PT_DYNAMIC)
		return (NULL);
	if (gate_call(SYS_ioctl, 0, TIOCGSID, (long)&sid, NULL) == 0 &&
	    gate_call(SYS_getpid, 0, 0, 0, NULL) == sid)
		return (&map);
	return (NULL);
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
	static const char pass[] = "Lumaris: Gate ELF interpreter probe passed\n";

	(void) gate_call(SYS_write, 0, (long)pass, sizeof (pass) - 1, NULL);
	(void) gate_call(SYS_exit, 0, 0, 0, NULL);
	for (;;)
		__asm__ volatile ("nop");
}
