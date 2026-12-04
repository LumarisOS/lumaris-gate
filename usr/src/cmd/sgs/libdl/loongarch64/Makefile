include		$(SRC)/lib/Makefile.filter.com
include		../Makefile.com
include		$(SRC)/lib/Makefile.lib.64

DYNFLAGS +=	-F /usr/lib/ld.so.1

install:	all $(ROOTLIBDIR) .WAIT $(ROOTLIBS) $(ROOTLINKS) \
		$(ROOTCOMPATLINKS)

include		$(SRC)/lib/Makefile.filter.targ
