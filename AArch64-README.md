# illumos for AArch64

This is the port of illumos to aarch64, mostly by:

- Hayashi Naoyuki <alpha@culzean.org>
- Michael van der Westhuizen <r1mikey@gmail.com>
- Jonathan Perkin <jonathan@perkin.org.uk>
- Andy Fiddaman <illumos@fiddaman.net>
- Dominik Hassler <hadfl@omnios.org>
- Marco van Wieringen <marco.van.wieringen@planets.elm.net>
- Richard Lowe <richlowe@richlowe.net>

## Building

A separate source tree that builds our dependencies and can be used to build
disk images is available from https://github.com/richlowe/arm64-gate

The primary difference when building this workspace like any other illumos
workspace is that `nightly` and `bldenv` now take a `-T <target>` option which
specifies the target ISA for which you're building (in this case, aarch64).

### Lumaris kernel and EFI loader

This port incorporates the [`richlowe/illumos-gate` ARM branch][port] and
the [`omniosorg/illumos-omnios` ARM branch][omnios-port]. The separate
[`richlowe/arm64-gate` bootstrap][bootstrap] describes the cross-toolchain
and the dependencies for building a full AArch64 userland.

On an x86 illumos build host, build the native tools and install the
AArch64 headers first. The environment uses native GCC 10 and target GCC 14
by default. Set `LUMARIS_CROSS` to the directory containing the Solaris
AArch64 toolchain and `LUMARIS_SYSROOT` to the target userland sysroot.
Set `LUMARIS_GCC_MAJOR=15` when using the GCC 15 cross toolchain.

```sh
export LUMARIS_CROSS=/path/to/cross
export LUMARIS_SYSROOT=/path/to/sysroot
export LUMARIS_VERSION=lumaris-aarch64

envfile=usr/src/tools/env/lumaris-aarch64.sh
bldenv=usr/src/tools/scripts/bldenv
"$bldenv" -T aarch64 "$envfile" 'cd usr/src && dmake bldtools && dmake sgs'
```

For a kernel and loader build, the target toolchain needs the
`aarch64-unknown-solaris2.11` versions of GCC, GNU binutils and the native
illumos link-editor built by `bldtools`. The target headers are installed into
`proto/root_aarch64/usr/include` by `sgs`. The bootstrap uses GCC 14.3.0
(`il-14_3_0-arm64`) and binutils 2.43.1 (`illumos-arm64-2-43-1`).

When using the GCC `il-15_2_0` port, set `LUMARIS_GCC_MAJOR=15` before
invoking `bldenv`. Keep the target sysroot separate from the OpenIndiana
host headers and libraries. A bootstrap toolchain with GNU `as` can build
the kernel, whose link steps use the Gate link-editor directly. For Gate
userland components that link through the GCC driver, configure GCC with
`--without-gnu-ld --with-ld=/path/to/onbld/bin/amd64/ld`. A generic GNU
link-editor does not implement all Gate link options, such as `-Bdirect`.
The `dboot` subdirectory under `uts/armv8` uses GNU linker options. Set
`GLD` to the Solaris AArch64 GNU linker if the GCC driver's `ld` points
to the Gate link-editor.

With the toolchain ready, build and install the kernel, modules and loader
into the proto area.

```sh
"$bldenv" -T aarch64 "$envfile" 'cd usr/src/uts && dmake install'
"$bldenv" -T aarch64 "$envfile" 'cd usr/src/boot && dmake install'
```

Use `proto/root_aarch64/platform/armv8/kernel/aarch64/unix`, the matching
modules in `kernel`, `platform` and `usr/kernel`, and
`proto/root_aarch64/boot/loader64.efi`.

### QEMU with illumos UEFI

For a standalone Lumaris kernel and minimal console, see
[Standalone Lumaris UEFI boot](UEFI-MINIMAL.md).

