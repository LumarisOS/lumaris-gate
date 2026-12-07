# Lumaris LoongArch64 on QEMU

LoongArch64 runs on QEMU `virt` with `la464` CPUs and EDK II. The EFI
application can start either the bootstrap self-tests or `unix-main`, which
enters Gate `main()` on CPU0 with the required `genunix` objects linked in.
The Gate kernel loads startup modules and launches a PLV3 PID 1 test
program from an HSFS, UFS, or ZFS root. HSFS can use the EFI archive
as a ramdisk. VirtIO disks can supply HSFS, UFS, or a ZFS boot dataset.
The test covers native system calls, ELF interpreter entry, serial
console input and output, and cross-process Doors RPC. The bootstrap also
tests secondary CPU wakeup and remote IPIs. A Gate boot with four QEMU CPUs
onlined all four CPUs on a writable UFS root. Validation of the installed
SMF login stack remains pending.

## Build and Run

Install a LoongArch64 GCC cross compiler, GNU binutils with the
`pei-loongarch64` objcopy target (tested with GNU binutils 2.46), `mtools`,
`qemu-system-loongarch64`, and LoongArch64 EDK II firmware. The bootstrap
and link probe default to `loongarch64-unknown-solaris2.11-` and require
its GCC to report `loongarch64-unknown-solaris2.11`. Set
`CROSS_COMPILE` to select another installation of that toolchain. The EFI
and kernel builds exclude standard include directories and link directly
with `ld` without startup objects or target libraries. The image builder
rejects `PT_INTERP` and `PT_DYNAMIC` in the EFI intermediate ELF and `unix`.

On OpenIndiana, use `CROSS_COMPILE` to select the GCC `il-15_2_0` Solaris
cross compiler and the corresponding GNU binutils; `GMAKE` selects GNU make.
Configure GNU binutils 2.46 with `--target=loongarch64-unknown-solaris2.11`
for the kernel and its probes. This configuration provides LoongArch PE/COFF
for the EFI conversion and a link-editor that supports shared ELF and PIE
for the probes. The `loongarch64-unknown-elf` configuration does not support
those links. Keep this set of binutils distinct from the Gate link-editor
used for Solaris userland. The kernel uses `-mabi=lp64s`; do not substitute
its objects or archives for the LP64D libraries in a userland sysroot.

From the gate root, choose a build directory that does not yet exist:

```sh
out=/tmp/lumaris-loongarch64-build
usr/src/tools/scripts/build-loongarch64-kernel "$out"
usr/src/tools/scripts/run-loongarch64-qemu --test "$out/esp.img"
```

To compile-check all shared `krtld` objects, including the boot-flags code
not yet linked into the bootstrap image:

```sh
make -C usr/src/uts/loongvirt/unix OUT="$out" krtld-objects
```

To build the Gate kernel, startup modules and the PID 1 probe, make
`rpcgen` and `vtfontcvt` available. `VTFONTCVT` can name the host tool
explicitly. `gate-main-link` writes `$out/unix-main`. The ESP still contains
the bootstrap image until you install `unix-main` on it.

```sh
make -C usr/src/uts/loongvirt/unix OUT="$out" gate-modules gate-main-link gate-init-probe
```

`gate-modules` writes LoongArch ELF `ET_REL` modules and driver configuration
under `$out/kernel`. These include the Gate dispatcher class, VFS and
pseudo filesystems, ELF execution module, STREAMS console drivers and
VirtIO block stack, as well as the loadable `sys/doorfs` and `sys/pipe`
syscall modules. The module set also includes the IPv4 and IPv6 STREAMS
drivers and their configuration files. Copy the entire `$out/kernel` tree
so the driver, `strmod`, and `socketmod` entries are available at boot.
Strong imports must be provided by the primary kernel
or a built direct dependency. At boot, the runtime module loader reads
the modules from the archive and then from the mounted root. The LoongArch
`procfs` build excludes legacy ioctls and old pagedata reads.

### USB keyboard console

Build `gate-modules` and `gate-main-link` together and install the matching
kernel and modules into the ESP and boot archive. The minimal image builder
supplies the HID rules in `/etc/dacf.conf` when that file is missing.
Add the following aliases to `/etc/driver_aliases` in the archive:

```text
xhci "pci1b36,d"
hubd "usbif,class9"
usb_mid "usb,device"
usb_ia "usb,ia"
hid "usbif,class3"
```

