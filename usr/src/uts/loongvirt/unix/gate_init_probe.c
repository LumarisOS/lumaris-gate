#include <errno.h>
#include <float.h>
#include <ieeefp.h>
#include <setjmp.h>
#include <signal.h>
#include <stdlib.h>
#include <ucontext.h>
#include <unistd.h>
#include <sys/door.h>
#include <sys/elf.h>
#include <sys/errno.h>
#include <sys/fdsync.h>
#include <sys/fcntl.h>
#include <sys/fork.h>
#include <sys/fs/namenode.h>
#include <sys/kstat.h>
#include <sys/la_syscall.h>
#include <sys/lwp.h>
#include <sys/mount.h>
#include <sys/pgrpsys.h>
#include <sys/processor.h>
#include <sys/statvfs.h>
#include <sys/stropts.h>
#include <sys/systeminfo.h>
#include <sys/termios.h>
#include <sys/time.h>
#include <sys/uadmin.h>
#include <sys/wait.h>
#include "base_conversion.h"
#include "gate_probe_syscall.h"
#include "thr_uberdata.h"

static volatile unsigned int probe_stage;
static ucontext_t context;
static void (*exit_handler)(void);
static __thread int probe_errno;
static __thread volatile uint64_t probe_tls_value = 0x4754454c46;
static struct probe_thread {
	ulwp_t thread;
	unsigned char tls[64];
} probe_main_thread, probe_lwp_thread;
static volatile int probe_lwp_status;
static unsigned char probe_lwp_stack[32768] __attribute__((aligned(16)));
static volatile sig_atomic_t probe_alarms;
static unsigned char probe_context_stack[32768] __attribute__((aligned(16)));
static unsigned char probe_signal_stack[32768] __attribute__((aligned(16)));
static volatile sig_atomic_t probe_context_args;
static volatile sig_atomic_t probe_signal_frames;
static uintptr_t probe_outer_pc;
static unsigned int probe_door_calls;
static unsigned int probe_door_depletions;
pid_t door_create_pid;

extern char **_environ;
extern char **___Argv;
extern const Elf64_Ehdr __ehdr_start;
extern long _syscall6(int, ...);
extern long __systemcall6(sysret_t *, int, ...);
extern int __close(int);
extern pid_t __forkx(int);
extern pid_t __forkallx(int);
extern ssize_t __read(int, void *, size_t);
extern int __waitid(idtype_t, id_t, siginfo_t *, int);
extern ssize_t __write(int, const void *, size_t);
extern int __sigaction(int, const struct sigaction *, struct sigaction *);
extern int __lwp_create(ucontext_t *, uint_t, lwpid_t *);
extern int __lwp_wait(lwpid_t, lwpid_t *);
extern int __door_call(int, door_arg_t *);
extern int __door_create(void (*)(void *, char *, size_t, door_desc_t *,
    uint_t), void *, uint_t);
extern int __door_return(caddr_t, size_t, door_return_desc_t *, caddr_t,
    size_t);
extern int __setcontext(const ucontext_t *);
extern hrtime_t __gethrtime(void);

int *
___errno(void)
{
	return (&probe_errno);
}

static int
prepare_tls(unsigned char *block, size_t size)
{
	const Elf64_Ehdr *header = &__ehdr_start;
	const Elf64_Phdr *phdr = (const void *)((uintptr_t)header +
	    header->e_phoff);

	if (header->e_phentsize != sizeof (*phdr))
		return (0);
	for (unsigned int index = 0; index < header->e_phnum; index++) {
		const Elf64_Phdr *tls = &phdr[index];
		const unsigned char *data = (const void *)(uintptr_t)tls->p_vaddr;

		if (tls->p_type != PT_TLS)
			continue;
		if (tls->p_filesz == 0 || tls->p_filesz >= tls->p_memsz ||
		    tls->p_memsz > size || tls->p_align == 0 ||
		    (uintptr_t)block % tls->p_align != 0)
			return (0);
		for (size_t byte = 0; byte < tls->p_memsz; byte++)
			block[byte] = byte < tls->p_filesz ? data[byte] : 0;
		return (1);
	}
	return (0);
}

int
atexit(void (*handler)(void))
{
	if (exit_handler != NULL)
		return (-1);
	exit_handler = handler;
	return (0);
}

void
_exit(int status)
{
	(void) gate_call(SYS_exit, status, 0, 0, NULL);
	for (;;)
		__asm__ volatile ("nop");
}

void
exit(int status)
{
	if (exit_handler != NULL)
		exit_handler();
	_exit(status);
}

void
do_exit_critical(void)
{
	_exit(16);
}

int
setcontext(const ucontext_t *saved)
{
	ulwp_t *self = curthread;

	self->ul_siglink = saved->uc_link;
	if (saved->uc_flags & UC_SIGMASK)
		self->ul_sigmask = saved->uc_sigmask;
	return (__setcontext(saved));
}

int
open(const char *path, int flags, ...)
{
	return (syscall(SYS_open, path, flags, 0L));
}

int
close(int fd)
{
	return (__close(fd));
}

ssize_t
pread(int fd, void *buf, size_t size, off_t offset)
{
	return (syscall(SYS_pread, fd, buf, size, offset));
}

