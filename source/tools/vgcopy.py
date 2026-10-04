#!/usr/bin/env python3
"""Copy one VGS application into an existing V-Gate FAT16 HDD image.

This intentionally changes only the FAT16 data, FAT tables, and root directory.
It never assembles stage 1/stage 2 or rebuilds the system image.
"""

from __future__ import annotations

import struct
import sys
from pathlib import Path


def fail(message: str) -> None:
    raise ValueError(message)


def fat_name(source: Path, requested: str | None) -> bytes:
    name = requested or source.name
    name = name.upper()
    if name.count(".") != 1:
        fail("a program name must look like NAME.VGS or NAME.VGE")
    stem, extension = name.split(".")
    if extension not in ("VGS", "VGE", "CFG", "INI") or not (1 <= len(stem) <= 8) or not stem.isascii() or not stem.isalnum():
        fail("names must use 1-8 ASCII letters or digits and .VGS, .VGE, .CFG or .INI")
    return f"{stem:<8}{extension}".encode("ascii")


def copy_program(image_path: Path, source_path: Path, requested_name: str | None) -> str:
    image = bytearray(image_path.read_bytes())
    program = source_path.read_bytes()
    if image[510:512] != b"\x55\xAA":
        fail("not a V-Gate FAT16 boot image")

    bytes_per_sector = struct.unpack_from("<H", image, 11)[0]
    sectors_per_cluster = image[13]
    reserved_sectors = struct.unpack_from("<H", image, 14)[0]
    fat_count = image[16]
    root_entries = struct.unpack_from("<H", image, 17)[0]
    sectors_per_fat = struct.unpack_from("<H", image, 22)[0]
    if bytes_per_sector != 512 or fat_count != 2:
        fail("unsupported FAT16 geometry")

    cluster_bytes = bytes_per_sector * sectors_per_cluster
    name = fat_name(source_path, requested_name)
    runtime_limit = 32768 if name[8:] == b"VGE" else 8192
    if not 0 < len(program) <= runtime_limit:
        fail(f"{name[8:].decode()} files must contain 1 to {runtime_limit} bytes")
    if name[8:] == b"VGE":
        if len(program) < 16 or program[:4] != b"VGE1":
            fail("VGE must have a VGE1 binary header")
        version, entry, size, flags, reserved1, reserved2 = struct.unpack_from("<6H", program, 4)
        if version != 1 or not 16 <= entry < len(program) or size != len(program) or flags or reserved1 or reserved2:
            fail("invalid or unsupported VGE1 header")
    fat_start = reserved_sectors * bytes_per_sector
    fat_bytes = sectors_per_fat * bytes_per_sector
    root_start_sector = reserved_sectors + fat_count * sectors_per_fat
    root_start = root_start_sector * bytes_per_sector
    root_bytes = root_entries * 32
    data_start = root_start + root_bytes

    entry_offset = None
    first_empty = None
    for index in range(root_entries):
        offset = root_start + index * 32
        marker = image[offset]
        if marker in (0, 0xE5):
            if first_empty is None:
                first_empty = offset
            if marker == 0:
                break
        elif image[offset : offset + 11] == name:
            entry_offset = offset
            break

    if entry_offset is None:
        if first_empty is None:
            fail("FAT16 root directory is full")
        entry_offset = first_empty
        old_chain: list[int] = []
    else:
        first_cluster = struct.unpack_from("<H", image, entry_offset + 26)[0]
        old_chain = []
        if first_cluster >= 2:
            cluster = first_cluster
            while True:
                if cluster in old_chain or cluster >= fat_bytes // 2:
                    fail("existing VGS entry has an invalid FAT chain")
                old_chain.append(cluster)
                next_cluster = struct.unpack_from("<H", image, fat_start + cluster * 2)[0]
                if next_cluster >= 0xFFF8:
                    break
                if next_cluster < 2:
                    fail("existing VGS entry has an invalid FAT chain")
                cluster = next_cluster

    needed_clusters = (len(program) + cluster_bytes - 1) // cluster_bytes
    free_clusters = [
        candidate
        for candidate in range(2, fat_bytes // 2)
        if struct.unpack_from("<H", image, fat_start + candidate * 2)[0] == 0
    ]
    if len(free_clusters) < needed_clusters:
        fail("FAT16 volume has too few free clusters")
    clusters = free_clusters[:needed_clusters]
    for index, cluster in enumerate(clusters):
        next_cluster = clusters[index + 1] if index + 1 < len(clusters) else 0xFFFF
        struct.pack_into("<H", image, fat_start + cluster * 2, next_cluster)
        struct.pack_into("<H", image, fat_start + fat_bytes + cluster * 2, next_cluster)

    for index, cluster in enumerate(clusters):
        data_offset = data_start + (cluster - 2) * cluster_bytes
        if data_offset + cluster_bytes > len(image):
            fail("FAT16 cluster points outside the image")
        start = index * cluster_bytes
        image[data_offset : data_offset + cluster_bytes] = program[start : start + cluster_bytes].ljust(cluster_bytes, b"\0")
    image[entry_offset : entry_offset + 32] = b"\0" * 32
    image[entry_offset : entry_offset + 11] = name
    image[entry_offset + 11] = 0x20
    struct.pack_into("<H", image, entry_offset + 26, clusters[0])
    struct.pack_into("<I", image, entry_offset + 28, len(program))
    for cluster in old_chain:
        struct.pack_into("<H", image, fat_start + cluster * 2, 0)
        struct.pack_into("<H", image, fat_start + fat_bytes + cluster * 2, 0)

    temporary = image_path.with_suffix(image_path.suffix + ".tmp")
    temporary.write_bytes(image)
    temporary.replace(image_path)
    return name.decode("ascii").strip()


def main() -> int:
    if not 3 <= len(sys.argv) <= 4:
        print("Usage: vgcopy.py IMAGE.IMG PROGRAM.VGS|PROGRAM.VGE [NAME.VGS|NAME.VGE]", file=sys.stderr)
        return 2
    image, source = map(Path, sys.argv[1:3])
    requested_name = sys.argv[3] if len(sys.argv) == 4 else None
    try:
        name = copy_program(image, source, requested_name)
    except (OSError, ValueError, struct.error) as error:
        print(f"VGCOPY: {error}", file=sys.stderr)
        return 1
    print(f"VGCOPY: {source.name} -> {image.name}:{name}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
