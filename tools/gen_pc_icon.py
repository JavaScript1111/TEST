#!/usr/bin/env python3
"""Generates and validates platform/pc/CubicBattle4.ico from the game launcher icons."""

from __future__ import annotations

import argparse
import math
import struct
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MIPMAP_ROOT = ROOT / "platform" / "android" / "res"
MASTER_ICON = MIPMAP_ROOT / "mipmap-xxxhdpi" / "ic_launcher.png"
NATIVE_MIPMAPS = {
    48: MIPMAP_ROOT / "mipmap-mdpi" / "ic_launcher.png",
    96: MIPMAP_ROOT / "mipmap-xhdpi" / "ic_launcher.png",
}
DEFAULT_OUT = ROOT / "platform" / "pc" / "CubicBattle4.ico"
ICO_SIZES = (16, 24, 32, 48, 64, 96, 128, 256)
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def paeth(a: int, b: int, c: int) -> int:
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def read_png_rgba(path: Path) -> tuple[int, int, bytes]:
    """Decodes an 8-bit RGB or RGBA non-interlaced PNG into top-down RGBA bytes."""
    data = path.read_bytes()
    if data[:8] != PNG_SIGNATURE:
        raise ValueError(f"{path}: not a PNG file")
    pos = 8
    width = height = 0
    bit_depth = color_type = interlace = -1
    idat = bytearray()
    while pos + 8 <= len(data):
        length, chunk_type = struct.unpack(">I4s", data[pos : pos + 8])
        chunk = data[pos + 8 : pos + 8 + length]
        pos += 12 + length
        if chunk_type == b"IHDR":
            width, height, bit_depth, color_type, _comp, _flt, interlace = struct.unpack(">IIBBBBB", chunk)
        elif chunk_type == b"IDAT":
            idat.extend(chunk)
        elif chunk_type == b"IEND":
            break
    if bit_depth != 8 or color_type not in (2, 6) or interlace != 0:
        raise ValueError(f"{path}: unsupported PNG format (depth={bit_depth}, type={color_type}, interlace={interlace})")
    bpp = 4 if color_type == 6 else 3
    stride = width * bpp
    raw = zlib.decompress(bytes(idat))
    out = bytearray(width * height * 4)
    prev = bytearray(stride)
    idx = 0
    for y in range(height):
        flt = raw[idx]
        idx += 1
        cur = bytearray(raw[idx : idx + stride])
        idx += stride
        if flt == 1:
            for i in range(bpp, stride):
                cur[i] = (cur[i] + cur[i - bpp]) & 0xFF
        elif flt == 2:
            for i in range(stride):
                cur[i] = (cur[i] + prev[i]) & 0xFF
        elif flt == 3:
            for i in range(stride):
                left = cur[i - bpp] if i >= bpp else 0
                cur[i] = (cur[i] + ((left + prev[i]) >> 1)) & 0xFF
        elif flt == 4:
            for i in range(stride):
                left = cur[i - bpp] if i >= bpp else 0
                up = prev[i]
                up_left = prev[i - bpp] if i >= bpp else 0
                cur[i] = (cur[i] + paeth(left, up, up_left)) & 0xFF
        elif flt != 0:
            raise ValueError(f"{path}: unsupported PNG filter {flt}")
        prev = cur
        dst = y * width * 4
        if bpp == 4:
            out[dst : dst + stride] = cur
        else:
            for x in range(width):
                s = x * 3
                d = dst + x * 4
                out[d] = cur[s]
                out[d + 1] = cur[s + 1]
                out[d + 2] = cur[s + 2]
                out[d + 3] = 255
    return width, height, bytes(out)


def png_chunk(chunk_type: bytes, payload: bytes) -> bytes:
    crc = zlib.crc32(chunk_type + payload) & 0xFFFFFFFF
    return struct.pack(">I4s", len(payload), chunk_type) + payload + struct.pack(">I", crc)