Build the AArch64 `ArmVirtPkg/ArmVirtQemu.dsc` platform from
[`illumos/uefi-edk2`][uefi] with the `RELEASE` target, and use its
`Build/ArmVirtQemu-AArch64/RELEASE_GCC/FV/QEMU_EFI.fd` as the firmware.
The `il-edk2-stable202608-1` release was used for this configuration.

The kernel needs an AArch64 root filesystem. For the OmniOS Braich QEMU
image, keep the source RAW image and create a separate QCOW2 overlay:

```sh
qemu-img create -f qcow2 -F raw -b /absolute/path/to/braich.raw lumaris.qcow2
```

Keep the backing RAW image at that path while using the overlay. This
procedure replaces the kernel and EFI loader; the userland remains OmniOS.

In a running AArch64 guest on the overlay, create and mount a boot
environment with `beadm create lumaris-aarch64` and
`beadm mount lumaris-aarch64 /mnt/lumaris-aarch64`. Install the proto
kernel, modules and loader into the mounted environment, preserving modes
and links. Copy `boot/loader64.efi` to `EFI/BOOT/BOOTAA64.EFI` on the EFI
system partition (the Braich EFI file may need `chmod u+w` first).
Rebuild the archive and activate the environment:

```sh
bootadm update-archive -f -R /mnt/lumaris-aarch64
beadm unmount lumaris-aarch64
beadm activate lumaris-aarch64
```

Shut down the image preparation guest. On the QEMU host, run:

```sh
usr/src/tools/scripts/run-aarch64-qemu /path/to/QEMU_EFI.fd lumaris.qcow2
```

The QEMU configuration uses GICv3, FDT and virtio block. After logging
in on the serial console, `uname -v` displays the build version and
`uname -p` displays `aarch64`. Use `Ctrl-a x` to exit QEMU.

The GCC 15 OpenIndiana kernel was also tested in QEMU with the Braich
U-Boot firmware and an isolated Braich ZFS overlay. Install the matching
`usr/kernel` modules as well as `kernel` and `platform`; the Braich debug
modules for `pm`, `ptm` and `pts` are not interchangeable with the release
kernel. The console rejected an incorrect password and accepted the
test account's password, giving a non-root shell on `lumaris-aarch64`
with two CPUs online. The user wrote and synced a file on ZFS, then logged
in again after reboot and read back the original contents. This test uses
the Braich userland, not a full Lumaris userland build.

[port]: https://github.com/richlowe/illumos-gate/tree/757ea2b4d55583dd3c49e12c460e83d5222222bd
[omnios-port]: https://github.com/omniosorg/illumos-omnios/tree/1cb2f7b7ff66871bb08266929bef0ede5e853314
[bootstrap]: https://github.com/richlowe/arm64-gate/tree/43502da923433662c6e0df580c301b0da699f3a5
[uefi]: https://github.com/illumos/uefi-edk2/releases/tag/il-edk2-stable202608-1

## A Note Regarding ABI

During the early illumos life of this port, none of the illumos ABI rules
apply.

*THIS INCLUDES LIBRARY VERSIONING*.

There are symbols missing from established library versions in this port,
particularly within `libm(3LIB)`, which is a separate port of the FreeBSD math
library with the SONAME `libm.so.0` at the present time.

Other ABI details may change prior to final integration into the main
illumos branch, without limit.

## A Note Regarding ksh(1)

The version of `ksh93(1)` in this port is incorrectly cross-compiled for the
sake of bootstrapping.

## Many Things Are Missing

Lot's of things you're used to are missing, improperly implemented, or both.
A great thing to help with is fixing this.

## Do Not Upstream Anything

Please, do not under any circumstances upstream things from this tree without
talking to anyone, a lot of code here is expedient rather than good.

## Find Things To Help With

Search for `XXXARM`, `NOT_AARCH64`, or fix whatever is broken for you!
Note that `not_aarch64` in packaging currently conveys multiple things, not
all of which represent bugs.

## See Also

* [IPD 24 Support for 64-bit ARM (AArch64)](https://github.com/illumos/ipd/blob/master/ipd/0024/README.md)
