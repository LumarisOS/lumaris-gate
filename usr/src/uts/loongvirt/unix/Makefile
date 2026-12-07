.DEFAULT_GOAL := all

unexport CPATH C_INCLUDE_PATH

ifndef OUT
$(error Set OUT to an existing build directory)
endif

SRC := $(abspath ../../..)
UTS := $(SRC)/uts
ARCH := $(UTS)/loongarch64
PLATFORM := $(UTS)/loongvirt
ZLIB := $(SRC)/contrib/zlib
BZIP2 := $(SRC)/common/bzip2
ZFS := $(UTS)/common/fs/zfs
CRYPTO_SRC := $(SRC)/common/crypto
CRYPTO_UTS := $(UTS)/common/crypto

include $(UTS)/common/Makefile.files

TARGET_TRIPLE := loongarch64-unknown-solaris2.11
CROSS_COMPILE ?= $(TARGET_TRIPLE)-
CC := $(CROSS_COMPILE)gcc
ifneq ($(shell $(CC) -dumpmachine 2>/dev/null),$(TARGET_TRIPLE))
$(error Required GCC target: $(TARGET_TRIPLE) (tried $(CC)))
endif
LD := $(CROSS_COMPILE)ld
NM := $(CROSS_COMPILE)nm
OBJDUMP := $(CROSS_COMPILE)objdump
AR := $(CROSS_COMPILE)ar
AWK ?= awk
RPCGEN ?= rpcgen
VTFONTCVT ?= vtfontcvt
RELEASE ?= 5.11
VERSION ?= SunOS Development
UNAME_M := $(notdir $(PLATFORM))
empty :=
space := $(empty) $(empty)
PRIV_NAMES := $(OUT)/include/sys/priv_names.h
PRIV_CONST := $(OUT)/include/sys/priv_const.h
RPC_SZTYPES := $(OUT)/include/rpc/rpc_sztypes.h
RPC_PMAP_PROT := $(OUT)/include/rpc/pmap_prot.h

CPPFLAGS += -D_KERNEL -D_ELF64 -D__EXTENSIONS__ -I$(ARCH) -I$(PLATFORM) -I$(UTS)/common \
	-I$(SRC)/head -I$(OUT)/include -nostdinc -isystem $(shell $(CC) -print-file-name=include)
ARCHFLAGS := -march=la64v1.0 -mabi=lp64s -mno-lsx -mno-lasx -mno-relax \
	-mstrict-align -mdirect-extern-access
USER_PROBE_FLAGS = $(filter-out -mabi=lp64s -mdirect-extern-access,$(ARCHFLAGS)) -mabi=lp64d
USER_CRT := $(SRC)/lib/crt
USER_LIBC := $(SRC)/lib/libc/loongarch64
USER_COMMON_SYS := $(SRC)/lib/libc/common/sys
USER_PORT_SYS := $(SRC)/lib/libc/port/sys
USER_SGS := $(SRC)/cmd/sgs
USER_RTLD := $(USER_SGS)/rtld/loongarch64
USER_RTLD_INC := -I$(USER_SGS)/include -I$(USER_RTLD)/../common \
	-I$(UTS)/common/krtld -I$(SRC)/common/elfcap -I$(SRC)/common/sgsrtcid
USER_RTLD_HEADERS := $(USER_RTLD)/../common/_rtld.h $(USER_SGS)/include/machdep.h \
	$(USER_SGS)/include/loongarch64/machdep_loongarch64.h $(ARCH)/sys/la_reloc.h
USER_SYSINC := -I$(USER_LIBC)/inc
USER_LIBC_INC := -I$(SRC)/lib/libc/inc
USER_FP_HEADER := $(SRC)/lib/libc/inc/base_conversion.h
USER_SYS_HEADERS := $(USER_LIBC)/inc/SYS.h $(ARCH)/sys/asm_linkage.h \
	$(ARCH)/sys/la_syscall.h $(UTS)/common/sys/syscall.h $(UTS)/common/sys/errno.h
USER_PROBE_SYS := $(addprefix $(OUT)/user-common-,alarm.o close.o execvex.o \
	getcpuid.o gethrtime.o _lgrp_home_fast.o read.o write.o _sigaction.o \
	sysinfo.o syslwp.o waitid.o) $(OUT)/user-execve.o $(OUT)/user-forkx.o \
	$(OUT)/user-door.o $(OUT)/user-getcontext.o $(OUT)/user-ucontext.o \
	$(OUT)/user-thread-machdep.o \
	$(OUT)/user-lwp-start.o $(OUT)/user-memset.o $(OUT)/user-fp-env.o \
	$(OUT)/user-fp-subr.o $(OUT)/user-flt-rounds.o \
	$(OUT)/user-setjmp.o $(OUT)/user-jump-context.o $(OUT)/user-upanic.o
USER_PROBE_SYS += $(OUT)/user-makectxt.o $(OUT)/user-vforkx.o $(OUT)/user-walkstack.o
CFLAGS += -std=gnu11 -O2 -g -Wall -Wextra -Werror -Wno-format -ffreestanding -fpie \
	-fvisibility=hidden -fno-stack-protector -fno-unwind-tables \
	-fno-asynchronous-unwind-tables -ffunction-sections -fdata-sections
LDFLAGS += --no-relax --build-id=none --gc-sections -z max-page-size=0x1000

OBJECTS := $(addprefix $(OUT)/,boot.o trap.o context.o kcopy.o onfault.o startup.o bootmem.o boot_mmu.o rtc.o hardclk.o \
	bootpages.o bootops.o mlsetup.o vm_machdep.o atomic.o lock.o intr.o \
	early_vm.o param.o hat_kpm.o hat_loongarch64.o swtch.o \
	memops.o memcmp.o boot_archive.o bootrd.o \
	ufsops.o hsfs.o bootrd_cpio.o bootfsops.o decompress.o elf_machdep.o kobj_isa.o kobj_reloc.o \
	kobj_mach.o reloc_fixture.o krtld_test.o krtld_fixture.o switch_test.o user_probe.o \
	inflate.o inftrees.o inffast.o adler32.o crc32.o zutil.o zmod.o zmod_subr.o)
KRTLD_OBJECTS := $(addprefix $(OUT)/,kobj.o kobj_lm.o kobj_subr.o kobj_bootflags.o)
OBJECTS += $(filter-out $(OUT)/kobj_bootflags.o,$(KRTLD_OBJECTS))
GENUNIX_BOOTSTRAP_OBJECTS := $(addprefix $(OUT)/,main.o space.o modctl.o modconf.o \
	memlist_new.o bp_map.o vm_page.o page_lock.o seg_kmem.o seg_kpm.o vmem.o vm_as.o vm_seg.o hat_refmod.o avl.o kmem.o \
	ffs.o kstat_fr.o list.o string.o mem_config_stubs.o strext.o watchpoint.o vm_pvn.o \
	ksyms_snapshot.o proc.o subr.o thread.o)
GENUNIX_BOOTSTRAP := $(OUT)/libgenunix-bootstrap.a
GENUNIX_RUNTIME_OS := audit_core audit_memory audit_zone autoconf bio bitmap bitset brand callb callout clock clock_highres clock_process \
	clock_realtime clock_thread clock_tick condvar cpu cpu_event cred cyclic ddi ddi_periodic \
	dacf dacf_clnt ddifm ddi_intr ddi_intr_irm ddi_nodeid ddi_ufm devcache devcfg devid_cache devpolicy dkioc_free_util \
	driver driver_lyr dtrace_subr errorq evchannels fio flock fm ftrace group instance kdi kiconv ksensor \
	id32 labelsys lgrp lgrp_topo lockstat_subr log_sysevent modhash modsubr ndifm nvpair_alloc_system pcifm retire_store \
	modsysfile msacct mutex pg pghw pid priv project refstr rwlock rwstlock sched schedctl semaphore \
	serializer session share sid sleepq softint strsubr sunddi sunmdi sunndi sunpci sunpm sysent task taskq \
	timer timers tlabel turnstile vfs_conf vm_meter vm_pageout vm_subr waitq zone \
	compress console contract copyops core dumpsubr exacct exec exit fbio fork klpd lwp pgrp policy pool printf procset rctl sig \
	aio_subr cpu_intr cpu_pm cpu_uarray ddi_hp_impl ddi_intr_impl grow ip_cksum iscsiboot_prop \
	logsubr mmapobj move netstack panic pool_pset port_subr putnext rctl_proc sctp_crc32 spawn streamio upanic urw vers
GENUNIX_RUNTIME_DISP := class cmt cmt_policy cpucaps cpupart disp disp_lock priocntl shuttle sysclass thread_intr
GENUNIX_RUNTIME_FS := dnlc fdbuffer fem fs_subr fsflush gfs lookup nbmlock pathname pkp_hash vfs vnode xattr
GENUNIX_RUNTIME_VM := page_retire seg_dev seg_hole seg_kp seg_map seg_spt seg_vn vm_anon vm_rm vm_swap vm_usage vpm
GENUNIX_RUNTIME_RPC := xdr xdr_array xdr_mem
GENUNIX_RUNTIME_ARCH := confunix ip_ocsum mutex_prim rwlock_prim thread_load thread_start
GENUNIX_RUNTIME_IO := avintr beep etheraddr l_strplumb pci_cap ptms_conf sad_conf sock_conf str_conf stream strsun sundlpi suntpi tty_common tty_ptyconf vcons_conf
GENUNIX_RUNTIME_SYSCALL := access acl adjtime alarm auditsys brandsys chdir chmod chown \
	cladm close corectl fcntl fdsync getcwd getdents getloadavg getpagesizes getpid getrandom gid \
	groups ioctl issetugid lgrpsys link lseek lwp_create lwp_info lwp_self lwp_sobj lwp_timer \
	lwpsys memcntl mkdir mknod mmapobjsys mount nice ntptime open p_online pathconf pause pgrpsys \
	poll ppriv processor_bind processor_info profil psecflags rctlsys readlink rename resolvepath \
	rlimit rusagesys rw sendfile sidsys sigaction sigaltstack signotify sigpending sigprocmask \
	sigqueue sigsendset sigsuspend sigtimedwait stat statfs statvfs strcalls symlink sync sysconfig \
	sysfs systeminfo tasksys time times uadmin ucredsys uid umask umount uname unlink utime \
	utssys uucopy yield
