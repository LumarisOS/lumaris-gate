BASEPLAT =	loongarch64

P_COMOBJS =	debugdata.o \
		analyze.o elf.o external.o globals.o \
		malloc.o paths.o setup.o util.o \
		dlfcns.o config_elf.o locale.o tsort.o \
		remove.o move.o tls.o cap.o
S_COMOBJS =	debug.o audit.o object.o
P_MACHOBJS =	loongarch64_elf.o _setup.o boot_reloc.o
P_ASOBJS =	boot.o binder.o

CRTSRCS =	../../../../lib/crt/loongarch64
CRTI =		pics/crti.o
CRTN =		pics/crtn.o
CRTS =		$(CRTI) $(CRTN)

include		../../../../Makefile.master
include		$(SRC)/cmd/sgs/rtld/Makefile.com
include		$(SRC)/lib/Makefile.lib.64

DTROBJ =
RTLD_DTRACE =
MAPFILE-ORDER =	../common/mapfile-order-gcc
SONAME =	/lib/ld.so.1
CPPFLAGS +=	-D_ELF64
LDLIBS +=	$(ELFLIBDIR)
SGSMSGTARG +=	$(SGSMSG32) $(SGSMSG64)

.KEEP_STATE:

all:		$(RTLD)

install:	all $(ROOTDYNLIB) $(ROOTCOMPATLINKS)

include		$(SRC)/cmd/sgs/rtld/Makefile.targ
