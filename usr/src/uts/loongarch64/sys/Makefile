include ../../../Makefile.master

HDRS =		\
	archsystm.h	\
	asm_linkage.h	\
	bootconf.h	\
	bootinfo.h	\
	bootvfs.h	\
	cpu.h		\
	ddi_isa.h	\
	frame.h		\
	inline.h	\
	kdi_machimpl.h	\
	la_cpu.h	\
	la_syscall.h	\
	machbrand.h	\
	machlock.h	\
	machsig.h	\
	machtypes.h	\
	mutex_impl.h	\
	obpdefs.h	\
	pcb.h		\
	privregs.h	\
	procfs_isa.h	\
	promif.h	\
	regset.h	\
	spl.h		\
	stack.h		\
	stat_impl.h	\
	synch32.h	\
	ucontext.h	\
	utrap.h		\
	vmparam.h

ROOTDIR =	$(ROOT)/usr/include/sys
ROOTHDRS =	$(HDRS:%=$(ROOTDIR)/%)
CHECKHDRS =	$(HDRS:%.h=%.check)

.KEEP_STATE:

.PARALLEL: $(CHECKHDRS) $(ROOTHDRS)

install_h: $(ROOTDIR) .WAIT $(ROOTHDRS)

$(ROOTDIR):
	$(INS.dir)

$(ROOTDIR)/%: %
	$(INS.file)

check: $(CHECKHDRS)