static int
check_crt_and_syscall(int argc, char **argv, char **envp)
{
	sysret_t results;

	if (argc < 1 || argv != ___Argv || argv[argc] != NULL ||
	    envp != argv + argc + 1 || envp != _environ || exit_handler == NULL)
		return (0);
	if (_syscall6(SYS_getpid) != 1 ||
	    __systemcall6(&results, SYS_getpid) != 0 ||
	    results.sys_rval1 != 1 || results.sys_rval2 != 0)
		return (0);
	if (syscall(SYS_close, -1L) != -1 || probe_errno != EBADF ||
	    __systemcall(&results, SYS_close, -1L) != EBADF ||
	    results.sys_rval1 != -1 || results.sys_rval2 != -1)
		return (0);
	probe_errno = 0;
	if (__close(-1) != -1 || probe_errno != EBADF)
		return (0);
	if (__systemcall(&results, SYS_mount, "none", "/etc/svc/volatile",
	    MS_OPTIONSTR, "tmpfs", NULL, 0L, NULL, -1L) != EINVAL)
		return (0);
	return (syscall(SYS_mount, "none", "/etc/svc/volatile", MS_OPTIONSTR,
	    "tmpfs", NULL, 0L, NULL, 32L) == -1 && probe_errno == EFAULT);
}

static int
check_startup_filesystems(void)
{
	static const struct {
		const char *path;
		const char *type;
	} mounts[] = {
		{ "/system/contract", "ctfs" },
		{ "/etc/mnttab", "mntfs" },
		{ "/etc/svc/volatile", "tmpfs" },
		{ "/system/object", "objfs" },
		{ "/system/boot", "bootfs" },
		{ "/etc/dfs/sharetab", "sharefs" },
	};
	static const char scratch[] = "/etc/svc/volatile/.gate-init-probe";
	struct statvfs fs;
	long fd, bytes, closed, removed;

	for (unsigned int index = 0; index < sizeof (mounts) / sizeof (*mounts);
	    index++) {
		const char *type = mounts[index].type;
		unsigned int offset = 0;

		if (gate_call(SYS_statvfs, (long)mounts[index].path, (long)&fs,
		    0, 0) != 0)
			return (0);
		while (type[offset] != '\0' && type[offset] == fs.f_basetype[offset])
			offset++;
		if (type[offset] != fs.f_basetype[offset])
			return (0);
	}
	if (syscall(SYS_mount, "fd", "/dev/fd", MS_DATA | MS_NOMNTTAB,
	    "fd", NULL, 0L, NULL, 0L) != 0)
		return (0);
	fd = open("/dev/fd/0", O_RDWR);
	if (fd < 0 || __close(fd) != 0 ||
	    syscall(SYS_umount2, "/dev/fd", 0L) != 0)
		return (0);

	fd = gate_call(SYS_open, (long)scratch, O_CREAT | O_EXCL | O_WRONLY,
	    0600, 0);
	if (fd < 0)
		return (0);
	bytes = gate_call(SYS_write, fd, (long)"ok", 2, 0);
	closed = gate_call(SYS_close, fd, 0, 0, 0);
	removed = gate_call(SYS_unlink, (long)scratch, 0, 0, 0);
	return (bytes == 2 && closed == 0 && removed == 0);
}

static int
check_fasttraps(void)
{
	hrtime_t user = gethrvtime();
	hrtime_t clock = __gethrtime();
	processorid_t previous_binding;
	int cpu_matches;
	long nsec;
	long sec = gate_call(LA_FAST_GETHRESTIME, 0, 0, 0, &nsec);

	if (syscall(SYS_processor_bind, P_LWPID, P_MYID, 0,
	    &previous_binding) != 0)
		return (0);
	cpu_matches = getcpuid() == 0;
	if (syscall(SYS_processor_bind, P_LWPID, P_MYID, previous_binding,
	    NULL) != 0)
		return (0);

	return (clock > 0 && __gethrtime() >= clock && user >= 0 &&
	    gethrvtime() >= user && cpu_matches && gethomelgroup() == 0 &&
	    sec >= 0 && nsec >= 0 && nsec < NANOSEC);
}

static void
set_fpu(uint64_t value, unsigned int condition, unsigned int control)
{
	__asm__ volatile ("movgr2fr.d $fa0, %0\n\t"
	    "movgr2cf $fcc0, %1\n\t"
	    "movgr2fcsr $fcsr0, %2" :: "r" (value), "r" (condition),
	    "r" (control) : "$f0", "memory");
}

