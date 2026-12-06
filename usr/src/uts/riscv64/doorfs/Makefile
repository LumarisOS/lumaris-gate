UTSBASE = ../..
include $(UTSBASE)/../Makefile.master

MODULE = doorfs
OBJECTS = $(DOORFS_OBJS:%=$(OBJS_DIR)/%)
ROOTMODULE = $(ROOT_SYS_DIR)/$(MODULE)

include $(UTSBASE)/riscv64/Makefile.riscv64

DOORFS_OBJS = door_vnops.o door_sys.o door_support.o

ALL_TARGET = $(BINARY)
INSTALL_TARGET = $(BINARY) $(ROOTMODULE)

CERRWARN += -_gcc=-Wno-parentheses $(CNOWARN_UNINIT)

.KEEP_STATE:

def: $(DEF_DEPS)
all: $(ALL_DEPS)
clean: $(CLEAN_DEPS)
clobber: $(CLOBBER_DEPS)
install: $(INSTALL_DEPS)

include $(UTSBASE)/riscv64/Makefile.targ
