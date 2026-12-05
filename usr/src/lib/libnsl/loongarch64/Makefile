include ../Makefile.com
include ../../Makefile.lib.64

# We do a blanket override of these here because it's simpler to compile
# the whole 64-bit library with PIC instead of "generically" compiling
# large parts of the 32-bit library with PIC unnecessarily.

loongarch64_C_PICFLAGS = $(loongarch64_C_BIGPICFLAGS)

install: all $(ROOTLIBS) $(ROOTLINKS) $(ROOTCOMPATLINKS)
