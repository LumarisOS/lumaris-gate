include ../Makefile.com
include ../../Makefile.lib.64

install: $(ROOTOBJECTS64) $(ROOTCOMPATLINKS64)

%.o: %.S
	$(COMPILE.s) -o $@ $<
	$(POST_PROCESS_O)