static int
check_writable_root(long console)
{
	static const char ufs_pass[] = "Lumaris: Gate writable UFS root probe passed\n";
	static const char zfs_pass[] = "Lumaris: Gate writable ZFS root probe passed\n";
	static const char ufs_persisted[] = "Lumaris: Gate UFS root persisted across reboot\n";
	static const char zfs_persisted[] = "Lumaris: Gate ZFS root persisted across reboot\n";
	static const char readonly[] = "Lumaris: Gate root remains read-only after remount\n";
	static const char data[] = "Gate writable root\n";
	struct statvfs fs;
	char readback[sizeof (data)];
	const char *path, *pass, *persisted;
	size_t pass_size, persisted_size;
	int is_zfs, found;
	long fd, bytes;

	if (gate_call(SYS_statvfs, (long)"/", (long)&fs, 0, NULL) != 0)
		return (0);
	is_zfs = fs.f_basetype[0] == 'z' && fs.f_basetype[1] == 'f' &&
	    fs.f_basetype[2] == 's' && fs.f_basetype[3] == '\0';
	if (!is_zfs && (fs.f_basetype[0] != 'u' || fs.f_basetype[1] != 'f' ||
	    fs.f_basetype[2] != 's' || fs.f_basetype[3] != '\0'))
		return (1);
	if ((fs.f_flag & ST_RDONLY) != 0) {
		long error = -gate_call(SYS_uadmin, A_REMOUNT, 0, 0, NULL);

		if (error != 0) {
			static const char digits[] = "0123456789abcdef";
			char message[] = "Lumaris: Gate root remount errno 0x0000\n";

			for (size_t index = sizeof (message) - 2;
			    index > sizeof (message) - 6; error >>= 4)
				message[--index] = digits[error & 0xf];
			(void) __write(console, message, sizeof (message) - 1);
			return (0);
		}
		if (gate_call(SYS_statvfs, (long)"/", (long)&fs, 0, NULL) != 0)
			return (0);
		if ((fs.f_flag & ST_RDONLY) != 0) {
			(void) __write(console, readonly, sizeof (readonly) - 1);
			return (0);
		}
	}

	path = is_zfs ? "/.gate-zfs-root-probe" : "/.gate-ufs-root-probe";
	pass = is_zfs ? zfs_pass : ufs_pass;
	pass_size = is_zfs ? sizeof (zfs_pass) - 1 : sizeof (ufs_pass) - 1;
	persisted = is_zfs ? zfs_persisted : ufs_persisted;
	persisted_size = is_zfs ? sizeof (zfs_persisted) - 1 :
	    sizeof (ufs_persisted) - 1;
	fd = gate_call(SYS_open, (long)path, O_RDONLY, 0, NULL);
	found = fd >= 0;
	if (!found) {
		long synced, closed;

		fd = gate_call(SYS_open, (long)path, O_CREAT | O_EXCL | O_RDWR,
		    0600, NULL);
		if (fd < 0)
			return (0);
		bytes = gate_call(SYS_write, fd, (long)data, sizeof (data), NULL);
		synced = gate_call(SYS_fdsync, fd, FDSYNC_FILE, 0, NULL);
		closed = gate_call(SYS_close, fd, 0, 0, NULL);
		if (bytes != sizeof (data) || synced != 0 || closed != 0)
			return (0);
		fd = gate_call(SYS_open, (long)path, O_RDONLY, 0, NULL);
	}
	if (fd < 0)
		return (0);
	bytes = gate_call(SYS_read, fd, (long)readback, sizeof (readback), NULL);
	if (gate_call(SYS_close, fd, 0, 0, NULL) != 0 ||
	    bytes != sizeof (readback))
		return (0);
	for (size_t index = 0; index < sizeof (data); index++) {
		if (readback[index] != data[index])
			return (0);
	}
	if (found && gate_call(SYS_unlink, (long)path, 0, 0, NULL) != 0)
		return (0);
	if (found && gate_call(SYS_write, console, (long)persisted,
	    persisted_size, NULL) != (long)persisted_size)
		return (0);
	return (gate_call(SYS_write, console, (long)pass, pass_size, NULL) ==
	    (long)pass_size);
}

static int
check_fpu(uint64_t expected, unsigned int condition, unsigned int control)
{
	uint64_t value;
	unsigned int fcc, fcsr;

	__asm__ volatile ("movfr2gr.d %0, $fa0\n\t"
	    "movcf2gr %1, $fcc0\n\t"
	    "movfcsr2gr %2, $fcsr0" : "=r" (value), "=r" (fcc), "=r" (fcsr)
	    :: "memory");
	return (value == expected && fcc == condition && fcsr == control);
}

static void *
probe_lwp(ulwp_t *thread)
{
	uintptr_t before, after;
	int valid = thread == &probe_lwp_thread.thread && curthread == thread &&
	    __curthread() == thread && probe_tls_value == 0x4754454c46 &&
	    probe_errno == 0;

	__asm__ volatile ("move %0, $tp" : "=r" (before));
	probe_tls_value = 7;
	probe_errno = EAGAIN;
	(void) gate_call(SYS_yield, 0, 0, 0, NULL);
	__asm__ volatile ("move %0, $tp" : "=r" (after));
	if (valid && before == (uintptr_t)probe_lwp_thread.tls && after == before &&
	    curthread == thread && probe_tls_value == 7 && probe_errno == EAGAIN)
		return (thread);
	return (NULL);
}

void
_thrp_terminate(void *value)
{
	probe_lwp_status = value == &probe_lwp_thread.thread;
	_lwp_terminate();
}

static int
check_lwp(long console)
{
	static const char pass[] = "Lumaris: Gate LWP and ELF TLS probe passed\n";
	static ucontext_t lwp_context;
	lwpid_t lwp = 0, departed;

	if (!prepare_tls(probe_lwp_thread.tls, sizeof (probe_lwp_thread.tls)))
		return (0);
	probe_lwp_thread.thread.ul_self = &probe_lwp_thread.thread;
	if (setup_context(&lwp_context, probe_lwp, &probe_lwp_thread.thread,
	    (caddr_t)probe_lwp_stack, sizeof (probe_lwp_stack)) != 0)
		return (0);
	probe_errno = 0;
	probe_tls_value = 9;
	if (__lwp_wait(-1, &departed) != ESRCH || probe_errno != 0 ||
	    __lwp_create(&lwp_context, 0, &lwp) != 0 || lwp == 0 ||
	    __lwp_wait(lwp, &departed) != 0 || departed != lwp ||
	    probe_lwp_status != 1 || curthread != &probe_main_thread.thread ||
	    probe_errno != 0 || probe_tls_value != 9)
		return (0);
	return (__write(console, pass, sizeof (pass) - 1) == sizeof (pass) - 1);
}

void
door_depletion_cb(door_info_t *info)
{
	if (info == NULL || info->di_target != door_create_pid ||
	    (info->di_attributes & (DOOR_PRIVATE | DOOR_LOCAL)) !=
	    (DOOR_PRIVATE | DOOR_LOCAL))
		_exit(18);
	probe_door_depletions++;
}

static void
probe_door_dispatch(void *cookie, char *data, size_t size,
    door_desc_t *descs, uint_t ndescs)
{
	char reply;

	if (cookie != &probe_door_calls || descs != NULL || ndescs != 0 ||
	    data == NULL || size != 1 ||
	    *data != (char)('a' + probe_door_calls) ||
	    probe_door_depletions != probe_door_calls + 1 ||
	    curthread != &probe_lwp_thread.thread)
		_exit(18);
	reply = 'A' + probe_door_calls++;
	(void) __door_return(&reply, sizeof (reply), NULL,
	    (caddr_t)probe_lwp_stack + sizeof (probe_lwp_stack),
	    sizeof (probe_lwp_stack));
	_exit(18);
}

