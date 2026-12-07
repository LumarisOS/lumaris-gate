#include "../../uts/common/sys/syscall.h"
#include "../../uts/common/sys/sysconfig.h"

#define AT_FDCWD (-3041965L)
#define O_RDWR 2
#define EINTR 4
#define PROT_READ 1
#define PROT_WRITE 2
#define MAP_SHARED 1
#define MAP_PRIVATE 2
#define MAP_ANON 0x100
#define MAP_NEW 0x80000000L
#define CLOCK_MONOTONIC 4
#define SI_SYSNAME 1
#define SI_HOSTNAME 2
#define SI_RELEASE 3
#define SI_VERSION 4
#define SI_MACHINE 5
#define SI_ARCHITECTURE 6
#define SI_SET_HOSTNAME 258
#define SI_PLATFORM 513
#define WEXITED 1
#define CLD_EXITED 1
#define SESSION_ID 101
#define BUFFER_SIZE 1024

#if defined(__x86_64__)
#define CALL6(number, first, second, third, fourth, fifth, sixth) ({ \
	long result = (number); \
	long result2 = (long)(third); \
	unsigned char failed; \
	register long arg3 __asm__("r10") = (long)(fourth); \
	register long arg4 __asm__("r8") = (long)(fifth); \
	register long arg5 __asm__("r9") = (long)(sixth); \
	__asm__ volatile ("syscall\n\tsetc %2" \
	    : "+a" (result), "+d" (result2), "=qm" (failed) \
	    : "D" ((long)(first)), "S" ((long)(second)), \
	    "r" (arg3), "r" (arg4), "r" (arg5) \
	    : "rcx", "r11", "cc", "memory"); \
	(struct result){ failed ? -result : result, result2 }; \
})
#else
#if defined(__aarch64__)
#define ARG0 "x0"
#define ARG1 "x1"
#define ARG2 "x2"
#define ARG3 "x3"
#define ARG4 "x4"
#define ARG5 "x5"
#define CODE "x8"
#define ERROR "x9"
#define TRAP "svc %c[sysnum]\n\tcset %w[code], cs"
#define TRAP_OPERAND(number) [sysnum] "i" (number),
#elif defined(__riscv)
#define ARG0 "a0"
#define ARG1 "a1"
#define ARG2 "a2"
#define ARG3 "a3"
#define ARG4 "a4"
#define ARG5 "a5"
#define CODE "t0"
#define ERROR "t1"
#define TRAP "ecall"
#define TRAP_OPERAND(number)
#elif defined(__loongarch__)
#define ARG0 "$a0"
#define ARG1 "$a1"
#define ARG2 "$a2"
#define ARG3 "$a3"
#define ARG4 "$a4"
#define ARG5 "$a5"
#define CODE "$t0"
#define ERROR "$t1"
#define TRAP "syscall 0"
#define TRAP_OPERAND(number)
#else
#error Unsupported boot test architecture
#endif

#define CALL6(number, first, second, third, fourth, fifth, sixth) ({ \
	register long arg0 __asm__(ARG0) = (long)(first); \
	register long arg1 __asm__(ARG1) = (long)(second); \
	register long arg2 __asm__(ARG2) = (long)(third); \
	register long arg3 __asm__(ARG3) = (long)(fourth); \
	register long arg4 __asm__(ARG4) = (long)(fifth); \
	register long arg5 __asm__(ARG5) = (long)(sixth); \
	register long code __asm__(CODE) = (number); \
	register long error __asm__(ERROR); \
	__asm__ volatile (TRAP : "+r" (arg0), "+r" (arg1), \
	    [code] "+r" (code), "=r" (error) : TRAP_OPERAND(number) \
	    "r" (arg2), "r" (arg3), "r" (arg4), "r" (arg5) : "cc", "memory"); \
	(struct result){ code ? -error : arg0, arg1 }; \
})
#endif

#define CALL(number, first, second, third) \
	CALL6(number, first, second, third, 0, 0, 0).value