Assign unused major numbers to `xhci`, `hubd`, `usb_mid`, `usb_ia` and `hid`
in `/etc/name_to_major`. To select USB keyboard input when `efifb` attaches,
include the following line in the archive's `/boot/solaris/bootenv.rc`:

```text
setprop console 'text'
```

Run `run-uefi-minimal-qemu` with `--display gtk --gpu ramfb` or
`--display gtk --gpu bochs`. The runner supplies `qemu-xhci` and `usb-kbd`.
For the serial smoke test, use `--test` without display or GPU options.

### Gate test from a VirtIO root disk

For a standalone Lumaris archive and minimal console, see
[Standalone Lumaris UEFI boot](UEFI-MINIMAL.md).

With `xorriso` installed, prepare a Rock Ridge boot archive and a separate
HSFS disk. Run the commands from the Gate source root after building the
kernel and probes. The disk supplies the PID 1 probe, its interpreter and
the ELF test executables. Verbose boot lets the runner check the actual
root device.

```sh
fixture=$(mktemp -d)
archive="$fixture/archive"
disk="$fixture/disk"
mkdir -p "$archive"/{dev/fd,devices,etc/dfs,etc/svc/volatile,proc,sbin,system/{boot,contract,object},tmp,var}
cp -R "$out/kernel" "$archive/kernel"
cp usr/src/uts/riscv64/os/name_to_sysnum "$archive/etc/name_to_sysnum"
touch "$archive"/etc/{driver_classes,minor_perm,mnttab,dfs/sharetab}
printf '#path_to_inst_bootstrap_1\n' > "$archive/etc/path_to_inst"
printf 'vioblk "pci1af4,1042"\npseudo "zconsnex"\n' > "$archive/etc/driver_aliases"
ln -s ../devices/pseudo/cn@0:console "$archive/dev/console"
ln -s ../devices/pseudo/mm@0:null "$archive/dev/null"
ln -s ../devices/pseudo/mm@0:zero "$archive/dev/zero"
ln -s ../devices/pseudo/kstat@0:kstat "$archive/dev/kstat"
ln -s ../devices/pseudo/random@0:urandom "$archive/dev/urandom"
ln -s ../devices/pseudo/sysmsg@0:msglog "$archive/dev/msglog"
cat > "$archive/etc/name_to_major" <<'EOF'
rootnex 0
ramdisk 1
asy 2
pseudo 3
options 4
clone 5
cn 6
conskbd 7
consms 8
iwscn 9
wc 10
laecam 11
vioblk 12
blkdev 13
dld 14
kstat 15
log 16
mm 17
random 18
sad 19
sysevent 20
sysmsg 21
arp 22
icmp 23
icmp6 24
ip 25
ip6 26
tcp 27
tcp6 28
udp 29
udp6 30
EOF
cat > "$archive/etc/system" <<'EOF'
rootfs: hsfs
rootdev: /pci@20000000/pci1af4,1042@2/blkdev@0,0:q
set boothowto = 0x2000
EOF
cp -a "$archive" "$disk"
install "$out/gate-init-probe" "$disk/sbin/init"
install "$out/gate-exec-probe" "$out/gate-exec-phdr-probe" \
    "$out/gate-exec-link-base-probe" "$out/gate-execfd-probe" \
    "$out/gate-interp-probe" "$disk/sbin/"
xorriso -as mkisofs -R -o "$fixture/boot_archive" "$archive"
xorriso -as mkisofs -R -o "$fixture/root.iso" "$disk"
cp "$out/esp.img" "$fixture/gate-esp.img"
mcopy -o -i "$fixture/gate-esp.img" "$out/unix-main" ::/platform/loongvirt/kernel/unix
mcopy -o -i "$fixture/gate-esp.img" "$fixture/boot_archive" ::/boot_archive
QEMU_ROOT_DISK="$fixture/root.iso" usr/src/tools/scripts/run-loongarch64-qemu \
    --test-gate "$fixture/gate-esp.img" "$firmware/QEMU_EFI.fd" "$firmware/QEMU_VARS.fd"
```

