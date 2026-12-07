# Standalone Lumaris UEFI boot

The minimal boot test runs the Lumaris kernel and a freestanding Lumaris
`/sbin/init` for x86-64, AArch64, RISC-V 64 and LoongArch64. Prepare each EFI system
partition and Rock Ridge HSFS boot archive from the matching Gate build.
The test starts a console session directly with UID and GID 101. This image
is intended for an isolated VM or a local hardware bring-up console.

| Target | QEMU machine | Removable-media EFI entry | Archive path in the ESP |
| --- | --- | --- | --- |
| x86-64 (`i86pc`) | `q35` | `EFI/BOOT/BOOTX64.EFI` | `platform/i86pc/amd64/boot_archive` |
| `aarch64-unknown-solaris2.11` | `virt,gic-version=3,acpi=off` | `EFI/BOOT/BOOTAA64.EFI` | `platform/armv8/aarch64/boot_archive` |
| `riscv64-unknown-solaris2.11` | `virt,acpi=off` | `EFI/BOOT/BOOTRISCV64.EFI` | `boot_archive` |
| `loongarch64-unknown-solaris2.11` | `virt,acpi=on` | `EFI/BOOT/BOOTLOONGARCH64.EFI` | `boot_archive` |

## Prepare the boot artifacts

- **x86-64.** Build the Gate kernel, modules and `loader64.efi`. Put the
  EFI loader, `/boot` Forth files and `platform/i86pc/kernel/amd64/unix`
  on the FAT image. Set `console="ttya"` in `/boot/loader.conf`. Include
  the Gate modules, `/etc/name_to_sysnum`, driver bindings and mountpoints
  in the archive. Use `rootdev:/ramdisk:a` and `rootfs:hsfs` in `/etc/system`.
  The image builder supplies the Gate `/etc/mach` if the input archive lacks
  it. The kernel reads this file to load the APIC platform modules for SMP.
  The builder also supplies the Gate `/etc/path_to_inst` bootstrap template
  if the archive's instance file is missing or empty.
- **AArch64.** Build the kernel, modules and EFI loader using the
  [AArch64 build instructions](AArch64-README.md). Install the Gate EFI
  loader and matching `/boot` files on the FAT image. Put the built `unix`
  at `platform/armv8/kernel/aarch64/unix`. Include the Gate kernel modules,
  driver metadata and mountpoint directories in the archive. Use
  `rootdev:/ramdisk:a` and `rootfs:hsfs` in its `/etc/system`.
- **RISC-V.** Follow the [RISC-V build instructions](RISCV64-README.md) for
  the Gate kernel, modules, `BOOTRISCV64.EFI` and `inetboot.bin`. Use
  `-D /soc/virtio_mmio@10008000` in `bootargs`. Include both `ip` and `arp`
  and their driver configuration files in the boot archive. The minimal runner also
  attaches the HSFS archive as a VirtIO MMIO disk. Keep the archive under
  48 MiB.
- **LoongArch64.** Follow the [LoongArch64 Gate test](LOONGARCH64-README.md)
  for the EFI loader, `unix-main`, Gate modules, and `/etc/name_to_major`
  entries for the STREAMS drivers. For the minimal test, put the console
  and modules in the archive and omit `rootfs` and `rootdev` overrides so
  the archive supplies the root filesystem. Use `VERSION="$LUMARIS_VERSION"`
  when invoking the LoongArch64 Gate makefile directly.

Set `LUMARIS_VERSION` to the same build identifier when building the
kernels. `uname -a` prints the kernel's real system, release, version,
machine, processor and platform fields. The machine, processor and platform
identify the running architecture.

## Build and test the minimal image

The host needs QEMU, Python 3, GNU cross GCC, `mtools`, `xorriso` and EDK II.
The image builder defaults to `<arch>-linux-gnu-gcc` and accepts a cross GCC
path via `CC`. The minimal init links without any host library or startup
object and uses the Gate syscall ABI directly. Use an existing Gate FAT
ESP image and a matching uncompressed Rock Ridge archive as inputs.

```sh
scripts=usr/src/tools/scripts
arch=aarch64 # or x86_64, riscv64 or loongarch64
"$scripts/build-uefi-minimal-image" \
    "$arch" lumaris-loader.esp lumaris-boot-archive "minimal-$arch"
"$scripts/run-uefi-minimal-qemu" "$arch" "minimal-$arch" --test \
    --require-network-stack --version "$LUMARIS_VERSION"
```

The automatic test defaults to four CPUs on each target. It checks the
kernel version banner, PID 1, online CPU count,
monotonic time, anonymous memory and `fork` copy-on-write, file-backed
copy-on-write, child exit and wait, and a serial session. It sends `id`,
`uname`, `uname -s -rv`, `uname -a`, `cd /etc`, `pwd`, `ls` and `exit`,
then verifies the output, including each target's machine, processor and
platform identifiers in `uname -a`. The `i386` processor identifier is
expected when the 64-bit x86 kernel runs. The Gate does not build a 32-bit
x86 kernel for this test.
`--require-network-stack` also fails the test on early STREAMS plumbing
errors. The VM starts without a network adapter by default. The LoongArch64
test accepts `--virtio-net` to attach a modern VirtIO PCI adapter and check
for the `vioif0` device registration message. Include the `vioif` module in
the archive, assign it an unused major number in `/etc/name_to_major`, add
`vioif "pci1af4,1041"` to `/etc/driver_aliases` and add `forceload: drv/vioif`
to `/etc/system`. Packet exchange needs a separate test.
Omit `--test` for interactive use. Type `help` to list commands and use
`Ctrl-a x` to leave QEMU.

The runner uses distro EDK II pflash code and a disposable variable store.
Select another local firmware build with `--firmware-code` and
`--firmware-vars`. The RISC-V EFI application is built using the pinned
illumos EDK II tree as described in the RISC-V guide. A firmware fork is
unnecessary for these QEMU configurations.

This test covers the boot path and the kernel interfaces above. Other kernel
capabilities, including writable root persistence, device and network
drivers, zones and observability, require separate tests. Physical machines
also need platform-specific firmware, device discovery and boot media
validation. The LoongArch64 `loongvirt` kernel platform is exercised using
`qemu-system-loongarch64` and its `virt` machine.