GENUNIX_RUNTIME_OBJECTS := $(addprefix $(OUT)/,$(addsuffix .o, \
	$(GENUNIX_RUNTIME_OS) $(GENUNIX_RUNTIME_DISP) $(GENUNIX_RUNTIME_FS) \
	$(GENUNIX_RUNTIME_VM) $(GENUNIX_RUNTIME_RPC) $(GENUNIX_RUNTIME_ARCH) \
	$(GENUNIX_RUNTIME_IO) $(GENUNIX_RUNTIME_SYSCALL) \
	acl_common blabel bootbanner conf ct_device ct_process devid devid_scsi exacct_core fnvpair fs_reparse id_space ilstr inet_ntop ippconf \
	ltos memchr nvpair nvpair_alloc_fixed octet popcountdi2 priv_const qsort secflags sha1 sscanf stdbit stol strtol strtoll strtoul strtoull \
	swap_subr swap_vnops u8_textprep uconv xattr_common))
GENUNIX_RUNTIME := $(OUT)/libgenunix-runtime-probe.a
GENUNIX_BZIP2_OBJECTS := $(addprefix $(OUT)/bz2,$(addsuffix .o,blocksort compress decompress randtable bzlib crctable huffman))
MODULE_EXPORTS := mod_install mod_remove mod_info mod_miscops
MP_DISCOVERY_OBJECTS := $(addprefix $(OUT)/,mp_probe.o mp_probe_entry.o)
BOOTSTRAP_ONLY_OBJECTS := $(addprefix $(OUT)/,early_callout.o early_mutex.o) $(MP_DISCOVERY_OBJECTS)
BOOT_CLOCK_OBJECTS := $(OUT)/timers.o
UNIX_INPUTS := $(OBJECTS) $(BOOTSTRAP_ONLY_OBJECTS) $(GENUNIX_BOOTSTRAP) \
	$(BOOT_CLOCK_OBJECTS) $(OUT)/dtracestubs.o
GATE_MAIN_VARIANTS := $(addprefix $(OUT)/,startup-main.o early_vm-main.o mlsetup-main.o)
GATE_MAIN_OBJECTS := $(filter-out $(OUT)/startup.o $(OUT)/early_vm.o $(OUT)/mlsetup.o,$(OBJECTS)) \
	$(GATE_MAIN_VARIANTS) $(MP_DISCOVERY_OBJECTS) $(addprefix $(OUT)/,gate_startup.o mp_startup.o mp_entry.o gate_intr.o cbe.o ddi_impl.o la_dma.o \
	lgrpplat.o gate_cpu.o gate_machdep.o kobj_kdi.o lwp_machdep.o fpu.o modstubs.o syscall.o \
	font.o font_8x16.o boot_fb.o)
GATE_MAIN_INPUTS := $(GATE_MAIN_OBJECTS) $(addprefix $(OUT)/,deflate.o trees.o) \
	$(GENUNIX_RUNTIME) $(OUT)/dtracestubs-main.o

MI_CFLAGS := $(filter-out -Werror -Wextra,$(CFLAGS)) -fno-strict-aliasing \
	-Wno-unused-variable -Wno-unused-function -Wno-unused-but-set-variable
MODULE_CFLAGS := -g0 -fno-pic -fno-pie -mcmodel=extreme -mexplicit-relocs=always
SPECFS_OBJECTS := $(addprefix $(OUT)/,specsubr.o specvfsops.o specvnops.o)
FIFOFS_OBJECTS := $(addprefix $(OUT)/,fifosubr.o fifovnops.o)
DEVFS_OBJECTS := $(addprefix $(OUT)/,devfs_subr.o devfs_vfsops.o devfs_vnops.o)
NAMEFS_OBJECTS := $(addprefix $(OUT)/,namevfs.o namevno.o)
PROCFS_MI_OBJECTS := $(addprefix $(OUT)/,prcontrol.o prsubr.o prusrio.o prvfsops.o prvnops.o)
PROCFS_OBJECTS := $(PROCFS_MI_OBJECTS) $(OUT)/prmachdep.o
DEV_OBJECTS := $(addprefix $(OUT)/,sdev_subr.o sdev_vfsops.o sdev_vnops.o \
	sdev_ptsops.o sdev_zvolops.o sdev_comm.o sdev_profile.o sdev_ncache.o \
	sdev_netops.o sdev_ipnetops.o sdev_vtops.o sdev_plugin.o)
CTFS_OBJECTS := $(addprefix $(OUT)/,ctfs_all.o ctfs_cdir.o ctfs_ctl.o \
	ctfs_event.o ctfs_latest.o ctfs_root.o ctfs_sym.o ctfs_tdir.o ctfs_tmpl.o)
OBJFS_OBJECTS := $(addprefix $(OUT)/,objfs_vfs.o objfs_root.o objfs_common.o \
	objfs_odir.o objfs_data.o)
MNTFS_OBJECTS := $(addprefix $(OUT)/,mntvfsops.o mntvnops.o)
BOOTFS_OBJECTS := $(addprefix $(OUT)/,bootfs_construct.o bootfs_vfsops.o bootfs_vnops.o)
SHAREFS_OBJECTS := $(addprefix $(OUT)/,sharetab.o sharefs_vfsops.o sharefs_vnops.o)
TMPFS_OBJECTS := $(addprefix $(OUT)/,tmp_dir.o tmp_subr.o tmp_tnode.o tmp_vfsops.o tmp_vnops.o)
FDFS_OBJECTS := $(OUT)/fdops.o
DOORFS_OBJECTS := $(addprefix $(OUT)/,door_support.o door_sys.o door_vnops.o)
PORTFS_OBJECTS := $(addprefix $(OUT)/,port.o port_vnops.o port_fd.o port_fop.o)
SYSCALL_OBJECTS := $(DOORFS_OBJECTS) $(PORTFS_OBJECTS) $(addprefix $(OUT)/,$(PIPE_OBJS))
SYSCALL_MODULES := $(addprefix $(OUT)/kernel/sys/,doorfs pipe portfs)
STARTUP_FS_OBJECTS := $(SPECFS_OBJECTS) $(FIFOFS_OBJECTS) $(DEVFS_OBJECTS) \
	$(DEV_OBJECTS) $(NAMEFS_OBJECTS) $(PROCFS_OBJECTS) $(CTFS_OBJECTS) \
	$(OBJFS_OBJECTS) $(MNTFS_OBJECTS) $(BOOTFS_OBJECTS) $(SHAREFS_OBJECTS) $(TMPFS_OBJECTS) $(FDFS_OBJECTS)
STARTUP_FS_MODULES := $(addprefix $(OUT)/kernel/fs/,specfs fifofs devfs dev \
	namefs procfs ctfs objfs mntfs bootfs sharefs tmpfs fdfs)
CONSOLE_DRIVER_OBJECTS := $(addprefix $(OUT)/,cons.o conskbd.o consms.o iwscons.o \
	wscons.o vcons.o tem.o tem_safe.o ldterm.o uwidth.o ttcompat.o)
EFIFB_OBJECTS := $(addprefix $(OUT)/,efifb.o gfxp_fb.o gfxp_bitmap.o)
KBTRANS_OBJECTS := $(addprefix $(OUT)/,kbtrans.o kbtrans_keytables.o kbtrans_polled.o kbtrans_streams.o usb_keytables.o)
CONSOLE_OBJECTS := $(addprefix $(OUT)/,consconfig.o consconfig_dacf.o consplat.o) \
	$(CONSOLE_DRIVER_OBJECTS) $(KBTRANS_OBJECTS) $(EFIFB_OBJECTS)
CONSOLE_MODULES := $(OUT)/kernel/dacf/consconfig_dacf \
	$(addprefix $(OUT)/kernel/misc/,consconfig kbtrans tem) \
	$(addprefix $(OUT)/kernel/drv/,cn conskbd consms efifb iwscn wc) \
	$(addprefix $(OUT)/kernel/strmod/,ldterm ttcompat)
CONSOLE_CONFIGS := $(addprefix $(OUT)/kernel/drv/,asy.conf cn.conf conskbd.conf consms.conf iwscn.conf wc.conf)
UFS_OBJECTS := $(addprefix $(OUT)/,ufs_alloc.o ufs_bmap.o ufs_dir.o ufs_xattr.o \
	ufs_inode.o ufs_subr.o ufs_tables.o ufs_vfsops.o ufs_vnops.o quota.o \
	quotacalls.o quota_ufs.o ufs_filio.o ufs_lockfs.o ufs_thread.o ufs_trans.o \
	ufs_acl.o ufs_panic.o ufs_directio.o ufs_log.o ufs_extvnops.o ufs_snap.o \
	lufs.o lufs_thread.o lufs_log.o lufs_map.o lufs_top.o lufs_debug.o)
HSFS_OBJECTS := $(addprefix $(OUT)/,hsfs_node.o hsfs_subr.o hsfs_vfsops.o \
	hsfs_vnops.o hsfs_susp.o hsfs_rrip.o hsfs_susp_subr.o)
ZFS_OBJECTS := $(addprefix $(OUT)/zfs/, $(ZFS_OBJS) $(LUA_OBJS) spa_boot.o)
SHA1_PROVIDER_OBJS := $(filter-out sha1.o,$(SHA1_OBJS))
ZFS_CRYPTO_OBJECTS := $(addprefix $(OUT)/crypto/, $(KCF_OBJS) $(SWRANDPROV_OBJS) \
	$(SHA1_PROVIDER_OBJS) $(SHA2_OBJS) $(SKEIN_OBJS) $(EDONR_OBJS))
ZFS_CRYPTO_MODULES := $(addprefix $(OUT)/kernel/misc/,kcf sha1 sha2 skein edonr) \
	$(OUT)/kernel/crypto/swrand
ROOT_FS_MODULES := $(addprefix $(OUT)/kernel/fs/,ufs hsfs zfs) $(OUT)/kernel/misc/fssnap_if \
	$(ZFS_CRYPTO_MODULES)
