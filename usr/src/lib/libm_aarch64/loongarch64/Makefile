include ../Makefile.com

pics/%.o: $(MSUN_BASE)/ld128/%.c
	$(COMPILE.c) -o $@ $<
	$(POST_PROCESS_O)

all: $(LIBS)

install: all $(ROOTLIBS) $(ROOTLINKS) $(ROOTCOMPATLINKS)
