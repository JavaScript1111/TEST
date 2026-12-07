#!/usr/bin/env python3
"""Publisher metadata verifier, PE checksum updater, and Authenticode signer for CubicBattle4.exe."""

from __future__ import annotations

import argparse
import base64
import datetime
import hashlib
import os
import struct
import sys
from pathlib import Path

PUBLISHER_NAME = "Cubic Team"
ROOT_CA_NAME = "Cubic Team Root CA"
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
    size_of_headers = struct.unpack_from("<I", data, opt_off + 60)[0]
    checksum_off = opt_off + 64
    dll_chars = struct.unpack_from("<H", data, opt_off + 70)[0]
    return {
        "pe_off": pe_off,
        "num_sections": num_sections,
        "opt_off": opt_off,
        "opt_size": opt_size,
        "sec_table": opt_off + opt_size,
        "size_of_headers": size_of_headers,
        "num_dirs": num_dirs,
        "dd_off": dd_off,
        "sec_dd_off": dd_off + 4 * 8,
        "dll_chars": dll_chars,
        "checksum_off": checksum_off,
    }


def compute_pe_checksum(data: bytes, checksum_off: int) -> int:
    """Standard Windows ImageHlp / PE OptionalHeader.CheckSum algorithm."""
    limit = len(data)
    acc = 0
    mv = memoryview(data)
    chunk_words = 65536
    chunk_bytes = chunk_words * 2
    pos = 0
    while pos < limit:
        end = min(pos + chunk_bytes, limit)
        block = mv[pos:end]
        if checksum_off >= pos and checksum_off < end:
            block_ba = bytearray(block)
            rel = checksum_off - pos
            for k in range(4):
                if 0 <= rel + k < len(block_ba):
                    block_ba[rel + k] = 0
            if len(block_ba) % 2 == 1:
                block_ba.append(0)
            words = struct.unpack(f"<{len(block_ba) // 2}H", block_ba)
        else:
            if len(block) % 2 == 1:
                block_ba = bytearray(block)
                block_ba.append(0)
                words = struct.unpack(f"<{len(block_ba) // 2}H", block_ba)
            else:
                words = struct.unpack(f"<{len(block) // 2}H", block)
        acc += sum(words)
        acc = (acc & 0xFFFFFFFF) + (acc >> 32)
        pos = end
    acc = (acc & 0xFFFF) + (acc >> 16)
    acc = (acc & 0xFFFF) + (acc >> 16)
    return (acc + limit) & 0xFFFFFFFF


def compute_authentihash_sha256(data: bytes, layout: dict[str, int]) -> bytes:
    """Microsoft PE Authenticode SHA-256 image digest (including embedded overlay)."""
    checksum_off = layout["checksum_off"]
    sec_dd_off = layout["sec_dd_off"]
    size_of_headers = layout["size_of_headers"]
    cert_off, _cert_sz = struct.unpack_from("<II", data, sec_dd_off) if layout["num_dirs"] > 4 else (0, 0)

    digest = hashlib.sha256()
    digest.update(data[:checksum_off])
    digest.update(data[checksum_off + 4 : sec_dd_off])
    digest.update(data[sec_dd_off + 8 : size_of_headers])

    sections: list[tuple[int, int]] = []
    sum_of_bytes_hashed = size_of_headers
    sec_table = layout["sec_table"]
    for i in range(layout["num_sections"]):
        raw_sz, raw_ptr = struct.unpack_from("<II", data, sec_table + i * 40 + 16)
        if raw_sz > 0:
            sections.append((raw_ptr, raw_sz))
    sections.sort(key=lambda item: item[0])
    for raw_ptr, raw_sz in sections:
        digest.update(data[raw_ptr : raw_ptr + raw_sz])
        sum_of_bytes_hashed = max(sum_of_bytes_hashed, raw_ptr + raw_sz)

    extra_end = cert_off if cert_off > 0 else len(data)
    if extra_end > sum_of_bytes_hashed:
        digest.update(data[sum_of_bytes_hashed:extra_end])
    return digest.digest()


def strip_existing_signature(data: bytes) -> bytearray:
    """Remove an existing Authenticode WIN_CERTIFICATE table so signing is idempotent."""
    layout = parse_pe_layout(data)
    if layout["num_dirs"] <= 4:
        return bytearray(data)
    cert_off, cert_sz = struct.unpack_from("<II", data, layout["sec_dd_off"])
    if cert_off == 0 or cert_sz == 0 or cert_off > len(data):
        return bytearray(data)
    out = bytearray(data[:cert_off])
    struct.pack_into("<II", out, layout["sec_dd_off"], 0, 0)
    struct.pack_into("<I", out, layout["checksum_off"], 0)
    return out


