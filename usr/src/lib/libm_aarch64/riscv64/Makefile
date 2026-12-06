include ../Makefile.com

DYNFLAGS = -Wl,-soname,$(DYNLIB),-z,text,-z,defs

pics/%.o: $(MSUN_BASE)/ld128/%.c
	$(COMPILE.c) -o $@ $<
	$(POST_PROCESS_O)

all: $(LIBS)

install: all $(ROOTLIBS) $(ROOTLINKS) $(ROOTCOMPATLINKS)