The test checks HSFS on the VirtIO `blkdev` child, serial input and output
through `/dev/console`, startup mounts, descriptor access via `fdfs`,
writable tmpfs, `/dev/null`, `/dev/zero`, `/dev/urandom`, the kstat chain
ioctl, and forwarding from `/dev/msglog` to the serial console. It also
checks entry into the probe ELF interpreter. The kernel exercises DDI peek and
poke on a mapped page and verifies both operations fail after the mapping
is removed. It checks `AT_PHDR` for three PIEs
with implicit headers, explicit `PT_PHDR`, and implicit headers at a
nonzero link address. It then exercises
`AT_EXECFD` and `mmapobj(2)` for the `ET_DYN` executable whose load segment
omits them. The Doors test publishes a private door via `namefs`, then a
separate process drops to non-root credentials, opens the door by path,
and makes two request/reply calls to the server LWP. This exercises
the LoongArch `door_return` stack handoff and server depletion upcall.
Both HSFS variants also exercise `makecontext` with eight register and
two stack arguments and return through `uc_link`; `vfork` child exit,
`vforkx` child `execve` and preservation of the signal mask; and nested
signal stack walking on the normal and alternate stacks. The non-root
`execve` and console session checks do not perform account login.
The VirtIO setup uses coherent direct DMA
with a 2 MiB boot-reserved pool and a fixed PCI interrupt. The root image
is opened read-only by QEMU. The ramdisk variant puts the same probes and
modules in the EFI archive, omits the `rootfs` and `rootdev` overrides, and
runs `--test-gate` with `QEMU_ROOT_DISK` unset.

### Gate ZFS and UFS root tests

Populate the writable root image with the same tree used for the HSFS
root disk, including the current probe binaries in `/sbin`. Prepare the
disk in an illumos environment and unmount the filesystem or export the
pool before starting QEMU. The tested ZFS image uses a single GPT-labelled
disk and `rpool/ROOT/loongvirt` as its boot dataset. For that layout, use
these settings in the EFI archive's `/etc/system`:

```text
rootfs: zfs
rootdev: /pci@20000000/pci1af4,1042@2/blkdev@0,0:a
set boothowto = 0x2000
```

Add `setprop zfs-bootfs 'rpool/ROOT/loongvirt'` to the archive's
`/boot/solaris/bootenv.rc`. The EFI application reads `unix` and the
archive from the ESP. Gate imports the pool and mounts the boot dataset
from VirtIO. Direct ZFS reads in the EFI application are pending.

Put the updated archive and `unix-main` on the ESP as above. Start with a
test dataset that has no `/.gate-zfs-root-probe` and run the following
command twice against the same image. The first run writes, syncs, and
reads back the test file. The second run checks the file from the first
boot and prints `Lumaris: Gate ZFS root persisted across reboot`.

```sh
QEMU_ROOT_DISK="$fixture/root.zfs" QEMU_ROOT_WRITABLE=1 \
    QEMU_ROOT_ZFS_DATASET=rpool/ROOT/loongvirt \
    usr/src/tools/scripts/run-loongarch64-qemu --test-gate \
    "$fixture/gate-esp.img" "$firmware/QEMU_EFI.fd" "$firmware/QEMU_VARS.fd"
```

For a disk with a UFS filesystem starting at sector zero, use `rootfs: ufs`
and `/pci@20000000/pci1af4,1042@2/blkdev@0,0:q` as `rootdev`. Leave
`QEMU_ROOT_ZFS_DATASET` unset and use a fresh, clean writable copy of the
UFS image with `QEMU_ROOT_DISK` and `QEMU_ROOT_WRITABLE=1`. Run the test
twice against the same UFS image, beginning without
`/.gate-ufs-root-probe`. The probe remounts the root read-write, then
writes, syncs, and reads its test file. The second run verifies data from
the first boot and prints `Lumaris: Gate UFS root persisted across reboot`.

For both writable disk tests, the runner waits for Gate to sync the root
filesystem and halt. Use separate images for UFS and ZFS, and boot each
image in one guest at a time.

To verify the EFI loader rejects a stripped `unix` and a `unix` with an
out-of-bounds section header table, run:

```sh
usr/src/tools/scripts/test-loongarch64-primary-symbols "$out/esp.img"
```

Pass a boot archive as the second build argument to install it as
`/boot_archive` on the ESP. This is the boot loader's input, not a root disk:

```sh
usr/src/tools/scripts/build-loongarch64-kernel "$out" "$archive"
usr/src/tools/scripts/run-loongarch64-qemu --test-archive "$out/esp.img"
```

