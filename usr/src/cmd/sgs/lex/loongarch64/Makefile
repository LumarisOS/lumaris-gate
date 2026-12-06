include ../../../Makefile.cmd
include ../../../Makefile.cmd.64
include ../Makefile.com
include ../../../../lib/Makefile.lib.64

.KEEP_STATE:

all: $(PROG)

all_lib: $(LIBS)

install: all $(ROOTPROG) $(ROOTFORMS) $(ROOTCCSBINLINK)

install_lib: all_lib $(ROOTLIBS) $(ROOTLINKS) $(DYNLINKLIB) $(ROOTCOMPATLINKS)

include ../Makefile.targ
include ../../../Makefile.targ
