LIBCBASE =	.
LIBCDIR =	$(SRC)/lib/libc
LIBRARY =	libc.a
VERS =		.1
TARGET_ARCH =	riscv64

include ../Makefile.p64objs

COMOBJS =	bcmp.o bcopy.o bsearch.o bzero.o explicit_bzero.o \
		memccpy.o memchr.o memcmp.o memcpy.o memmem.o memmove.o \
		memset.o qsort.o strtol.o strtoul.o strtoll.o strtoull.o

GENOBJS =	abs.o arc4random.o arc4random_uniform.o attrat.o byteorder.o \
		cuexit.o ecvt.o endian.o errlst.o filter_symbols.o jump_context.o \
		ldivide.o makectxt.o new_list.o qcvt.o setjmp.o siginfolst.o \
		stack_grow.o strcmp.o strcpy.o strlen.o strncmp.o strncpy.o strnlen.o

SYSOBJS =	admin.o door.o forkx.o getcontext.o syscall.o \
		time_syscalls.o umount.o vforkx.o

OBJECTS =	atomic.o cerror.o fp_subr.o lwp_mutex_unlock.o lwp_start.o machdep.o \
		$(CHACHAOBJS) $(XATTROBJS) $(COMOBJS) $(GENOBJS) \
		$(PORTFP) $(PORTGEN) $(PORTI18N) $(PORTI18N_COND) \
		$(PORTINET) $(PORTLOCALE) $(PORTPRINT) $(PORTPRINT_W) \
		$(PORTREGEX) $(PORTSTDIO) $(PORTSTDIO_W) $(PORTSYS) \
		$(AIOOBJS) $(RTOBJS) $(SECFLAGSOBJS) $(TPOOLOBJS) \
		$(THREADSOBJS) $(UNICODEOBJS) $(COMSYSOBJS) $(SYSOBJS) \
		$(VALUES) $(BITOBJS) thrp_unwind.o

include ../../Makefile.lib
include ../../Makefile.lib.64

GENASSYM =	$(SHELL) $(SRC)/tools/scripts/genassym.sh
CSTD =		$(CSTD_GNU99)
CPPFLAGS =	-D_REENTRANT -I. -I$(LIBCBASE)/inc -I$(LIBCDIR)/inc \
		$(CPPFLAGS.master)
$(NOT_RELEASE_BUILD)CPPFLAGS += -DTHREAD_DEBUG
CFLAGS64 +=	$(CTF_FLAGS) $(XSTRCONST) -_gcc=-fno-omit-frame-pointer
ASFLAGS64 +=	$(AS_PICFLAGS) -D_ASM -D__XOPEN_OR_POSIX=1 $(CPPFLAGS)
BUILD.s =	$(COMPILE.s) -o $@ $<

CERRWARN +=	$(CNOWARN_UNINIT) -_gcc=-Wno-parentheses -_gcc=-Wno-switch \
		-_gcc=-Wno-unused-value -_gcc=-Wno-unused-variable \
		-_gcc=-Wno-type-limits -_gcc=-Wno-char-subscripts \
		-_gcc=-Wno-clobbered -_gcc=-Wno-unused-function \
		-_gcc=-Wno-address
$(RELEASE_BUILD)CERRWARN += -_gcc=-Wno-unused
SMATCH =	off
STACKPROTECT =	none

$(PORTSTDIO_W:%=pics/%) $(PORTPRINT_W:%=pics/%) := CPPFLAGS += -D_WIDE
$(PORTI18N_COND:%=pics/%) := CPPFLAGS += -D_WCS_LONGLONG
pics/arc4random.o := CPPFLAGS += -I$(SRC)/common/crypto/chacha
pics/memcmp.o pics/memcpy.o pics/memmove.o pics/memset.o := \
	CPPFLAGS += -D_LIBC_MEMFUNC_IMPL
pics/memcpy.o pics/memmove.o pics/memset.o pics/strlen.o := \
	CFLAGS64 += -_gcc=-fno-tree-loop-distribute-patterns

CLEANFILES +=	$(LIBCDIR)/port/gen/errlst.c $(LIBCDIR)/port/gen/new_list.c \
		assym.h

.KEEP_STATE:

objects: pics .WAIT $(PICS)

include ../Makefile.targ

assym.h: genassym.cf
	$(GENASSYM) -- $(CC) $(CFLAGS64) $(CPPFLAGS) < genassym.cf > $@.tmp
	$(MV) $@.tmp $@

pics/stack_grow.o pics/vforkx.o: assym.h

pics/doprnt.o: $(LIBCDIR)/port/print/doprnt.c
	$(COMPILE.c) -o $@ $(LIBCDIR)/port/print/doprnt.c
	$(POST_PROCESS_O)

pics/atomic.o: $(SRC)/uts/loongarch64/os/atomic.c
	$(COMPILE.c) -o $@ $(SRC)/uts/loongarch64/os/atomic.c
	$(POST_PROCESS_O)

pics/lwp_mutex_unlock.o: $(LIBCDIR)/loongarch64/threads/lwp_mutex_unlock.c
	$(COMPILE.c) -o $@ $(LIBCDIR)/loongarch64/threads/lwp_mutex_unlock.c
	$(POST_PROCESS_O)

pics/thrp_unwind.o: $(LIBCDIR)/loongarch64/unwind/thrp_unwind.c
	$(COMPILE.c) -o $@ $(LIBCDIR)/loongarch64/unwind/thrp_unwind.c
	$(POST_PROCESS_O)

$(LIBCDIR)/port/gen/errlst.c + \
$(LIBCDIR)/port/gen/new_list.c: $(LIBCDIR)/port/gen/errlist $(LIBCDIR)/port/gen/errlist.awk
	cd $(LIBCDIR)/port/gen; $(AWK) -f errlist.awk < errlist

pics/errlst.o: $(LIBCDIR)/port/gen/errlst.c
pics/new_list.o: $(LIBCDIR)/port/gen/new_list.c
