# V-Gate OS Aurora — October 4, 2026

Install the new full image once: this update changes the resident shell API and
puts the desktop application at SYSTEM/GE.VGE. User data in the prior Desktop
image is preserved during publishing. Future GUI-only updates replace that file.
The volume remains 128 MiB FAT16; it has not been expanded to 2 GiB.

Boot: gate logo and startup recording, then account selection/login.
Desktop user: Denys, password osdev. Root is not a desktop login option.
Terminal `su` asks for the current sudo password (default vgate); `whoami`
reports Denys/root; `exit` leaves root, then closes Terminal on the next use.
Closing Terminal or leaving GE resets elevation. Root bypasses existing sudo
command gates. These are hobby-OS session controls, not process isolation or
cryptographically protected multiuser authentication.

HDA driver is a NASM real-mode adaptation of BleskOS's MIT-licensed hda.c.
Original source, exact revision and license: third_party/bleskos/.
It enumerates PCI, resets HDA, initializes CORB/RIRB, traverses analog output
routes, unmutes amps, and plays two DMA descriptors at 16kHz mono/16-bit.
Temporary unreal-FS accesses reach MMIO; normal segment limits and GDTR are
restored before interrupts/BIOS calls. Requires 576KB conventional RAM for sound.
Absent/unsupported audio skips playback without blocking login. No HDMI, SOF
DSP, USB audio or codec-specific quirks yet. Real hardware still needs testing.
QEMU test devices: `-device intel-hda -device hda-duplex,audiodev=hda` with
`-audiodev dsound,id=hda`. The supplied recording is converted offline using
already installed ffmpeg by tools/startup_audio.py; GE does not decode MP3.

Graphics remain mode 13h, 320x200, BIOS ROM 8x8 font. OS-tan wallpaper uses its
own indexed palette without overwriting the UI colors. No resolution increase,
protected-mode desktop, concurrent processes or Windows/DOS binary compatibility.

Cursor fix: plain pointer movement restores only the old 8x12 cursor backing
and paints its new position, without rebuilding the desktop or login screen.
With >=639KiB conventional RAM, full UI frames are composed at 9000:0000
then copied to VGA after a bounded retrace wait. Lower-memory systems keep the
direct frame renderer but still use local cursor updates. The supplied blue
V-Gate logo is contained on black in SYSTEM/BOOTLOGO.VGP, displayed while the
startup recording plays, before the wallpaper/login palette is loaded.
For this follow-up alone, replace SYSTEM/GE.VGE and add SYSTEM/BOOTLOGO.VGP
on an image already carrying the October 4 HDA/login/kernel update.

Ctrl+Alt+T opens the real resident VSH in Terminal. Gate uses Win, Ctrl+Esc,
F1 fallback or a mouse click. Commands and file arguments use the text shell's
dispatcher; TYPE README.TXT, DIR, CD, ECHO redirection, EDIT and RUN work there.
One previous command is recalled with Up. Interactive native children keep
keyboard control until they return; direct BIOS screen output is not virtualized.
`textmode` requires explicit confirmation plus the current sudo password.

Finder lists actual FAT folders/files, folders first, with a draggable scrollbar.
Root/Up navigation, Create text/folder/shortcut, delete confirmation, and a desktop
shortcut action are available through buttons/context menus. Nonempty folders
are protected against deletion. File names follow FAT 8.3 and paths are bounded.
Shortcut format: VGL1 header, 16-bit x/y and 64-byte NUL-terminated target.
DESKTOP is a real folder. Built-in launch targets: @FINDER, @TERMINAL, @EDIT.
Shortcut icons can be dragged, with positions saved on release; at most 12 icons.

Finder, Terminal and Edit have normal program icons and independent windows:
drag title, resize bottom-right, `_` minimize, `O` maximize/restore, `X` close.
Taskbar entries follow opening order; right-click pins/unpins or makes a desktop
shortcut. Pin state is stored in SYSTEM/TASKBAR.CFG. Pinned entries persist.
Welcome/About windows close normally and do not consume taskbar slots.

