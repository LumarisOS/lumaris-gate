ISASRCDIR =	.

include ../Makefile.com
include ../../Makefile.lib.64

CFLAGS64 +=	-_gcc=-fno-omit-frame-pointer

TYPES=library standalone

INSTALL_DEPS_library = $(ROOTLINKS) $(ROOTLIBS) \
	$(ROOTCOMPATLINKS)

include ../Makefile.targ