`--test-archive` also requires that the kernel read a nonempty `/etc/system`
from the archive. To test Rock Ridge ISO, an ISO containing a gzip-compressed
`/etc/system`, an old ASCII CPIO archive, and rejection of an invalid archive,
install `xorriso`, `gzip` and GNU `cpio` and run:

```sh
usr/src/tools/scripts/test-loongarch64-boot-archive --module "$out/fssnap_if" \
    "$out/esp.img"
```

`--module` adds a test of loading, running and releasing the real Gate
`fssnap_if` from both ISO and CPIO, plus rejection of malformed module files.

To cross-build the actual Gate ramdisk driver as a LoongArch ELF module:

```sh
make -C usr/src/uts/loongvirt/unix OUT="$out" ramdisk-module
```

This produces `$out/kernel/drv/ramdisk` and its `.conf` file, as well as the
original `$out/ramdisk` build output. It is not installed or attached by the
bootstrap, and the optional boot archive is not a root mount.

The runner defaults to `/usr/share/qemu-efi-loongarch64/QEMU_EFI.fd` and
`/usr/share/qemu-efi-loongarch64/QEMU_VARS.fd`. Pass both paths explicitly
to use another firmware pair, for example:

```sh
usr/src/tools/scripts/run-loongarch64-qemu --test "$out/esp.img" \
    "$firmware/QEMU_EFI.fd" "$firmware/QEMU_VARS.fd"
```

The runner copies the firmware variable store before opening it. `--test`
checks for a serial completion marker, terminates QEMU, and returns nonzero
if that marker is not reached. Omit it to leave QEMU running. `QEMU_MEMORY`
changes the default 1024 MiB guest size and `QEMU_TIMEOUT` changes the
default 60-second test deadline.

To test ACPI CPU discovery, firmware mailbox wakeup, and delivery of a
remote IOCSR IPI to every secondary CPU, run:

```sh
QEMU_CPUS=4 usr/src/tools/scripts/run-loongarch64-qemu --test "$out/esp.img"
```

The runner checks the reported CPU count and requires an acknowledgment
from all three secondary CPUs. The test has passed with the upstream and
illumos firmware pairs. The secondary CPUs park after acknowledging the
IPI; they are not online in the Gate scheduler.

The versioned illumos EDK II branch `il-edk2-stable202608` at
`0a720ddaf5f0f95b1ebcfcc554bbb82428b2fea2` contains
`OvmfPkg/LoongArchVirt/LoongArchVirtQemu.dsc`; the repository's older
default branch does not. With the fork's submodules checked out (or its
bundled source release), build from the EDK II root:

```sh
make -C BaseTools -j8
. ./edksetup.sh --reconfig
export GCC_LOONGARCH64_PREFIX=loongarch64-linux-gnu-
printf '\n*_GCC_*_*_BUILDRULEFAMILY = CLANGDWARF\n' >> Conf/tools_def.txt
build -a LOONGARCH64 -t GCC -b RELEASE \
    -p OvmfPkg/LoongArchVirt/LoongArchVirtQemu.dsc
```

The local BaseTools rule override above is for the pinned illumos branch's
GCC cross-build on Linux: it sends `--start-group` and `--end-group` to
the linker through the GCC driver. It does not change the firmware sources.
Use the `QEMU_EFI.fd` and `QEMU_VARS.fd` files from
`Build/LoongArchVirtQemu/RELEASE_GCC/FV/`. An upstream EDK II LoongArchVirt
firmware pair also works; do not substitute AArch64, RISC-V, or x86 images.
The EFI application is unsigned; use firmware without Secure Boot enforcement.

Tested on QEMU 10.2.1 with GCC 15.2 and binutils 2.46, using the illumos
EDK II build and a packaged upstream EDK II `2025.11` build. The EFI loader
also rejects a missing `unix` or an ELF with a different machine field.

## Boot Contract

- The FAT boot image contains `EFI/BOOT/BOOTLOONGARCH64.EFI` (PE32+, EFI
  application, LP64D) and `platform/loongvirt/kernel/unix` (LoongArch ELF64
  Object ABI v1, LP64S). Kernel C code uses neither FP nor SIMD. LP64S here
  is the calling convention of the kernel image, not a declaration of the
  user ABI. The PLV3 fixture executes raw instructions; it is not an ELF
  program and does not test the Gate system call table.