ROOT_DRIVER_MODULES := $(addprefix $(OUT)/kernel/drv/,rootnex laecam pseudo options clone)
ROOT_DRIVER_OBJECTS := $(addprefix $(OUT)/,rootnex.o laecam.o pseudonex.o options.o clone.o)
LOGIN_DRIVERS := kstat log mm random sad sy sysevent sysmsg
LOGIN_MODULES := $(addprefix $(OUT)/kernel/drv/,$(LOGIN_DRIVERS))
LOGIN_CONFIGS := $(addsuffix .conf,$(LOGIN_MODULES))
LOGIN_OBJECTS := $(addprefix $(OUT)/,gentty.o kstat.o log.o mem.o random.o sad.o sysevent.o sysmsg.o)
ELFEXEC_OBJECTS := $(addprefix $(OUT)/,elf.o elf_notes.o core_shstrtab.o)
INTPEXEC_OBJECTS := $(addprefix $(OUT)/,$(INTPEXEC_OBJS))
EXEC_MODULES := $(addprefix $(OUT)/kernel/exec/,elfexec intpexec)
DLD_OBJECTS := $(addprefix $(OUT)/,dld_drv.o dld_proto.o dld_str.o dld_flow.o)
DLS_OBJECTS := $(addprefix $(OUT)/,dls.o dls_link.o dls_mod.o dls_stat.o dls_mgmt.o)
MAC_OBJECTS := $(addprefix $(OUT)/,mac.o mac_bcast.o mac_client.o mac_datapath_setup.o mac_flow.o \
	mac_hio.o mac_mod.o mac_ndd.o mac_provider.o mac_sched.o mac_protect.o \
	mac_soft_ring.o mac_stat.o mac_util.o)
SCHED_OBJECTS := $(addprefix $(OUT)/,ts.o ts_dptbl.o) $(addprefix $(OUT)/sched/,$(SDC_OBJS))
SCHED_MODULES := $(addprefix $(OUT)/kernel/sched/,TS TS_DPTBL SDC)
VIRTIO_OBJECTS := $(addprefix $(OUT)/,virtio_main.o virtio_dma.o virtio_legacy.o virtio_modern.o virtio_mmio.o)
BLOCK_OBJECTS := $(OUT)/vioblk.o $(OUT)/blkdev.o $(OUT)/cmlb.o
BLOCK_MODULES := $(addprefix $(OUT)/kernel/,misc/virtio drv/vioblk drv/blkdev misc/cmlb)
MODULE_DEPS := $(addprefix $(OUT)/,specfs-deps.o dev-deps.o dld-deps.o dls-deps.o consconfig-deps.o conskbd-deps.o wc-deps.o ufs-deps.o ts-deps.o vioblk-deps.o blkdev-deps.o zfs-deps.o digest-deps.o swrand-deps.o random-deps.o pipe-deps.o)
INET := $(UTS)/common/inet
INET_DRIVERS := arp icmp icmp6 ip ip6 tcp tcp6 udp udp6
INET_MODULES := $(addprefix $(OUT)/kernel/, $(addprefix drv/,$(INET_DRIVERS)) \
	fs/sockfs misc/dcopy misc/md5 misc/hook misc/neti misc/cc cc/cc_sunreno \
	cc/cc_newreno cc/cc_cubic strmod/timod drv/vioif mac/mac_ether)
INET_CONFIGS := $(addprefix $(OUT)/kernel/drv/,$(addsuffix .conf,$(INET_DRIVERS) vioif))
INET_STRMODS := $(addprefix $(OUT)/kernel/strmod/,arp icmp ip tcp udp)
INET_SOCKMODS := $(addprefix $(OUT)/kernel/socketmod/,icmp tcp udp)

USB := $(UTS)/common/io/usb
USB_MODULES := $(addprefix $(OUT)/kernel/,misc/usba misc/hidparser \
	drv/xhci drv/hubd drv/usb_mid drv/usb_ia drv/hid strmod/usbkbm)
USB_OBJECTS := $(addprefix $(OUT)/usb/,$(USBA_OBJS) $(HIDPARSER_OBJS) \
	$(XHCI_OBJS) $(HUBD_OBJS) $(USB_MID_OBJS) $(USB_IA_OBJS) $(HID_OBJS) $(USBKBM_OBJS))

GATE_MODULES := $(STARTUP_FS_MODULES) $(SYSCALL_MODULES) $(CONSOLE_MODULES) $(ROOT_FS_MODULES) $(SCHED_MODULES) \
	$(ROOT_DRIVER_MODULES) $(LOGIN_MODULES) $(BLOCK_MODULES) $(addprefix $(OUT)/kernel/drv/,asy ramdisk dld) \
	$(EXEC_MODULES) $(INET_MODULES) $(USB_MODULES) $(addprefix $(OUT)/kernel/misc/,strplumb dls mac)
GATE_MODULE_EXPORTS := $(OUT)/gate-module-exports.rsp
RUNTIME_ZLIB_OBJECTS := $(addprefix $(OUT)/,inflate.o inftrees.o inffast.o \
	adler32.o crc32.o zutil.o deflate.o trees.o)

.PHONY: all krtld-objects genunix-runtime-objects gate-main-link ramdisk-module startup-fs-modules root-fs-modules serial-module elfexec-module gate-modules gate-init-probe
all: $(OUT)/unix $(OUT)/fssnap_if
krtld-objects: $(KRTLD_OBJECTS) $(OUT)/kobj_isa.o $(OUT)/kobj_reloc.o $(OUT)/kobj_mach.o
genunix-runtime-objects: $(GENUNIX_RUNTIME)
ramdisk-module: $(OUT)/ramdisk $(OUT)/kernel/drv/ramdisk $(OUT)/kernel/drv/ramdisk.conf
serial-module: $(CONSOLE_MODULES) $(OUT)/kernel/drv/asy $(CONSOLE_CONFIGS)
startup-fs-modules: $(STARTUP_FS_MODULES)
root-fs-modules: $(ROOT_FS_MODULES)
elfexec-module: $(OUT)/kernel/exec/elfexec
gate-modules: $(GATE_MODULE_EXPORTS) $(CONSOLE_CONFIGS) $(LOGIN_CONFIGS) $(addprefix $(OUT)/kernel/drv/,ramdisk.conf pseudo.conf options.conf clone.conf vioblk.conf dld.conf zfs.conf) $(OUT)/kernel/drv/zfs \
	$(INET_CONFIGS) $(INET_STRMODS) $(INET_SOCKMODS) $(OUT)/kernel/drv/xhci.conf
gate-main-link: $(GATE_MAIN_INPUTS) $(OUT)/unix.lds $(GATE_MODULE_EXPORTS)
	$(LD) $(LDFLAGS) -T $(OUT)/unix.lds $(addprefix -u ,$(MODULE_EXPORTS)) \
	    @$(GATE_MODULE_EXPORTS) -o $(OUT)/unix-main $(GATE_MAIN_INPUTS)

gate-init-probe: $(OUT)/gate-init-probe $(OUT)/gate-exec-probe \
	$(OUT)/gate-exec-phdr-probe $(OUT)/gate-exec-link-base-probe \
	$(OUT)/gate-execfd-probe $(OUT)/gate-interp-probe

$(OUT)/gate-init-probe.o: gate_init_probe.c gate_probe_syscall.h \
	$(ARCH)/sys/la_syscall.h $(ARCH)/sys/ucontext.h $(USER_FP_HEADER) \
	$(SRC)/lib/libc/inc/thr_uberdata.h $(SRC)/lib/libc/inc/thr_inlines.h | $(PRIV_NAMES)
	$(CC) $(CPPFLAGS) -U_KERNEL $(USER_LIBC_INC) $(USER_PROBE_FLAGS) $(CFLAGS) -fno-pie \
	    -fno-omit-frame-pointer -ftls-model=local-exec -c $< -o $@

$(OUT)/user-common-crt.o: $(USER_CRT)/common/common-crt.c | $(PRIV_NAMES)
	$(CC) $(CPPFLAGS) -U_KERNEL $(USER_PROBE_FLAGS) $(CFLAGS) -fno-pie -c $< -o $@

$(OUT)/user-%.o: $(USER_CRT)/loongarch64/%.S
	$(CC) $(CPPFLAGS) -U_KERNEL -D_ASM $(USER_PROBE_FLAGS) -c $< -o $@

$(OUT)/user-crt1.o: $(OUT)/user-mach-crt1.o $(OUT)/user-common-crt.o
	$(LD) --no-relax -r -o $@ $^

$(OUT)/user-syscall.o: $(USER_LIBC)/sys/syscall.S $(USER_SYS_HEADERS)
	$(CC) $(CPPFLAGS) -U_KERNEL -D_ASM $(USER_SYSINC) $(USER_PROBE_FLAGS) -c $< -o $@

$(OUT)/user-forkx.o: $(USER_LIBC)/sys/forkx.S $(USER_SYS_HEADERS)
	$(CC) $(CPPFLAGS) -U_KERNEL -D_ASM $(USER_SYSINC) $(USER_PROBE_FLAGS) -c $< -o $@

$(OUT)/user-door.o: $(USER_LIBC)/sys/door.S $(USER_SYS_HEADERS) $(UTS)/common/sys/door.h
	$(CC) $(CPPFLAGS) -U_KERNEL -D_ASM $(USER_SYSINC) $(USER_PROBE_FLAGS) -c $< -o $@

$(OUT)/user-cerror.o: $(USER_LIBC)/crt/cerror.S $(USER_SYS_HEADERS)
	$(CC) $(CPPFLAGS) -U_KERNEL -D_ASM $(USER_SYSINC) $(USER_PROBE_FLAGS) -c $< -o $@

$(OUT)/user-common-%.o: $(USER_COMMON_SYS)/%.S $(USER_SYS_HEADERS)
	$(CC) $(CPPFLAGS) -U_KERNEL -D_ASM $(USER_SYSINC) $(USER_PROBE_FLAGS) -c $< -o $@

$(OUT)/user-getcontext.o: $(USER_LIBC)/sys/getcontext.S $(USER_SYS_HEADERS) \
	$(ARCH)/sys/ucontext.h $(ARCH)/sys/regset.h
	$(CC) $(CPPFLAGS) -U_KERNEL -D_ASM $(USER_SYSINC) $(USER_PROBE_FLAGS) -c $< -o $@

$(OUT)/user-execve.o: $(USER_PORT_SYS)/execve.c $(SRC)/lib/libc/inc/lint.h \
	$(UTS)/common/sys/execx.h
	$(CC) $(CPPFLAGS) -U_KERNEL -I$(SRC)/lib/libc/inc $(USER_PROBE_FLAGS) $(CFLAGS) -fno-pie -c $< -o $@

$(OUT)/user-ucontext.o: $(USER_PORT_SYS)/ucontext.c $(SRC)/lib/libc/inc/lint.h \
	$(ARCH)/sys/ucontext.h
	$(CC) $(CPPFLAGS) -U_KERNEL -I$(SRC)/lib/libc/inc $(USER_PROBE_FLAGS) $(CFLAGS) -fno-pie -c $< -o $@

