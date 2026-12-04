include ../Makefile.com
include ../../Makefile.lib.64

install: $(ROOTOBJECTS) $(ROOTCOMPATLINKS)

%.o: %.S
	$(COMPILE.s) -o $@ $<
	$(POST_PROCESS_O)