- `unix` has an entry address of `0xffff800000001000` and three page-aligned
  load segments for RX text, R read-only data and RW data/BSS. The `p_paddr`
  fields are offsets from the physical base allocated by UEFI. The loader
  validates the ELF and copies the segments, zeroes BSS, and hands over the
  ABI v4 boot info, final EFI memory map, ACPI RSDP and optional boot archive
  allocation (up to 48 MiB) after `ExitBootServices()`. It also copies the
  validated ELF symbol table and its string table from the same `unix` file
  into reserved pages, mapped read-only/NX by the kernel. `unix` must retain
  `.symtab`; no archive copy of `unix` is used. Rebuild the EFI loader and
  `unix` together.
- The kernel enters a cached direct-map window with its own stack, installs
  an uncached UART window and switches to the high-half PGDH page tables.
  Tests cover the PLV0 exception frame, breakpoint return, TLB refill,
  remap, unmap, the fault from writing to read-only data, NX via TLB readback,
  byte locks, atomics, `setjmp`/`longjmp`, and one-shot timer interrupts.
  The local timer accepts monotonic deadlines. Tests cover overdue deadlines,
  PIL masking and delivery, and replacement of a pending timer by a future
  deadline without premature delivery. The timer test also verifies delivery
  on a dedicated interrupt stack. The QEMU `virt` IOCSR doorbell tests cover
  soft interrupt priority, masking, coalescing, and repost during delivery.
- `mlsetup` links the boot CPU to the Gate's `t0`, `p0`, `lwp0` and `kas`.
  The EFI memory map supplies installed and available memory lists. Once
  early allocations have been removed from available RAM, startup builds
  `memseg`/`page_t` metadata, runs the Gate's `add_physmem()`, populates the
  4 KiB free list and builds the PFN hash. The test checks both ends of each
  managed span via the Gate's PFN lookup and checks that the metadata remains
  outside the managed spans.
- After sealing the EFI-backed early allocator, startup takes a managed
  physical page from the Gate's free list and uses more managed pages to
  create its high-half page tables. The test verifies the mapping, its
  removal and the resulting TLB fault, and that the data page and all newly
  empty page-table pages return to the free list with matching accounting.
  KPM page copy, partial zeroing and full-page scrubbing are exercised on
  managed pages, including checks on unaffected bytes and reclamation.
- The bootstrap initializes the kernel heap with the Gate's `vmem`,
  `segkmem` and early `kmem` slab allocator. Tests cover 4 KiB kernel HAT
  load, permission changes and unload; multi-page heap allocation and
  reclamation; and slab, oversize, and private cache allocations. Bootstrap
  lock implementations are not ready for contention or dispatcher use. A separate
  test verifies two `t0` → idle → worker → idle → `t0` cycles, including
  the saved idle context, using a switch stack separate from the idle
  thread's own stack. It does not run the dispatcher or block on a lock.
- The HAT supports 4 KiB locked, NOSYNC mappings in the kernel heap and
  in private low-half address spaces. CPU0 switches PGDL and flushes the
  local TLB on a root change; PGDH stays shared. The PLV3 test verifies that
  the same user VA accesses different pages under two roots, that the user
  stack has the NX bit set, and that revoking user access from a cached
  mapping produces a privilege fault. The fixture enters PLV3 with `ertn`,
  takes `syscall` on a supervisor stack with the kernel thread pointer,
  returns to PLV3 with a result, and verifies page-table reclamation on
  teardown. It does not call Gate `sysent` or load a user ELF.
- Locked `hat_devload()` mappings use coherent caching for EFI RAM and
  strongly ordered, uncached access for MMIO. The bootstrap reads the UART
  line-control register and, when present, bytes from the reserved EFI
  archive through those mappings. It tests mapping across a page-table
  boundary and verifies that unloading aliases leaves the accounting for
  existing managed mappings intact. The real Gate `bp_mapin()` and
  `bp_mapout()` also map and release a buffered I/O request spanning two
  locked pages. The ramdisk driver itself has not attached or done I/O.
- `copyin`, `copyout`, `copyinstr` and `copyoutstr` check each resident
  user mapping's permissions under the HAT lock. The bootstrap exercises
  cross-page reads, string bounds and rejection of read-only, supervisor-only,
  unmapped and out-of-range addresses. It does not resolve demand faults.
  `kcopy` recovers from an unmapped source or read-only destination and
  restores the previous thread fault handler.
