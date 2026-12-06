include ../Makefile.com
include ../../Makefile.lib.64

$(CRT1) := LD = $(GLD)

install: $(ROOTOBJECTS) $(ROOTCOMPATLINKS)

%.o: %.S
	$(COMPILE.s) -o $@ $<
	$(POST_PROCESS_O)
