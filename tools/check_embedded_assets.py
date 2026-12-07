#!/usr/bin/env python3
"""Checks that an executable carries the asset payload appended to it.

The Windows build ships as a single .exe: ``tools/embed_assets.py`` appends the
staged asset tree to the binary and writes a trailer, and ``tools/sign_pc_exe.py``
may append an Authenticode certificate table afterwards. This check proves the
trailer is there and points at a sane index. Run it on any built binary:

    python3 tools/check_embedded_assets.py build/pc/CubicBattle4.exe
"""

from __future__ import annotations

import struct
import sys
from pathlib import Path

MAGIC = b"CB4EMBED"
ASSET_CRYPT_MAGIC = b"C4E1"
TRAILER = struct.Struct("<8sIQQ")  # magic, file count, index size, index offset


def pe_payload_end(handle, file_size: int) -> int:
    """Return the end of the embedded payload (before any PE Authenticode cert table)."""
    if file_size < 256:
        return file_size
    handle.seek(0)
    mz = handle.read(64)
    if len(mz) < 64 or mz[:2] != b"MZ":
        return file_size
    pe_off = struct.unpack_from("<I", mz, 0x3C)[0]
    if pe_off < 64 or pe_off + 180 > file_size:
        return file_size
    handle.seek(pe_off)
    hdr = handle.read(180)
    if len(hdr) < 180 or hdr[:4] != b"PE\x00\x00":
        return file_size
    magic = struct.unpack_from("<H", hdr, 24)[0]
    if magic == 0x020B:
        num_dirs = struct.unpack_from("<I", hdr, 24 + 108)[0]
        sec_dd = 24 + 144
    elif magic == 0x010B:
        num_dirs = struct.unpack_from("<I", hdr, 24 + 92)[0]
        sec_dd = 24 + 128
    else:
        return file_size
    if num_dirs <= 4:
        return file_size
    cert_off, cert_sz = struct.unpack_from("<II", hdr, sec_dd)
    if cert_off == 0 or cert_sz == 0 or cert_off > file_size:
        return file_size
    return cert_off


def main(argv: list[str]) -> int:
    if len(argv) != 1:
        print("usage: check_embedded_assets.py <binary>", file=sys.stderr)
        return 2
    binary = Path(argv[0])
    if not binary.is_file():
        print(f"нет файла: {binary}", file=sys.stderr)
        return 1
    size = binary.stat().st_size
    with binary.open("rb") as handle:
        if size < TRAILER.size:
            print(f"{binary.name}: слишком маленький файл", file=sys.stderr)
            return 1
        end = pe_payload_end(handle, size)
        found = None
        for pad in range(8):
            cand = end - pad
            if cand < TRAILER.size:
                break
            handle.seek(cand - TRAILER.size)
            magic, count, index_size, index_offset = TRAILER.unpack(handle.read(TRAILER.size))
            if magic == MAGIC:
                found = (cand, count, index_size, index_offset)
                break
        if found is None:
            handle.seek(max(0, end - TRAILER.size))
            got = handle.read(8)
            print(f"{binary.name}: нет хвоста {MAGIC!r} (нашли {got!r})", file=sys.stderr)
            return 1
        end, count, index_size, index_offset = found
        if count == 0 or index_size == 0:
            print(f"{binary.name}: пустое оглавление", file=sys.stderr)
            return 1
        # The payload starts right after the image; the index is offset from
        # there, and both are measured from payload_end.
        payload_start = end - TRAILER.size - index_size - index_offset
        if payload_start <= 0:
            print(f"{binary.name}: оглавление вне файла", file=sys.stderr)
            return 1
        handle.seek(payload_start + index_offset)
        index = handle.read(index_size)
    names = 0
    pos = 0
    entries: list[tuple[str, int, int]] = []
    for _ in range(count):
        if pos + 20 > len(index):
            break
        name_len, offset, length = struct.unpack_from("<IQQ", index, pos)
        pos += 20
        if name_len == 0 or pos + name_len > len(index):
            break
        name = index[pos : pos + name_len].decode("utf-8", errors="strict")
        pos += name_len
        if offset + length > index_offset:
            print(f"{binary.name}: file '{name}' extends beyond asset data", file=sys.stderr)
            return 1
        entries.append((name, offset, length))
        names += 1
    if names != count:
        print(f"{binary.name}: index is incomplete ({names} of {count})", file=sys.stderr)
        return 1

    with binary.open("rb") as handle:
        for name, offset, length in entries:
            handle.seek(payload_start + offset)
            prefix = handle.read(8)
            suffix = Path(name).suffix.lower()
            if suffix == ".png":
                if prefix != b"\x89PNG\r\n\x1a\n":
                    print(f"{binary.name}: public PNG is not readable: {name}", file=sys.stderr)
                    return 1
            elif prefix[:4] != ASSET_CRYPT_MAGIC:
                print(f"{binary.name}: resource is not encrypted: {name}", file=sys.stderr)
                return 1
    print(f"{binary.name}: вшито файлов {count}, оглавление {index_size} байт, данные {index_offset} байт")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
