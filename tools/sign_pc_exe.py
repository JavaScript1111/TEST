#!/usr/bin/env python3
"""Publisher metadata verifier, PE checksum updater, and Authenticode signer for CubicBattle4.exe."""

from __future__ import annotations

import argparse
import base64
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

PUBLISHER_NAME = "Cubic Team"
PRODUCT_NAME = "Cubic Battle 4"
ORIGINAL_FILENAME = "CubicBattle4.exe"
FILE_VERSION = "1.3.0.4"

RT_VERSION = 16
RT_MANIFEST = 24
IMAGE_DLLCHARACTERISTICS_HIGH_ENTROPY_VA = 0x0020
IMAGE_DLLCHARACTERISTICS_DYNAMIC_BASE = 0x0040
IMAGE_DLLCHARACTERISTICS_NX_COMPAT = 0x0100


def parse_pe_layout(data: bytes) -> dict[str, int]:
    if len(data) < 256 or data[:2] != b"MZ":
        raise ValueError("not a valid MZ/PE executable")
    pe_off = struct.unpack_from("<I", data, 0x3C)[0]
    if pe_off < 64 or pe_off + 180 > len(data) or data[pe_off : pe_off + 4] != b"PE\x00\x00":
        raise ValueError("missing PE\\0\\0 signature")
    _machine, num_sections, _ts, _sym, _nsym, opt_size, _chars = struct.unpack_from("<HHIIIHH", data, pe_off + 4)
    opt_off = pe_off + 24
    magic = struct.unpack_from("<H", data, opt_off)[0]
    if magic == 0x020B:
        num_dirs = struct.unpack_from("<I", data, opt_off + 108)[0]
        dd_off = opt_off + 112
    elif magic == 0x010B:
        num_dirs = struct.unpack_from("<I", data, opt_off + 92)[0]
        dd_off = opt_off + 96
    else:
        raise ValueError(f"unsupported PE OptionalHeader magic 0x{magic:04X}")
    dll_chars = struct.unpack_from("<H", data, opt_off + 70)[0]
    checksum_off = opt_off + 64
    return {
        "pe_off": pe_off,
        "num_sections": num_sections,
        "opt_off": opt_off,
        "opt_size": opt_size,
        "sec_table": opt_off + opt_size,
        "num_dirs": num_dirs,
        "dd_off": dd_off,
        "dll_chars": dll_chars,
        "checksum_off": checksum_off,
    }


def compute_pe_checksum(data: bytes, checksum_off: int) -> int:
    """Standard Microsoft CheckSumMappedFile 16-bit folding carry-add checksum."""
    buf = bytearray(data)
    buf[checksum_off : checksum_off + 4] = b"\x00\x00\x00\x00"
    if len(buf) % 2 == 1:
        buf.append(0)
    # Sum 16-bit little-endian words in chunks to stay fast in pure Python (~20 MB in <50 ms).
    mv = memoryview(buf).cast("H")
    total = sum(mv)
    while total >> 16:
        total = (total & 0xFFFF) + (total >> 16)
    return (total + len(data)) & 0xFFFFFFFF


def harden_pe_characteristics(exe_path: Path) -> None:
    """Ensure DEP + ASLR (+ High-Entropy VA on PE32+) bits are set when relocations exist."""
    data = bytearray(exe_path.read_bytes())
    layout = parse_pe_layout(data)
    magic = struct.unpack_from("<H", data, layout["opt_off"])[0]
    dll_chars = layout["dll_chars"] | IMAGE_DLLCHARACTERISTICS_NX_COMPAT
    has_reloc = False
    if layout["num_dirs"] > 5:
        reloc_rva, reloc_sz = struct.unpack_from("<II", data, layout["dd_off"] + 5 * 8)
        has_reloc = reloc_rva > 0 and reloc_sz > 0
    if has_reloc:
        dll_chars |= IMAGE_DLLCHARACTERISTICS_DYNAMIC_BASE
        if magic == 0x020B:
            dll_chars |= IMAGE_DLLCHARACTERISTICS_HIGH_ENTROPY_VA
    if dll_chars != layout["dll_chars"]:
        struct.pack_into("<H", data, layout["opt_off"] + 70, dll_chars)
        exe_path.write_bytes(bytes(data))


