include		../Makefile.com

.KEEP_STATE:

ELFLIBDIR =	$(ELFLIBDIR64)
LDDBGLIBDIR =	$(LDDBGLIBDIR64)
CONVLIBDIR =	$(CONVLIBDIR64)

$(ROOTFS_DYNLIB64) :=	FILEMODE= 755

all:		$(DYNLIB) $(LIBLINKS)

install:	all $(ROOTFS_DYNLIB)

include		../Makefile.targ
include		$(SRC)/Makefile.master.64
