# BIOS / USB test notes

This build is a 16-bit BIOS system. It requires an x86 PC with legacy BIOS
or enabled CSM, BIOS EDD/LBA disk services, and BIOS keyboard services.
USB keyboard input depends on firmware USB legacy support. It does not
contain native USB/xHCI drivers or a UEFI loader.

The image is a 64 MiB FAT16 whole-volume (superfloppy) image without an MBR
partition table. Some firmware will not boot that USB layout. Actual PC
compatibility remains unverified; QEMU results are not proof for all firmware.

The bootloader loads one sector per BIOS request, checks EDD availability,
and retries failed reads three times. Stage2 must fit below physical 0x10000:
its real limit is 33,280 bytes despite 79 reserved sectors on disk.

## Updating an existing image

Stop the VM first. Assemble both boot files with NASM, then run
`python tools/update_boot.py`. This preserves the existing FAT and files and
keeps the first pre-update image as `build/vgate-bios-hdd.img.before-boot-update`.
`make` creates a fresh filesystem image, so it should not be used to update
an image containing files you need to keep.

## Checks completed

- SeaBIOS boot from an emulated USB storage device with a USB keyboard attached.
- VGS execution of a command starting at file offset 4096.
- Copy and two consecutive editor saves followed by successful execution.
- Offline comparison of every copied byte, both FATs, and cluster ownership:
  no cross-linked or leaked clusters in that test.

The reproducible offline check is `python tools/check_usb_regression.py` and
expects the test image `build/usb-regression.img` produced by the QEMU session.

## Manual hardware check

Use a spare USB drive: writing the whole image replaces its contents. Select
Legacy/CSM boot and enable USB legacy keyboard support if the firmware offers
it. Test `dir`, `mem`, `run CHAIN.VGS`, then `copy CHAIN.VGS TEST.VGS` and
`run TEST.VGS`. The program should print `SECOND CLUSTER OK`.
Open TEST.VGS in EDIT, save and exit, reboot, then run it again to check
persistence. Do not use this experimental filesystem as the only copy of data.

Current limits: 8.3 names; copy uses the current directory; EDIT/VGS/copy are
limited to 8 KiB; directories occupy one cluster. Nested VGS execution and
power-loss recovery are not implemented.