$(OUT)/user-thread-machdep.o: $(USER_LIBC)/threads/machdep.c \
	$(SRC)/lib/libc/inc/thr_uberdata.h $(SRC)/lib/libc/inc/thr_inlines.h | $(PRIV_NAMES)
	$(CC) $(CPPFLAGS) -U_KERNEL $(USER_LIBC_INC) $(USER_PROBE_FLAGS) $(CFLAGS) -fno-pie -c $< -o $@

$(OUT)/user-lwp-start.o: $(USER_LIBC)/threads/lwp_start.S $(USER_SYS_HEADERS)
	$(CC) $(CPPFLAGS) -U_KERNEL -D_ASM $(USER_SYSINC) $(USER_PROBE_FLAGS) -c $< -o $@

$(OUT)/user-fp-env.o: $(USER_LIBC)/fp/fp_env.c $(SRC)/head/ieeefp.h $(UTS)/common/sys/ieeefp.h
	$(CC) $(CPPFLAGS) -U_KERNEL $(USER_PROBE_FLAGS) $(CFLAGS) -fno-pie -c $< -o $@

$(OUT)/user-fp-subr.o: $(USER_LIBC)/fp/fp_subr.c $(USER_FP_HEADER)
	$(CC) $(CPPFLAGS) -U_KERNEL $(USER_LIBC_INC) $(USER_PROBE_FLAGS) $(CFLAGS) -fno-pie -c $< -o $@

$(OUT)/user-flt-rounds.o: $(SRC)/lib/libc/port/fp/__flt_rounds.c $(SRC)/head/float.h | $(PRIV_NAMES)
	$(CC) $(CPPFLAGS) -U_KERNEL $(USER_LIBC_INC) -I$(SRC)/lib/libnvpair \
	    $(USER_PROBE_FLAGS) $(CFLAGS) -fno-pie -c $< -o $@

$(OUT)/user-setjmp.o: $(USER_LIBC)/gen/setjmp.S $(USER_SYS_HEADERS) \
	$(ARCH)/sys/ucontext.h $(ARCH)/sys/regset.h
	$(CC) $(CPPFLAGS) -U_KERNEL -D_ASM $(USER_SYSINC) $(USER_PROBE_FLAGS) -c $< -o $@

$(OUT)/user-jump-context.o: $(USER_LIBC)/gen/jump_context.c \
	$(SRC)/head/iso/setjmp_iso.h $(SRC)/lib/libc/inc/thr_uberdata.h | $(PRIV_NAMES)
	$(CC) $(CPPFLAGS) -U_KERNEL $(USER_LIBC_INC) $(USER_PROBE_FLAGS) $(CFLAGS) -fno-pie -c $< -o $@

$(OUT)/user-makectxt.o: $(USER_LIBC)/gen/makectxt.c $(ARCH)/sys/ucontext.h
	$(CC) $(CPPFLAGS) -U_KERNEL $(USER_PROBE_FLAGS) $(CFLAGS) -fno-pie -c $< -o $@

$(OUT)/user-walkstack.o: $(SRC)/lib/libc/port/gen/walkstack.c $(ARCH)/sys/frame.h
	$(CC) $(CPPFLAGS) -U_KERNEL -U_ELF64 $(USER_LIBC_INC) $(USER_PROBE_FLAGS) \
	    $(CFLAGS) -Wno-sign-compare -fno-pie -c $< -o $@

$(OUT)/user-libc/assym.h: $(USER_LIBC)/genassym.cf $(SRC)/tools/scripts/genassym.sh \
	$(SRC)/lib/libc/inc/thr_uberdata.h $(SRC)/lib/libc/inc/thr_inlines.h | $(PRIV_NAMES)
	mkdir -p $(@D)
	$(SHELL) $(SRC)/tools/scripts/genassym.sh -- $(CC) $(CPPFLAGS) -U_KERNEL \
	    $(USER_LIBC_INC) $(USER_PROBE_FLAGS) < $< > $@.tmp
	mv $@.tmp $@

$(OUT)/user-vforkx.o: $(USER_LIBC)/sys/vforkx.S $(OUT)/user-libc/assym.h $(USER_SYS_HEADERS)
	$(CC) $(CPPFLAGS) -U_KERNEL -D_ASM -I$(OUT)/user-libc \
	    $(USER_SYSINC) $(USER_PROBE_FLAGS) -c $< -o $@

$(OUT)/user-upanic.o: $(USER_PORT_SYS)/upanic.c $(SRC)/head/upanic.h
	$(CC) $(CPPFLAGS) -U_KERNEL $(USER_PROBE_FLAGS) $(CFLAGS) -fno-pie -c $< -o $@

$(OUT)/user-memset.o: $(SRC)/common/util/memset.c
	$(CC) $(CPPFLAGS) -U_KERNEL -D_BOOT $(USER_PROBE_FLAGS) $(CFLAGS) -fno-pie -c $< -o $@

$(OUT)/gate-init-probe: $(OUT)/user-crt1.o $(OUT)/user-crti.o \
	$(OUT)/gate-init-probe.o $(OUT)/user-syscall.o $(OUT)/user-cerror.o \
	$(USER_PROBE_SYS) $(OUT)/user-crtn.o
	$(LD) $(LDFLAGS) -Ttext-segment=0x20000 -e _start -o $@ $^

$(OUT)/gate-exec-probe.o: gate_exec_probe.S $(UTS)/common/sys/syscall.h
	$(CC) $(CPPFLAGS) -U_KERNEL -D_ASM $(USER_PROBE_FLAGS) -c $< -o $@

$(OUT)/gate-exec-phdr-probe.lds: PROBE_LAYOUT_FLAGS = -DPROBE_PT_PHDR
$(OUT)/gate-exec-link-base-probe.lds: PROBE_LAYOUT_FLAGS = -DPROBE_LOAD_VADDR=0x20000

$(OUT)/gate-exec-probe.lds $(OUT)/gate-exec-phdr-probe.lds \
    $(OUT)/gate-exec-link-base-probe.lds: gate_exec_probe.lds Makefile
	$(CC) -E -P -x c $(PROBE_LAYOUT_FLAGS) $< -o $@

$(OUT)/gate-exec-probe $(OUT)/gate-exec-phdr-probe: %: $(OUT)/gate-exec-probe.o %.lds
	$(LD) $(LDFLAGS) -pie --no-dynamic-linker --hash-style=sysv -T $@.lds -o $@ $<

$(OUT)/gate-exec-link-base-probe: $(OUT)/gate-exec-probe.o $(OUT)/gate-exec-link-base-probe.lds
	$(LD) $(LDFLAGS) -shared --hash-style=sysv -T $@.lds -o $@ $<

$(OUT)/gate-execfd-probe: $(OUT)/gate-exec-probe.o gate_execfd_probe.lds Makefile
	$(LD) $(LDFLAGS) -shared --hash-style=sysv -T gate_execfd_probe.lds -o $@ $<

$(OUT)/gate-interp-probe.o: gate_interp_probe.c gate_probe_syscall.h \
	$(USER_RTLD_HEADERS) $(USER_RTLD)/../common/_inline_phdr.h
	$(CC) $(CPPFLAGS) -U_KERNEL $(USER_RTLD_INC) $(USER_LIBC_INC) $(USER_PROBE_FLAGS) $(CFLAGS) -fPIC -c $< -o $@

$(OUT)/user-rtld-boot.o: $(USER_RTLD)/boot.S $(UTS)/common/sys/link.h \
	$(UTS)/common/sys/auxv.h $(UTS)/common/sys/syscall.h
	$(CC) $(CPPFLAGS) -U_KERNEL -D_ASM $(USER_PROBE_FLAGS) -c $< -o $@

$(OUT)/user-rtld-boot-reloc.o: $(USER_RTLD)/boot_reloc.c $(ARCH)/sys/la_reloc.h
	$(CC) $(CPPFLAGS) -U_KERNEL $(USER_PROBE_FLAGS) $(CFLAGS) -fPIC -c $< -o $@

$(OUT)/user-rtld-setup.o: $(USER_RTLD)/_setup.c $(USER_RTLD_HEADERS)
	$(CC) $(CPPFLAGS) -U_KERNEL $(USER_RTLD_INC) $(USER_LIBC_INC) $(USER_PROBE_FLAGS) $(CFLAGS) -fPIC -c $< -o $@

$(OUT)/gate-interp-probe: $(OUT)/user-rtld-boot.o $(OUT)/user-rtld-boot-reloc.o \
	$(OUT)/user-rtld-setup.o $(OUT)/gate-interp-probe.o Makefile
	$(LD) $(LDFLAGS) --hash-style=sysv -shared -e _rt_boot \
	    -soname /sbin/gate-interp-probe -o $@ $(filter %.o,$^)

$(GATE_MODULE_EXPORTS): $(GATE_MODULES) Makefile
	@set -e; : > $@.required; \
	for module in $(GATE_MODULES); do \
		LC_ALL=C $(OBJDUMP) -p "$$module" > $@.dynamic; \
		: > $@.provided; \
		for dep in $$($(AWK) '$$1 == "NEEDED" { print $$2 }' $@.dynamic); do \
			case " $(GATE_MODULES) " in \
			*" $(OUT)/kernel/$$dep "*) \
				$(NM) -g --defined-only --format=posix "$(OUT)/kernel/$$dep" >> $@.provided ;; \
			*) printf '%s: module dependency not built by probe: %s\n' "$$module" "$$dep" >&2 ;; \
			esac; \
		done; \
		$(NM) -u --format=posix "$$module" > $@.undefined; \
		$(AWK) 'FILENAME == ARGV[1] { provided[$$1] = 1; next } \
		    $$2 == "U" && !($$1 in provided) { print "--require-defined=" $$1 }' \
		    $@.provided $@.undefined >> $@.required; \
	done
	LC_ALL=C sort -u $@.required > $@.tmp
	mv $@.tmp $@
	rm -f $@.required $@.dynamic $@.provided $@.undefined

$(PRIV_NAMES): $(UTS)/common/os/privs.awk $(UTS)/common/os/priv_defs
	mkdir -p $(@D)
	$(AWK) -v pubhfile=$@.tmp -f $^ && mv $@.tmp $@

$(PRIV_CONST): $(UTS)/common/os/privs.awk $(UTS)/common/os/priv_defs
	mkdir -p $(@D)
	$(AWK) -v privhfile=$@.tmp -f $^ && mv $@.tmp $@

$(OUT)/priv_const.c: $(UTS)/common/os/privs.awk $(UTS)/common/os/priv_defs
	$(AWK) -v cfile=$@.tmp -f $^ && mv $@.tmp $@