def encode_png_rgba(width: int, height: int, rgba: bytes) -> bytes:
    """Encodes top-down RGBA bytes as a deterministic 8-bit RGBA PNG."""
    stride = width * 4
    scanlines = bytearray()
    for y in range(height):
        row = rgba[y * stride : (y + 1) * stride]
        # Sub filter (1) compresses smooth icon gradients compactly and deterministically.
        scanlines.append(1)
        for i in range(stride):
            left = row[i - 4] if i >= 4 else 0
            scanlines.append((row[i] - left) & 0xFF)
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    compressed = zlib.compress(bytes(scanlines), 9)
    return PNG_SIGNATURE + png_chunk(b"IHDR", ihdr) + png_chunk(b"IDAT", compressed) + png_chunk(b"IEND", b"")


def srgb_to_linear_table() -> list[float]:
    table = []
    for i in range(256):
        c = i / 255.0
        table.append(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4)
    return table


def linear_to_srgb_byte(v: float) -> int:
    if v <= 0.0:
        return 0
    if v >= 1.0:
        return 255
    s = v * 12.92 if v <= 0.0031308 else 1.055 * (v ** (1.0 / 2.4)) - 0.055
    return max(0, min(255, int(round(s * 255.0))))


def lanczos3(x: float) -> float:
    ax = abs(x)
    if ax < 1e-9:
        return 1.0
    if ax >= 3.0:
        return 0.0
    px = math.pi * x
    return (math.sin(px) / px) * (math.sin(px / 3.0) / (px / 3.0))


def lanczos_weights(src_n: int, dst_n: int) -> list[tuple[int, list[float]]]:
    scale = src_n / dst_n
    filter_scale = max(1.0, scale)
    support = 3.0 * filter_scale
    result: list[tuple[int, list[float]]] = []
    for i in range(dst_n):
        center = (i + 0.5) * scale - 0.5
        start = max(0, int(math.floor(center - support)))
        end = min(src_n - 1, int(math.ceil(center + support)))
        raw = [lanczos3((j - center) / filter_scale) for j in range(start, end + 1)]
        total = sum(raw) or 1.0
        result.append((start, [w / total for w in raw]))
    return result


def resample_rgba(src_w: int, src_h: int, rgba: bytes, dst_w: int, dst_h: int) -> bytes:
    """Separable premultiplied linear-light Lanczos-3 resampler."""
    if (src_w, src_h) == (dst_w, dst_h):
        return rgba
    to_lin = srgb_to_linear_table()
    # Unpack into premultiplied linear floats [r*a, g*a, b*a, a].
    src = [0.0] * (src_w * src_h * 4)
    for i in range(src_w * src_h):
        b0 = i * 4
        a = rgba[b0 + 3] / 255.0
        src[b0] = to_lin[rgba[b0]] * a
        src[b0 + 1] = to_lin[rgba[b0 + 1]] * a
        src[b0 + 2] = to_lin[rgba[b0 + 2]] * a
        src[b0 + 3] = a

    x_weights = lanczos_weights(src_w, dst_w)
    horiz = [0.0] * (dst_w * src_h * 4)
    for y in range(src_h):
        row_off = y * src_w * 4
        out_row = y * dst_w * 4
        for x, (start, weights) in enumerate(x_weights):
            r = g = b = a = 0.0
            for k, w in enumerate(weights):
                p = row_off + (start + k) * 4
                r += src[p] * w
                g += src[p + 1] * w
                b += src[p + 2] * w
                a += src[p + 3] * w
            d = out_row + x * 4
            horiz[d] = r
            horiz[d + 1] = g
            horiz[d + 2] = b
            horiz[d + 3] = a

    y_weights = lanczos_weights(src_h, dst_h)
    out = bytearray(dst_w * dst_h * 4)
    for y, (start, weights) in enumerate(y_weights):
        for x in range(dst_w):
            r = g = b = a = 0.0
            for k, w in enumerate(weights):
                p = ((start + k) * dst_w + x) * 4
                r += horiz[p] * w
                g += horiz[p + 1] * w
                b += horiz[p + 2] * w
                a += horiz[p + 3] * w
            d = (y * dst_w + x) * 4
            if a <= 1e-6:
                out[d : d + 4] = b"\x00\x00\x00\x00"
            else:
                ac = max(0.0, min(1.0, a))
                out[d] = linear_to_srgb_byte(r / ac)
                out[d + 1] = linear_to_srgb_byte(g / ac)
                out[d + 2] = linear_to_srgb_byte(b / ac)
                out[d + 3] = max(0, min(255, int(round(ac * 255.0))))
    return bytes(out)


