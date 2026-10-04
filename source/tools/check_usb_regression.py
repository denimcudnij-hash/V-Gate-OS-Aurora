"""Check persisted QEMU copy/save results, including both FATs and ownership."""
import struct
from pathlib import Path

root = Path(__file__).resolve().parents[1]
image = (root / 'build/usb-regression.img').read_bytes()
fat_start = 80 * 512
fat_size = 128 * 512
assert image[fat_start:fat_start+fat_size] == image[fat_start+fat_size:fat_start+2*fat_size]
assert struct.unpack_from('<HH', image, fat_start) == (0xfff8, 0xffff)
owners = {}
files = {}
for offset in range(336*512, 368*512, 32):
    if image[offset] == 0:
        break
    if image[offset] == 0xe5 or image[offset+11] & 0x18:
        continue
    name = image[offset:offset+11].decode('ascii')
    cluster = struct.unpack_from('<H', image, offset+26)[0]
    size = struct.unpack_from('<I', image, offset+28)[0]
    content = bytearray()
    while cluster >= 2 and cluster < 0xfff8:
        assert cluster <= 16339 and cluster not in owners, (name, cluster)
        owners[cluster] = name
        start = 368*512 + (cluster-2)*4096
        content.extend(image[start:start+4096])
        cluster = struct.unpack_from('<H', image, fat_start+cluster*2)[0]
    assert len(content) >= size
    files[name] = bytes(content[:size])
assert files['CHAIN   VGS'] == files['USBTEST VGS']
assert b'echo SECOND CLUSTER OK' in files['USBTEST VGS'][4096:]
allocated = {c for c in range(2, 16340) if struct.unpack_from('<H', image, fat_start+c*2)[0]}
assert allocated == set(owners), ('Unowned clusters', allocated - set(owners))
print('PASS: persisted copy and repeated save match all bytes; FAT copies agree; no shared or leaked clusters.')