def harden_pe_characteristics(exe_path: Path) -> None:
    """Ensure ASLR + High-Entropy 64-bit VA + DEP/NX flags are set in OptionalHeader."""
    raw = bytearray(exe_path.read_bytes())
    layout = parse_pe_layout(raw)
    want = (
        IMAGE_DLLCHARACTERISTICS_HIGH_ENTROPY_VA
        | IMAGE_DLLCHARACTERISTICS_DYNAMIC_BASE
        | IMAGE_DLLCHARACTERISTICS_NX_COMPAT
    )
    new_dll_chars = layout["dll_chars"] | want
    struct.pack_into("<H", raw, layout["opt_off"] + 70, new_dll_chars)
    csum = compute_pe_checksum(raw, layout["checksum_off"])
    struct.pack_into("<I", raw, layout["checksum_off"], csum)
    exe_path.write_bytes(bytes(raw))


def update_pe_checksum(exe_path: Path) -> int:
    raw = bytearray(exe_path.read_bytes())
    layout = parse_pe_layout(raw)
    csum = compute_pe_checksum(raw, layout["checksum_off"])
    struct.pack_into("<I", raw, layout["checksum_off"], csum)
    exe_path.write_bytes(bytes(raw))
    return csum


def rva_to_offset(data: bytes, layout: dict[str, int], rva: int) -> int:
    sec_off = layout["sec_table"]
    for i in range(layout["num_sections"]):
        vsize, va, rsize, ptr = struct.unpack_from("<IIII", data, sec_off + i * 40 + 8)
        span = max(vsize, rsize)
        if va <= rva < va + span:
            return ptr + (rva - va)
    raise ValueError(f"unmapped RVA 0x{rva:X}")


def extract_pe_resources(data: bytes, layout: dict[str, int]) -> dict[int, dict[int, bytes]]:
    """Return {resource_type: {resource_id: raw_bytes}} from .rsrc."""
    if layout["num_dirs"] <= 2:
        return {}
    rsrc_rva, rsrc_sz = struct.unpack_from("<II", data, layout["dd_off"] + 2 * 8)
    if rsrc_rva == 0 or rsrc_sz == 0:
        return {}
    rsrc_base = rva_to_offset(data, layout, rsrc_rva)

    def read_dir(off: int) -> list[tuple[int | str, int]]:
        _ch, _ts, _maj, _min, n_named, n_id = struct.unpack_from("<IIHHHH", data, off)
        out: list[tuple[int | str, int]] = []
        cur = off + 16
        for _ in range(n_named + n_id):
            name_or_id, sub = struct.unpack_from("<II", data, cur)
            cur += 8
            if name_or_id & 0x80000000:
                noff = rsrc_base + (name_or_id & 0x7FFFFFFF)
                nlen = struct.unpack_from("<H", data, noff)[0]
                key: int | str = data[noff + 2 : noff + 2 + nlen * 2].decode("utf-16le", errors="replace")
            else:
                key = name_or_id
            out.append((key, sub))
        return out

    tree: dict[int, dict[int, bytes]] = {}
    for type_key, type_sub in read_dir(rsrc_base):
        if not isinstance(type_key, int) or not (type_sub & 0x80000000):
            continue
        id_map: dict[int, bytes] = {}
        for id_key, id_sub in read_dir(rsrc_base + (type_sub & 0x7FFFFFFF)):
            if not isinstance(id_key, int) or not (id_sub & 0x80000000):
                continue
            lang_entries = read_dir(rsrc_base + (id_sub & 0x7FFFFFFF))
            if not lang_entries:
                continue
            _, data_sub = lang_entries[0]
            if data_sub & 0x80000000:
                continue
            data_rva, data_sz, _cp, _res = struct.unpack_from("<IIII", data, rsrc_base + data_sub)
            blob_off = rva_to_offset(data, layout, data_rva)
            id_map[id_key] = data[blob_off : blob_off + data_sz]
        tree[type_key] = id_map
    return tree