static void *
probe_door_lwp(ulwp_t *thread)
{
	if (door_bind((int)(intptr_t)thread->ul_startarg) != 0)
		_exit(18);
	(void) __door_return(NULL, 0, NULL,
	    (caddr_t)probe_lwp_stack + sizeof (probe_lwp_stack),
	    sizeof (probe_lwp_stack));
	_exit(18);
}

static int
drop_credentials(void)
{
	gid_t supplementary = GATE_PROBE_GROUP;

	return (gate_call(SYS_setgroups, 1, (long)&supplementary,
	    0, NULL) == 0 &&
	    gate_call(SYS_setgid, GATE_PROBE_GID, 0, 0, NULL) == 0 &&
	    gate_call(SYS_setuid, GATE_PROBE_UID, 0, 0, NULL) == 0);
}

static int
probe_door_client(int inherited, const char *path)
{
	long door;

	if (__close(inherited) != 0 || !drop_credentials() ||
	    (door = gate_call(SYS_open, (long)path, O_RDONLY, 0, NULL)) < 0)
		return (0);
	for (char request = 'a'; request <= 'b'; request++) {
		char reply[16];
		door_arg_t args = { .data_ptr = &request, .data_size = 1,
		    .rbuf = reply, .rsize = sizeof (reply) };

		if (__door_call(door, &args) != 0 || args.data_ptr != reply ||
		    args.data_size != 1 || args.desc_num != 0 ||
		    reply[0] != request - 'a' + 'A')
			return (0);
	}
	return (__close(door) == 0);
}

static int
check_doors(long console)
{
	static const char path[] = "/etc/svc/volatile/.gate-door-probe";
	static const char pass[] = "Lumaris: Gate Doors RPC passed\r\n";
	ucontext_t server_context;
	door_info_t info;
	siginfo_t status;
	struct namefd attach;
	pid_t client;
	lwpid_t server;
	long node;

	door_create_pid = gate_call(SYS_getpid, 0, 0, 0, NULL);
	if (door_info(-1, &info) != -1 || probe_errno != EBADF ||
	    !prepare_tls(probe_lwp_thread.tls, sizeof (probe_lwp_thread.tls)))
		return (0);
	attach.fd = __door_create(probe_door_dispatch, &probe_door_calls,
	    DOOR_PRIVATE | DOOR_REFUSE_DESC);
	if (attach.fd < 0 || door_info(attach.fd, &info) != 0 ||
	    info.di_target != door_create_pid ||
	    info.di_data != (door_ptr_t)(uintptr_t)&probe_door_calls)
		return (0);
	node = gate_call(SYS_open, (long)path, O_CREAT | O_EXCL | O_WRONLY,
	    0644, NULL);
	if (node < 0 || __close(node) != 0 ||
	    syscall(SYS_mount, NULL, path, MS_DATA | MS_NOMNTTAB, "namefs",
	    &attach, (long)sizeof (attach), NULL, 0L) != 0)
		return (0);
	client = __forkx(0);
	if (client == 0)
		_exit(probe_door_client(attach.fd, path) ? 0 : 18);
	probe_lwp_thread.thread.ul_startarg = (void *)(intptr_t)attach.fd;
	if (setup_context(&server_context, probe_door_lwp,
	    &probe_lwp_thread.thread, (caddr_t)probe_lwp_stack,
	    sizeof (probe_lwp_stack)) != 0 ||
	    client < 0 || __lwp_create(&server_context, 0, &server) != 0)
		return (0);
	if (__waitid(P_PID, client, &status, WEXITED) != 0 ||
	    status.si_pid != client || status.si_code != CLD_EXITED ||
	    status.si_status != 0 ||
	    gate_call(SYS_umount2, (long)path, 0, 0, NULL) != 0 ||
	    gate_call(SYS_unlink, (long)path, 0, 0, NULL) != 0 ||
	    door_revoke(attach.fd) != 0 || door_info(attach.fd, &info) != -1 ||
	    probe_errno != EBADF)
		return (0);
	return (__write(console, pass, sizeof (pass) - 1) == sizeof (pass) - 1);
}

static void
probe_alarm(int sig, siginfo_t *info, ucontext_t *ucontext)
{
	static const char ready[] = "Lumaris: Gate serial probe ready\r\n";

	if (sig != SIGALRM || info == NULL || info->si_signo != SIGALRM ||
	    ucontext == NULL)
		_exit(5);
	probe_alarms++;
	if (probe_alarms == 2 && __write(0, ready, sizeof (ready) - 1) !=
	    sizeof (ready) - 1)
		_exit(5);
}

static void
probe_alarm_entry(int sig, siginfo_t *info, void *ucontext)
{
	__sighndlr(sig, info, ucontext, probe_alarm);
	(void) __setcontext(ucontext);
	_exit(5);
}