#define OPEN(path, flags) CALL(SYS_openat, AT_FDCWD, path, flags)

struct result {
	long value;
	long second;
};

struct child_info {
	int signal;
	int code;
	int error;
	int pad;
	int pid;
	long user_time;
	int status;
	long system_time;
	char reserved[256];
};

struct directory_entry {
	unsigned long inode;
	long offset;
	unsigned short length;
	char name[];
};

static long console;

static unsigned long
length(const char *text)
{
	const char *end = text;

	while (*end != '\0')
		end++;
	return (end - text);
}

static void
put(const char *text)
{
	unsigned long remaining = length(text);

	while (remaining != 0) {
		long written = CALL(SYS_write, console, text, remaining);
		if (written == -EINTR)
			continue;
		if (written <= 0)
			break;
		text += written;
		remaining -= written;
	}
}

static void
put_number(long value)
{
	char digits[24];
	char *next = digits + sizeof (digits);
	unsigned long number = value;

	*--next = '\0';
	if (value < 0)
		number = 0UL - number;
	do {
		*--next = '0' + number % 10;
		number /= 10;
	} while (number != 0);
	if (value < 0)
		*--next = '-';
	put(next);
}

static int
equal(const char *left, const char *right)
{
	while (*left == *right && *left != '\0') {
		left++;
		right++;
	}
	return (*left == *right);
}

static void
fail(const char *step, long result)
{
	put("Lumaris boot check failed: ");
	put(step);
	put(" (");
	put_number(result);
	put(")\n");
}

static void
identity(int selector)
{
	char value[256];
	long count = CALL(SYS_systeminfo, selector, value, sizeof (value));

	if (count > 0 && count <= (long)sizeof (value))
		put(value);
	else
		put("unknown");
}

static void
uname(const char *option)
{
	static const char flags[] = "snrvmpi";
	static const int selectors[] = { SI_SYSNAME, SI_HOSTNAME, SI_RELEASE,
	    SI_VERSION, SI_MACHINE, SI_ARCHITECTURE, SI_PLATFORM };
	unsigned int selected = 0;
	int printed = 0;

	while (*option != '\0') {
		if (*option++ != '-' || *option == '\0' || *option == ' ' ||
		    *option == '\t')
			goto usage;
		while (*option != '\0' && *option != ' ' && *option != '\t') {
			unsigned int index = 0;

			if (*option == 'a') {
				selected = (1U << (sizeof (flags) - 1)) - 1;
			} else {
				while (flags[index] != '\0' &&
				    flags[index] != *option)
					index++;
				if (flags[index] == '\0')
					goto usage;
				selected |= 1U << index;
			}
			option++;
		}
		while (*option == ' ' || *option == '\t')
			option++;
	}
	if (selected == 0)
		selected = 1;
	for (unsigned int index = 0; index < sizeof (flags) - 1; index++) {
		if ((selected & (1U << index)) == 0)
			continue;
		if (printed)
			put(" ");
		identity(selectors[index]);
		printed = 1;
	}
	put("\n");
	return;

usage:
	put("usage: uname [-asnrvmpi]\n");
}

static void
list(const char *path)
{
	union {
		long alignment;
		char bytes[4096];
	} buffer;
	long fd = OPEN(path, 0);
	long count;

	if (fd < 0) {
		fail("ls open", fd);
		return;
	}
	while ((count = CALL(SYS_getdents, fd, buffer.bytes,
	    sizeof (buffer.bytes))) > 0) {
		long offset = 0;
		unsigned long header = __builtin_offsetof(struct directory_entry,
		    name);

		while (offset < count) {
			const struct directory_entry *entry =
			    (const void *)(buffer.bytes + offset);
			if (count - offset <= (long)header ||
			    entry->length <= header || entry->length > count - offset ||
			    entry->length % sizeof (long) != 0) {
				fail("ls directory record", offset);
				goto done;
			}
			long limit = entry->length - header;
			long index = 0;
			while (index < limit && entry->name[index] != '\0')
				index++;
			if (index == limit) {
				fail("ls directory name", offset);
				goto done;
			}
			if (!equal(entry->name, ".") && !equal(entry->name, "..")) {
				put(entry->name);
				put("\n");
			}
			offset += entry->length;
		}
	}
	if (count < 0)
		fail("ls getdents", count);
done:
	(void) CALL(SYS_close, fd, 0, 0);
}

