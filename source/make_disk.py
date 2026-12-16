from pathlib import Path
import struct

SECTOR               = 512
TOTAL_SECTORS        = 262_144      # 128 MiB
RESERVED_SECTORS     = 80           # 1 VBR + up to 79 stage2 sectors
FAT_COUNT            = 2
SECTORS_PER_FAT      = 128
ROOT_ENTRIES         = 512
ROOT_SECTORS         = ROOT_ENTRIES * 32 // SECTOR
SECTORS_PER_CLUSTER  = 8
FAT_START            = RESERVED_SECTORS
ROOT_START           = FAT_START + FAT_COUNT * SECTORS_PER_FAT
DATA_START           = ROOT_START + ROOT_SECTORS

root  = Path(__file__).parent
build = root / 'build'
stage1 = bytearray((build / 'stage1.bin').read_bytes())
stage2 = (build / 'stage2.bin').read_bytes()

if len(stage1) != SECTOR:
    raise SystemExit(f'stage1 must be exactly 512 bytes; got {len(stage1)}')

max_stage2 = min((RESERVED_SECTORS - 1) * SECTOR, 0x10000 - 0x7E00)
if len(stage2) > max_stage2:
    raise SystemExit(f'stage2 is too large ({len(stage2)} bytes; limit {max_stage2})')

image = bytearray(TOTAL_SECTORS * SECTOR)

# --- patch BPB in stage1 to match our geometry ---
# bytes 14-15 (offset from start): reserved sector count (little-endian word)
# stage1 BPB layout: jmp(2)+nop(1)+OEM(8)+BPS(2)+SPC(1)+reserved(2)...
# offset 14 = reserved sectors count
struct.pack_into('<H', stage1, 14, RESERVED_SECTORS)
# offset 22-23 = sectors per FAT
struct.pack_into('<H', stage1, 22, SECTORS_PER_FAT)

image[:SECTOR] = stage1
image[SECTOR:SECTOR + len(stage2)] = stage2

# --- FAT ---
fat = bytearray(SECTORS_PER_FAT * SECTOR)
struct.pack_into('<H', fat, 0, 0xFFF8)   # cluster 0: media byte
struct.pack_into('<H', fat, 2, 0xFFFF)   # cluster 1: reserved
next_cluster = 2

# --- root directory ---
root_dir  = bytearray(ROOT_SECTORS * SECTOR)
data      = bytearray((TOTAL_SECTORS - DATA_START) * SECTOR)

files = {
    b'README  TXT': (
        b'Welcome to V-Gate OS Aurora.\r\n'
        b'FAT16 volume, 16-bit real mode, BIOS services only.\r\n'
        b'Type "help" for a list of commands.\r\n'
    ),
    b'MUSIC   TXT': (
        b'Music player instructions\r\n'
        b'1. Put a file named SONG.PCM in the root of the FAT16 image.\r\n'
        b'2. Exit the Aurora GUI to the text shell.\r\n'
        b'3. Type: run PLAY.VGE\r\n'
        b'4. Press any key to stop playback.\r\n'
        b'PCM: signed 16-bit stereo, 44.1 kHz, raw little-endian.\r\n'
        b'PLAY.VGE reads SONG.PCM from the root directory.\r\n'
    ),
    b'SYSTEM  TXT': (
        b'V-Gate OS Aurora -- system information\r\n'
        b'Architecture : x86 real mode (16-bit)\r\n'
        b'Video        : INT 10h\r\n'
        b'Keyboard     : INT 16h\r\n'
        b'Disk         : INT 13h EDD/LBA\r\n'
        b'Filesystem   : FAT16 (read/write)\r\n'
        b'Privilege    : two-tier (user / sudo)\r\n'
        b'Default pw   : vgate\r\n'
    ),
    b'PASSWD  SYS': (
        b'vgate\r\n'
    ),
    b'SYSTEM  CFG': (
        b'[system]\r\n'
        b'name=V-Gate OS Aurora\r\n'
        b'gui=Aurora\r\n'
        b'autostart=GE.VGE\r\n'
        b'language=en\r\n'
    ),
    b'GE      INI': (
        b'[desktop]\r\n'
        b'wallpaper=blue\r\n'
        b'taskbar=bottom\r\n'
        b'finder=FINDER.VGE\r\n'
    ),
}

# Every VGC or NASM output becomes a root-level FAT16 executable. This is
# intentionally strict 8.3 naming, matching the current filesystem layer.
for program in sorted((*build.glob('*.VGS'), *build.glob('*.VGE'))):
    stem = program.stem.upper()
    if not 1 <= len(stem) <= 8 or not stem.isascii() or not stem.isalnum():
        raise SystemExit(f'{program.name}: program names must use 1-8 ASCII letters or digits')
    extension = program.suffix[1:].upper()
    files[f'{stem:<8}{extension}'.encode('ascii')] = program.read_bytes()

from tools.fat_image import build_image, upgrade_tree
file_tree={name[:8].decode().rstrip()+'.'+name[8:].decode().rstrip(): content for name,content in files.items()}
file_tree=upgrade_tree(file_tree,root)
if (build/'SONG.PCM').is_file():file_tree['SONG.PCM']=(build/'SONG.PCM').read_bytes()
output=build/'vgate-bios-hdd.img'
output.write_bytes(build_image(bytes(stage1),stage2,file_tree))
print('Created Aurora 128 MiB FAT16 image, SYSTEM/GE.VGE and DESKTOP')