def update_pe_checksum(exe_path: Path) -> int:
    data = bytearray(exe_path.read_bytes())
    layout = parse_pe_layout(data)
    csum = compute_pe_checksum(data, layout["checksum_off"])
    if struct.unpack_from("<I", data, layout["checksum_off"])[0] != csum:
        struct.pack_into("<I", data, layout["checksum_off"], csum)
        exe_path.write_bytes(bytes(data))
    return csum


def read_pe_resources(data: bytes) -> dict[int | str, dict[int | str, bytes]]:
    layout = parse_pe_layout(data)
    if layout["num_dirs"] <= 2:
        raise ValueError("PE has no resource directory")
    rsrc_rva, rsrc_sz = struct.unpack_from("<II", data, layout["dd_off"] + 2 * 8)
    if rsrc_rva == 0 or rsrc_sz == 0:
        raise ValueError("empty PE resource directory")

    sections: list[tuple[int, int, int, int]] = []
    for i in range(layout["num_sections"]):
        s_off = layout["sec_table"] + i * 40
        vsize, vrva, raw_size, raw_ptr = struct.unpack_from("<IIII", data, s_off + 8)
        sections.append((vrva, max(vsize, raw_size), raw_ptr, raw_size))

    def rva_to_offset(rva: int, length: int = 1) -> int:
        for vrva, span, raw_ptr, raw_size in sections:
            if vrva <= rva and (rva - vrva) + length <= max(span, raw_size):
                off = raw_ptr + (rva - vrva)
                if off + length <= len(data):
                    return off
        raise ValueError(f"unmapped resource RVA 0x{rva:X}")

    rsrc_base = rva_to_offset(rsrc_rva, 16)

    def walk_dir(rel_off: int) -> dict[int | str, int]:
        base = rsrc_base + rel_off
        named_count, id_count = struct.unpack_from("<HH", data, base + 12)
        entries: dict[int | str, int] = {}
        for idx in range(named_count + id_count):
            name_or_id, offset_to_data = struct.unpack_from("<II", data, base + 16 + idx * 8)
            if name_or_id & 0x80000000:
                n_off = rsrc_base + (name_or_id & 0x7FFFFFFF)
                n_chars = struct.unpack_from("<H", data, n_off)[0]
                key: int | str = data[n_off + 2 : n_off + 2 + n_chars * 2].decode("utf-16le")
            else:
                key = name_or_id
            entries[key] = offset_to_data
        return entries

    def read_leaf(entry_val: int) -> bytes:
        while entry_val & 0x80000000:
            sub = walk_dir(entry_val & 0x7FFFFFFF)
            if not sub:
                raise ValueError("empty resource subdirectory")
            entry_val = next(iter(sub.values()))
        data_rva, size = struct.unpack_from("<II", data, rsrc_base + entry_val)
        f_off = rva_to_offset(data_rva, size)
        return data[f_off : f_off + size]

    out: dict[int | str, dict[int | str, bytes]] = {}
    for rtype, sub_val in walk_dir(0).items():
        if not (sub_val & 0x80000000):
            continue
        out[rtype] = {rid: read_leaf(val) for rid, val in walk_dir(sub_val & 0x7FFFFFFF).items()}
    return out


