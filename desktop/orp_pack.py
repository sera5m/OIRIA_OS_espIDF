#!/usr/bin/env python3
"""Pack a Xtensa ELF and an assets blob into a .orp.
Header is fixed. No compression. See ORP.md.
"""
import struct, sys, pathlib

PERMS = 128
RESERVED = 64

def pack(elf: bytes, assets: bytes, name: str, ver: str, dev: str, caps: int, hw: int) -> bytes:
    perms = struct.pack("<II", caps, hw)
    perms += name.encode()[:31].ljust(32, b"\0")
    perms += ver.encode()[:15].ljust(16, b"\0")
    perms += dev.encode()[:31].ljust(32, b"\0")
    perms = perms.ljust(PERMS, b"\0")
    head_len = 4 + 2 + 2 + PERMS + RESERVED + 28
    elf_off = head_len
    assets_off = elf_off + len(elf)
    hdr = b"ORP1"
    hdr += struct.pack("<HH", 1, 0)
    hdr += perms
    hdr += b"\0" * RESERVED
    hdr += struct.pack("<IIIIIII", elf_off, len(elf), assets_off, len(assets), 0, 0, 0)
    return hdr + elf + assets

if __name__ == "__main__":
    elf = pathlib.Path(sys.argv[1]).read_bytes()
    assets = pathlib.Path(sys.argv[2]).read_bytes() if len(sys.argv) > 2 else b""
    name = sys.argv[3] if len(sys.argv) > 3 else "app"
    out = pack(elf, assets, name, "0.1", "sera5m", 0, 0)
    pathlib.Path(name + ".orp").write_bytes(out)
    print("wrote", name + ".orp", len(out))
