include ../Makefile.com
include $(SRC)/lib/Makefile.lib.64

CERRWARN += -_gcc=-Wno-cast-function-type
LDLIBS += -lgcc

install: all $(ROOTLIBS) $(ROOTLINKS)

include ../Makefile.targ
