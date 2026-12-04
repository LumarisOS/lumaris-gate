include		$(SRC)/cmd/sgs/librtld/Makefile.com
include		$(SRC)/Makefile.master.64

CPPFLAGS +=	-D_ELF64 -I$(SRC)/uts/loongarch64/krtld
CONVLIBDIR =	$(CONVLIBDIR64)
ELFLIBDIR =	$(ELFLIBDIR64)

.KEEP_STATE:

all:		$(DYNLIB) $(LIBLINKS)

install:	all $(ROOTLIBS) $(ROOTCOMPATLINKS)

include		$(SRC)/cmd/sgs/librtld/Makefile.targ