EDIT.VGE calls the registered graphical editor service while GE is running;
text VSH uses the shared text editor. GUI Edit supports insertion, cursor movement,
Delete/Backspace, wrapping, viewport scrolling, Ctrl+S/Save and Ctrl+X/close.
Dirty buffers prompt Save/Discard/Cancel before closing or opening another file.
It is a single-buffer editor without undo, selection or clipboard support.

Native VGE limit is 32KiB. GE remains at 4000:0000, children at 5000:0000.
PS/2 uses the BIOS INT15/C2 callback, with queued deltas handled outside IRQs.
USB mouse/keyboard still require firmware legacy emulation.

Verified in QEMU: HDA DMA completion and nonzero captured audio; missing HDA;
correct/incorrect login; su correct/incorrect password; root mkdir without sudo;
exit returns Denys; shell TYPE/EDIT; Finder create/save; drag/resize;
minimize/maximize/restore; shortcut movement/persistence; pin persistence.


## October 4: regional rendering and analog HDA diagnostics
The desktop is retained at 0x89000..0x989FF (requires 611 KiB conventional RAM). Window movement redraws the union of old and new bounds; primitives and wallpaper are clipped, and only the changed rectangle is copied to VGA. Cursor motion retains its small backing rectangle. Opening/minimizing/closing also updates the taskbar. Direct VGA remains a full redraw fallback on low-memory machines.

HDA now uses bounded BIOS delays during controller/codec reset and power transitions. Each startup writes SYSTEM/HDA.LOG with controller, codec, selected analog pin/DAC, DMA position, stage and failure reason. Stage 5 indicates completed DMA, not confirmation of audible physical output. Tested using QEMU intel-hda/hda-duplex; HP Pro 3500 analog output still requires a hardware test.


## ALC662 sample-rate fix
Startup audio is now 48 kHz mono signed 16-bit PCM, split into four 52,320-byte files (STARTUP.PCM through STARTUP4.PCM). DMA buffers at 0x50000,0x60000,0x71000,0x80000 are used only before the wallpaper and retained framebuffer are populated. Requires 576 KiB conventional memory. DAC negotiation checks 48 kHz and 16-bit capabilities instead of rejecting ALC662 for missing 16 kHz support. HDA.LOG v3 includes DAC PCM capabilities. QEMU completed all four descriptors with nonzero WAV output; real ALC662 analog output awaits confirmation. Replace GE.VGE AND all four PCM files together.


HDA diagnostic v4: bounded RUN-stop/SRST-assert/SRST-clear handshakes replace fixed reset delays. Reports GCAP, stream control/status, CBL, LVI, format, BDL address and enabled PCI command before stopping DMA. Failure 9 distinguishes reset acknowledgement failure. HP ALC662 now negotiates DAC 2 and analog pin 0x14 at 48 kHz, but its previous log reported DMA timeout with LPIB=0; physical playback is not yet confirmed.

HDA.LOG v5 separates insufficient conventional memory (reason 1) from the unsupported GE execution segment (reason 10), and reports both the BIOS INT12 result and execution segment even on early failure. QEMU stage 5 validated.


## HDA DMA coherency fix (diagnostic v6)
The BleskOS port now includes its missing WBINVD publication of audio/BDL memory. CORB requests are published before advancing WP; clean RIRB cache lines are invalidated after response arrival. Intel 8086:1c20 additionally uses TCSEL=class 0 and DEVC No-Snoop disabled while playing, following the documented cache-coherency policy for ordinary WB RAM. Only that identified controller receives the PCI-specific configuration, and original fields are restored after DMA stops.

Success no longer bypasses stream stop. RUN is cleared and polled before GUI reuses the sample memory; failed stop revokes bus mastering and reports reason 11. Existing PCM files, GUI ABI and memory placement are unchanged. Requires WBINVD-capable 486+ hardware when HDA is present.

Verified: QEMU ICH6 and ICH9 both reached stage 5 with nonzero captured audio and RUN cleared afterwards; missing HDA reaches the normal login; a forced test build exercised the PCH write/restore branch on QEMU's ICH6 PCI function. That forced test does not model PCH no-snoop/cache behavior. Physical HP confirmation is still required. HDA.LOG v6 includes original/active PCH settings, FIFO size, codec stream/format and stop state.