static int
check_startup_devices(void)
{
	static const char message[] = "Lumaris: Gate msglog delivered to console\r\n";
	unsigned char bytes[16];
	long fd, result;

	fd = gate_call(SYS_open, (long)"/dev/null", O_RDWR, 0, NULL);
	if (fd < 0)
		return (0);
	result = __read(fd, bytes, sizeof (bytes));
	if (result == 0 && __write(fd, "illumos", sizeof ("illumos") - 1) !=
	    sizeof ("illumos") - 1)
		result = -1;
	(void) __close(fd);
	if (result != 0)
		return (0);

	fd = gate_call(SYS_open, (long)"/dev/zero", O_RDONLY, 0, NULL);
	if (fd < 0)
		return (0);
	for (size_t index = 0; index < sizeof (bytes); index++)
		bytes[index] = 0xff;
	result = __read(fd, bytes, sizeof (bytes));
	(void) __close(fd);
	if (result != sizeof (bytes))
		return (0);
	for (size_t index = 0; index < sizeof (bytes); index++) {
		if (bytes[index] != 0)
			return (0);
	}

	fd = gate_call(SYS_open, (long)"/dev/kstat", O_RDONLY, 0, NULL);
	if (fd < 0)
		return (0);
	result = gate_call(SYS_ioctl, fd, KSTAT_IOC_CHAIN_ID, 0, NULL);
	(void) __close(fd);
	if (result <= 0)
		return (0);

	fd = gate_call(SYS_open, (long)"/dev/urandom", O_RDONLY, 0, NULL);
	if (fd < 0)
		return (0);
	result = __read(fd, bytes, sizeof (bytes));
	(void) __close(fd);
	if (result != sizeof (bytes))
		return (0);

	fd = open("/dev/msglog", O_WRONLY | O_NOCTTY);
	if (fd < 0)
		return (0);
	result = __write(fd, message, sizeof (message) - 1);
	(void) __close(fd);
	return (result == sizeof (message) - 1);
}

static void
check_console(void)
{
	static const char pass[] = "Lumaris: Gate serial probe passed\r\n";
	static const char signal_pass[] = "Lumaris: Gate signal and syscall restart probe passed\r\n";
	static const char fs_pass[] = "Lumaris: Gate startup filesystems probe passed\r\n";
	static const char fs_fail[] = "Lumaris: Gate startup filesystems probe failed\r\n";
	static const char dev_pass[] = "Lumaris: Gate startup devices probe passed\r\n";
	static const char arch_pass[] = "Lumaris: Gate SI_ARCHITECTURE=loongarch64\r\n";
	static const char architecture[] = "loongarch64";
	static const char input[] = "illumos\n";
	static char exec_path[] = "/sbin/gate-exec-probe";
	static char *const argv[] = { exec_path, "illumos", NULL };
	static char *const envp[] = { "GATE_PROBE=1", NULL };
	static struct sigaction action = { .sa_flags = SA_SIGINFO,
	    .sa_sigaction = probe_alarm_entry };
	const uint64_t fp_value = 0x4019000000000000ULL;
	char buf[sizeof (input) - 1];
	char arch[sizeof (architecture)];
	struct termios term;
	fpregset_t *fp = &context.uc_mcontext.fpregs;
	pid_t sid, group;
	long fd, pid;

	probe_stage = 2;
	pid = gate_call(SYS_getpid, 0, 0, 0, NULL);
	if (pid <= 1 ||
	    gate_call(SYS_pgrpsys, PGRPSYS_SETSID, 0, 0, NULL) != pid)
		goto stop;
	probe_stage = 3;
	fd = gate_call(SYS_open, (long)"/dev/console", O_RDWR, 0, 0);
	if (fd != 0)
		goto stop;
	while (gate_call(SYS_ioctl, fd, I_POP, 0, NULL) == 0)
		;
	probe_stage = 4;
	if (gate_call(SYS_ioctl, fd, I_PUSH, (long)"ldterm", NULL) != 0 ||
	    gate_call(SYS_ioctl, fd, I_PUSH, (long)"ttcompat", NULL) != 0 ||
	    gate_call(SYS_ioctl, fd, TIOCGSID, (long)&sid, NULL) != 0 ||
	    gate_call(SYS_ioctl, fd, TIOCGPGRP, (long)&group, NULL) != 0 ||
	    sid != pid || group != pid ||
	    gate_call(SYS_ioctl, fd, TCGETS, (long)&term, NULL) != 0)
		goto stop;
	term.c_lflag |= ICANON;
	term.c_lflag &= ~(ECHO | ECHONL);
	if (gate_call(SYS_ioctl, fd, TCSETS, (long)&term, NULL) != 0 ||
	    gate_call(SYS_ioctl, fd, TCGETS, (long)&term, NULL) != 0 ||
	    (term.c_lflag & (ICANON | ECHO | ECHONL)) != ICANON)
		goto stop;
	probe_stage = 5;
	if (__sigaction(SIGALRM, &action, NULL) != 0 || alarm(1) != 0 ||
	    __read(fd, buf, sizeof (buf)) != -1 || probe_errno != EINTR ||
	    probe_alarms != 1)
		goto stop;
	probe_stage = 6;
	action.sa_flags |= SA_RESTART;
	if (__sigaction(SIGALRM, &action, NULL) != 0 || alarm(1) != 0)
		goto stop;
	set_fpu(fp_value, 1, 0x100);
	if (__read(fd, buf, sizeof (buf)) != sizeof (buf) || probe_alarms != 2 ||
	    !check_fpu(fp_value, 1, 0x100))
		goto stop;
	for (unsigned int index = 0; index < sizeof (buf); index++) {
		if (buf[index] != input[index])
			goto stop;
	}
	probe_stage = 7;
	if (getcontext(&context) != 0 ||
	    (context.uc_flags & UC_FPU) == 0 || fp->__fpr[0] != fp_value ||
	    (fp->__fcc & 1) == 0 || fp->__fcsr != 0x100)
		goto stop;
	context.uc_flags = UC_FPU;
	set_fpu(0, 0, 0);
	if (__setcontext(&context) != 0 ||
	    !check_fpu(fp_value, 1, 0x100))
		goto stop;
	probe_stage = 8;
	(void) __write(fd, signal_pass, sizeof (signal_pass) - 1);
	(void) __write(fd, pass, sizeof (pass) - 1);
	probe_stage = 9;
	if (!check_startup_filesystems()) {
		(void) gate_call(SYS_write, fd, (long)fs_fail, sizeof (fs_fail) - 1, 0);
		goto stop;
	}
	(void) gate_call(SYS_write, fd, (long)fs_pass, sizeof (fs_pass) - 1, 0);
	probe_stage = 20;
	if (!check_startup_devices())
		goto stop;
	(void) __write(fd, dev_pass, sizeof (dev_pass) - 1);
	probe_stage = 10;
	if (!check_writable_root(fd))
		goto stop;
	probe_stage = 12;
	if (!check_lwp(fd))
		goto stop;
	probe_stage = 13;
	if (sysinfo(SI_ARCHITECTURE, arch, sizeof (arch)) != sizeof (arch))
		goto stop;
	for (unsigned int index = 0; index < sizeof (arch); index++) {
		if (arch[index] != architecture[index])
			goto stop;
	}
	(void) __write(fd, arch_pass, sizeof (arch_pass) - 1);
	probe_stage = 11;
	if (execve("/sbin/gate-exec-missing", argv, envp) != -1 ||
	    probe_errno != ENOENT)
		goto stop;
	probe_stage = 18;
	if (!check_doors(fd))
		goto stop;
	probe_stage = 14;
	if (!drop_credentials())
		goto stop;
	(void) execve(exec_path, argv, envp);
stop:
	(void) gate_call(SYS_exit, probe_stage, 0, 0, NULL);
	for (;;)
		__asm__ volatile ("nop");
}