- The relocation self-test applies LoongArch ELF64 RELA records to a
  fixture using a writable, non-executable heap mapping. It changes the
  virtual mapping to read/execute, verifies that writes fault, and executes
  PCALA64 and CALL36 sequences from the heap.
- After early `kmem` starts, shared `krtld` registers the already-linked
  `unix` on its primary link map and the Gate `modctl` list without
  `PT_DYNAMIC` or a boot allocator. It verifies primary lookup by name and
  address. At the end of the bootstrap, `kobj_sync()` exports the primary
  symbols to `ksyms` and the test verifies the lookup again after the handoff.
- A second test passes a GCC-generated LP64S `ET_REL` fixture to the
  LoongArch section layout and relocation backend. It checks rejection of an
  unresolved strong symbol, then uses the Gate module resolver to bind two
  references against running `unix` and executes the relocated code. It
  verifies RX text, read-only/NX constants, and RW/NX data, and checks that
  the module arenas return those pages to the Gate. The fixture is embedded
  in `unix`; it does not exercise `modload()` or the archive module reader.
- The boot archive is mounted and read with the Gate's `bootrd` and
  `BRD_*` interfaces. ISO/HSFS (including gzip-compressed files) and CPIO
  have been tested; the UFS reader is linked but not yet verified here.
  Bootops exports `whoami`, `boot-file`, an empty `bootargs`, `mfg-name`,
  `impl-arch-name` and the platform `module-path`. With a module-bearing archive, standalone
  `kobj_load_boot_module()` reads `fssnap_if` and exercises its `_init`, `_info`
  and `_fini` entry points. This is not runtime `modload()` and does not mount
  root or apply `/etc/system`.
- The success marker is `Lumaris: loongarch64 bootstrap complete`. The
  kernel idles after the self-tests. This is not a login marker.

## Gate Runtime and Remaining Port Work

On CPU0, Gate `main()` initializes DDI, the dispatcher, the cyclic clock,
interrupt threads and VM, then mounts the root and schedules PID 1.
The VirtIO disk boot exercises the Gate `vioblk`, `blkdev` and `cmlb`
stack with DMA and INTx through the PCH PIC. The serial probe opens
`/dev/console`, pushes `ldterm`, and reads and writes through `cn` and `asy`.
The libc process probes check `forksys` return values and errors, reaping
with `waitid`, and isolation of a child's write to a copy-on-write page.
Memory pressure and swap still need dedicated runtime tests.
Four-CPU bootstrap tests cover AP wakeup and remote IPIs. Gate SMP needs
per-CPU HAT, trap, stack and clock setup, cross-calls, TLB shootdown and
scheduler registration.

The syscall entry uses Gate `SYS_*` numbers in `t0` and argument registers
`a0`–`a7`. On return, `t0` is the error status, `t1` carries errno on error,
and `a0`/`a1` return results on success. The kernel and modules use LP64S.
The PLV3 probes exercise LP64D and verify `execve`, the interpreter's initial
stack and auxiliary vector, and floating-point context restoration.

### Dynamic userland smoke test

The dynamic smoke test uses Gate's libc and runtime linker and the GCC
shared C++ runtime. Its PID 1 is a test binary, not the system `init`.

Use a `loongarch64-unknown-solaris2.11-gcc` target toolchain and the Gate
link-editor to build libc, CRT objects and the production runtime linker.
On an illumos build host, set `LUMARIS_CROSS` to the toolchain installation
prefix and select the target explicitly:

```sh
export LUMARIS_CROSS=/opt/loongarch64-illumos
usr/src/tools/scripts/bldenv -T loongarch64 usr/src/tools/env/lumaris-loongarch64.sh
```

The environment checks the target and Solaris compiler definitions before
configuring the build. Use `-T loongarch64` with `nightly` as well.
The architecture headers are installed by `usr/src/uts`'s `install_h`
target for `MACH=loongarch64`.

LP64D Object ABI v1 uses ELF `e_flags=0x43` and `/lib/ld.so.1` as `PT_INTERP`.
Use the Solaris GCC target's default `-msimd=none` for userland and its
runtime libraries: the kernel does not enable or preserve LSX/LASX state.
Rebuild existing userland objects and runtimes that were built with SIMD.
The build stages `libc.so.1` and `ld.so.1` in `/lib`, compatibility links
in `/usr/lib`, and CRT objects in `/usr/lib`. It builds `libc_pic.a` for
the runtime linker in the workspace without installing it. The optional
`ld.so` MDB module is not built for LoongArch64.
Do not substitute the freestanding probe compiler path or its ELF fixtures
for the production build.

