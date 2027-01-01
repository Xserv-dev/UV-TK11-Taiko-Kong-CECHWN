"""Address-dependent program encryption used by TK11 Bootloader 4.x and 5.x."""

import struct

BASE = 0x8000
END = 0x60000
MAGIC = struct.pack("<I", 0xB0BEBDC9)

_KEYS = (0x7696CB25, 0xE4A1AE04, 0x61C5FC30, 0x57ED7866)
_MODES = (
    (0, 1, 0, 1, 1), (1, 0, 1, 1, 1), (2, 1, 1, 1, 0),
    (1, 0, 0, 0, 1), (0, 0, 1, 1, 0), (3, 0, 1, 1, 1),
    (3, 1, 0, 1, 1), (0, 1, 0, 0, 0), (1, 1, 0, 1, 1),
    (2, 0, 1, 1, 0), (2, 0, 0, 1, 1), (2, 1, 1, 0, 1),
    (0, 0, 0, 0, 1), (2, 0, 1, 0, 1), (0, 0, 0, 1, 1),
)
_RULES = (
    ((), (0,)), ((), (1,)), ((), (2,)), ((), (2,)), ((), (3,)),
    ((), (3,)), ((), (4,)), ((18,), (5, 1)), ((), (6,)), ((), (7,)),
    ((), (7,)), ((), (0,)), ((), (3,)), ((), (5,)), ((), (7,)),
    ((), (0,)), ((9, 12), (4, 0, 3, 2)), ((9,), (3, 1)),
    ((7, 9), (9, 3, 12, 4)), ((7, 9), (13, 5, 0, 4)),
    ((7,), (4, 12)), ((7,), (11, 10)), ((), (8,)), ((), (0,)),
    ((17, 18), (10, 9, 14, None)),
    ((16, 17, 18), (0, 11, 2, None, 13, 6, 0, None)),
    ((16, 17, 18), (2, 3, 7, None, 0, 1, 11, None)),
    ((14, 16, 17), (4, 0, 12, 8, 3, 2, 9, 7)),
    ((13, 14, 16), (3, 2, 1, 0, 4, 0, 5, 13)),
    ((12, 13, 14), (10, 1, 9, 3, 14, 5, 12, 4)),
    ((12, 13, 14), (2, 3, 7, 9, 0, 1, 11, 10)),
    ((12, 13), (3, 2, 9, 7)),
)


def _swap32(value: int) -> int:
    return int.from_bytes(value.to_bytes(4, "little"), "big")


def _mask(address: int) -> tuple[int, bool]:
    if address < BASE or address >= END or address & 3:
        raise ValueError(f"unsupported encryption address 0x{address:06X}")
    bits, choices = _RULES[(address >> 2) & 31]
    choice = 0
    for bit in bits:
        choice = (choice << 1) | ((address >> bit) & 1)
    mode_index = choices[choice]
    if mode_index is None:
        raise ValueError(f"unknown encryption at 0x{address:06X}")

    key_index, swap_key, invert_key, swap_address, swap_word = _MODES[mode_index]
    key = _swap32(_KEYS[key_index]) if swap_key else _KEYS[key_index]
    if invert_key:
        key ^= 0xFFFFFFFF
    address_word = _swap32(address) if swap_address else address
    return key ^ address_word, bool(swap_word)


def _convert(data: bytes, encrypting: bool, base: int = BASE) -> bytes:
    if len(data) % 4:
        raise ValueError("program length must be a multiple of four bytes")
    result = bytearray(len(data))
    for offset in range(0, len(data), 4):
        word = struct.unpack_from("<I", data, offset)[0]
        mask, swap_word = _mask(base + offset)
        if encrypting:
            converted = (_swap32(word) if swap_word else word) ^ mask
        else:
            converted = word ^ mask
            if swap_word:
                converted = _swap32(converted)
        struct.pack_into("<I", result, offset, converted)
    return bytes(result)


def encrypt(data: bytes) -> bytes:
    return _convert(data, True)


def decrypt(data: bytes, base: int = BASE) -> bytes:
    return _convert(data, False, base)


def kind(data: bytes) -> str | None:
    header = data[:0x100]
    if len(header) != 0x100:
        return None
    if header[0x9C:0xA0] == MAGIC:
        return "plain"
    try:
        if decrypt(header)[0x9C:0xA0] == MAGIC:
            return "encrypted"
    except ValueError:
        return None
    return None