static int
check_context_resume(void)
{
	static volatile sig_atomic_t resumed;

	if (getcontext_extd(&context, 1) != -1 || probe_errno != EINVAL ||
	    getcontext_extd(&context, 0) != 0 ||
	    context.uc_mcontext.gregs[REG_TP] != (greg_t)probe_main_thread.tls)
		return (0);
	if (resumed != 0)
		return (1);
	resumed = 1;
	(void) __setcontext(&context);
	return (0);
}

static void
probe_context_entry(long first, long second, long third, long fourth,
    long fifth, long sixth, long seventh, long eighth, long ninth, long tenth)
{
	probe_context_args = first == 1 && second == -2 && third == 3 &&
	    fourth == 4 && fifth == 5 && sixth == 6 && seventh == 7 &&
	    eighth == 8 && ninth == -9 && tenth == (1L << 40);
}

static int
check_makecontext(void)
{
	static ucontext_t caller, callee;
	static volatile sig_atomic_t entered;

	if (getcontext(&caller) != 0)
		return (0);
	if (entered)
		return (probe_context_args);
	entered = 1;
	if (getcontext(&callee) != 0)
		return (0);
	callee.uc_link = &caller;
	callee.uc_stack.ss_sp = probe_context_stack;
	callee.uc_stack.ss_size = sizeof (probe_context_stack);
	makecontext(&callee, (void (*)(void))probe_context_entry, 10,
	    1L, -2L, 3L, 4L, 5L, 6L, 7L, 8L, -9L, 1L << 40);
	(void) setcontext(&callee);
	return (0);
}

typedef struct signal_walk {
	uintptr_t inner_pc;
	int seen;
} signal_walk_t;

static int
probe_signal_walk(uintptr_t pc, int sig, void *arg)
{
	signal_walk_t *walk = arg;

	if (sig == 0)
		return (0);
	if (walk->seen == 0 && sig == SIGUSR2 && pc == walk->inner_pc) {
		walk->seen++;
		return (0);
	}
	if (walk->seen == 1 && sig == SIGUSR1 && pc == probe_outer_pc)
		walk->seen++;
	else
		walk->seen = -1;
	return (1);
}

static void
probe_signal_entry(int sig, siginfo_t *info, void *arg)
{
	ucontext_t *interrupted = arg;
	pid_t pid = gate_call(SYS_getpid, 0, 0, 0, NULL);

	if (info == NULL || info->si_signo != sig || interrupted == NULL)
		_exit(20);
	if (sig == SIGUSR1) {
		probe_outer_pc = interrupted->uc_mcontext.gregs[REG_PC];
		if (syscall(SYS_kill, pid, SIGUSR2) != 0)
			_exit(20);
	} else if (sig == SIGUSR2) {
		ucontext_t handler;
		signal_walk_t walk = { interrupted->uc_mcontext.gregs[REG_PC], 0 };
		uintptr_t base = (uintptr_t)probe_signal_stack;
		uintptr_t sp = (uintptr_t)interrupted;
		if (getcontext(&handler) != 0)
			_exit(22);
		if (walkcontext(&handler, probe_signal_walk, &walk) != 0)
			_exit(23);
		if (walk.seen != 2)
			_exit(24);
		probe_signal_frames |= sp >= base &&
		    sp - base < sizeof (probe_signal_stack) ? 2 : 1;
	}
	(void) __setcontext(interrupted);
	_exit(20);
}

static int
check_signal_frames(void)
{
	struct sigaction action = { .sa_flags = SA_SIGINFO,
	    .sa_sigaction = probe_signal_entry };
	stack_t stack = { .ss_sp = probe_signal_stack,
	    .ss_size = sizeof (probe_signal_stack) };
	pid_t pid = gate_call(SYS_getpid, 0, 0, 0, NULL);

	if (__sigaction(SIGUSR1, &action, NULL) != 0 ||
	    __sigaction(SIGUSR2, &action, NULL) != 0 ||
	    syscall(SYS_kill, pid, SIGUSR1) != 0 ||
	    probe_signal_frames != 1 ||
	    gate_call(SYS_sigaltstack, (long)&stack, 0, 0, NULL) != 0)
		return (0);
	action.sa_flags |= SA_ONSTACK;
	return (__sigaction(SIGUSR1, &action, NULL) == 0 &&
	    __sigaction(SIGUSR2, &action, NULL) == 0 &&
	    syscall(SYS_kill, pid, SIGUSR1) == 0 &&
	    probe_signal_frames == 3);
}