The Gate link-editor has been tested with traditional GD, LD and IE TLS
relocations, including partial linking. DTrace `-G` has been tested with
ordinary calls, tail calls and is-enabled probes and emits a linkable DOF
object. This tests link-time rewriting, not kernel USDT activation.

Use the hosted Solaris compiler and its matching sysroot to build the
dynamic probe on OpenIndiana:

```sh
loongarch64-unknown-solaris2.11-g++ -std=c++17 -O1 -frounding-math \
    -fno-builtin -o cxx-probe usr/src/tools/scripts/loongarch64-cxx-probe.cc
```

Install it as `/sbin/init` **only on a disposable test root** with the Gate
kernel on the ESP and a VirtIO UFS root. Stage `/lib/ld.so.1`, `libc.so.1`,
`libm.so.0`, `libgcc_s.so.1`, `libstdc++.so.6` and the matching `liblddbg`,
`librtld`, `libld` and `libelf` dependencies. Rebuild and install the entire
runtime-linker library set with the current Gate link-editor: replacing
only `ld.so.1` leaves older libraries that can still branch to an ELF header
instead of an external function's PLT entry.

```sh
QEMU_ROOT_DISK="$fixture/root.img" \
    usr/src/tools/scripts/run-loongarch64-qemu --test-dynamic \
    "$fixture/gate-esp.img" "$firmware/QEMU_EFI.fd" "$firmware/QEMU_VARS.fd"
```

The single-CPU QEMU smoke test checks dynamic PLT binding, `libm`/`fenv`
including 128-bit `long double`, C++ exception unwinding, and a re-exec with
`LD_DEBUG=files,detail` that emits diagnostics and exits successfully.
It does not test authenticated login, Gate SMP, floating-point traps,
all dynamic TLS models or thread cancellation.

### Authenticated serial login

On a writable root, boot the real `/sbin/init` with `/etc/inittab`,
`svc.startd`, `svc.configd` and the `system/console-login` service, so the
console uses `ttymon` and `/usr/bin/login` with the installed PAM and account
configuration. A root using `passwd: files` also needs the LoongArch64
`nss_files.so.1` backend from `usr/src/lib/nsswitch/files` and its dependencies,
including `libnsl.so.1`, in the runtime linker's default library paths. The
dynamic linker loads this backend at account lookup time, so checking only
the ELF dependencies of `login` or `svc.configd` does not verify it.
Run the QEMU script without `--test-gate` for an interactive
console. To verify login automatically, use a disposable copy of the
installed root disk with a password-protected ordinary test account and
ksh93 as its login shell. Install `/etc/ksh.kshrc` and `/usr/bin/hostname`,
configure a hostname, and leave `PS1` unset to use the default
`user@hostname:path$ ` prompt. `cd` is a shell builtin. The root image must
provide `/usr/bin/ls` and include `/usr/bin` in the account's `PATH`. For a
ZFS root, set `QEMU_ROOT_ZFS_DATASET` to the installed boot dataset as well.

```sh
QEMU_ROOT_DISK="$fixture/root.img" QEMU_ROOT_WRITABLE=1 QEMU_CPUS=4 \
    usr/src/tools/scripts/test-loongarch64-login --user logincheck --uid 101 \
    --release 5.11 --version "$LUMARIS_VERSION" \
    "$fixture/gate-esp.img" "$firmware/QEMU_EFI.fd" "$firmware/QEMU_VARS.fd"
```

The test prompts for the guest password. For unattended use, supply
`--password-file` with a private one-line password file. The test checks
that PAM rejects an incorrect password, confirms the UID and account name
after a successful login, verifies the prompt, exercises `cd` and `ls`, and
checks the `uname` fields. Set `LUMARIS_VERSION` to the value used for the
matching x86-64 build. The machine, platform and processor values are
`loongvirt`, `loongvirt` and `loongarch64`. The test checks that the SMF
console login service is online, runs `psrinfo`, `mount -p` and `svcs -xv`,
and waits for the login prompt after logout.
