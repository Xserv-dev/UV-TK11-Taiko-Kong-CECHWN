#!/usr/bin/env python3
"""Emit generated APRS read-only assets as a firmware C array."""
import pathlib
import sys


def main():
    if len(sys.argv) != 3:
        raise SystemExit("usage: embed_assets.py <assets.bin> <output.c>")
    data = pathlib.Path(sys.argv[1]).read_bytes()
    rows = []
    for offset in range(0, len(data), 12):
        rows.append("    " + ", ".join(f"0x{byte:02X}u" for byte in data[offset:offset + 12]))
    source = (
        "#include <stdint.h>\n\n"
        "const uint8_t gAprsResidentAssets[] = {\n"
        + ",\n".join(rows)
        + "\n};\n"
        "const uint32_t gAprsResidentAssetsSize = sizeof gAprsResidentAssets;\n"
    )
    pathlib.Path(sys.argv[2]).write_text(source, encoding="ascii")


if __name__ == "__main__":
    main()