static void
shell(void)
{
	char line[BUFFER_SIZE];
	char cwd[BUFFER_SIZE];

	for (;;) {
		unsigned long used = 0;
		char character;
		long count;

		put("lumaris@");
		identity(SI_HOSTNAME);
		put("$ ");
		for (;;) {
			count = CALL(SYS_read, console, &character, 1);
			if (count == -EINTR)
				continue;
			if (count <= 0)
				return;
			if (character == '\n' || character == '\r')
				break;
			if (used < sizeof (line))
				line[used++] = character;
		}
		if (used == sizeof (line)) {
			put("command too long\n");
			continue;
		}
		line[used] = '\0';
		char *command = line;
		while (*command == ' ' || *command == '\t')
			command++;
		char *argument = command;
		while (*argument != '\0' && *argument != ' ' && *argument != '\t')
			argument++;
		if (*argument != '\0')
			*argument++ = '\0';
		while (*argument == ' ' || *argument == '\t')
			argument++;
		put("\n");
		if (equal(command, "exit"))
			return;
		if (equal(command, "id")) {
			put("uid=");
			put_number(CALL(SYS_getuid, 0, 0, 0));
			put(" gid=");
			put_number(CALL(SYS_getgid, 0, 0, 0));
			put("\n");
		} else if (equal(command, "uname")) {
			uname(argument);
		} else if (equal(command, "pwd")) {
			long result = CALL(SYS_getcwd, cwd, sizeof (cwd), 0);
			if (result < 0) {
				fail("pwd", result);
			} else {
				put(cwd);
				put("\n");
			}
		} else if (equal(command, "cd")) {
			long result = CALL(SYS_chdir, *argument ? argument : "/", 0, 0);
			if (result < 0)
				fail("cd", result);
		} else if (equal(command, "ls")) {
			list(*argument ? argument : ".");
		} else if (equal(command, "help")) {
			put("cd [path], ls [path], pwd, id, uname [-a|-v|-p], exit\n");
		} else if (*command != '\0') {
			put("unknown command; type help\n");
		}
	}
}

static long
wait_child(long pid)
{
	struct child_info info;
	long result;

	do {
		result = CALL6(SYS_waitid, 0, pid, &info, WEXITED, 0, 0).value;
	} while (result == -EINTR);
	if (result < 0)
		return (result);
	if (info.pid != pid)
		return (-1);
	if (info.code != CLD_EXITED)
		return (128 + info.status);
	return (info.status);
}

static int
mapping_failed(long address)
{
	return ((unsigned long)address >= (unsigned long)-4095);
}

static int
check_file_mapping(void)
{
	long fd = OPEN("/sbin/init", 0);
	if (fd < 0) {
		fail("open init", fd);
		return (0);
	}
	long shared = CALL6(SYS_mmap, 0, 4096, PROT_READ,
	    MAP_NEW | MAP_SHARED, fd, 0).value;
	long copy = CALL6(SYS_mmap, 0, 4096, PROT_READ | PROT_WRITE,
	    MAP_NEW | MAP_PRIVATE, fd, 0).value;
	(void) CALL(SYS_close, fd, 0, 0);
	if (mapping_failed(shared) || mapping_failed(copy)) {
		fail("file mmap", mapping_failed(shared) ? shared : copy);
		return (0);
	}
	const volatile unsigned char *original = (void *)shared;
	volatile unsigned char *private = (void *)copy;
	int correct = original[0] == 0x7f && private[0] == 0x7f;
	private[0] = 0x55;
	correct = correct && original[0] == 0x7f && private[0] == 0x55;
	long unmap_shared = CALL(SYS_munmap, shared, 4096, 0);
	long unmap_copy = CALL(SYS_munmap, copy, 4096, 0);
	if (!correct || unmap_shared < 0 || unmap_copy < 0) {
		fail("file mapping copy-on-write", -1);
		return (0);
	}
	return (1);
}