static int
check_jump(void)
{
	const uint64_t fp_value = 0x4045000000000000ULL;
	ulwp_t *self = curthread;
	uint64_t actual;
	jmp_buf env;

	__asm__ volatile ("movgr2fr.d $fs0, %0" :: "r" (fp_value) : "$f24");
	switch (setjmp(env)) {
	case 0:
		self->ul_siglink = &context;
		__asm__ volatile ("movgr2fr.d $fs0, $zero" ::: "$f24");
		longjmp(env, 0);
	case 1:
		__asm__ volatile ("movfr2gr.d %0, $fs0" : "=r" (actual));
		return (actual == fp_value && self->ul_siglink == NULL);
	default:
		return (0);
	}
}

static int
check_signal_jump(int savemask)
{
	const sigset_t mask = { .__sigbits = { 1U << (SIGUSR1 - 1) } };
	const sigset_t empty = { 0 };
	ulwp_t *self = curthread;
	sigset_t actual;
	sigjmp_buf env;

	if (gate_call(SYS_sigprocmask, SIG_SETMASK, (long)&mask, 0, NULL) != 0)
		return (0);
	self->ul_sigmask = mask;
	switch (sigsetjmp(env, savemask)) {
	case 0:
		if (gate_call(SYS_sigprocmask, SIG_SETMASK, (long)&empty, 0,
		    NULL) != 0)
			return (0);
		self->ul_sigmask = empty;
		siglongjmp(env, -2);
	case -2:
		if (gate_call(SYS_sigprocmask, SIG_SETMASK, (long)&empty,
		    (long)&actual, NULL) != 0)
			return (0);
		self->ul_sigmask = empty;
		return (actual.__sigbits[0] == (savemask ? mask.__sigbits[0] : 0));
	default:
		return (0);
	}
}

static int
check_fp_env(void)
{
	set_fpu(0, 0, 0);
	if (fpsetround(FP_RP) != FP_RN || fpsetmask(FP_X_INV) != 0 ||
	    fpsetsticky(FP_X_IMP | FP_X_DZ) != 0 || fpgetround() != FP_RP ||
	    fpgetmask() != FP_X_INV || fpgetsticky() != (FP_X_IMP | FP_X_DZ) ||
	    fpsetround(FP_RM) != FP_RP || fpsetmask(0) != FP_X_INV ||
	    fpsetsticky(0) != (FP_X_IMP | FP_X_DZ) ||
	    !check_fpu(0, 0, 0x300))
		return (0);
	return (fpsetround(FP_RN) == FP_RM);
}

static int
check_fp_conversion(void)
{
	__ieee_flags_type saved;
	int inexact;
	double value;

	(void) fpsetround(FP_RP);
	(void) fpsetmask(FP_X_INV);
	(void) fpsetsticky(FP_X_DZ);
	__get_ieee_flags(&saved);
	if (FLT_ROUNDS != 1 || fpgetmask() != 0 || fpgetsticky() != 0)
		return (0);
	__set_ieee_flags(&saved);
	if (__mul_set(2.0, 4.0, &inexact) != 8.0 || inexact != 0 ||
	    __mul_set(0x1p-1022, 0x1p-53, &inexact) != 0x1p-1074 ||
	    inexact == 0)
		return (0);
	value = __div_set(1.0, 3.0, &inexact);
	if (value != 0x1.5555555555556p-2 || inexact == 0 ||
	    FLT_ROUNDS != 2 || fpgetmask() != FP_X_INV ||
	    fpgetsticky() != FP_X_DZ)
		return (0);
	(void) fpsetmask(0);
	(void) fpsetsticky(0);
	return (fpsetround(FP_RN) == FP_RP);
}

static int
check_forkall(void)
{
	static volatile int value = 1;
	siginfo_t info;
	pid_t child;

	if (__forkx(-1) != -1 || probe_errno != EINVAL ||
	    __forkallx(-1) != -1 || probe_errno != EINVAL)
		return (0);
	child = __forkallx(0);
	if (child == 0) {
		value = 2;
		_exit(42);
	}
	return (child > 0 && __waitid(P_PID, child, &info, WEXITED) == 0 &&
	    info.si_pid == child && info.si_code == CLD_EXITED &&
	    info.si_status == 42 && value == 1);
}

static int
check_vfork(void)
{
	ulwp_t *self = curthread;
	sigset_t mask = { .__sigbits = { 1U << (SIGUSR1 - 1) } };
	sigset_t previous, actual;
	siginfo_t info;
	pid_t child;

	if (gate_call(SYS_sigprocmask, SIG_SETMASK, (long)&mask,
	    (long)&previous, NULL) != 0)
		return (0);
	self->ul_sigmask = mask;
	if (vforkx(-1) != -1 || probe_errno != EINVAL)
		return (0);
	child = vfork();
	if (child == 0) {
		if (self->ul_vfork != 1 || gate_call(SYS_sigprocmask,
		    SIG_SETMASK, 0, (long)&actual, NULL) != 0 ||
		    actual.__sigbits[0] != mask.__sigbits[0])
			_exit(21);
		_exit(42);
	}
	if (child < 0 || self->ul_vfork != 0 ||
	    __waitid(P_PID, child, &info, WEXITED) != 0 ||
	    info.si_pid != child || info.si_code != CLD_EXITED ||
	    info.si_status != 42)
		return (0);
	child = vforkx(0);
	if (child == 0) {
		static char *const argv[] = { "/sbin/init", "vfork-exec", NULL };
		static char *const envp[] = { NULL };

		(void) execve(argv[0], argv, envp);
		_exit(21);
	}
	if (child < 0 || self->ul_vfork != 0 ||
	    __waitid(P_PID, child, &info, WEXITED) != 0 ||
	    info.si_pid != child || info.si_code != CLD_EXITED ||
	    info.si_status != 43 || gate_call(SYS_sigprocmask, SIG_SETMASK,
	    (long)&previous, (long)&actual, NULL) != 0 ||
	    actual.__sigbits[0] != mask.__sigbits[0])
		return (0);
	self->ul_sigmask = previous;
	return (1);
}

