# Lumaris RISC-V on QEMU

The RV64 port boots on QEMU `virt` with EDK II. The distribution's upstream
EDK II 2025.11 `RISCV_VIRT_CODE.fd` and `RISCV_VIRT_VARS.fd` booted the Gate
kernel with four CPUs in QEMU 10.2.1. The [illumos EDK II fork](https://github.com/illumos/uefi-edk2)
at `0a720ddaf5f0f95b1ebcfcc554bbb82428b2fea2` is the build workspace for the
Lumaris EFI application. It can also build the firmware from
`OvmfPkg/RiscVVirt/RiscVVirtQemu.dsc` for `RISCV64`.

## Build Environment

Use the [n-hys reference gate](https://github.com/n-hys/illumos-gate) at
`3f7cd4cfd46338350ccedfc7356664508a61c688` with its RV64 prototype tree and
installed cross tools. The scripts use the pinned openSUSE Leap 15.4 build
container and the `riscv64-solaris2.11-gcc` target compiler. The reference
prototype provides userland and the build infrastructure for the Lumaris
kernel sources.

From the Lumaris checkout, with `reference`, `proto` and `output` set to
absolute paths and `output` already created, run:

```sh
usr/src/tools/scripts/build-riscv64-kernel "$reference" "$proto" \
    "$output/kernel" ip arp ipsecah ipsecesp objfs FX FX_DPTBL IA
usr/src/tools/scripts/build-riscv64-reference-libc "$reference" "$proto" \
    "$output/libc"
usr/src/tools/scripts/build-riscv64-reference-fs-tools "$reference" "$proto" \
    "$output/fs-tools"
usr/src/tools/scripts/build-riscv64-inetboot "$reference" "$proto" \
    "$output/inetboot"
```

The first command builds `genunix`, `unix` and the listed modules.
On OpenIndiana, the kernel and `inetboot` commands use native tools instead
of Docker. Set
`CROSS_COMPILE` to the path prefix of the installed
`riscv64-unknown-solaris2.11-` toolchain, and `RV64_HOST_TOOLS` to the bin
directory containing native `cw`, `ctfconvert`, `ctfmerge`, `genassym` and
`vtfontcvt`. The native `cw` must understand the reference gate's compiler
flags. Build the CTF tools with RV64 support in libctf and libdwarf; the
kernel build passes GNU C99 and DWARF 4 explicitly for GCC 15. For module
links, use the [reference Solaris binutils][rv64-binutils], configured for
`riscv64-unknown-solaris2.11`. Its GNU link-editor supports shared objects
and `--force-add-needed`, which records kernel module dependencies such as
`misc/md5` in the ELF `DT_NEEDED` table. Both `${CROSS_COMPILE}ld` and the
linker selected by the cross GCC must support this option; an unmodified
GNU or bare-metal link-editor is not a substitute. Use `DTRACE` to
select a native DTrace executable that can
generate RV64 objects if the system executable does not support it. The
RV64 proto is still required, including the RV64 standalone archives under
`stand/lib` by default for `inetboot`. Both native commands accept the
[pinned GitHub source tarball][rv64-archive] as the reference source argument
and verify its SHA-256 before extraction. On OpenIndiana, you can build
the standalone archives with the same GCC 15 toolchain instead of using
the prebuilt ones:

```sh
usr/src/tools/scripts/build-riscv64-inetboot --build-standalone \
    "$reference_archive" "$proto" "$output/inetboot"
```

This requires the pinned archive and the proto headers. It applies the UFS
directory traversal lifetime fix to the unpacked copy and installs the
archives under `$output/inetboot/stand/lib` without changing the proto.
The libc and filesystem-tool builds above still use the reference container.

[rv64-archive]: https://codeload.github.com/n-hys/illumos-gate/tar.gz/3f7cd4cfd46338350ccedfc7356664508a61c688
[rv64-binutils]: https://github.com/n-hys/binutils-gdb/tree/bb29d796c62300d6314c6cb77ec08681d291c1ba

Use the optional module names to build the rest of the kernel modules required
by the boot archive and the ZFS root image. On QEMU `virt`, use the `platmmc`
driver for the FDT `virtio-blk` device, not the PCI `vioblk` driver. The named
board modules (`platmod`, `platuart`, `platmac` and `platmmc`) are built from
`uts/riscv64pf/virt`.

In the boot archive and root image, install `unix` at
`/platform/riscv64/kernel/unix`. Install the board drivers under
`/platform/SUNW,virt/kernel/drv` and kernel modules directly in their class
directories (for example `/kernel/fs/specfs` and `/kernel/misc/mac`), without
an additional `riscv64` directory. Include their ELF `DT_NEEDED` dependencies
in the archive; for example, `fs/dev` needs `misc/dls`, which needs `misc/mac`.
Include the driver configuration files as well as the binaries. In particular,
`pseudo.conf` is needed to initialize the root device tree, and `dld.conf`,
`consms.conf` and `iwscn.conf` are needed to attach the corresponding pseudo
devices. The early console also needs `misc/consconfig` and its
`dacf/consconfig_dacf` dependency.
Install the rebuilt `ip` and `arp` modules under both `/kernel/drv` and
`/kernel/strmod` and install `uts/common/inet/arp/arp.conf` from the reference
Gate under `/kernel/drv`. The early STREAMS setup opens both drivers.
Install `objfs` under `/kernel/fs`
and the scheduling modules under `/usr/kernel/sched`. Use the rebuilt `objfs`
in both the boot archive and the root image so `/system/object` exposes
module CTF with the kernel's current module layout. Install the rebuilt libc in the
reference root tree as `/lib/libc.so.1` and stage the contents of
`$output/fs-tools/overlay` in that tree. It includes the filesystem mount
helpers, the `m4` executable used by `syslogd`, and the `mkisofs` implementation
and Joliet character conversions needed by `bootadm`. For a reference tree created
by an unprivileged host build, set the guest owner and group of `/var/run`,
`/etc/pam.conf` and the PAM modules to root. The root account must have an
installed shell, such as `/sbin/sh`. The test image uses `generic_minimum.xml` as its SMF
`/etc/svc/profile/generic.xml` profile. Set
`/etc/svc/profile/name_service.xml` to a symlink to `ns_files.xml`, which the
generic profile includes.

## Boot

The EFI system partition contains `/EFI/BOOT/BOOTRISCV64.EFI`, `/inetboot.bin`
and `/bootargs`. Build the EFI application using the `LumarisBoot.dsc` under
`usr/src/boot/efi/riscv64` in the pinned EDK II workspace, and stage
`LumarisBoot.efi` as `BOOTRISCV64.EFI`. Use the second-stage binary at
`$output/inetboot/virt/inetboot.bin`.

For an initialized ZFS root, inetboot reads `/platform/riscv64/boot_archive`
directly from the boot dataset. Create a FAT image from a directory containing
`BOOTRISCV64.EFI` and `inetboot.bin`:

```sh
truncate -s 96M esp.fat
mformat -i esp.fat -F ::
mmd -i esp.fat ::/EFI ::/EFI/BOOT
mcopy -i esp.fat BOOTRISCV64.EFI ::/EFI/BOOT/BOOTRISCV64.EFI
printf '%s\n' '-D /soc/virtio_mmio@10008000' > bootargs
mcopy -i esp.fat inetboot.bin bootargs ::/
```

To bootstrap the root image, place the initial HSFS archive in the EFI system
partition with `mcopy -i esp.fat boot_archive ::/boot_archive`. Keep the archive
under 48 MiB and include the same rebuilt kernel and drivers in the archive and
root image. When present, the EFI archive takes precedence. After the guest has
created its root archive, use an EFI image containing only the two loaders and
`bootargs` so subsequent `bootadm update-archive -F hsfs` updates take effect on
reboot.

The root image contains a Solaris root GPT partition and a ZFS boot dataset.
For a standalone Lumaris HSFS image and minimal console, see
[Standalone Lumaris UEFI boot](UEFI-MINIMAL.md).

```sh
usr/src/tools/scripts/run-riscv64-qemu --persistent \
    RISCV_VIRT_CODE.fd RISCV_VIRT_VARS.fd esp.fat root.img -nic none
```

The launcher uses a serial console, four CPUs and a VirtIO MMIO root disk.
Pass a writable copy of the raw root image with `--persistent`. The first boot
can spend several minutes importing SMF manifests, then reboot after updating
the archive cache on the root disk. Once the root image is initialized, omit
`--persistent` for a snapshot run. To check the boot after logging in on the
serial console, run `uname -p`, `psrinfo`, `mount -p` and `svcs -xv`.

For a login image with the installed SMF console service and an ordinary
password-protected ksh93 account, run the serial login regression on a
disposable writable copy of the root disk:

```sh
QEMU_ROOT_DISK="$fixture/root.img" QEMU_ROOT_WRITABLE=1 QEMU_CPUS=4 \
    usr/src/tools/scripts/test-loongarch64-login --arch riscv64 \
    --user logincheck --uid 101 --release 5.11 --version "$LUMARIS_VERSION" \
    "$fixture/esp.fat" RISCV_VIRT_CODE.fd RISCV_VIRT_VARS.fd
```

Build the kernel with the same `LUMARIS_VERSION` as x86-64 to match its
`uname -v`. A four-CPU OpenIndiana GCC 15 probe confirmed `SunOS`, `5.11`
and the shared build version. The machine, platform and processor fields
are `riscv64`, `SUNW,virt` and `riscv64`.

The reference-container QEMU validation used the reference RV64 userland,
the Lumaris kernel and the illumos EDK II firmware. It covered serial login,
four online CPUs, a ZFS root, healthy SMF services, and a DTrace TCP probe
triggered over loopback. This does not validate those results for the
OpenIndiana GCC 15 build. With that build, QEMU's four CPUs came online on
an HSFS test image. The kernel executed a static Solaris test binary as
PID 1; the probe wrote to the serial console, mapped anonymous memory,
stored and read back a value, forked a child that modified its private
mapping, and used `waitid` to verify the child's exit status before
checking that the parent's page was unchanged and unmapping it.

The separate freestanding `riscv64-lwp-probe.c` binds PID 1 to CPU 0 and
a suspended LWP to CPU 1, then resumes the LWP, exchanges a value using
acquire/release atomics and waits for the LWP to exit. Build it on
OpenIndiana with the RV64 Solaris cross compiler and installed Gate
headers (`$sysroot/usr/include`):

```sh
riscv64-unknown-solaris2.11-gcc --sysroot="$sysroot" -O2 \
    -Wall -Wextra -Werror -fno-pie -msmall-data-limit=0 \
    -ffreestanding -nostdlib -static -no-pie \
    -o rv64-lwp-probe usr/src/tools/scripts/riscv64-lwp-probe.c
```

Install the probe as `/sbin/init` only on a disposable RV64 HSFS test root.
Use that root both as the EFI boot archive and on the VirtIO disk. A pass
prints `RV64 cross-CPU LWP exchange and join passed` on the QEMU serial
console. This validates kernel LWP syscalls and CPU binding, not `pthread`,
dynamic linking, SMF login, or writable root storage.

The reference CRT sources also compile on OpenIndiana with the RV64
Solaris GCC 15 toolchain. In an empty output directory, with `ref_src`
pointing at `usr/src` in the pinned reference and `sysroot` pointing at
the RV64 Gate proto containing installed headers, build the objects with:

```sh
cross=${CROSS_COMPILE:-riscv64-unknown-solaris2.11-}
for name in mach-crt1 crti crtn; do
    "${cross}gcc" --sysroot="$sysroot" -isystem "$sysroot/usr/include" \
        -O2 -fPIC -x assembler-with-cpp -D_ASM -DPIC \
        -c "$ref_src/lib/crt/riscv64/$name.s" -o "$name.o"
done
for name in common-crt values-Xa values-Xc values-Xs values-Xt values-xpg4 values-xpg6; do
    "${cross}gcc" --sysroot="$sysroot" -isystem "$sysroot/usr/include" \
        -O2 -fPIC -D__EXTENSIONS__ -I"$ref_src/lib/libc/inc" \
        -c "$ref_src/lib/crt/common/$name.c" -o "$name.o"
done
"${cross}ld" -r mach-crt1.o common-crt.o -o crt1.o
"${cross}readelf" -hW crt1.o
```

This produces `crt1.o`, `crti.o`, `crtn.o` and the `values-*.o` objects;
`crt1.o` is an ELF64 RISC-V relocatable with the double-float ABI. It is
not yet linked into a booted executable. The native proto still lacks
the RV64 runtime linker, libc, and the `init`/SMF/login stack needed to
build a login image. External networking and physical hardware are
outside this test configuration.
