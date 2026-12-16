#!/usr/bin/env python3
"""Pack certs/trusted_roots.pem into ESP-IDF esp_crt_bundle binary header include/RootCaBundle.h."""

from __future__ import annotations

import argparse
import base64
import os
import re
import struct
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PEM_PATH = os.path.join(ROOT, "certs", "trusted_roots.pem")
HEADER_PATH = os.path.join(ROOT, "include", "visual", "RootCaBundle.h")


def read_der_tlv(data: bytes, offset: int) -> tuple[int, bytes, int]:
    """Read one ASN.1 DER TLV starting at offset, returning (tag, full_tlv, next_offset)."""
    if offset >= len(data):
        raise ValueError("Unexpected end of DER data")
    tag = data[offset]
    pos = offset + 1
    if (tag & 0x1F) == 0x1F:
        raise ValueError("High-tag-number form not expected in X.509 cert")
    if pos >= len(data):
        raise ValueError("Truncated DER length")
    len_byte = data[pos]
    pos += 1
    if (len_byte & 0x80) == 0:
        length = len_byte
    else:
        num_octets = len_byte & 0x7F
        if num_octets == 0 or pos + num_octets > len(data):
            raise ValueError("Invalid DER length")
        length = int.from_bytes(data[pos : pos + num_octets], "big")
        pos += num_octets
    end = pos + length
    if end > len(data):
        raise ValueError("DER element exceeds buffer")
    return tag, data[offset:end], end


def extract_der_children(tlv: bytes) -> list[tuple[int, bytes]]:
    """Return child (tag, full_tlv) elements of a constructed DER TLV."""
    pos = 1
    len_byte = tlv[pos]
    pos += 1
    if (len_byte & 0x80) != 0:
        pos += len_byte & 0x7F
    children = []
    while pos < len(tlv):
        tag, child_tlv, pos = read_der_tlv(tlv, pos)
        children.append((tag, child_tlv))
    return children


def extract_subject_and_spki(cert_der: bytes) -> tuple[bytes, bytes]:
    """Extract raw DER subject and subjectPublicKeyInfo from an X.509 certificate."""
    cert_tag, cert_tlv, end = read_der_tlv(cert_der, 0)
    if cert_tag != 0x30 or end != len(cert_der):
        raise ValueError("Root element is not a valid X.509 SEQUENCE")
    cert_children = extract_der_children(cert_tlv)
    if len(cert_children) < 3 or cert_children[0][0] != 0x30:
        raise ValueError("Missing TBSCertificate SEQUENCE")

    tbs_children = extract_der_children(cert_children[0][1])
    idx = 0
    if tbs_children and tbs_children[0][0] == 0xA0:  # optional [0] EXPLICIT version
        idx = 1
    # TBSCertificate order: serialNumber(0), signature(1), issuer(2), validity(3), subject(4), spki(5)
    if len(tbs_children) < idx + 6:
        raise ValueError("TBSCertificate too short")
    subject_tag, subject_der = tbs_children[idx + 4]
    spki_tag, spki_der = tbs_children[idx + 5]
    if subject_tag != 0x30 or spki_tag != 0x30:
        raise ValueError("Unexpected subject or SPKI ASN.1 tag")
    return subject_der, spki_der


def parse_pem_certs(pem_text: str) -> list[tuple[str, bytes]]:
    """Parse PEM certificates and optional preceding '# Label' comments."""
    certs: list[tuple[str, bytes]] = []
    pattern = re.compile(
        r"(?:^#\s*([^\r\n]+)\s*\r?\n)?-----BEGIN CERTIFICATE-----\s*(.*?)\s*-----END CERTIFICATE-----",
        re.M | re.S,
    )
    for m in pattern.finditer(pem_text):
        label = (m.group(1) or f"Root CA #{len(certs) + 1}").strip()
        b64 = re.sub(r"\s+", "", m.group(2))
        certs.append((label, base64.b64decode(b64)))
    return certs


def build_bundle(pem_text: str) -> tuple[bytes, list[str]]:
    """Build ESP-IDF esp_crt_bundle binary payload and sorted label list."""
    parsed = parse_pem_certs(pem_text)
    if not parsed:
        raise ValueError("No certificates found in PEM file")
    entries: list[tuple[bytes, bytes, str]] = []
    for label, der in parsed:
        subj, spki = extract_subject_and_spki(der)
        entries.append((subj, spki, label))

    entries.sort(key=lambda item: item[0])

    # Ensure strictly unique subjects so binary search is unambiguous
    for i in range(1, len(entries)):
        if entries[i][0] == entries[i - 1][0]:
            raise ValueError(f"Duplicate certificate subject: {entries[i][2]}")

    out = bytearray(struct.pack(">H", len(entries)))
    for subj, spki, _ in entries:
        out.extend(struct.pack(">HH", len(subj), len(spki)))
        out.extend(subj)
        out.extend(spki)
    return bytes(out), [label for _, _, label in entries]


def render_header(bundle: bytes, labels: list[str]) -> str:
    lines = [
        "#pragma once",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "#ifdef ARDUINO",
        "#include <pgmspace.h>",
        "#else",
        "#ifndef PROGMEM",
        "#define PROGMEM",
        "#endif",
        "#endif",
        "",
        f"// Generated from certs/trusted_roots.pem ({len(labels)} CAs -> {len(bundle)} bytes binary esp_crt_bundle)",
    ]
    for lbl in labels:
        lines.append(f"//  - {lbl}")
    lines.append("static const uint8_t kTrustedRootCaBundle[] PROGMEM = {")
    for i in range(0, len(bundle), 16):
        chunk = bundle[i : i + 16]
        hex_items = ", ".join(f"0x{b:02X}" for b in chunk)
        comma = "," if (i + 16 < len(bundle)) else ""
        lines.append(f"    {hex_items}{comma}")
    lines.extend([
        "};",
        "",
        "static constexpr size_t kTrustedRootCaBundleLen = sizeof(kTrustedRootCaBundle);",
        "",
    ])
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true", help="Verify include/RootCaBundle.h is up to date")
    args = parser.parse_args()

    with open(PEM_PATH, "r", encoding="utf-8") as f:
        pem_text = f.read()

    bundle, labels = build_bundle(pem_text)

    if args.check:
        if not os.path.exists(HEADER_PATH):
            print(f"ERROR: {HEADER_PATH} does not exist", file=sys.stderr)
            return 1
        with open(HEADER_PATH, "r", encoding="utf-8") as f:
            actual = f.read()
        m = re.search(r"kTrustedRootCaBundle\[\]\s+PROGMEM\s*=\s*\{([^}]*)\};", actual, re.S)
        if not m or "kTrustedRootCaBundleLen" not in actual:
            print("ERROR: include/RootCaBundle.h missing kTrustedRootCaBundle[] or kTrustedRootCaBundleLen", file=sys.stderr)
            return 1
        actual_bytes = bytes(int(h, 16) for h in re.findall(r"0x([0-9a-fA-F]{2})", m.group(1)))
        if actual_bytes != bundle:
            print("ERROR: include/RootCaBundle.h is out of date. Run: python scripts/build_ca_bundle.py", file=sys.stderr)
            return 1
        print(f"OK: include/RootCaBundle.h matches certs/trusted_roots.pem ({len(labels)} CAs, {len(bundle)} bytes)")
        return 0

    header_text = render_header(bundle, labels)
    with open(HEADER_PATH, "w", encoding="utf-8", newline="\n") as f:
        f.write(header_text)
    print(f"Generated include/RootCaBundle.h ({len(labels)} CAs, {len(bundle)} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