int
main(int argc, char **argv, char **envp)
{
	static const char crt_pass[] = "Lumaris: Gate crt1 and syscall probe passed\n";
	static const char fast_pass[] = "Lumaris: Gate libc clock and CPU fast traps passed\n";
	static const char context_pass[] = "Lumaris: Gate libc context resume passed\n";
	static const char fork_pass[] = "Lumaris: Gate libc fork, COW and wait passed\n";
	static const char jump_pass[] = "Lumaris: Gate libc jump and FP environment passed\n";
	static const char fp_conversion_pass[] = "Lumaris: Gate libc FP conversion passed\n";
	static const char context_args_pass[] = "Lumaris: Gate libc makecontext arguments and return passed\n";
	static const char vfork_pass[] = "Lumaris: Gate libc vfork and signal mask passed\n";
	static const char signal_frames_pass[] = "Lumaris: Gate libc nested signal stack walk passed\n";
	static const char pass[] = "Lumaris: Gate console session probe passed\n";
	static const char shutdown_fail[] = "Lumaris: Gate shutdown probe failed\n";
	char fail[] = "Lumaris: Gate console session probe failed (stage 00)\n";
	struct statvfs fs;
	siginfo_t info;
	long parent, fd;
	pid_t child;

	if (argc == 2 && argv[1][0] == 'v' &&
	    gate_call(SYS_getpid, 0, 0, 0, NULL) > 1)
		_exit(43);
	probe_stage = 1;
	if (__curthread() == NULL && prepare_tls(probe_main_thread.tls,
	    sizeof (probe_main_thread.tls))) {
		probe_main_thread.thread.ul_self = &probe_main_thread.thread;
		set_curthread(&probe_main_thread.thread);
		probe_stage = 14;
	}
	if (probe_stage == 14 && __curthread() == &probe_main_thread.thread &&
	    probe_tls_value == 0x4754454c46 &&
	    probe_errno == 0 && check_context_resume() &&
	    check_crt_and_syscall(argc, argv, envp) &&
	    gate_call(SYS_getpid, 0, 0, 0, &parent) == 1 && parent == 0 &&
	    check_fasttraps()) {
		probe_stage = 15;
		if (!check_forkall())
			goto report;
		probe_stage = 16;
		if (!check_jump() || !check_signal_jump(0) || !check_signal_jump(1) ||
		    !check_fp_env())
			goto report;
		probe_stage = 17;
		if (!check_fp_conversion())
			goto report;
		probe_stage = 18;
		if (!check_makecontext())
			goto report;
		probe_stage = 19;
		if (!check_vfork())
			goto report;
		fd = gate_call(SYS_open, (long)"/dev/console", O_WRONLY | O_NOCTTY,
		    0, NULL);
		if (fd >= 0) {
			(void) gate_call(SYS_write, fd, (long)crt_pass,
			    sizeof (crt_pass) - 1, NULL);
			(void) __write(fd, fast_pass, sizeof (fast_pass) - 1);
			(void) __write(fd, context_pass, sizeof (context_pass) - 1);
			(void) __write(fd, fork_pass, sizeof (fork_pass) - 1);
			(void) __write(fd, jump_pass, sizeof (jump_pass) - 1);
			(void) __write(fd, fp_conversion_pass,
			    sizeof (fp_conversion_pass) - 1);
			(void) __write(fd, context_args_pass,
			    sizeof (context_args_pass) - 1);
			(void) __write(fd, vfork_pass, sizeof (vfork_pass) - 1);
			(void) gate_call(SYS_close, fd, 0, 0, NULL);
		}
		probe_stage = 1;
		child = __forkx(0);
		if (child == 0) {
			if (!check_signal_frames())
				_exit(20);
			fd = gate_call(SYS_open, (long)"/dev/console",
			    O_WRONLY | O_NOCTTY, 0, NULL);
			if (fd >= 0) {
				(void) __write(fd, signal_frames_pass,
				    sizeof (signal_frames_pass) - 1);
				(void) __close(fd);
			}
			check_console();
		}
		if (child > 0 && __waitid(P_PID, child, &info, WEXITED) == 0 &&
		    info.si_pid == child &&
		    info.si_code == CLD_EXITED && probe_stage == 1)
			probe_stage = info.si_status;
	}
report:
	fd = gate_call(SYS_open, (long)"/dev/console", O_WRONLY | O_NOCTTY,
	    0, NULL);
	if (fd >= 0) {
		if (probe_stage == 0) {
			(void) gate_call(SYS_write, fd, (long)pass, sizeof (pass) - 1,
			    NULL);
			if (gate_call(SYS_statvfs, (long)"/", (long)&fs, 0, NULL) == 0 &&
			    (fs.f_flag & ST_RDONLY) == 0) {
				(void) gate_call(SYS_uadmin, A_SHUTDOWN, AD_HALT, 0, NULL);
				(void) __write(fd, shutdown_fail, sizeof (shutdown_fail) - 1);
			}
		} else {
			fail[sizeof (fail) - 5] += probe_stage / 10;
			fail[sizeof (fail) - 4] += probe_stage % 10;
			(void) gate_call(SYS_write, fd, (long)fail, sizeof (fail) - 1,
			    NULL);
		}
	}
	for (;;)
		__asm__ volatile ("nop");
}