def encode_ico_dib(width: int, height: int, rgba: bytes) -> bytes:
    """Encodes top-down RGBA into a 32-bit BGRA bottom-up Windows ICO DIB + AND mask."""
    and_stride = ((width + 31) // 32) * 4
    xor_size = width * height * 4
    and_size = and_stride * height
    header = struct.pack(
        "<IiiHHIIiiII",
        40,
        width,
        height * 2,
        1,
        32,
        0,
        xor_size + and_size,
        0,
        0,
        0,
        0,
    )
    xor_buf = bytearray(xor_size)
    and_buf = bytearray(and_size)
    for y in range(height):
        src_row = (height - 1 - y) * width * 4
        dst_row = y * width * 4
        mask_row = y * and_stride
        for x in range(width):
            s = src_row + x * 4
            d = dst_row + x * 4
            r, g, b, a = rgba[s], rgba[s + 1], rgba[s + 2], rgba[s + 3]
            xor_buf[d] = b
            xor_buf[d + 1] = g
            xor_buf[d + 2] = r
            xor_buf[d + 3] = a
            if a == 0:
                and_buf[mask_row + (x >> 3)] |= 0x80 >> (x & 7)
    return header + bytes(xor_buf) + bytes(and_buf)


def build_ico() -> bytes:
    master_w, master_h, master_rgba = read_png_rgba(MASTER_ICON)
    frames: list[tuple[int, bytes]] = []
    for size in ICO_SIZES:
        native = NATIVE_MIPMAPS.get(size)
        if native and native.is_file():
            w, h, rgba = read_png_rgba(native)
            if (w, h) != (size, size):
                rgba = resample_rgba(w, h, rgba, size, size)
        else:
            rgba = resample_rgba(master_w, master_h, master_rgba, size, size)
        payload = encode_png_rgba(size, size, rgba) if size >= 256 else encode_ico_dib(size, size, rgba)
        frames.append((size, payload))

    header = struct.pack("<HHH", 0, 1, len(frames))
    entries = bytearray()
    blobs = bytearray()
    offset = 6 + 16 * len(frames)
    for size, payload in frames:
        dim = 0 if size >= 256 else size
        entries += struct.pack("<BBBBHHII", dim, dim, 0, 0, 1, 32, len(payload), offset)
        blobs += payload
        offset += len(payload)
    return header + bytes(entries) + bytes(blobs)


def parse_ico_sizes(data: bytes) -> list[tuple[int, int, int, str]]:
    """Parses an .ico file and returns (width, height, bpp, kind) for each entry."""
    if len(data) < 6:
        raise ValueError("ICO too short")
    reserved, ico_type, count = struct.unpack_from("<HHH", data, 0)
    if reserved != 0 or ico_type != 1 or count == 0:
        raise ValueError(f"invalid ICO header: reserved={reserved}, type={ico_type}, count={count}")
    if len(data) < 6 + count * 16:
        raise ValueError("ICO directory truncated")
    parsed: list[tuple[int, int, int, str]] = []
    for i in range(count):
        bw, bh, _colors, rsv, planes, bpp, size, offset = struct.unpack_from("<BBBBHHII", data, 6 + i * 16)
        if rsv != 0 or offset + size > len(data) or size < 40:
            raise ValueError(f"invalid ICO entry #{i}")
        w = 256 if bw == 0 else bw
        h = 256 if bh == 0 else bh
        blob = data[offset : offset + size]
        if blob[:8] == PNG_SIGNATURE:
            pw, ph = struct.unpack_from(">II", blob, 16)
            if (pw, ph) != (w, h):
                raise ValueError(f"PNG entry #{i} size mismatch: dir=({w},{h}) png=({pw},{ph})")
            parsed.append((w, h, bpp, "png"))
        else:
            hdr_size, dw, dh, dplanes, dbpp, comp = struct.unpack_from("<IiiHHI", blob, 0)
            if hdr_size != 40 or dw != w or dh != h * 2 or dplanes != 1 or dbpp != 32 or comp != 0:
                raise ValueError(f"DIB entry #{i} header invalid: {(hdr_size, dw, dh, dplanes, dbpp, comp)}")
            parsed.append((w, h, planes * dbpp, "dib"))
    return parsed


def verify_pe_icon(exe_path: Path, expected_group_id: int = 1) -> list[tuple[int, int, str]]:
    """Parses the PE32+ .rsrc directory of exe_path and verifies RT_GROUP_ICON + RT_ICON."""
    data = exe_path.read_bytes()
    if len(data) < 0x100 or data[:2] != b"MZ":
        raise ValueError(f"{exe_path}: not a DOS/PE executable")
    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    if pe_off + 24 > len(data) or data[pe_off : pe_off + 4] != b"PE\x00\x00":
        raise ValueError(f"{exe_path}: invalid PE signature")
    _machine, num_sections, _ts, _sym, _nsym, opt_size, _chars = struct.unpack_from("<HHIIIHH", data, pe_off + 4)
    opt_off = pe_off + 24
    magic = struct.unpack_from("<H", data, opt_off)[0]
    if magic == 0x20B:
        dd_off = opt_off + 112
    elif magic == 0x10B:
        dd_off = opt_off + 96
    else:
        raise ValueError(f"{exe_path}: unsupported PE optional header magic 0x{magic:x}")
    rsrc_rva, rsrc_size = struct.unpack_from("<II", data, dd_off + 2 * 8)
    if rsrc_rva == 0 or rsrc_size == 0:
        raise ValueError(f"{exe_path}: PE has no resource directory (.rsrc)")

    sections: list[tuple[int, int, int, int]] = []
    sec_table = opt_off + opt_size
    for i in range(num_sections):
        off = sec_table + i * 40
        vsize, rva, raw_size, raw_ptr = struct.unpack_from("<IIII", data, off + 8)
        sections.append((rva, max(vsize, raw_size), raw_ptr, raw_size))

    def rva_to_offset(rva: int, length: int = 1) -> int:
        for sec_rva, sec_span, raw_ptr, raw_size in sections:
            if sec_rva <= rva < sec_rva + sec_span:
                delta = rva - sec_rva
                if delta + length > raw_size or raw_ptr + delta + length > len(data):
                    raise ValueError(f"{exe_path}: RVA 0x{rva:x}+{length} outside raw section data")
                return raw_ptr + delta
        raise ValueError(f"{exe_path}: unmapped RVA 0x{rva:x}")

    rsrc_file_base = rva_to_offset(rsrc_rva, 16)

    def walk_dir(dir_rel: int) -> dict[int | str, int]:
        base = rsrc_file_base + dir_rel
        _chars, _ts, _maj, _min, n_named, n_id = struct.unpack_from("<IIHHHH", data, base)
        entries: dict[int | str, int] = {}
        pos = base + 16
        for _ in range(n_named + n_id):
            name_or_id, offset_to_data = struct.unpack_from("<II", data, pos)
            pos += 8
            if name_or_id & 0x80000000:
                n_off = rsrc_file_base + (name_or_id & 0x7FFFFFFF)
                n_chars = struct.unpack_from("<H", data, n_off)[0]
                key: int | str = data[n_off + 2 : n_off + 2 + n_chars * 2].decode("utf-16le")
            else:
                key = name_or_id
            entries[key] = offset_to_data
        return entries

    def read_leaf(entry_val: int) -> bytes:
        # Traverse language subdirectory down to IMAGE_RESOURCE_DATA_ENTRY.
        while entry_val & 0x80000000:
            sub = walk_dir(entry_val & 0x7FFFFFFF)
            if not sub:
                raise ValueError(f"{exe_path}: empty resource subdirectory")
            entry_val = next(iter(sub.values()))
        data_rva, size = struct.unpack_from("<II", data, rsrc_file_base + entry_val)
        f_off = rva_to_offset(data_rva, size)
        return data[f_off : f_off + size]

    root_types = walk_dir(0)
    if 14 not in root_types or 3 not in root_types:
        raise ValueError(f"{exe_path}: missing RT_GROUP_ICON (14) or RT_ICON (3), found {sorted(map(str, root_types))}")
    groups = walk_dir(root_types[14] & 0x7FFFFFFF)
    if expected_group_id not in groups:
        raise ValueError(f"{exe_path}: RT_GROUP_ICON lacks ID {expected_group_id} (found {sorted(map(str, groups))})")
    icons = walk_dir(root_types[3] & 0x7FFFFFFF)

    grp_blob = read_leaf(groups[expected_group_id])
    rsv, gtype, count = struct.unpack_from("<HHH", grp_blob, 0)
    if rsv != 0 or gtype != 1 or count == 0 or len(grp_blob) < 6 + count * 14:
        raise ValueError(f"{exe_path}: invalid GRPICONDIR header")
    verified: list[tuple[int, int, str]] = []
    for i in range(count):
        bw, bh, _colors, grsv, _planes, _bpp, bytes_in_res, icon_id = struct.unpack_from("<BBBBHHIH", grp_blob, 6 + i * 14)
        if grsv != 0 or icon_id not in icons:
            raise ValueError(f"{exe_path}: GRPICONDIRENTRY #{i} references missing RT_ICON {icon_id}")
        w = 256 if bw == 0 else bw
        h = 256 if bh == 0 else bh
        icon_blob = read_leaf(icons[icon_id])
        if len(icon_blob) != bytes_in_res:
            raise ValueError(f"{exe_path}: RT_ICON {icon_id} length {len(icon_blob)} != {bytes_in_res}")
        if icon_blob[:8] == PNG_SIGNATURE:
            pw, ph = struct.unpack_from(">II", icon_blob, 16)
            if (pw, ph) != (w, h):
                raise ValueError(f"{exe_path}: RT_ICON {icon_id} PNG size {(pw, ph)} != {(w, h)}")
            verified.append((w, h, "png"))
        else:
            hdr_size, dw, dh, dplanes, dbpp, comp = struct.unpack_from("<IiiHHI", icon_blob, 0)
            if hdr_size != 40 or dw != w or dh != h * 2 or dplanes != 1 or dbpp != 32 or comp != 0:
                raise ValueError(f"{exe_path}: RT_ICON {icon_id} DIB invalid")
            verified.append((w, h, "dib"))
    return verified


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Generate or check CubicBattle4.ico")
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT, help="output .ico path")
    parser.add_argument("--check", action="store_true", help="verify existing .ico without rewriting")
    parser.add_argument("--check-exe", type=Path, help="verify PE icon resources inside a built .exe")
    args = parser.parse_args(argv)

    if args.check_exe:
        if not args.check_exe.is_file():
            print(f"missing executable: {args.check_exe}", file=sys.stderr)
            return 1
        verified = verify_pe_icon(args.check_exe)
        sizes = tuple(w for w, h, _kind in verified if w == h)
        if sizes != ICO_SIZES:
            print(f"{args.check_exe}: expected PE icon sizes {ICO_SIZES}, got {verified}", file=sys.stderr)
            return 1
        print(f"{args.check_exe.name}: PE icon resource ID 1 ok ({', '.join(f'{w}x{h}:{k}' for w, h, k in verified)})")
        return 0

    if args.check:
        if not args.out.is_file():
            print(f"missing icon: {args.out}", file=sys.stderr)
            return 1
        entries = parse_ico_sizes(args.out.read_bytes())
        sizes = tuple(w for w, h, bpp, _kind in entries if w == h and bpp == 32)
        if sizes != ICO_SIZES:
            print(f"{args.out}: expected sizes {ICO_SIZES}, got {entries}", file=sys.stderr)
            return 1
        print(f"{args.out.relative_to(ROOT)}: ok ({len(entries)} frames: {', '.join(f'{s}x{s}' for s in sizes)})")
        return 0

    args.out.parent.mkdir(parents=True, exist_ok=True)
    ico_bytes = build_ico()
    entries = parse_ico_sizes(ico_bytes)
    args.out.write_bytes(ico_bytes)
    summary = ", ".join(f"{w}x{h} ({kind})" for w, h, _bpp, kind in entries)
    print(f"wrote {args.out} ({len(ico_bytes)} bytes): {summary}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