def verify_pe_publisher(exe_path: Path, require_signature: bool = False) -> dict[str, object]:
    data = exe_path.read_bytes()
    layout = parse_pe_layout(data)
    stored_csum = struct.unpack_from("<I", data, layout["checksum_off"])[0]
    expected_csum = compute_pe_checksum(data, layout["checksum_off"])
    if stored_csum != expected_csum:
        raise ValueError(
            f"{exe_path}: PE CheckSum mismatch (stored=0x{stored_csum:08X}, expected=0x{expected_csum:08X})"
        )

    for flag, label in (
        (IMAGE_DLLCHARACTERISTICS_DYNAMIC_BASE, "DYNAMIC_BASE"),
        (IMAGE_DLLCHARACTERISTICS_NX_COMPAT, "NX_COMPAT"),
        (IMAGE_DLLCHARACTERISTICS_HIGH_ENTROPY_VA, "HIGH_ENTROPY_VA"),
    ):
        if not (layout["dll_chars"] & flag):
            raise ValueError(f"{exe_path}: missing PE DllCharacteristics flag {label}")

    resources = extract_pe_resources(data, layout)
    if RT_VERSION not in resources or 1 not in resources[RT_VERSION]:
        raise ValueError(f"{exe_path}: missing VERSIONINFO resource (RT_VERSION=16, ID=1)")
    ver_blob = resources[RT_VERSION][1]
    for field, value in (
        ("CompanyName", PUBLISHER_NAME),
        ("ProductName", PRODUCT_NAME),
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
        cert_off, cert_sz = struct.unpack_from("<II", data, layout["sec_dd_off"])
        if cert_off > 0 and cert_sz > 8 and cert_off + cert_sz <= len(data):
            dw_len, w_rev, w_type = struct.unpack_from("<IHH", data, cert_off)
            if dw_len >= 8 and w_rev == 0x0200 and w_type == 0x0002:
                signed = True
    if require_signature and not signed:
        raise ValueError(f"{exe_path}: missing Authenticode signature (WIN_CERTIFICATE)")

    if signed:
        try:
            import lief  # type: ignore[import-not-found]
        except ImportError:
            lief = None
        if lief is not None:
            pe = lief.PE.parse(str(exe_path))
            if pe is None or len(pe.signatures) == 0:
                raise ValueError(f"{exe_path}: LIEF failed to parse Authenticode PKCS#7 signature")
            ver_flags = pe.verify_signature()
            if ver_flags != lief.PE.Signature.VERIFICATION_FLAGS.OK:
                raise ValueError(f"{exe_path}: Authenticode signature verification failed: {ver_flags}")

    return {
        "publisher": PUBLISHER_NAME,
        "product": PRODUCT_NAME,
        "version": FILE_VERSION,
        "checksum": stored_csum,
        "signed": signed,
    }


def write_trust_helper(cert_dir: Path, leaf_cer: bytes, root_cer: bytes | None) -> None:
    cert_dir.mkdir(parents=True, exist_ok=True)
    cer_path = cert_dir / "CubicTeam.cer"
    cer_path.write_bytes(leaf_cer)
    root_line = ""
    if root_cer:
        root_path = cert_dir / "CubicTeamRootCA.cer"
        root_path.write_bytes(root_cer)
        root_line = 'certutil -addstore -f "Root" "%~dp0CubicTeamRootCA.cer"\r\n'
    else:
        root_line = 'certutil -addstore -f "Root" "%~dp0CubicTeam.cer"\r\n'
    cmd_path = cert_dir / "TrustPublisher-CubicTeam.cmd"
    cmd_text = (
        "@echo off\r\n"
        "chcp 65001 >nul\r\n"
        "echo Установка сертификата издателя Cubic Team (требуются права администратора)...\r\n"
        f"{root_line}"
        'certutil -addstore -f "TrustedPublisher" "%~dp0CubicTeam.cer"\r\n'
        "echo Готово: издатель Cubic Team добавлен в доверенные.\r\n"
        "pause\r\n"
    )
    cmd_path.write_bytes(cmd_text.encode("utf-8"))


def build_authenticode_pkcs7(pe_digest: bytes, leaf_key: object, leaf_der: bytes, extra_ders: list[bytes]) -> bytes:
    """Construct an RFC-2315 / Microsoft Authenticode PKCS#7 SignedData blob."""
    from asn1crypto import algos, cms, core, x509 as asn1_x509
    from cryptography.hazmat.primitives import hashes
    from cryptography.hazmat.primitives.asymmetric import ec, padding, rsa

    cms.ContentType._map["1.3.6.1.4.1.311.2.1.4"] = "spc_indirect_data_content"
    cms.CMSAttributeType._map["1.3.6.1.4.1.311.2.1.12"] = "spc_sp_opus_info"
    cms.CMSAttributeType._map["1.3.6.1.4.1.311.2.1.11"] = "spc_statement_type"

    class SpcString(core.Choice):
        _alternatives = [
            ("unicode", core.BMPString, {"implicit": 0}),
            ("ascii", core.IA5String, {"implicit": 1}),
        ]

    class SpcLink(core.Choice):
        _alternatives = [
            ("url", core.IA5String, {"implicit": 0}),
            ("file", SpcString, {"explicit": 2}),
        ]

    class SpcPeImageData(core.Sequence):
        _fields = [
            ("flags", core.BitString),
            ("file", SpcLink, {"explicit": 0, "optional": True}),
        ]

    class SpcAttributeTypeAndOptionalValue(core.Sequence):
        _fields = [
            ("type", core.ObjectIdentifier),
            ("value", SpcPeImageData, {"optional": True}),
        ]

    class DigestInfo(core.Sequence):
        _fields = [
            ("digest_algorithm", algos.DigestAlgorithm),
            ("digest", core.OctetString),
        ]

    class SpcIndirectDataContent(core.Sequence):
        _fields = [
            ("data", SpcAttributeTypeAndOptionalValue),
            ("message_digest", DigestInfo),
        ]

    class Pkcs7EncapContentInfo(core.Sequence):
        _fields = [
            ("content_type", cms.ContentType),
            ("content", SpcIndirectDataContent, {"explicit": 0, "optional": True}),
        ]

    class Pkcs7SignedData(core.Sequence):
        _fields = [
            ("version", cms.CMSVersion),
            ("digest_algorithms", cms.DigestAlgorithms),
            ("encap_content_info", Pkcs7EncapContentInfo),
            ("certificates", cms.CertificateSet, {"implicit": 0, "optional": True}),
            ("crls", cms.RevocationInfoChoices, {"implicit": 1, "optional": True}),
            ("signer_infos", cms.SignerInfos),
        ]

    class Pkcs7ContentInfo(core.Sequence):
        _fields = [
            ("content_type", cms.ContentType),
            ("content", Pkcs7SignedData, {"explicit": 0}),
        ]

    class SpcSpOpusInfo(core.Sequence):
        _fields = [
            ("program_name", SpcString, {"explicit": 0, "optional": True}),
            ("more_info", SpcLink, {"explicit": 1, "optional": True}),
        ]

    class SetOfSpcSpOpusInfo(core.SetOf):
        _child_spec = SpcSpOpusInfo

    class SpcStatementType(core.SequenceOf):
        _child_spec = core.ObjectIdentifier

    class SetOfSpcStatementType(core.SetOf):
        _child_spec = SpcStatementType

    cms.CMSAttribute._oid_specs["spc_sp_opus_info"] = SetOfSpcSpOpusInfo
    cms.CMSAttribute._oid_specs["spc_statement_type"] = SetOfSpcStatementType

    spc = SpcIndirectDataContent(
        {
            "data": {
                "type": "1.3.6.1.4.1.311.2.1.15",
                "value": SpcPeImageData(
                    {
                        "flags": (),
                        "file": SpcLink("file", SpcString("unicode", "<<<Obsolete>>>")),
                    }
                ),
            },
            "message_digest": {
                "digest_algorithm": {"algorithm": "sha256", "parameters": core.Null()},
                "digest": pe_digest,
            },
        }
    )
    spc.dump()
    spc_value_digest = hashlib.sha256(spc.contents).digest()

    now = datetime.datetime.now(datetime.timezone.utc)
    leaf_asn1 = asn1_x509.Certificate.load(leaf_der)
    cert_chain = [leaf_asn1, *[asn1_x509.Certificate.load(c) for c in extra_ders]]

    raw_attrs = [
        cms.CMSAttribute({"type": "content_type", "values": ["spc_indirect_data_content"]}),
        cms.CMSAttribute({"type": "signing_time", "values": [cms.Time({"utc_time": core.UTCTime(now)})]}),
        cms.CMSAttribute({"type": "spc_statement_type", "values": [["1.3.6.1.4.1.311.2.1.21"]]}),
        cms.CMSAttribute(
            {
                "type": "spc_sp_opus_info",
                "values": [SpcSpOpusInfo({"program_name": SpcString("unicode", PRODUCT_NAME)})],
            }
        ),
        cms.CMSAttribute({"type": "message_digest", "values": [spc_value_digest]}),
    ]
    raw_attrs.sort(key=lambda attr: attr.dump())
    signed_attrs = cms.CMSAttributes(raw_attrs)
    attrs_der_for_sig = b"\x31" + signed_attrs.dump()[1:]

    if isinstance(leaf_key, rsa.RSAPrivateKey):
        signature = leaf_key.sign(attrs_der_for_sig, padding.PKCS1v15(), hashes.SHA256())
        sig_alg = {"algorithm": "rsassa_pkcs1v15", "parameters": core.Null()}
    elif isinstance(leaf_key, ec.EllipticCurvePrivateKey):
        signature = leaf_key.sign(attrs_der_for_sig, ec.ECDSA(hashes.SHA256()))
        sig_alg = {"algorithm": "sha256_ecdsa"}
    else:
        raise TypeError(f"unsupported signing private key type: {type(leaf_key)!r}")

    signer_info = cms.SignerInfo(
        {
            "version": "v1",
            "sid": cms.SignerIdentifier(
                "issuer_and_serial_number",
                cms.IssuerAndSerialNumber(
                    {
                        "issuer": leaf_asn1.issuer,
                        "serial_number": leaf_asn1.serial_number,
                    }
                ),
            ),
            "digest_algorithm": {"algorithm": "sha256", "parameters": core.Null()},
            "signed_attrs": signed_attrs,
            "signature_algorithm": sig_alg,
            "signature": signature,
        }
    )

    content_info = Pkcs7ContentInfo(
        {
            "content_type": "signed_data",
            "content": Pkcs7SignedData(
                {
                    "version": "v1",
                    "digest_algorithms": [{"algorithm": "sha256", "parameters": core.Null()}],
                    "encap_content_info": {
                        "content_type": "spc_indirect_data_content",
                        "content": spc,
                    },
                    "certificates": cert_chain,
                    "signer_infos": [signer_info],
                }
            ),
        }
    )
    return content_info.dump()


def generate_cubic_team_chain() -> tuple[object, bytes, bytes]:
    """Generate a proper 2-tier X.509 v3 Root CA -> Code-Signing Leaf chain for Cubic Team."""
    from cryptography import x509
    from cryptography.hazmat.primitives import hashes, serialization
    from cryptography.hazmat.primitives.asymmetric import rsa
    from cryptography.x509.oid import ExtendedKeyUsageOID, NameOID

    now = datetime.datetime.now(datetime.timezone.utc)
    root_key = rsa.generate_private_key(public_exponent=65537, key_size=3072)
    root_name = x509.Name(
        [
            x509.NameAttribute(NameOID.COMMON_NAME, ROOT_CA_NAME),
            x509.NameAttribute(NameOID.ORGANIZATION_NAME, PUBLISHER_NAME),
        ]
    )
    root_cert = (
        x509.CertificateBuilder()
        .subject_name(root_name)
        .issuer_name(root_name)
        .public_key(root_key.public_key())
        .serial_number(x509.random_serial_number())
        .not_valid_before(now - datetime.timedelta(days=1))
        .not_valid_after(now + datetime.timedelta(days=3650))
        .add_extension(x509.BasicConstraints(ca=True, path_length=0), critical=True)
        .add_extension(
            x509.KeyUsage(
                digital_signature=False,
                content_commitment=False,
                key_encipherment=False,
                data_encipherment=False,
                key_agreement=False,
                key_cert_sign=True,
                crl_sign=True,
                encipher_only=False,
                decipher_only=False,
            ),
            critical=True,
        )
        .add_extension(x509.SubjectKeyIdentifier.from_public_key(root_key.public_key()), critical=False)
        .sign(root_key, hashes.SHA256())
    )

    leaf_key = rsa.generate_private_key(public_exponent=65537, key_size=3072)
    leaf_name = x509.Name(
        [
            x509.NameAttribute(NameOID.COMMON_NAME, PUBLISHER_NAME),
            x509.NameAttribute(NameOID.ORGANIZATION_NAME, PUBLISHER_NAME),
        ]
    )
    leaf_cert = (
        x509.CertificateBuilder()
        .subject_name(leaf_name)
        .issuer_name(root_name)
        .public_key(leaf_key.public_key())
        .serial_number(x509.random_serial_number())
        .not_valid_before(now - datetime.timedelta(days=1))
        .not_valid_after(now + datetime.timedelta(days=3650))
        .add_extension(x509.BasicConstraints(ca=False, path_length=None), critical=True)
        .add_extension(
            x509.KeyUsage(
                digital_signature=True,
                content_commitment=False,
                key_encipherment=False,
                data_encipherment=False,
                key_agreement=False,
                key_cert_sign=False,
                crl_sign=False,
                encipher_only=False,
                decipher_only=False,
            ),
            critical=True,
        )
        .add_extension(x509.ExtendedKeyUsage([ExtendedKeyUsageOID.CODE_SIGNING]), critical=True)
        .add_extension(x509.SubjectKeyIdentifier.from_public_key(leaf_key.public_key()), critical=False)
        .add_extension(x509.AuthorityKeyIdentifier.from_issuer_public_key(root_key.public_key()), critical=False)
        .sign(root_key, hashes.SHA256())
    )

    leaf_der = leaf_cert.public_bytes(serialization.Encoding.DER)
    root_der = root_cert.public_bytes(serialization.Encoding.DER)
    return leaf_key, leaf_der, root_der


def sign_executable(exe_path: Path, cert_out_dir: Path | None = None, require_signature: bool = False) -> str:
    harden_pe_characteristics(exe_path)
    try:
        import asn1crypto  # noqa: F401
        from cryptography.hazmat.primitives import serialization
        from cryptography.hazmat.primitives.serialization import pkcs12

        has_crypto = True
    except ImportError:
        has_crypto = False

    if not has_crypto:
        if require_signature:
            raise RuntimeError(
                "Python packages 'cryptography' and 'asn1crypto' are required for --require-signature"
            )
        csum = update_pe_checksum(exe_path)
        return f"PE checksum updated (0x{csum:08X}); cryptography/asn1crypto not installed, skipped Authenticode"

    raw = strip_existing_signature(exe_path.read_bytes())
    if len(raw) % 8 != 0:
        raw.extend(b"\x00" * (8 - (len(raw) % 8)))
    layout = parse_pe_layout(raw)
    if layout["num_dirs"] <= 4:
        raise ValueError(f"{exe_path}: PE OptionalHeader lacks Security DataDirectory slot")

    pfx_b64 = os.environ.get("WINDOWS_SIGN_PFX_BASE64", "").strip()
    pfx_env_path = os.environ.get("WINDOWS_SIGN_PFX_PATH", "").strip()
    pfx_pass = os.environ.get("WINDOWS_SIGN_PASSWORD", "")

    root_der_for_helper: bytes | None = None
    if pfx_b64 or pfx_env_path:
        pfx_bytes = base64.b64decode(pfx_b64) if pfx_b64 else Path(pfx_env_path).read_bytes()
        password_bytes = pfx_pass.encode("utf-8") if pfx_pass else None
        priv_key, cert, add_certs = pkcs12.load_key_and_certificates(pfx_bytes, password_bytes)
        if priv_key is None or cert is None:
            raise ValueError("PFX archive lacks a private key or leaf code-signing certificate")
        leaf_key: object = priv_key
        leaf_der = cert.public_bytes(serialization.Encoding.DER)
        extra_ders = [c.public_bytes(serialization.Encoding.DER) for c in (add_certs or [])]
        if extra_ders:
            root_der_for_helper = extra_ders[-1]
        mode = "trusted/custom PFX"
    else:
        leaf_key, leaf_der, root_der = generate_cubic_team_chain()
        extra_ders = [root_der]
        root_der_for_helper = root_der
        mode = f"Authenticode X.509 ({PUBLISHER_NAME})"

    pe_digest = compute_authentihash_sha256(bytes(raw), layout)
    pkcs7_der = build_authenticode_pkcs7(pe_digest, leaf_key, leaf_der, extra_ders)

    cert_off = len(raw)
    win_cert_len = 8 + len(pkcs7_der)
    pad_len = (8 - (win_cert_len % 8)) % 8
    win_cert = struct.pack("<IHH", win_cert_len + pad_len, 0x0200, 0x0002) + pkcs7_der + (b"\x00" * pad_len)

    struct.pack_into("<II", raw, layout["sec_dd_off"], cert_off, len(win_cert))
    raw.extend(win_cert)
    csum = compute_pe_checksum(bytes(raw), layout["checksum_off"])
    struct.pack_into("<I", raw, layout["checksum_off"], csum)
    exe_path.write_bytes(bytes(raw))

    if cert_out_dir:
        write_trust_helper(cert_out_dir, leaf_der, root_der_for_helper)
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
