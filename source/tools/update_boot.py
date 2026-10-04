"""Update boot code in an existing, offline image without rebuilding FAT data."""
import struct
from pathlib import Path

root = Path(__file__).resolve().parents[1]
build = root / 'build'
path = build / 'vgate-bios-hdd.img'
image = bytearray(path.read_bytes())
stage1 = (build / 'stage1.bin').read_bytes()
stage2 = (build / 'stage2.bin').read_bytes()
assert len(stage1) == 512 and stage1[510:] == b'\x55\xaa'
assert 0 < len(stage2) <= 0x10000 - 0x7e00
assert image[11:36] == stage1[11:36], 'Incompatible disk geometry'
reserved = struct.unpack_from('<H', image, 14)[0]
assert reserved == 80
backup = path.with_suffix('.img.before-boot-update')
if not backup.exists():
    backup.write_bytes(image)
image[:512] = stage1
image[512:reserved * 512] = stage2.ljust((reserved - 1) * 512, b'\0')
temporary = path.with_suffix('.img.update')
temporary.write_bytes(image)
temporary.replace(path)
print('Boot code updated; FAT, directories and file contents preserved.')
