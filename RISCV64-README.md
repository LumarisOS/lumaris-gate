# Lumaris RISC-V on QEMU

The RV64 port boots on QEMU `virt` using the [illumos EDK II fork](https://github.com/illumos/uefi-edk2)
at `0a720ddaf5f0f95b1ebcfcc554bbb82428b2fea2`. The firmware files
`RISCV_VIRT_CODE.fd` and `RISCV_VIRT_VARS.fd` come from the release build of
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
    "$output/kernel" ip ipsecah ipsecesp objfs FX FX_DPTBL IA
usr/src/tools/scripts/build-riscv64-reference-libc "$reference" "$proto" \
    "$output/libc"
usr/src/tools/scripts/build-riscv64-reference-fs-tools "$reference" "$proto" \
    "$output/fs-tools"
usr/src/tools/scripts/build-riscv64-inetboot "$reference" "$proto" \
    "$output/inetboot"
```

The first command builds `genunix`, `unix` and the listed modules.
Use the optional module names to build the rest of the kernel modules required
by the boot archive and the ZFS root image. Install the rebuilt IP modules
under both `/kernel/drv` and `/kernel/strmod`, `objfs` under `/kernel/fs`,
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

The QEMU validation uses the reference RV64 userland, the Lumaris kernel and
the illumos EDK II firmware. It covers serial login, four online CPUs, a ZFS
root, healthy SMF services, and a DTrace TCP probe triggered over loopback.
External networking and physical hardware are outside this test configuration.
