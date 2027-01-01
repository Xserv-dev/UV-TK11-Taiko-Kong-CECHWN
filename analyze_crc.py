#!/usr/bin/env python3
"""
Analyze a decrypted firmware image:
  1. Strip metadata, as parse_fw_new does.
  2. Read image_size and code_crc from the flash image.
  3. Try CRC algorithms to reproduce the stored code_crc.

Usage: python3 analyze_crc.py fw_orig_dec.bin
"""

import struct
import sys
from pathlib import Path

# Same keys as in flash.py
NOREX_KEY2 = bytes([214, 198, 130, 220, 124, 89, 226, 65,
                    184,  31, 150, 231, 138,  25, 128,  2])

OFF_IMAGE_SIZE = 0x80
OFF_CODE_CRC   = 0x98


def _content_norex(data: bytearray, key: bytes) -> None:
    for i in range(len(data)):
        data[i] ^= key[i % len(key)]


def _unpad_pkcs7(data: bytes, block: int = 8) -> bytes:
    pad = data[-1]
    if 1 <= pad <= block and data[-pad:] == bytes([pad] * pad):
        return data[:-pad]
    return data


def strip_new_format(raw: bytes):
    """
    Reproduce parse_fw_new logic without the DES step.
    Return (flash_image, ver_str), or (None, None).
    """
    dec = bytearray(_unpad_pkcs7(raw))

    if len(dec) < 274:
        return None, None

    # Version at dec[256:272]
    ver_buf = bytearray(dec[256:272])
    _content_norex(ver_buf, NOREX_KEY2)
    ver_str = ver_buf.decode('ascii', errors='replace').rstrip('\x00 ')

    # Strip: [0:128] + [160:256] + [272:end-2]
    image = bytes(dec[0:128]) + bytes(dec[160:256]) + bytes(dec[272:len(dec) - 2])
    return image, ver_str


# ── CRC algorithms ────────────────────────────────────────────────────────────

def crc32_variants(data: bytes) -> dict:
    """Return {name: value} for common CRC-32 variants."""
    results = {}

    def _crc32(data, poly, init, ref_in, ref_out, xor_out):
        if ref_in:
            poly_r = int(f'{poly:032b}'[::-1], 2)
            crc = init
            for b in data:
                crc ^= b
                for _ in range(8):
                    if crc & 1:
                        crc = (crc >> 1) ^ poly_r
                    else:
                        crc >>= 1
            if ref_out:
                crc = int(f'{crc:032b}'[::-1], 2)
        else:
            crc = init
            for b in data:
                crc ^= b << 24
                for _ in range(8):
                    if crc & 0x80000000:
                        crc = ((crc << 1) ^ poly) & 0xFFFFFFFF
                    else:
                        crc = (crc << 1) & 0xFFFFFFFF
            if ref_out:
                crc = int(f'{crc:032b}'[::-1], 2)
        return (crc ^ xor_out) & 0xFFFFFFFF

    specs = {
        'CRC-32/ISO-HDLC (zlib)': (0x04C11DB7, 0xFFFFFFFF, True,  True,  0xFFFFFFFF),
        'CRC-32/BZIP2':           (0x04C11DB7, 0xFFFFFFFF, False, False, 0xFFFFFFFF),
        'CRC-32/MPEG-2':          (0x04C11DB7, 0xFFFFFFFF, False, False, 0x00000000),
        'CRC-32/POSIX':           (0x04C11DB7, 0x00000000, False, False, 0xFFFFFFFF),
        'CRC-32/JAMCRC':          (0x04C11DB7, 0xFFFFFFFF, True,  True,  0x00000000),
        'CRC-32/AIXM':            (0x814141AB, 0x00000000, False, False, 0x00000000),
        'CRC-32/BASE91-D':        (0xA833982B, 0xFFFFFFFF, True,  True,  0xFFFFFFFF),
        'CRC-32/CD-ROM-EDC':      (0x8001801B, 0x00000000, True,  True,  0x00000000),
        'CRC-32/CKSUM':           (0x04C11DB7, 0x00000000, False, False, 0xFFFFFFFF),
        'CRC-32/MEF':             (0x741B8CD7, 0xFFFFFFFF, True,  True,  0x00000000),
        'CRC-32/XFER':            (0x000000AF, 0x00000000, False, False, 0x00000000),
    }

    for name, (poly, init, ri, ro, xo) in specs.items():
        results[name] = _crc32(data, poly, init, ri, ro, xo)

    return results


def analyze(path: str) -> None:
    raw = Path(path).read_bytes()
    print(f"File: {path}  ({len(raw)} bytes)\n")

    image, ver_str = strip_new_format(raw)
    if image is None:
        sys.exit("[!] Could not parse file (too small or invalid format)")

    print(f"Firmware version: {ver_str!r}")
    print(f"Flash image after metadata stripping: {len(image)} bytes\n")

    if len(image) <= OFF_CODE_CRC + 4:
        sys.exit("[!] Image is too small to read metadata")

    image_size = struct.unpack_from('<I', image, OFF_IMAGE_SIZE)[0]
    code_crc   = struct.unpack_from('<I', image, OFF_CODE_CRC)[0]

    print(f"image_size @ 0x{OFF_IMAGE_SIZE:02X} = {image_size:#010x}  ({image_size})")
    print(f"code_crc   @ 0x{OFF_CODE_CRC:02X} = {code_crc:#010x}\n")

    if image_size == 0xFFFFFFFF:
        print("[!] image_size is not set; the offset or structure may differ")
    if code_crc == 0xFFFFFFFF:
        print("[!] code_crc is not set")
        return

    # Calculate CRC with the code_crc field set to 0.
    patched = bytearray(image)
    struct.pack_into('<I', patched, OFF_CODE_CRC, 0)

    print("─" * 60)
    print(f"{'Algorithm':<35} {'Result':<12}  Match?")
    print("─" * 60)

    found = False
    for name, val in crc32_variants(bytes(patched)).items():
        match = "✓  ←" if val == code_crc else ""
        if val == code_crc:
            found = True
        print(f"  {name:<33} {val:#010x}  {match}")

    print("─" * 60)
    if not found:
        print(f"\n[?] None of the standard algorithms produced {code_crc:#010x}")
        print("    The CRC region may differ, or the algorithm may be non-standard.")
        print("\n    Trying CRC over the entire image (including the field):")
        for name, val in crc32_variants(bytes(image)).items():
            match = "✓  ←" if val == code_crc else ""
            if val == code_crc:
                found = True
            if match:
                print(f"      {name:<33} {val:#010x}  {match}")
        if not found:
            print("    No match. The SDK or a bootloader disassembler is needed.")


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(f"Usage: {sys.argv[0]} fw_orig_dec.bin")
    analyze(sys.argv[1])