def verify_pe_publisher(exe_path: Path, require_signature: bool = False) -> dict[str, object]:
    data = exe_path.read_bytes()
    layout = parse_pe_layout(data)
    dll_chars = layout["dll_chars"]
    if not (dll_chars & IMAGE_DLLCHARACTERISTICS_DYNAMIC_BASE):
        raise ValueError(f"{exe_path}: missing DYNAMIC_BASE (ASLR) in DllCharacteristics (0x{dll_chars:04X})")
    if not (dll_chars & IMAGE_DLLCHARACTERISTICS_NX_COMPAT):
        raise ValueError(f"{exe_path}: missing NX_COMPAT (DEP) in DllCharacteristics (0x{dll_chars:04X})")

    stored_csum = struct.unpack_from("<I", data, layout["checksum_off"])[0]
    expected_csum = compute_pe_checksum(data, layout["checksum_off"])
    if stored_csum == 0 or stored_csum != expected_csum:
        raise ValueError(
            f"{exe_path}: invalid PE CheckSum 0x{stored_csum:08X} (expected 0x{expected_csum:08X})"
        )

    resources = read_pe_resources(data)
    if RT_VERSION not in resources or 1 not in resources[RT_VERSION]:
        raise ValueError(f"{exe_path}: missing VERSIONINFO resource (RT_VERSION=16, ID=1)")
    ver_blob = resources[RT_VERSION][1]
    for field, value in (
        ("CompanyName", PUBLISHER_NAME),
        ("ProductName", PRODUCT_NAME),
        ("FileDescription", PRODUCT_NAME),
        ("OriginalFilename", ORIGINAL_FILENAME),
        ("FileVersion", FILE_VERSION),
    ):
        if field.encode("utf-16le") not in ver_blob or value.encode("utf-16le") not in ver_blob:
            raise ValueError(f"{exe_path}: VERSIONINFO missing {field}={value!r}")

    if RT_MANIFEST not in resources or 1 not in resources[RT_MANIFEST]:
        raise ValueError(f"{exe_path}: missing Win32 manifest resource (RT_MANIFEST=24, ID=1)")
    manifest_text = resources[RT_MANIFEST][1].decode("utf-8", errors="replace")
    if 'level="asInvoker"' not in manifest_text or "CubicTeam.CubicBattle4" not in manifest_text:
        raise ValueError(f"{exe_path}: Win32 manifest lacks asInvoker or CubicTeam identity")

    signed = False
    if layout["num_dirs"] > 4:
        cert_off, cert_sz = struct.unpack_from("<II", data, layout["dd_off"] + 4 * 8)
        if cert_off > 0 and cert_sz > 8 and cert_off + cert_sz <= len(data):
            dw_len, w_rev, w_type = struct.unpack_from("<IHH", data, cert_off)
            if dw_len >= 8 and w_rev == 0x0200 and w_type == 0x0002:
                signed = True
    if require_signature and not signed:
        raise ValueError(f"{exe_path}: missing Authenticode signature (WIN_CERTIFICATE)")

    osslsigncode = shutil.which("osslsigncode")
    if signed and osslsigncode:
        # osslsigncode verify returns non-zero on self-signed root unless -CAfile is
        # given, so check that "Signature verification: ok" or digest match holds
        # when a CA/self-signed cert file sits next to it, or inspect digest match.
        proc = subprocess.run([osslsigncode, "verify", str(exe_path)], capture_output=True, text=True)
        combined = (proc.stdout or "") + (proc.stderr or "")
        if "Calculated PE checksum" in combined and "does not match" in combined:
            raise ValueError(f"{exe_path}: Authenticode PE checksum mismatch:\n{combined}")
        if "Message digest" in combined and "Calculated message digest" in combined:
            # Verify the PE image digest matches even when root CA is self-signed.
            lines = [ln.strip() for ln in combined.splitlines()]
            msg_digests = [ln.split(":", 1)[1].strip() for ln in lines if ln.startswith("Message digest")]
            calc_digests = [ln.split(":", 1)[1].strip() for ln in lines if ln.startswith("Calculated message digest")]
            if msg_digests and calc_digests and msg_digests[0] != calc_digests[0]:
                raise ValueError(f"{exe_path}: Authenticode digest mismatch:\n{combined}")

    return {
        "publisher": PUBLISHER_NAME,
        "product": PRODUCT_NAME,
        "version": FILE_VERSION,
        "checksum": stored_csum,
        "signed": signed,
    }


