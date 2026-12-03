UTSBASE = ../..
include $(UTSBASE)/../Makefile.master

MODULE = bootfs
OBJECTS = $(BOOTFS_OBJS:%=$(OBJS_DIR)/%)
ROOTMODULE = $(ROOT_FS_DIR)/$(MODULE)

include $(UTSBASE)/riscv64/Makefile.riscv64

ALL_TARGET = $(BINARY)
INSTALL_TARGET = $(BINARY) $(ROOTMODULE)

.KEEP_STATE:

def: $(DEF_DEPS)
all: $(ALL_DEPS)
clean: $(CLEAN_DEPS)
clobber: $(CLOBBER_DEPS)
install: $(INSTALL_DEPS)

include $(UTSBASE)/riscv64/Makefile.targ
