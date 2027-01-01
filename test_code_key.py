import struct
import unittest
import zlib

import code_key
from flash import firmware_for_bootloader


class FirmwareEncryptionTests(unittest.TestCase):
    def test_cipher_matches_known_vector(self):
        plain = bytearray(0x2F000)
        for index in range(len(plain) // 4):
            struct.pack_into(
                "<I", plain, 4 * index,
                (index * 0x9E3779B1 + 0x12345678) & 0xFFFFFFFF,
            )

        encrypted = code_key.encrypt(plain)

        self.assertEqual(zlib.crc32(encrypted), 0x62D23D0E)
        self.assertEqual(code_key.decrypt(encrypted), plain)

    def test_bootloader_five_encrypts_padded_plain_image(self):
        image = bytearray(5080)
        struct.pack_into("<I", image, 0x9C, 0xB0BEBDC9)
        padded = bytes(image) + b"\xff" * (-len(image) % 256)

        prepared = firmware_for_bootloader(bytes(image), 5)

        self.assertEqual(code_key.kind(prepared), "encrypted")
        self.assertEqual(code_key.decrypt(prepared), padded)

    def test_bootloader_six_keeps_plain_image(self):
        image = bytearray(5080)
        struct.pack_into("<I", image, 0x9C, 0xB0BEBDC9)
        padded = bytes(image) + b"\xff" * (-len(image) % 256)

        self.assertEqual(firmware_for_bootloader(bytes(image), 6), padded)

    def test_bootloader_five_does_not_double_encrypt(self):
        image = bytearray(5080)
        struct.pack_into("<I", image, 0x9C, 0xB0BEBDC9)
        padded = bytes(image) + b"\xff" * (-len(image) % 256)
        encrypted = code_key.encrypt(padded)

        self.assertEqual(firmware_for_bootloader(encrypted, 5), encrypted)


if __name__ == "__main__":
    unittest.main()
