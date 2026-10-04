# V-Gate OS -- BIOS real-mode edition

This isolated copy is a 16-bit rewrite. It never enters protected mode and uses BIOS services instead of custom drivers. The disk image is a 64 MiB FAT16 HDD volume, accessed with BIOS EDD/LBA calls.

| Service | BIOS interrupt |
| --- | --- |
| Text output and clear | `INT 10h` |
| Keyboard input | `INT 16h` |
| Disk boot, FAT16 metadata, and file reads | `INT 13h/AH=42h` |
| Clock ticks | `INT 1Ah` |
| Conventional-memory size | `INT 12h` |

Run `make` to create `build/vgate-bios-hdd.img`. For QEMU: `qemu-system-i386 -drive format=raw,file=build/vgate-bios-hdd.img`.

`dir` lists the current FAT16 directory; `type README.TXT` and `type SYSTEM.TXT` read files from FAT16. The current filesystem supports 8.3 names, subdirectories, and navigation with `cd NAME`, `cd ..`, and `cd \`. `copy SOURCE.EXT DEST.EXT` copies a file in the current directory. `sudo mkdir NAME` creates a real FAT16 directory with `.` and `..` entries. `EDIT <FILE.EXT>` launches `EDIT.VGS`, so the editor is an application instead of a shell command embedded in the dispatcher. `run HELLO.VGS` launches the example VGS program.

## V-Gate C (VGC)

`echo hello world > FILE.TXT` writes text plus CR/LF to a file in the current
directory, creating it or replacing its previous contents. Spaces around `>`
are optional. The destination must be a single 8.3 filename; paths, `>>`, and
quoted redirection are not supported. Directories and read-only files cannot
be overwritten. Without `>`, echo still prints to the screen.

`sudo del FILE.EXT` removes a regular file and releases its FAT16 cluster
chain. It refuses directories and protected FAT entries, so removing a folder
cannot silently orphan its contents.

Programs live in `programs/` and compile automatically when you run `make`. Add a `NAME.C` file with a 1-8 character ASCII name; the build puts `NAME.VGS` on the FAT16 image. VGC is deliberately a small bootstrap compiler, not a full ISO C compiler: it accepts a simple `main()` and produces a VGS1 application for the 16-bit system.

```c
#include "VGS.H"

int main(void) {
    vgs_echo("Hello from my C program!");
    vgs_command("mem");
    return 0;
}
```

Run `make`, then use `run NAME.VGS` in V-Gate. `vgs_edit_arg()` is the system API used by `EDIT.C`; it opens the file supplied as the first program argument. This keeps the kernel's BIOS and FAT16 services separate from user-facing applications, while giving us a practical C path before we build a larger language runtime.

### `stdio.h` and `maths.h`

VGC now recognizes the familiar headers below. They are a compact Genesis library,
so their functions operate at compile time or through the VGS shell rather than a
full libc runtime:

```c
#include <stdio.h>
#include <maths.h>

int main(void) {
    puts("Hello from stdio.h");
    printf("2^8 = %d", pow(2, 8));
    printf("clamped = %d", clamp(99, 0, 10));
    return 0;
}
```

`puts`, `printf`, `putchar`, and `system` are available from `stdio.h`.
`printf` accepts literal formats with `%d`, `%u`, `%c`, and `%%`; its numeric
arguments may use integer literals, `+ - * / %`, and `abs`, `min`, `max`, `pow`,
or `clamp` from `maths.h`. `putchar` emits a printable ASCII character as a VGS
console line. Variables, loops, and floating point remain outside this bootstrap
compiler for now.

### Native VGE programs

For real 16-bit machine-code applications, add an `NAME.ASM` file using
`programs/VGE.INC`. `make` assembles it as `NAME.VGE` and places it in the fresh
FAT16 image along with VGS programs. Run it with `run NAME.VGE`.

VGE has a small stable interrupt API at `INT 60h`: `AH=0` reports API version
1.00, `AH=1` prints a zero-terminated string at `DS:SI`, `AH=2` prints `AL`, and
`AH=3` waits for a BIOS key. The program executes in its own 64 KiB real-mode
segment and returns with `retf`. `NATIVE.ASM` is the working example.

`GE.ASM` is the foundation for Genesis GE: a graphical MS-DOS Executive-style
shell in 320×200 BIOS mode. It is intentionally an ordinary `GE.VGE` program
at this stage, so boot still lands in the proven text shell. Run `GE.VGE` to
enter the desktop; press `Ctrl+Alt+T` to restore the Genesis terminal. The next
GE steps are desktop icons, program launching, and automatic startup once that
path is stable.

### Genesis GE development without rebuilding the OS

Use the separate GUI builder whenever only `programs\\GE.ASM` changed:

```text
gebuild
```

It creates only `build\\GE.VGE`. It does not assemble the bootloader, recreate
the FAT16 volume, or change any system file. Copy that one file over `GE.VGE` on
the Genesis FAT16 flash drive, then boot and run `GE.VGE`. For a disk image
instead of a mounted flash drive, replace just that file with:

```text
vgcopy build\\vgate-bios-hdd.img build\\GE.VGE
```

### Install a program without rebuilding V-Gate OS

Use the standalone compiler from the project folder:

```text
vgcc programs\HELLO.C out\HELLO.VGS
```

Or call it directly:

```text
python tools\vgcc.py programs\HELLO.C out\HELLO.VGS
```

This creates only `out\HELLO.VGS`; it does not assemble the bootloader, rebuild the FAT16 HDD image, or start QEMU.

To put that VGS program into an already-built Genesis disk, use the separate DOS-style copy tool:

```text
vgcopy build\vgate-bios-hdd.img out\HELLO.VGS
```

The tool updates the existing FAT16 volume in place. It preserves the bootloader and system files, and can add a new VGS or VGE file or replace an existing one with the same name. It follows FAT16 cluster chains, so the current runtime supports programs up to 8192 bytes (two 4 KiB clusters).

For a complete external-program example that never uses `make`:

```text
vgcc examples\DOSDEMO.C out\DOSDEMO.VGS
vgcopy build\vgate-bios-hdd.img out\DOSDEMO.VGS
```

Then boot the existing image and run `DOSDEMO.VGS`. Put a C file in `programs\` and run `make` only when you want to create a fresh system image with that program included from the start.

The old 32-bit sources in `kernel/` remain only for reference and are excluded from this build.