$(OUT)/priv_const.o: $(OUT)/priv_const.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/qsort.o: $(SRC)/common/util/qsort.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/cred.o $(OUT)/fs_subr.o $(OUT)/sid.o: CPPFLAGS += -I$(SRC)/common
$(OUT)/core.o: CPPFLAGS += -I$(SRC)/common/core
$(OUT)/dumpsubr.o: CPPFLAGS += -I$(SRC)/common

$(GENUNIX_BZIP2_OBJECTS): $(OUT)/bz2%.o: $(BZIP2)/%.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(GENUNIX_RUNTIME_OBJECTS): | $(PRIV_CONST)

$(RPC_SZTYPES): $(UTS)/common/rpc/rpc_sztypes.x Makefile
	mkdir -p $(@D)
	$(RPCGEN) -C -h $< > $@.rpcgen
	sed 's/\bu_quad_t\b/u_longlong_t/g; s/\bquad_t\b/longlong_t/g' $@.rpcgen > $@.tmp
	if cmp -s $@.tmp $@; then rm -f $@.tmp; else mv $@.tmp $@; fi
	rm -f $@.rpcgen

$(RPC_PMAP_PROT): $(UTS)/common/rpc/pmap_prot.x Makefile
	mkdir -p $(@D)
	$(AWK) 'BEGIN { print "#ifndef _RPC_PMAP_PROT_H\n#define _RPC_PMAP_PROT_H" } \
	    BEGIN { print "#include <rpc/rpc.h>" } \
	    /^%#else.*ndef _KERNEL/ { kernel = 1; next } \
	    /^%#endif.*ndef _KERNEL/ { kernel = 0; found = 1 } \
	    kernel && sub(/^%/, "") { print } \
	    END { if (!found) exit 1; print "#endif" }' $< > $@.tmp
	mv $@.tmp $@

$(OBJECTS) $(BOOTSTRAP_ONLY_OBJECTS) $(GENUNIX_BOOTSTRAP_OBJECTS) $(GENUNIX_RUNTIME_OBJECTS) $(OUT)/fssnap_if.o $(OUT)/ramdisk.o $(GATE_MAIN_OBJECTS): | $(PRIV_NAMES)

$(OUT)/unix: $(UNIX_INPUTS) $(OUT)/unix.lds
	$(LD) $(LDFLAGS) -T $(OUT)/unix.lds $(addprefix -u ,$(MODULE_EXPORTS)) \
	    -o $@ $(UNIX_INPUTS)

$(GENUNIX_BOOTSTRAP): $(GENUNIX_BOOTSTRAP_OBJECTS) Makefile
$(GENUNIX_RUNTIME): $(GENUNIX_BOOTSTRAP_OBJECTS) $(GENUNIX_RUNTIME_OBJECTS) $(GENUNIX_BZIP2_OBJECTS) Makefile
$(GENUNIX_BOOTSTRAP) $(GENUNIX_RUNTIME):
	rm -f $@.tmp
	$(AR) rcs $@.tmp $(filter %.o,$^)
	mv $@.tmp $@

$(OUT)/dtracestubs.S: $(OBJECTS) $(BOOTSTRAP_ONLY_OBJECTS) $(BOOT_CLOCK_OBJECTS) $(GENUNIX_BOOTSTRAP_OBJECTS)
$(OUT)/dtracestubs-main.S: $(GATE_MAIN_OBJECTS) $(GENUNIX_BOOTSTRAP_OBJECTS) $(GENUNIX_RUNTIME_OBJECTS) $(GATE_MODULES)
$(OUT)/dtracestubs.S $(OUT)/dtracestubs-main.S:
	$(NM) -u $^ | awk '$$2 ~ /^__dtrace_probe_/ { print $$2 }' | sort -u | \
	    awk 'BEGIN { print ".text" } { print ".globl " $$1 "\n.type " $$1 ", @function\n" $$1 ":\n\tret\n.size " $$1 ", . - " $$1 }' > $@

$(OUT)/dtracestubs.o $(OUT)/dtracestubs-main.o: $(OUT)/%.o: $(OUT)/%.S
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) -c $< -o $@

$(OUT)/unix.lds: ldscript.loongarch64
	$(CC) $(CPPFLAGS) -E -P -x assembler-with-cpp -MMD -MP $< -o $@

$(OUT)/%.o: $(ARCH)/ml/%.S
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) -g -MMD -MP -c $< -o $@

$(OUT)/%.o: $(ARCH)/vm/%.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/%.o: $(ARCH)/os/%.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/swtch.o: CPPFLAGS += -D_MACHDEP
$(OUT)/gate_machdep.o: CFLAGS += -Wno-unknown-pragmas

