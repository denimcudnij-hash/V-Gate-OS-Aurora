# HDA source and adaptation

Upstream: https://github.com/VendelinSlezak/BleskOS
Pinned revision: 2394a42a9c5d3d92da56682e15d175d009c32574
Files: source/drivers/sound/hda.c and hda.h, MIT license, preserved verbatim here.

programs/GUI_HDA.INC adapts the upstream controller reset, CORB/RIRB
communication, codec/function-group/widget discovery, connection traversal,
amplifier/pin power setup, and buffer descriptor/stream programming into NASM.
The upstream C depends on BleskOS's 32-bit allocator, PCI and MMIO services;
V-Gate instead uses reserved conventional-memory buffers and a temporary
unreal-FS bridge. Execution stays 16-bit, including the short CR0 transitions.
Normal FS limits and the previous GDTR are restored before enabling interrupts.

Current scope: first PCI HDA controller below 4GB; 256-entry CORB/RIRB;
first usable analog line-out/speaker/headphone route; 48kHz mono 16-bit PCM;
polling without an HDA IRQ handler. Requires at least 576KB conventional RAM.
No HDMI, USB audio, DSP/SOF firmware or hotplug. Intel 6/C200 PCH (8086:1c20) now receives the documented TCSEL/DEVC cache-coherency setup.
Every controller wait has a bound. Unsupported/absent hardware skips sound.
QEMU intel-hda + hda-duplex completed playback and produced nonzero WAV audio.
Physical motherboard testing remains outstanding.

ALC662 follow-up: use 48 kHz/16-bit, four DMA descriptors. The temporary sample buffers overlap later GUI wallpaper/frame memory only after playback is stopped. HDA.LOG v3 reports negotiated DAC capabilities.


DMA coherency correction: the original hda_play_pcm_data_in_loop explicitly executes WBINVD after constructing its BDL; this operation was missing in the initial NASM port. GUI_HDA.INC now publishes PCM/BDL and command/response ring memory using WBINVD, preserving flags/interrupt state. Ordinary cacheable conventional RAM remains allocated; the code does not disable CPU caching. On Intel 8086:1c20, PCI TCSEL[2:0] is cleared and DEVC[11] No-Snoop Enable is cleared during playback. Byte/word PCI writes preserve adjacent status fields. The original fields are restored after stream/ring DMA stop.

Register semantics: Intel 6/C200 Datasheet, sections 17.1.1.34 (DEVC), 17.1.2.35 (SDCTL), 17.1.2.36 (SDSTS).
https://www.intel.com/content/dam/www/public/us/en/documents/datasheets/6-chipset-c200-chipset-datasheet.pdf
Linux v6.12 hda_intel.c azx_init_pci was consulted for the same PCH register policy; no GPL source implementation was imported.
https://github.com/torvalds/linux/blob/v6.12/sound/pci/hda/hda_intel.c

Also correct successful playback cleanup: clear RUN and observe its acknowledgement before reusing PCM memory as GUI resources. Bus mastering is temporarily revoked during cleanup and stays disabled if RUN cannot be stopped. HDA.LOG v6 reports the active PCH settings, calculated FIFO size, codec format/stream readbacks and stopped RUN state.
