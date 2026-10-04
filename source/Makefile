NASM   ?= nasm
PYTHON := python
BUILD  := build
VGC    := tools/vgcc.py
SOURCES := $(wildcard programs/*.C)
NATIVE_SOURCES := $(wildcard programs/*.ASM)
HEADERS := $(wildcard programs/*.h programs/*.H)
VGS_PROGRAMS := $(patsubst programs/%.C,$(BUILD)/%.VGS,$(SOURCES))
VGE_PROGRAMS := $(patsubst programs/%.ASM,$(BUILD)/%.VGE,$(NATIVE_SOURCES))
PROGRAMS := $(VGS_PROGRAMS) $(VGE_PROGRAMS)

.PHONY: all image clean

all: image

image: $(BUILD)/vgate-bios-hdd.img

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/stage1.bin: boot/stage1.asm | $(BUILD)
	$(NASM) -f bin $< -o $@

$(BUILD)/stage2.bin: boot/stage2.asm | $(BUILD)
	$(NASM) -f bin $< -o $@

$(BUILD)/%.VGS: programs/%.C $(HEADERS) $(VGC) | $(BUILD)
	$(PYTHON) $(VGC) $< $@

$(BUILD)/%.VGE: programs/%.ASM programs/VGE.INC programs/FINDER.INC $(wildcard programs/GUI_*.INC) | $(BUILD)
	$(NASM) -f bin $< -o $@

$(BUILD)/WALLPAPR.VGP: assets/os-tan.png tools/wallpaper.py | $(BUILD)
	$(PYTHON) tools/wallpaper.py

$(BUILD)/BOOTLOGO.VGP: assets/boot-logo.png tools/boot_logo.py | $(BUILD)
	$(PYTHON) tools/boot_logo.py

$(BUILD)/STARTUP.PCM: assets/startup.mp3 tools/startup_audio.py | $(BUILD)
	$(PYTHON) tools/startup_audio.py

$(BUILD)/STARTUP2.PCM $(BUILD)/STARTUP3.PCM $(BUILD)/STARTUP4.PCM: $(BUILD)/STARTUP.PCM
	$(PYTHON) tools/startup_audio.py

$(BUILD)/vgate-bios-hdd.img: $(BUILD)/BOOTLOGO.VGP $(BUILD)/STARTUP.PCM $(BUILD)/STARTUP2.PCM $(BUILD)/STARTUP3.PCM $(BUILD)/STARTUP4.PCM $(BUILD)/WALLPAPR.VGP $(BUILD)/stage1.bin $(BUILD)/stage2.bin $(PROGRAMS) make_disk.py tools/fat_image.py
	$(PYTHON) make_disk.py

clean:
	-del /q $(BUILD)\stage1.bin $(BUILD)\stage2.bin $(BUILD)\*.VGS $(BUILD)\*.VGE $(BUILD)\vgate-bios-hdd.img
