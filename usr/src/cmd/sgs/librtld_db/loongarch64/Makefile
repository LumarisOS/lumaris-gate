COMOBJS64 =	rtld_db.o rd_elf64.o
PLTOBJS =	plt64_resolution.o
PLTSRCS =	plt64_resolution.c

include		../Makefile.com
include		$(SRC)/lib/Makefile.lib.64

COMOBJS =
MSGSRCS =	../common/rtld_db.c ../common/rd_elf.c $(PLTSRCS) $(BLTDATA)

.KEEP_STATE:

all:		$(DYNLIB) $(LINTLIB)

install:	all $(ROOTFS_DYNLIB) $(ROOTFS_LINKS) $(ROOTCOMPATLINKS)

include		../Makefile.targ
