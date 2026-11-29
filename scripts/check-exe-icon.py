#!/usr/bin/env python3
"""Checks that Windows executables carry an icon resource (#236).

    python3 -I scripts/check-exe-icon.py <exe>...

Reads each PE file's resource directory and requires an icon group
(RT_GROUP_ICON) with its images (RT_ICON): what Explorer, the taskbar and
Alt-Tab show. The engine's executables get theirs from
packaging/windows/quat-3d.rc.in. Exits 1 naming each executable without one.
"""

import pathlib
import struct
import sys

RT_ICON = 3
RT_GROUP_ICON = 14
RESOURCE_DIRECTORY = 2  # index in the optional header's data directories


def resource_types(data: bytes) -> set[int] | str:
    """The numeric resource type IDs at the root of the resource tree, or why not."""
    if len(data) < 0x40 or data[:2] != b"MZ":
        return "not an MZ executable"
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if pe + 24 > len(data) or data[pe:pe + 4] != b"PE\0\0":
        return "no PE header"
    sections, optional_size = struct.unpack_from("<H12xH", data, pe + 6)
    optional = pe + 24
    magic = struct.unpack_from("<H", data, optional)[0]
    directories = optional + {0x10B: 96, 0x20B: 112}.get(magic, -1)
    if directories < optional:
        return f"unknown optional header magic {magic:#x}"
    count = struct.unpack_from("<I", data, directories - 4)[0]
    if count <= RESOURCE_DIRECTORY:
        return "no resource directory"
    rva, size = struct.unpack_from("<II", data, directories + 8 * RESOURCE_DIRECTORY)
    if rva == 0 or size == 0:
        return "no resources"
    table = optional + optional_size
    for i in range(sections):
        header = table + 40 * i
        if header + 40 > len(data):
            return "truncated section table"
        vsize, vaddr, raw_size, raw_ptr = struct.unpack_from("<IIII", data, header + 8)
        if vaddr <= rva < vaddr + max(vsize, raw_size):
            root = raw_ptr + (rva - vaddr)
            if root + 16 > len(data):
                return "truncated resource directory"
            named, ids = struct.unpack_from("<HH", data, root + 12)
            entries = root + 16 + 8 * named  # named entries come first
            types = set()
            for j in range(ids):
                if entries + 8 * j + 8 > len(data):
                    return "truncated resource directory"
                types.add(struct.unpack_from("<I", data, entries + 8 * j)[0])
            return types
    return "the resource directory is in no section"


def main(argv: list[str]) -> int:
    if len(argv) < 2:
        print(__doc__, file=sys.stderr)
        return 2
    failed = False
    for name in argv[1:]:
        path = pathlib.Path(name)
        try:
            types = resource_types(path.read_bytes())
        except (OSError, struct.error) as e:
            types = str(e)
        if isinstance(types, str):
            print(f"{path}: {types}", file=sys.stderr)
            failed = True
        elif not {RT_ICON, RT_GROUP_ICON} <= types:
            print(f"{path}: no icon resource (resource types {sorted(types)})", file=sys.stderr)
            failed = True
        else:
            print(f"{path}: icon resource present")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
