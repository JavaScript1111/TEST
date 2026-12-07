#!/usr/bin/env python3
"""Appends the game assets to the executable, so a bare .exe is playable.

People download ``CubicBattle4.exe`` on its own, drop it somewhere and run it -
without an ``assets`` folder next to it the game had no textures, no font and
no music. Instead of compiling a 20 MB C array (slow to build, slow to link),
the staged asset tree is appended to the binary as a payload:

    [PE image][align pad][file bytes...][index][trailer "CB4EMBED", count, index size, index offset][optional Authenticode WIN_CERTIFICATE]

Trailing bytes after the image are ignored by Windows, Authenticode signs the
entire image + asset payload when ``tools/sign_pc_exe.py`` runs afterwards, and
the runtime reader (``src/platform/pc/pc_embedded.inc``) reads its own
executable to serve any asset that is not on disk. A loose ``assets`` folder or
a texture pack still wins over the embedded copy.

Usage: embed_assets.py <assets dir> <binary>   (rewrites the binary in place)
"""

from __future__ import annotations

import struct
import sys
from pathlib import Path

MAGIC = b"CB4EMBED"
TRAILER = struct.Struct("<8sIQQ")  # magic, file count, index size, index offset
ENTRY = struct.Struct("<IQQ")     # name length, data offset, data length


def asset_files(source: Path) -> list[tuple[str, Path]]:
    """Every file of a staged asset tree under the name the engine asks for."""
    return [
        (path.relative_to(source).as_posix(), path)
        for path in sorted(source.rglob("*"))
        if path.is_file()
    ]


def strip_pe_signature(data: bytes) -> bytes:
    """Strip an existing PE Authenticode certificate table before re-embedding."""
    if len(data) < 256 or data[:2] != b"MZ":
        return data
    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    if pe_off < 64 or pe_off + 180 > len(data) or data[pe_off : pe_off + 4] != b"PE\x00\x00":
        return data
    magic = struct.unpack_from("<H", data, pe_off + 24)[0]
    if magic == 0x020B:
        num_dirs = struct.unpack_from("<I", data, pe_off + 24 + 108)[0]
        sec_dd = pe_off + 24 + 144
    elif magic == 0x010B:
        num_dirs = struct.unpack_from("<I", data, pe_off + 24 + 92)[0]
        sec_dd = pe_off + 24 + 128
    else:
        return data
    if num_dirs <= 4:
        return data
    cert_off, cert_sz = struct.unpack_from("<II", data, sec_dd)
    if cert_off == 0 or cert_sz == 0 or cert_off > len(data):
        return data
    patched = bytearray(data[:cert_off])
    struct.pack_into("<II", patched, sec_dd, 0, 0)
    struct.pack_into("<I", patched, pe_off + 24 + 64, 0)
    return bytes(patched)


def embed(source: Path, binary: Path) -> tuple[int, int]:
    body = strip(binary.read_bytes())
    files = asset_files(source)
    if not files:
        raise SystemExit(f"нет ресурсов для встраивания: {source}")
    payload = bytearray()
    offsets: list[tuple[str, int, int]] = []
    for name, path in files:
        data = path.read_bytes()
        offsets.append((name, len(payload), len(data)))
        payload += data
    index = bytearray()
    for name, offset, size in offsets:
        encoded = name.encode("utf-8")
        index += ENTRY.pack(len(encoded), offset, size) + encoded
    # Align inside the payload (before the index) so the final file ends on an
    # 8-byte boundary for Authenticode WIN_CERTIFICATE while `start` still
    # points to the exact end of `body` with zero ambiguity.
    unpadded_total = len(body) + len(payload) + len(index) + TRAILER.size
    pad_len = (-unpadded_total) % 8
    payload += b"\x00" * pad_len
    index_offset = len(payload)
    payload += index
    payload += TRAILER.pack(MAGIC, len(offsets), len(index), index_offset)

    binary.write_bytes(body + bytes(payload))
    return len(offsets), len(payload)


def strip(data: bytes) -> bytes:
    """Remove an Authenticode tail and payload this tool appended earlier."""
    data = strip_pe_signature(data)
    if len(data) < TRAILER.size:
        return data
    for trim in range(8):
        end = len(data) - trim
        if end < TRAILER.size:
            break
        magic, count, index_size, index_offset = TRAILER.unpack(data[end - TRAILER.size : end])
        if magic != MAGIC or index_size > end - TRAILER.size:
            continue
        start = end - TRAILER.size - index_size - index_offset
        if start <= 0:
            continue
        pos = start + index_offset
        ok = True
        for _ in range(count):
            if pos + ENTRY.size > end - TRAILER.size:
                ok = False
                break
            name_len = ENTRY.unpack(data[pos : pos + ENTRY.size])[0]
            pos += ENTRY.size + name_len
        if ok:
            return data[:start]
    return data


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print("usage: embed_assets.py <assets dir> <binary>", file=sys.stderr)
        return 2
    source, binary = Path(argv[0]), Path(argv[1])
    if not binary.is_file():
        raise SystemExit(f"нет файла для встраивания: {binary}")
    count, size = embed(source, binary)
    print(f"встроено файлов: {count}, байт: {size} -> {binary.name} "
          f"({binary.stat().st_size} байт всего)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