$(OUT)/%.o: $(PLATFORM)/os/%.c
	$(CC) $(CPPFLAGS) -D_MACHDEP $(ARCHFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(GATE_MAIN_VARIANTS): $(OUT)/%-main.o: $(PLATFORM)/os/%.c
	$(CC) $(CPPFLAGS) -D_MACHDEP -DLA_GATE_MAIN_PROBE $(ARCHFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/%.o: $(PLATFORM)/vm/%.c
	$(CC) $(CPPFLAGS) -D_MACHDEP $(ARCHFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/memlist_new.o: $(UTS)/common/os/memlist_new.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(addprefix $(OUT)/,$(addsuffix .o,vm_page page_lock seg_kmem seg_kpm vm_as vm_seg vm_pvn hat_refmod $(GENUNIX_RUNTIME_VM))): $(OUT)/%.o: $(UTS)/common/vm/%.c
	$(CC) $(CPPFLAGS) -D_MACHDEP $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/main.o $(OUT)/modctl.o $(OUT)/modconf.o $(OUT)/space.o $(OUT)/vmem.o $(OUT)/kmem.o $(OUT)/kstat_fr.o $(OUT)/mem_config_stubs.o $(OUT)/strext.o $(OUT)/subr.o $(OUT)/watchpoint.o $(OUT)/bp_map.o: $(OUT)/%.o: $(UTS)/common/os/%.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(addprefix $(OUT)/,$(addsuffix .o,$(filter-out vers,$(GENUNIX_RUNTIME_OS)) ksyms_snapshot proc)): $(OUT)/%.o: $(UTS)/common/os/%.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/clock_tick.o $(OUT)/cpu.o $(OUT)/cpu_intr.o $(OUT)/cpu_pm.o \
$(OUT)/rctl_proc.o $(OUT)/softint.o $(OUT)/vm_pageout.o: CPPFLAGS += -D_MACHDEP
$(OUT)/clock_tick.o: private ARCHFLAGS += -mno-direct-extern-access
$(OUT)/clock.o $(OUT)/sysent.o $(OUT)/timer.o $(OUT)/timers.o: CPPFLAGS += -U__EXTENSIONS__
UTS_DEFINES = -DUTS_RELEASE="$(subst $(space),_,$(strip $(RELEASE)))" \
	-DUTS_VERSION="$(subst $(space),_,$(strip $(VERSION)))" -DUTS_PLATFORM="$(UNAME_M)"

.PHONY: check-uts-version
$(OUT)/uts-version: check-uts-version
	mkdir -p $(@D)
	printf '%s\n' '$(UTS_DEFINES)' > $@.tmp
	if cmp -s $@.tmp $@; then rm -f $@.tmp; else mv $@.tmp $@; fi

$(OUT)/vers.o: $(UTS)/common/os/vers.c $(OUT)/uts-version Makefile
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(CFLAGS) -MMD -MP \
	    $(foreach define,$(UTS_DEFINES),'$(define)') -c $< -o $@

$(addprefix $(OUT)/,$(addsuffix .o,$(GENUNIX_RUNTIME_DISP) thread)): $(OUT)/%.o: $(UTS)/common/disp/%.c
	$(CC) $(CPPFLAGS) -D_MACHDEP $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(addprefix $(OUT)/,$(addsuffix .o,$(GENUNIX_RUNTIME_FS))): $(OUT)/%.o: $(UTS)/common/fs/%.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/tlabel.o $(OUT)/vfs.o: CPPFLAGS += -I$(UTS)/common/fs/zfs
$(OUT)/vfs.o: | $(RPC_SZTYPES)

$(OUT)/conf.o: $(UTS)/common/io/conf.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/avintr.o: CPPFLAGS += -D_MACHDEP

$(addprefix $(OUT)/,$(addsuffix .o,$(GENUNIX_RUNTIME_IO))): $(OUT)/%.o: $(UTS)/common/io/%.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(addprefix $(OUT)/,$(addsuffix .o,$(GENUNIX_RUNTIME_SYSCALL))): $(OUT)/%.o: $(UTS)/common/syscall/%.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/acl.o $(OUT)/utssys.o: CPPFLAGS += -I$(SRC)/common

$(OUT)/blabel.o: $(SRC)/common/tsol/blabel.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/ippconf.o: $(UTS)/common/ipp/ippconf.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/ct_device.o: $(UTS)/common/contract/device.c
$(OUT)/ct_process.o: $(UTS)/common/contract/process.c
$(OUT)/ct_device.o $(OUT)/ct_process.o:
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/swap_subr.o $(OUT)/swap_vnops.o: $(OUT)/%.o: $(UTS)/common/fs/swapfs/%.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/acl_common.o: $(SRC)/common/acl/acl_common.c
	$(CC) $(CPPFLAGS) -I$(SRC)/common $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(addprefix $(OUT)/,$(addsuffix .o,$(GENUNIX_RUNTIME_RPC))): $(OUT)/%.o: $(UTS)/common/rpc/%.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/nvpair.o $(OUT)/nvpair_alloc_fixed.o $(OUT)/fnvpair.o: $(OUT)/%.o: $(SRC)/common/nvpair/%.c
$(OUT)/id_space.o: $(SRC)/common/idspace/id_space.c
$(OUT)/ilstr.o: $(SRC)/common/ilstr/ilstr.c
$(OUT)/bootbanner.o: CPPFLAGS += -DBOOTBANNER1='"^o Version ^v ^w-bit"' \
	-DBOOTBANNER2='""' -DBOOTBANNER3='""' -DBOOTBANNER4='""' -DBOOTBANNER5='""'
$(OUT)/bootbanner.o: $(SRC)/common/bootbanner/bootbanner.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@
$(OUT)/ilstr.o:
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@
$(OUT)/devid.o: $(SRC)/common/devid/devid.c
$(OUT)/devid_scsi.o: $(SRC)/common/devid/devid_scsi.c
$(OUT)/exacct_core.o: $(SRC)/common/exacct/exacct_core.c
$(OUT)/fs_reparse.o: $(SRC)/common/fsreparse/fs_reparse.c
$(OUT)/octet.o: $(SRC)/common/net/dhcp/octet.c
$(OUT)/secflags.o: $(SRC)/common/secflags/secflags.c
$(OUT)/stdbit.o: $(SRC)/common/bitext/stdbit.c
$(OUT)/stol.o: $(SRC)/common/tsol/stol.c
$(OUT)/xattr_common.o: $(SRC)/common/xattr/xattr_common.c
$(OUT)/stol.o: CPPFLAGS += -I$(SRC)/common
$(OUT)/devid.o $(OUT)/devid_scsi.o $(OUT)/exacct_core.o $(OUT)/fnvpair.o $(OUT)/fs_reparse.o $(OUT)/id_space.o \
$(OUT)/nvpair.o $(OUT)/nvpair_alloc_fixed.o $(OUT)/octet.o $(OUT)/secflags.o $(OUT)/stdbit.o \
$(OUT)/stol.o $(OUT)/xattr_common.o:
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/nvpair.o $(OUT)/nvpair_alloc_system.o $(addprefix $(OUT)/,$(addsuffix .o,$(GENUNIX_RUNTIME_RPC))): | $(RPC_SZTYPES)

$(OUT)/sha1.o: $(SRC)/common/crypto/sha1/sha1.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/u8_textprep.o $(OUT)/uconv.o: $(OUT)/%.o: $(SRC)/common/unicode/%.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/font.o: $(SRC)/common/font/font.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/font_8x16.c: $(SRC)/data/consfonts/ter-u16n.bdf
	$(VTFONTCVT) -f source -o $@ $<

$(OUT)/font_8x16.o: $(OUT)/font_8x16.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/startup-main.o $(OUT)/boot_fb.o: CPPFLAGS += -I$(UTS)/armv8 -I$(UTS)/armv8/boot

$(OUT)/boot_fb.o: $(UTS)/armv8/boot/boot_fb.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(EFIFB_OBJECTS): CPPFLAGS += -I$(UTS)/armv8
$(OUT)/efifb.o: $(UTS)/armv8/io/efifb.c
$(OUT)/gfxp_fb.o $(OUT)/gfxp_bitmap.o: $(OUT)/%.o: $(UTS)/armv8/io/gfx_private/%.c
$(EFIFB_OBJECTS):
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) $(MODULE_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/fssnap_if.o $(OUT)/ramdisk.o $(OUT)/asy.o $(OUT)/strplumb.o: $(OUT)/%.o: $(UTS)/common/io/%.c | $(PRIV_NAMES)
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) $(MODULE_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/fssnap_if $(OUT)/ramdisk: %: %.o
	$(LD) --no-relax -r -o $@ $<

$(OUT)/kernel/drv/asy $(OUT)/kernel/drv/ramdisk: $(OUT)/kernel/drv/%: $(OUT)/%.o
	mkdir -p $(@D)
	$(LD) --no-relax -r -o $@ $^

$(OUT)/kernel/misc/strplumb: $(OUT)/strplumb.o
	mkdir -p $(@D)
	$(LD) --no-relax -r -o $@ $^

$(CONSOLE_CONFIGS) $(addprefix $(OUT)/kernel/drv/,ramdisk.conf pseudo.conf options.conf clone.conf): $(OUT)/kernel/drv/%: $(UTS)/common/io/%
	mkdir -p $(@D)
	cp $< $@

$(OUT)/elf.o $(OUT)/elf_notes.o: $(OUT)/%.o: $(UTS)/common/exec/elf/%.c
$(OUT)/core_shstrtab.o: $(SRC)/common/core/core_shstrtab.c
$(INTPEXEC_OBJECTS): $(OUT)/%.o: $(UTS)/common/exec/intp/%.c
$(ELFEXEC_OBJECTS): | $(PRIV_CONST) $(PRIV_NAMES)
	$(CC) $(CPPFLAGS) -I$(SRC)/common/core $(ARCHFLAGS) $(MI_CFLAGS) $(MODULE_CFLAGS) -MMD -MP -c $< -o $@
$(INTPEXEC_OBJECTS): | $(PRIV_NAMES)
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) $(MODULE_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/kernel/exec/elfexec: $(ELFEXEC_OBJECTS)
$(OUT)/kernel/exec/intpexec: $(INTPEXEC_OBJECTS)
$(EXEC_MODULES):
	mkdir -p $(@D)
	$(LD) --no-relax -r -o $@ $^

$(SPECFS_OBJECTS): $(OUT)/%.o: $(UTS)/common/fs/specfs/%.c
$(FIFOFS_OBJECTS): $(OUT)/%.o: $(UTS)/common/fs/fifofs/%.c
$(DEVFS_OBJECTS): $(OUT)/%.o: $(UTS)/common/fs/devfs/%.c
$(DEV_OBJECTS): $(OUT)/%.o: $(UTS)/common/fs/dev/%.c
$(NAMEFS_OBJECTS): $(OUT)/%.o: $(UTS)/common/fs/namefs/%.c
$(PROCFS_MI_OBJECTS): $(OUT)/%.o: $(UTS)/common/fs/proc/%.c
$(OUT)/prmachdep.o: $(ARCH)/fs/proc/prmachdep.c
$(CTFS_OBJECTS): $(OUT)/%.o: $(UTS)/common/fs/ctfs/%.c
$(OBJFS_OBJECTS): $(OUT)/%.o: $(UTS)/common/fs/objfs/%.c
$(MNTFS_OBJECTS): $(OUT)/%.o: $(UTS)/common/fs/mntfs/%.c
$(BOOTFS_OBJECTS): $(OUT)/%.o: $(UTS)/common/fs/bootfs/%.c
$(SHAREFS_OBJECTS): $(OUT)/%.o: $(UTS)/common/fs/sharefs/%.c
$(TMPFS_OBJECTS): $(OUT)/%.o: $(UTS)/common/fs/tmpfs/%.c
$(FDFS_OBJECTS): $(OUT)/%.o: $(UTS)/common/fs/fd/%.c
$(UFS_OBJECTS): $(OUT)/%.o: $(UTS)/common/fs/ufs/%.c
$(HSFS_OBJECTS): $(OUT)/%.o: $(UTS)/common/fs/hsfs/%.c
$(OUT)/pseudonex.o $(OUT)/options.o $(OUT)/clone.o: $(OUT)/%.o: $(UTS)/common/io/%.c
$(LOGIN_OBJECTS): $(OUT)/%.o: $(UTS)/common/io/%.c
$(LOGIN_CONFIGS): $(OUT)/kernel/drv/%.conf: $(UTS)/common/io/%.conf
	mkdir -p $(@D)
	cp $< $@
$(OUT)/rootnex.o $(OUT)/laecam.o: $(OUT)/%.o: $(PLATFORM)/io/%.c
$(VIRTIO_OBJECTS): $(OUT)/%.o: $(UTS)/common/io/virtio/%.c
$(OUT)/vioblk.o: $(UTS)/common/io/vioblk/vioblk.c
$(OUT)/vioblk.o: CPPFLAGS += -I$(UTS)/common/io/virtio
$(OUT)/blkdev.o: $(UTS)/common/io/blkdev/blkdev.c
$(OUT)/cmlb.o: $(UTS)/common/io/cmlb.c
$(OUT)/kernel/drv/vioblk.conf: $(UTS)/common/io/vioblk/vioblk.conf
	mkdir -p $(@D)
	cp $< $@
$(OUT)/kernel/drv/dld.conf: $(UTS)/common/io/dld/dld.conf
	mkdir -p $(@D)
	cp $< $@
$(OUT)/kernel/drv/zfs.conf: $(ZFS)/zfs.conf
	mkdir -p $(@D)
	cp $< $@
$(OUT)/kernel/drv/zfs: $(OUT)/kernel/fs/zfs
	mkdir -p $(@D)
	ln -f $< $@
$(OUT)/ufs_subr.o $(OUT)/ufs_panic.o: CPPFLAGS += -U__EXTENSIONS__
$(OUT)/consconfig.o $(OUT)/consconfig_dacf.o $(CONSOLE_DRIVER_OBJECTS): $(OUT)/%.o: $(UTS)/common/io/%.c
$(KBTRANS_OBJECTS): $(OUT)/%.o: $(UTS)/common/io/kbtrans/%.c
$(OUT)/consplat.o: $(PLATFORM)/os/consplat.c
$(DLD_OBJECTS): $(OUT)/%.o: $(UTS)/common/io/dld/%.c
$(DLS_OBJECTS): $(OUT)/%.o: $(UTS)/common/io/dls/%.c
$(MAC_OBJECTS): $(OUT)/%.o: $(UTS)/common/io/mac/%.c
$(OUT)/door_sys.o $(OUT)/door_vnops.o: $(OUT)/%.o: $(UTS)/common/fs/doorfs/%.c
$(PORTFS_OBJECTS): $(OUT)/%.o: $(UTS)/common/fs/portfs/%.c
$(addprefix $(OUT)/,$(PIPE_OBJS)): $(OUT)/%.o: $(UTS)/common/syscall/%.c
$(OUT)/door_support.o: $(ARCH)/os/door_support.c
$(DLD_OBJECTS) $(DLS_OBJECTS) $(MAC_OBJECTS): CPPFLAGS += -I$(UTS)/common/io/bpf
$(DEV_OBJECTS): CPPFLAGS += -I$(UTS)/common/fs/zfs -I$(UTS)/common/io/bpf
$(STARTUP_FS_OBJECTS) $(SYSCALL_OBJECTS) $(DLD_OBJECTS) $(DLS_OBJECTS) $(MAC_OBJECTS) $(filter-out $(EFIFB_OBJECTS),$(CONSOLE_OBJECTS)) $(UFS_OBJECTS) $(HSFS_OBJECTS) $(ROOT_DRIVER_OBJECTS) $(LOGIN_OBJECTS) $(VIRTIO_OBJECTS) $(BLOCK_OBJECTS): | $(PRIV_CONST) $(PRIV_NAMES)
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) $(MODULE_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/kernel/fs/specfs: $(SPECFS_OBJECTS) $(OUT)/specfs-deps.o
$(OUT)/kernel/fs/fifofs: $(FIFOFS_OBJECTS)
$(OUT)/kernel/fs/devfs: $(DEVFS_OBJECTS)
$(OUT)/kernel/fs/namefs: $(NAMEFS_OBJECTS)
$(OUT)/kernel/fs/procfs: $(PROCFS_OBJECTS)
$(OUT)/kernel/fs/ctfs: $(CTFS_OBJECTS)
$(OUT)/kernel/fs/objfs: $(OBJFS_OBJECTS)
$(OUT)/kernel/fs/mntfs: $(MNTFS_OBJECTS)
$(OUT)/kernel/fs/bootfs: $(BOOTFS_OBJECTS)
$(OUT)/kernel/fs/sharefs: $(SHAREFS_OBJECTS)
$(OUT)/kernel/fs/tmpfs: $(TMPFS_OBJECTS)
$(OUT)/kernel/fs/fdfs: $(FDFS_OBJECTS)
$(OUT)/kernel/sys/doorfs: $(DOORFS_OBJECTS)
$(OUT)/kernel/sys/pipe: $(addprefix $(OUT)/,$(PIPE_OBJS)) $(OUT)/pipe-deps.o
$(OUT)/kernel/sys/portfs: $(PORTFS_OBJECTS)
$(OUT)/pipe-deps.o: CPPFLAGS += -DLA_MODULE_PIPE
$(OUT)/specfs-deps.o: CPPFLAGS += -DLA_MODULE_SPECFS
$(OUT)/dev-deps.o: CPPFLAGS += -DLA_MODULE_DEV
$(OUT)/dld-deps.o: CPPFLAGS += -DLA_MODULE_DLD
$(OUT)/dls-deps.o: CPPFLAGS += -DLA_MODULE_DLS
$(OUT)/consconfig-deps.o: CPPFLAGS += -DLA_MODULE_CONSCONFIG
$(OUT)/conskbd-deps.o: CPPFLAGS += -DLA_MODULE_CONSKBD
$(OUT)/wc-deps.o: CPPFLAGS += -DLA_MODULE_WC
$(OUT)/ufs-deps.o: CPPFLAGS += -DLA_MODULE_UFS
$(OUT)/ts-deps.o: CPPFLAGS += -DLA_MODULE_TS
$(OUT)/vioblk-deps.o: CPPFLAGS += -DLA_MODULE_VIOBLK
$(OUT)/blkdev-deps.o: CPPFLAGS += -DLA_MODULE_BLKDEV
$(OUT)/zfs-deps.o: CPPFLAGS += -DLA_MODULE_ZFS
$(OUT)/digest-deps.o: CPPFLAGS += -DLA_MODULE_DIGEST
$(OUT)/swrand-deps.o: CPPFLAGS += -DLA_MODULE_SWRAND
$(OUT)/random-deps.o: CPPFLAGS += -DLA_MODULE_RANDOM
$(MODULE_DEPS): module-deps.S
	$(CC) $(CPPFLAGS) -D_ASM $(ARCHFLAGS) -MMD -MP -c $< -o $@

$(OUT)/ts.o $(OUT)/ts_dptbl.o: $(OUT)/%.o: $(UTS)/common/disp/%.c
$(addprefix $(OUT)/sched/,$(SDC_OBJS)): $(OUT)/sched/%.o: $(UTS)/common/disp/%.c
$(SCHED_OBJECTS): | $(PRIV_NAMES)
	mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) $(MODULE_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/kernel/sched/TS: $(OUT)/ts.o $(OUT)/ts-deps.o
$(OUT)/kernel/sched/TS_DPTBL: $(OUT)/ts_dptbl.o
$(OUT)/kernel/sched/SDC: $(addprefix $(OUT)/sched/,$(SDC_OBJS))
$(OUT)/kernel/fs/dev: $(DEV_OBJECTS) $(OUT)/dev-deps.o
$(OUT)/kernel/drv/dld: $(DLD_OBJECTS) $(OUT)/dld-deps.o
$(OUT)/kernel/misc/dls: $(DLS_OBJECTS) $(OUT)/dls-deps.o
$(OUT)/kernel/misc/mac: $(MAC_OBJECTS)
$(OUT)/kernel/misc/consconfig: $(OUT)/consconfig.o $(OUT)/consconfig-deps.o
$(OUT)/kernel/dacf/consconfig_dacf: $(OUT)/consconfig_dacf.o $(OUT)/consplat.o
$(OUT)/kernel/misc/kbtrans: $(KBTRANS_OBJECTS)
$(OUT)/kernel/drv/cn: $(OUT)/cons.o
$(OUT)/kernel/drv/conskbd: $(OUT)/conskbd.o $(OUT)/conskbd-deps.o
$(OUT)/kernel/drv/consms: $(OUT)/consms.o
$(OUT)/kernel/drv/efifb: $(EFIFB_OBJECTS)
$(OUT)/kernel/drv/iwscn: $(OUT)/iwscons.o
$(OUT)/kernel/drv/wc: $(OUT)/wscons.o $(OUT)/vcons.o $(OUT)/wc-deps.o
$(OUT)/kernel/misc/tem: $(OUT)/tem.o $(OUT)/tem_safe.o $(OUT)/consconfig-deps.o
$(OUT)/kernel/strmod/ldterm: $(OUT)/ldterm.o $(OUT)/uwidth.o
$(OUT)/kernel/strmod/ttcompat: $(OUT)/ttcompat.o
$(OUT)/kernel/fs/ufs: $(UFS_OBJECTS) $(OUT)/ufs-deps.o
$(OUT)/kernel/fs/hsfs: $(HSFS_OBJECTS)
$(OUT)/kernel/fs/zfs: $(ZFS_OBJECTS) $(OUT)/zfs-deps.o
$(OUT)/kernel/misc/kcf: $(addprefix $(OUT)/crypto/,$(KCF_OBJS))
$(OUT)/kernel/misc/sha1: $(addprefix $(OUT)/crypto/,$(SHA1_PROVIDER_OBJS)) $(OUT)/digest-deps.o Makefile
$(OUT)/kernel/misc/sha2: $(addprefix $(OUT)/crypto/,$(SHA2_OBJS)) $(OUT)/digest-deps.o
$(OUT)/kernel/misc/skein: $(addprefix $(OUT)/crypto/,$(SKEIN_OBJS)) $(OUT)/digest-deps.o
$(OUT)/kernel/misc/edonr: $(addprefix $(OUT)/crypto/,$(EDONR_OBJS)) $(OUT)/digest-deps.o
$(OUT)/kernel/crypto/swrand: $(addprefix $(OUT)/crypto/,$(SWRANDPROV_OBJS)) $(OUT)/swrand-deps.o
$(OUT)/kernel/misc/fssnap_if: $(OUT)/fssnap_if.o
$(OUT)/kernel/drv/rootnex: $(OUT)/rootnex.o
$(OUT)/kernel/drv/laecam: $(OUT)/laecam.o
$(OUT)/kernel/drv/pseudo: $(OUT)/pseudonex.o
$(OUT)/kernel/drv/options: $(OUT)/options.o
$(OUT)/kernel/drv/clone: $(OUT)/clone.o
$(OUT)/kernel/drv/mm: $(OUT)/mem.o
$(OUT)/kernel/drv/random: $(OUT)/random.o $(OUT)/random-deps.o
$(OUT)/kernel/drv/sy: $(OUT)/gentty.o
$(filter-out $(OUT)/kernel/drv/mm $(OUT)/kernel/drv/random $(OUT)/kernel/drv/sy,$(LOGIN_MODULES)): $(OUT)/kernel/drv/%: $(OUT)/%.o
$(OUT)/kernel/misc/virtio: $(VIRTIO_OBJECTS)
$(OUT)/kernel/drv/vioblk: $(OUT)/vioblk.o $(OUT)/vioblk-deps.o
$(OUT)/kernel/drv/blkdev: $(OUT)/blkdev.o $(OUT)/blkdev-deps.o
$(OUT)/kernel/misc/cmlb: $(OUT)/cmlb.o
$(STARTUP_FS_MODULES) $(CONSOLE_MODULES) $(ROOT_FS_MODULES) $(ROOT_DRIVER_MODULES) $(LOGIN_MODULES) $(SCHED_MODULES) $(BLOCK_MODULES) $(OUT)/kernel/drv/dld $(OUT)/kernel/misc/dls $(OUT)/kernel/misc/mac $(SYSCALL_MODULES): module.lds
	mkdir -p $(@D)
	$(LD) --no-relax -r -T module.lds -o $@ $(filter %.o,$^)

$(ZFS_OBJECTS): CPPFLAGS += -I$(ZFS) -I$(ZFS)/lua -I$(SRC)/common -I$(SRC)/common/zfs
$(OUT)/zfs/lz4.o: CPPFLAGS += -I$(SRC)/common/lz4
$(ZFS_CRYPTO_OBJECTS): CPPFLAGS += -I$(CRYPTO_SRC)
$(ZFS_OBJECTS) $(ZFS_CRYPTO_OBJECTS): | $(PRIV_NAMES) $(PRIV_CONST) $(RPC_SZTYPES)
define compile_module_objects
$(OUT)/$(1)/%.o: $(2)/%.c
	mkdir -p $$(@D)
	$$(CC) $$(CPPFLAGS) $$(ARCHFLAGS) $$(MI_CFLAGS) $$(MODULE_CFLAGS) -MMD -MP -c $$< -o $$@
endef

$(foreach dir,$(ZFS) $(ZFS)/lua $(SRC)/common/zfs $(SRC)/common/lz4 $(UTS)/riscv64/fs/zfs,\
	$(eval $(call compile_module_objects,zfs,$(dir))))
$(foreach dir,$(addprefix $(CRYPTO_UTS)/,api core io spi) \
	$(addprefix $(CRYPTO_SRC)/,modes rng sha1 sha2 skein edonr),\
	$(eval $(call compile_module_objects,crypto,$(dir))))

INET_SOURCE_DIRS := $(INET) $(addprefix $(INET)/,arp cc icmp ilb ip rts sctp tcp udp) \
	$(UTS)/common/os $(UTS)/common/io $(UTS)/common/io/vioif \
	$(UTS)/common/io/mac/plugins $(UTS)/common/fs/sockfs \
	$(CRYPTO_UTS)/io $(CRYPTO_SRC)/md5 $(SRC)/common/inet $(SRC)/common/net/patricia
$(foreach dir,$(INET_SOURCE_DIRS),$(eval $(call compile_module_objects,inet,$(dir))))

define gate_subdir_module
$(OUT)/kernel/$(2): $(addprefix $(OUT)/$(1)/,$(3)) $(if $(4),$(OUT)/$(1)/$(notdir $(2))-deps.o) module.lds
	mkdir -p $$(@D)
	$$(LD) --no-relax -r -T module.lds -o $$@ $$(filter %.o,$$^)
ifneq ($(strip $(4)),)
$(OUT)/$(1)/$(notdir $(2))-deps.o: module-deps.S Makefile
	mkdir -p $$(@D)
	$$(CC) $$(CPPFLAGS) -D_ASM $$(ARCHFLAGS) '-DLA_MODULE_DEPS=$(foreach dep,$(4),needed $(dep) ;)' -c $$< -o $$@
endif
endef

define inet_module
$(call gate_subdir_module,inet,$(1),$(2),$(3))
INET_OBJECTS += $(2)
endef

$(eval $(call inet_module,drv/ip,$(IP_OBJS),misc/md5 misc/kcf crypto/swrand misc/hook misc/neti misc/cc cc/cc_sunreno cc/cc_newreno cc/cc_cubic))
$(eval $(call inet_module,drv/ip6,$(IP6_OBJS),drv/ip))
$(eval $(call inet_module,drv/arp,$(ARP_OBJS),drv/ip))
$(eval $(call inet_module,drv/icmp,$(ICMP_OBJS),drv/ip fs/sockfs))
$(eval $(call inet_module,drv/icmp6,$(ICMP6_OBJS),drv/ip drv/ip6 drv/icmp))
$(eval $(call inet_module,drv/tcp,$(TCP_OBJS),drv/ip misc/md5 fs/sockfs))
$(eval $(call inet_module,drv/tcp6,$(TCP6_OBJS),drv/tcp drv/ip drv/ip6))
$(eval $(call inet_module,drv/udp,$(UDP_OBJS),drv/ip fs/sockfs))
$(eval $(call inet_module,drv/udp6,$(UDP6_OBJS),drv/udp drv/ip drv/ip6))
$(eval $(call inet_module,fs/sockfs,$(SOCK_OBJS),drv/ip))
$(eval $(call inet_module,misc/dcopy,dcopy.o))
$(eval $(call inet_module,misc/md5,$(MD5_OBJS),misc/kcf))
$(eval $(call inet_module,misc/hook,$(HOOK_OBJS)))
$(eval $(call inet_module,misc/neti,$(NETI_OBJS),misc/hook))
$(eval $(call inet_module,misc/cc,$(CC_OBJS)))
$(eval $(call inet_module,cc/cc_sunreno,$(CC_SUNRENO_OBJS),misc/cc))
$(eval $(call inet_module,cc/cc_newreno,$(CC_NEWRENO_OBJS),misc/cc))
$(eval $(call inet_module,cc/cc_cubic,$(CC_CUBIC_OBJS),misc/cc cc/cc_newreno))
$(eval $(call inet_module,strmod/timod,$(TIMOD_OBJS)))
$(eval $(call inet_module,drv/vioif,$(VIOIF_OBJS),misc/virtio misc/mac))
$(eval $(call inet_module,mac/mac_ether,$(MAC_ETHER_OBJS),misc/mac))

USB_SOURCE_DIRS := $(addprefix $(USB)/,hcd/xhci usba hubd usb_mid usb_ia \
	clients/hid clients/hidparser clients/usbkbm)
$(foreach dir,$(USB_SOURCE_DIRS),$(eval $(call compile_module_objects,usb,$(dir))))
$(eval $(call gate_subdir_module,usb,misc/usba,$(USBA_OBJS)))
$(eval $(call gate_subdir_module,usb,misc/hidparser,$(HIDPARSER_OBJS),misc/usba))
$(eval $(call gate_subdir_module,usb,drv/xhci,$(XHCI_OBJS),misc/usba))
$(eval $(call gate_subdir_module,usb,drv/hubd,$(HUBD_OBJS),misc/usba))
$(eval $(call gate_subdir_module,usb,drv/usb_mid,$(USB_MID_OBJS),misc/usba))
$(eval $(call gate_subdir_module,usb,drv/usb_ia,$(USB_IA_OBJS),misc/usba))
$(eval $(call gate_subdir_module,usb,drv/hid,$(HID_OBJS),misc/usba misc/hidparser dacf/consconfig_dacf))
$(eval $(call gate_subdir_module,usb,strmod/usbkbm,$(USBKBM_OBJS),misc/usba misc/kbtrans misc/hidparser))
$(USB_OBJECTS): | $(PRIV_CONST) $(PRIV_NAMES)
$(OUT)/kernel/drv/xhci.conf: $(USB)/hcd/xhci/xhci.conf
	mkdir -p $(@D)
	cp $< $@
-include $(USB_OBJECTS:.o=.d)

$(addprefix $(OUT)/inet/,$(INET_OBJECTS)): CPPFLAGS += -I$(UTS)/common/io/bpf
$(addprefix $(OUT)/inet/,$(INET_OBJECTS)): | $(PRIV_CONST) $(PRIV_NAMES) $(RPC_SZTYPES)
$(OUT)/inet/ip_if.o: CPPFLAGS += -DNO_NFS_DLBOOT
$(addprefix $(OUT)/inet/,tcp.o tcp_bind.o udp.o): $(RPC_PMAP_PROT)
$(OUT)/inet/md5.o $(OUT)/inet/md5_mod.o: CPPFLAGS += -I$(CRYPTO_SRC)
$(addprefix $(OUT)/inet/,$(VIOIF_OBJS)): CPPFLAGS += -I$(UTS)/common/io/virtio

$(OUT)/inet_ntop.o: $(INET)/ip/inet_ntop.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(INET_CONFIGS): $(OUT)/kernel/drv/%.conf: %.conf
	mkdir -p $(@D)
	cp $< $@
vpath %.conf $(addprefix $(INET)/,arp ip tcp udp) $(UTS)/common/io/vioif

$(INET_STRMODS): $(OUT)/kernel/strmod/%: $(OUT)/kernel/drv/%
	mkdir -p $(@D)
	ln -f $< $@
$(INET_SOCKMODS): $(OUT)/kernel/socketmod/%: $(OUT)/kernel/drv/%
	mkdir -p $(@D)
	ln -f $< $@

-include $(addprefix $(OUT)/inet/,$(INET_OBJECTS:.o=.d))

$(OUT)/string.o: $(SRC)/common/util/string.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/memcmp.o: $(SRC)/common/util/memcmp.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/sscanf.o: CPPFLAGS += -I$(SRC)/common
$(OUT)/ffs.o $(OUT)/memchr.o $(OUT)/popcountdi2.o $(OUT)/sscanf.o $(OUT)/strtol.o $(OUT)/strtoll.o $(OUT)/strtoul.o $(OUT)/strtoull.o: $(OUT)/%.o: $(SRC)/common/util/%.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/ltos.o: $(SRC)/common/tsol/ltos.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/avl.o: $(SRC)/common/avl/avl.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/list.o: $(SRC)/common/list/list.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/bootrd.o: $(UTS)/common/krtld/bootrd.c
	$(CC) $(CPPFLAGS) -DBOOTRD_SEGKMEM $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/kobj_isa.o $(OUT)/kobj_reloc.o: $(OUT)/%.o: $(ARCH)/krtld/%.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/kobj_bootflags.o: CPPFLAGS += -I$(SRC)/common
$(KRTLD_OBJECTS) $(OUT)/kobj_kdi.o: $(OUT)/%.o: $(UTS)/common/krtld/%.c | $(PRIV_NAMES)
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/krtld_fixture.elf: krtld_fixture.c
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) $(CFLAGS) -g0 -fno-pic -fno-pie \
	    -mcmodel=extreme -mexplicit-relocs=always -c $< -o $@

$(OUT)/krtld_fixture.o: krtld_fixture.S $(OUT)/krtld_fixture.elf
	$(CC) $(CPPFLAGS) $(ARCHFLAGS) -DMODULE_ELF='"$(OUT)/krtld_fixture.elf"' -c $< -o $@

$(OUT)/ufsops.o $(OUT)/hsfs.o $(OUT)/bootrd_cpio.o $(OUT)/bootfsops.o $(OUT)/decompress.o: $(OUT)/%.o: $(SRC)/common/fs/%.c
	$(CC) $(CPPFLAGS) -I$(ZLIB) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/inflate.o $(OUT)/deflate.o $(OUT)/trees.o: CPPFLAGS += -DHAVE_MEMCPY -include sys/systm.h
$(OUT)/deflate.o $(OUT)/trees.o: Makefile
$(RUNTIME_ZLIB_OBJECTS): $(OUT)/%.o: $(ZLIB)/%.c
	$(CC) $(CPPFLAGS) -I$(ZLIB) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/zmod.o $(OUT)/zmod_subr.o: $(OUT)/%.o: $(UTS)/common/zmod/%.c
	$(CC) $(CPPFLAGS) -I$(ZLIB) $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

$(OUT)/param.o: $(UTS)/common/conf/param.c
	$(CC) $(CPPFLAGS) -D_MACHDEP $(ARCHFLAGS) $(MI_CFLAGS) -MMD -MP -c $< -o $@

-include $(OBJECTS:.o=.d) $(BOOTSTRAP_ONLY_OBJECTS:.o=.d) \
	$(GENUNIX_BOOTSTRAP_OBJECTS:.o=.d) $(GENUNIX_RUNTIME_OBJECTS:.o=.d) \
	$(GENUNIX_BZIP2_OBJECTS:.o=.d) \
	$(KRTLD_OBJECTS:.o=.d) $(GATE_MAIN_OBJECTS:.o=.d) $(STARTUP_FS_OBJECTS:.o=.d) $(SYSCALL_OBJECTS:.o=.d) \
	$(UFS_OBJECTS:.o=.d) $(HSFS_OBJECTS:.o=.d) $(ZFS_OBJECTS:.o=.d) $(ZFS_CRYPTO_OBJECTS:.o=.d) \
	$(ROOT_DRIVER_OBJECTS:.o=.d) $(LOGIN_OBJECTS:.o=.d) $(SCHED_OBJECTS:.o=.d) \
	$(VIRTIO_OBJECTS:.o=.d) $(BLOCK_OBJECTS:.o=.d) \
	$(ELFEXEC_OBJECTS:.o=.d) $(INTPEXEC_OBJECTS:.o=.d) $(DLD_OBJECTS:.o=.d) $(DLS_OBJECTS:.o=.d) $(MAC_OBJECTS:.o=.d) $(MODULE_DEPS:.o=.d) $(CONSOLE_OBJECTS:.o=.d) \
	$(RUNTIME_ZLIB_OBJECTS:.o=.d) $(OUT)/fssnap_if.d $(OUT)/ramdisk.d $(OUT)/asy.d $(OUT)/strplumb.d $(OUT)/unix.d