void
_start(void)
{
	long started[2];
	long after[2];
	static const char hostname[] = "lumaris-boot";
	const long pid = CALL(SYS_getpid, 0, 0, 0);
	long result;

	console = OPEN("/dev/console", O_RDWR);
	if (console < 0)
		console = OPEN("/devices/pseudo/cn@0:console", O_RDWR);
	if (console < 0)
		goto idle;
	put("Lumaris minimal init\n");
	if (pid != 1) {
		fail("getpid", pid);
		goto idle;
	}
	result = CALL(SYS_systeminfo, SI_SET_HOSTNAME, hostname, sizeof (hostname));
	if (result < 0) {
		fail("set hostname", result);
		goto idle;
	}
	result = CALL(SYS_sysconfig, _CONFIG_NPROC_ONLN, 0, 0);
	if (result <= 0) {
		fail("online CPUs", result);
		goto idle;
	}
	put("Lumaris online CPUs: ");
	put_number(result);
	put("\n");
	if (!check_file_mapping())
		goto idle;
	if (CALL(SYS_clock_gettime, CLOCK_MONOTONIC, started, 0) < 0) {
		fail("clock_gettime", -1);
		goto idle;
	}
	result = CALL6(SYS_mmap, 0, 8192, PROT_READ | PROT_WRITE,
	    MAP_NEW | MAP_PRIVATE | MAP_ANON, -1, 0).value;
	if (mapping_failed(result)) {
		fail("mmap", result);
		goto idle;
	}
	volatile unsigned long *page = (void *)result;
	page[0] = 37;
	page[8192 / sizeof (*page) - 1] = 51;
	struct result child = CALL6(SYS_forksys, 0, 0, 0, 0, 0, 0);
	if (child.value < 0) {
		fail("fork", child.value);
		goto idle;
	}
	if (child.second != 0) {
		if (page[0] != 37 || page[8192 / sizeof (*page) - 1] != 51)
			(void) CALL(SYS_exit, 2, 0, 0);
		page[0] = 62;
		(void) CALL(SYS_exit, page[0] == 62 ? 0 : 3, 0, 0);
		goto idle;
	}
	result = wait_child(child.value);
	if (result != 0 || page[0] != 37) {
		fail("fork copy-on-write and wait", result);
		goto idle;
	}
	if (CALL(SYS_munmap, page, 8192, 0) < 0 ||
	    CALL(SYS_clock_gettime, CLOCK_MONOTONIC, after, 0) < 0 ||
	    after[0] < started[0] ||
	    (after[0] == started[0] && after[1] <= started[1])) {
		fail("munmap or monotonic clock", -1);
		goto idle;
	}
	put("Lumaris kernel checks passed\n");
	for (;;) {
		child = CALL6(SYS_forksys, 0, 0, 0, 0, 0, 0);
		if (child.value < 0) {
			fail("fork shell", child.value);
			break;
		}
		if (child.second != 0) {
			if (CALL(SYS_setgroups, 0, 0, 0) < 0 ||
			    CALL(SYS_setgid, SESSION_ID, 0, 0) < 0 ||
			    CALL(SYS_setuid, SESSION_ID, 0, 0) < 0 ||
			    CALL(SYS_getuid, 0, 0, 0) != SESSION_ID ||
			    CALL(SYS_getgid, 0, 0, 0) != SESSION_ID) {
				fail("shell credentials", -1);
				(void) CALL(SYS_exit, 1, 0, 0);
				goto idle;
			}
			shell();
			(void) CALL(SYS_exit, 0, 0, 0);
			goto idle;
		}
		result = wait_child(child.value);
		if (result != 0)
			fail("shell wait", result);
		else
			put("Lumaris console session ended\n");
		break;
	}
idle:
	for (;;)
		(void) CALL(SYS_pause, 0, 0, 0);
}
