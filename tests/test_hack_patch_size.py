from pathlib import Path
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[1]


def varint(value):
    """RFC 3284's number: 7 bits a byte, high bit set on all but the last."""
    out = bytearray([value & 0x7F])
    value >>= 7
    while value:
        out.append(value & 0x7F | 0x80)
        value >>= 7
    return bytes(reversed(out))


def window(indicator, target, data, inst, addr, seg=b''):
    """One VCDIFF window as xdelta writes it, with its adler32."""
    body = varint(len(target)) + b'\x00'  # (target length, uncompressed sections)
    body += varint(len(data)) + varint(len(inst)) + varint(len(addr))
    body += struct.pack('>I', zlib.adler32(target))
    body += data + inst + addr
    return bytes([indicator | 0x04]) + seg + varint(len(body)) + body


class HackPatchSizeTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which('c++'), 'C++ compiler required')
    def test_xdelta_over_64_mib_makes_its_hack(self):
        mib = 1 << 20
        block = bytes((i * 7 + 3) & 255 for i in range(65536))
        rom_bytes = block * (36 * mib // len(block))  # a 36 MiB "clean ROM"
        copied = rom_bytes[35 * mib:36 * mib]
        # The patch: a window copying the ROM's last MiB (the base ROM is found by this
        # window's checksum), then nine windows of 8 MiB of the hack's own data, as a hack
        # that rewrites most of its ROM has. 73 MiB in all: over the 64 MiB that was the cap.
        app = b'boundless-test.nds//clean.nds/'
        patch = b'\xd6\xc3\xc4\x00\x04' + varint(len(app)) + app
        copy_inst = bytes([19]) + varint(mib)  # (COPY, size in the stream, mode 0)
        patch += window(0x01, copied, b'', copy_inst, varint(0),
                        seg=varint(mib) + varint(35 * mib))
        add_inst = bytes([1]) + varint(8 * mib)  # (ADD, size in the stream)
        for i in range(9):
            data = bytes((b + i) & 255 for b in block) * (8 * mib // len(block))
            patch += window(0x00, data, data, add_inst, b'')
        self.assertGreater(len(patch), 64 * mib)
        with tempfile.TemporaryDirectory() as folder:
            temp = Path(folder)
            (temp / 'hacks').mkdir()
            (temp / 'hacks' / 'boundless-test.xdelta').write_bytes(patch)
            (temp / 'clean.nds').write_bytes(rom_bytes)
            # Another dump of the same game: a byte differs inside what the patch copies.
            other = bytearray(rom_bytes)
            other[35 * mib + 5] ^= 1
            (temp / 'other-dump.nds').write_bytes(other)
            exe = temp / ('make.exe' if os.name == 'nt' else 'make')
            subprocess.run(['c++', '-std=c++17', '-pthread',
                            str(ROOT / 'tests/test_hack_patch_size.cpp'), '-o', str(exe)], check=True)
            subprocess.run([str(exe), str(temp / 'hacks'), str(temp / 'clean.nds'),
                            str(temp / 'made'), str(temp / 'other-dump.nds'),
                            str(temp / 'made-other')], check=True)


if __name__ == '__main__':
    unittest.main()