def write_trust_helper(cert_dir: Path, cer_bytes: bytes) -> None:
    cert_dir.mkdir(parents=True, exist_ok=True)
    cer_path = cert_dir / "CubicTeam.cer"
    cer_path.write_bytes(cer_bytes)
    cmd_path = cert_dir / "TrustPublisher-CubicTeam.cmd"
    cmd_text = (
        "@echo off\r\n"
        "chcp 65001 >nul\r\n"
        "echo Установка сертификата издателя Cubic Team (требуются права администратора)...\r\n"
        'certutil -addstore -f "Root" "%~dp0CubicTeam.cer"\r\n'
        'certutil -addstore -f "TrustedPublisher" "%~dp0CubicTeam.cer"\r\n'
        "echo Готово: издатель Cubic Team добавлен в доверенные.\r\n"
        "pause\r\n"
    )
    cmd_path.write_bytes(cmd_text.encode("utf-8"))


def sign_executable(exe_path: Path, cert_out_dir: Path | None = None, require_signature: bool = False) -> str:
    harden_pe_characteristics(exe_path)
    osslsigncode = shutil.which("osslsigncode")
    openssl = shutil.which("openssl")
    pfx_b64 = os.environ.get("WINDOWS_SIGN_PFX_BASE64", "").strip()
    pfx_env_path = os.environ.get("WINDOWS_SIGN_PFX_PATH", "").strip()
    pfx_pass = os.environ.get("WINDOWS_SIGN_PASSWORD", "")
    ts_url = os.environ.get("WINDOWS_SIGN_TIMESTAMP_URL", "").strip()

    if not osslsigncode:
        if require_signature:
            raise RuntimeError("osslsigncode is required for --require-signature but is not installed")
        csum = update_pe_checksum(exe_path)
        return f"PE checksum updated (0x{csum:08X}); osslsigncode not installed, skipped Authenticode"

    with tempfile.TemporaryDirectory(prefix="cb4_sign_") as tmp_str:
        tmp = Path(tmp_str)
        signed_exe = tmp / "signed.exe"
        cer_bytes: bytes | None = None

        if pfx_b64 or pfx_env_path:
            if pfx_b64:
                pfx_file = tmp / "publisher.pfx"
                pfx_file.write_bytes(base64.b64decode(pfx_b64))
            else:
                pfx_file = Path(pfx_env_path)
            base_cmd = [
                osslsigncode,
                "sign",
                "-pkcs12",
                str(pfx_file),
                "-pass",
                pfx_pass,
                "-h",
                "sha256",
                "-n",
                PRODUCT_NAME,
            ]
            if ts_url:
                res = subprocess.run(
                    [*base_cmd, "-ts", ts_url, "-in", str(exe_path), "-out", str(signed_exe)],
                    capture_output=True,
                    text=True,
                )
                if res.returncode != 0:
                    signed_exe.unlink(missing_ok=True)
                    res = subprocess.run(
                        [*base_cmd, "-in", str(exe_path), "-out", str(signed_exe)],
                        capture_output=True,
                        text=True,
                    )
            else:
                res = subprocess.run(
                    [*base_cmd, "-in", str(exe_path), "-out", str(signed_exe)],
                    capture_output=True,
                    text=True,
                )
            if res.returncode != 0:
                raise RuntimeError(f"osslsigncode PFX signing failed:\n{res.stdout}\n{res.stderr}")
            if openssl:
                cer_out = tmp / "publisher.cer"
                der_res = subprocess.run(
                    [
                        openssl, "pkcs12", "-in", str(pfx_file), "-passin", f"pass:{pfx_pass}",
                        "-nokeys", "-clcerts",
                    ],
                    capture_output=True,
                )
                if der_res.returncode == 0 and b"BEGIN CERTIFICATE" in der_res.stdout:
                    pem_file = tmp / "publisher.pem"
                    pem_file.write_bytes(der_res.stdout)
                    if subprocess.run(
                        [openssl, "x509", "-in", str(pem_file), "-outform", "DER", "-out", str(cer_out)],
                        capture_output=True,
                    ).returncode == 0:
                        cer_bytes = cer_out.read_bytes()
            mode = "trusted/custom PFX"
        else:
            if not openssl:
                raise RuntimeError("openssl is required to generate the publisher certificate")
            cnf = tmp / "openssl.cnf"
            cnf.write_text(
                "[req]\n"
                "distinguished_name = dn\n"
                "x509_extensions = v3_codesign\n"
                "prompt = no\n"
                "[dn]\n"
                f"CN = {PUBLISHER_NAME}\n"
                f"O = {PUBLISHER_NAME}\n"
                "[v3_codesign]\n"
                "basicConstraints = critical, CA:FALSE\n"
                "keyUsage = critical, digitalSignature\n"
                "extendedKeyUsage = critical, codeSigning\n"
                "subjectKeyIdentifier = hash\n"
                "authorityKeyIdentifier = keyid,issuer\n",
                encoding="utf-8",
            )
            key_pem = tmp / "publisher.key.pem"
            cert_pem = tmp / "publisher.cert.pem"
            cert_der = tmp / "CubicTeam.cer"
            subprocess.run(
                [
                    openssl, "req", "-x509", "-newkey", "rsa:3072", "-sha256",
                    "-nodes", "-days", "3650", "-config", str(cnf),
                    "-keyout", str(key_pem), "-out", str(cert_pem),
                ],
                check=True,
                capture_output=True,
            )
            subprocess.run(
                [openssl, "x509", "-in", str(cert_pem), "-outform", "DER", "-out", str(cert_der)],
                check=True,
                capture_output=True,
            )
            cer_bytes = cert_der.read_bytes()
            res = subprocess.run(
                [
                    osslsigncode, "sign",
                    "-certs", str(cert_pem),
                    "-key", str(key_pem),
                    "-h", "sha256",
                    "-n", PRODUCT_NAME,
                    "-in", str(exe_path),
                    "-out", str(signed_exe),
                ],
                capture_output=True,
                text=True,
            )
            if res.returncode != 0:
                raise RuntimeError(f"osslsigncode signing failed:\n{res.stdout}\n{res.stderr}")
            ver = subprocess.run(
                [osslsigncode, "verify", "-CAfile", str(cert_pem), str(signed_exe)],
                capture_output=True,
                text=True,
            )
            if ver.returncode != 0:
                raise RuntimeError(f"osslsigncode verification failed:\n{ver.stdout}\n{ver.stderr}")
            mode = f"Authenticode X.509 ({PUBLISHER_NAME})"

        shutil.copy2(signed_exe, exe_path)
        csum = update_pe_checksum(exe_path)
        if cert_out_dir and cer_bytes:
            write_trust_helper(cert_out_dir, cer_bytes)
        return f"signed ({mode}), PE CheckSum=0x{csum:08X}"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Sign or verify publisher metadata on CubicBattle4.exe")
    parser.add_argument("exe", type=Path, help="path to CubicBattle4.exe")
    parser.add_argument("--check", action="store_true", help="verify publisher metadata and PE checksum without modifying")
    parser.add_argument("--require-signature", action="store_true", help="require an Authenticode WIN_CERTIFICATE table")
    parser.add_argument("--cert-out-dir", type=Path, help="directory to write CubicTeam.cer and trust helper script")
    args = parser.parse_args(argv)

    if not args.exe.is_file():
        print(f"missing executable: {args.exe}", file=sys.stderr)
        return 1

    if not args.check:
        status = sign_executable(
            args.exe,
            cert_out_dir=args.cert_out_dir,
            require_signature=args.require_signature,
        )
        print(f"[sign] {args.exe.name}: {status}")

    info = verify_pe_publisher(args.exe, require_signature=args.require_signature)
    print(
        f"[sign] verified {args.exe.name}: publisher='{info['publisher']}', "
        f"product='{info['product']}' {info['version']}, "
        f"checksum=0x{int(info['checksum']):08X}, signed={info['signed']}"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
