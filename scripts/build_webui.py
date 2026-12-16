#!/usr/bin/env python3
"""Compress web/index.html into gzipped PROGMEM header include/WebUiHtml.h."""

from __future__ import annotations

import argparse
import gzip
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HTML_PATH = os.path.join(ROOT, "web", "index.html")
HEADER_PATH = os.path.join(ROOT, "include", "visual", "WebUiHtml.h")


def render_header(gz_bytes: bytes, raw_len: int) -> str:
    lines = [
        "#pragma once",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "#include <pgmspace.h>",
        "",
        f"// Generated from web/index.html ({raw_len} bytes raw -> {len(gz_bytes)} bytes gzip)",
        "static const uint8_t kWebUiHtmlGz[] PROGMEM = {",
    ]
    for i in range(0, len(gz_bytes), 16):
        chunk = gz_bytes[i : i + 16]
        hex_items = ", ".join(f"0x{b:02X}" for b in chunk)
        comma = "," if (i + 16 < len(gz_bytes)) else ""
        lines.append(f"    {hex_items}{comma}")
    lines.extend([
        "};",
        "",
        "static constexpr size_t kWebUiHtmlGzLen = sizeof(kWebUiHtmlGz);",
        "",
    ])
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true", help="Verify include/WebUiHtml.h is up to date")
    args = parser.parse_args()

    with open(HTML_PATH, "rb") as f:
        raw = f.read().replace(b"\r\n", b"\n")

    if args.check:
        if not os.path.exists(HEADER_PATH):
            print(f"ERROR: {HEADER_PATH} does not exist", file=sys.stderr)
            return 1
        with open(HEADER_PATH, "r", encoding="utf-8") as f:
            actual = f.read()
        m = re.search(r"kWebUiHtmlGz\[\]\s+PROGMEM\s*=\s*\{([^}]*)\};", actual, re.S)
        if not m or "kWebUiHtmlGzLen" not in actual:
            print("ERROR: include/WebUiHtml.h missing kWebUiHtmlGz[] or kWebUiHtmlGzLen", file=sys.stderr)
            return 1
        gz_bytes = bytes(int(h, 16) for h in re.findall(r"0x([0-9a-fA-F]{2})", m.group(1)))
        try:
            decompressed = gzip.decompress(gz_bytes).replace(b"\r\n", b"\n")
        except Exception as exc:
            print(f"ERROR: Failed to decompress kWebUiHtmlGz: {exc}", file=sys.stderr)
            return 1
        if decompressed != raw:
            print("ERROR: include/WebUiHtml.h is out of date. Run: python scripts/build_webui.py", file=sys.stderr)
            return 1
        print(f"OK: WebUiHtml.h up to date ({len(raw)} B -> {len(gz_bytes)} B gzip)")
        return 0

    gz = gzip.compress(raw, compresslevel=9, mtime=0)
    expected = render_header(gz, len(raw))
    with open(HEADER_PATH, "w", encoding="utf-8", newline="\n") as f:
        f.write(expected)
    print(f"Generated include/WebUiHtml.h ({len(raw)} B -> {len(gz)} B gzip)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
