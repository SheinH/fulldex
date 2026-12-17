"""A Black 2 hack that rewrote a screen's overlay: the function watch follows the screen's functions to
where the player's ROM has them (frontend/bw2_relocate.h), as Boundless Black 2's Definitive Edition's
Options, whose main function moved from 0219D0EC to 0219D7A0 (the screen flipped between one screen
and two), and whose second page (R) is an overlay of the hack's own (344) loaded where the screen's
is, its process in the same place. ROM-free: a synthetic ROM with the overlays it reads."""
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]

OV12, OV140 = 0x0216C000, 0x0219C000
POINTER = 0x0216CC14  # in overlay 12: the Options' process
PROC = 0x0219EECC     # in overlay 140: Init, Main and Exit
INIT, MAIN, EXIT = 0x0219CE80, 0x0219D0EC, 0x0219D048  # Black 2's
MOVED_MAIN, MOVED_EXIT = 0x0219D7A0, 0x0219D7F4
PAGE_INIT, PAGE_MAIN, PAGE_EXIT = 0x0219D4A8, 0x0219EAC4, 0x0219DEE0  # the second page's (overlay 344)

CHECK = r'''
#define FULLDEX_NO_MELONDS
#include "bw2_relocate.h"
#include <cstdio>
int main(int argc, char** argv)
{
    FuncWatch::RomPath = argv[2];
    FuncWatch watch;
    if (!watch.Load(argv[1])) return 2;
    // (Not a name in the table, nor an address outside the watched memory.)
    if (watch.Relocate("NoSuchFunction", 0x02100000, true, 0) || watch.Relocate("ConfigPanel_Main", 0x03000000, true, 0)) return 3;
    if (watch.AddAlias("NoSuchFunction", 0x02100000, true, 0, "ov1") || watch.AddAlias("ConfigPanel_Main", 0x03000000, true, 0, "ov1")) return 4;
    const size_t before = watch.Count();
    const int moved = Bw2Relocate::Apply(watch, argv[2]);
    std::printf("moved %d added %d", moved, (int)(watch.Count() - before));
    for (const char* name : { "ConfigPanel_Init", "ConfigPanel_Main", "ConfigPanel_Exit", "FieldMain",
                              "ConfigPanel_Main@ov344", "ConfigPanel_Main@ov100" })
    {
        const int f = watch.Find(name);
        if (f < 0) { std::printf(" %s=none", name); continue; }
        const FuncWatch::Func& fn = watch.Get(f);
        std::printf(" %s=%08X/%d/%d/%08X/%s", name, fn.addr, fn.thumb, fn.check, fn.first,
                    fn.alias >= 0 ? watch.Get(fn.alias).name.c_str() : "-");
    }
    std::printf("\n");
    return 0;
}
'''


def first(addr, overlay=140):
    return 0xB5000000 | (overlay << 16 & 0xFF0000) | (addr & 0xFFFF)


def build_rom(path, proc, pointer=PROC, pages=()):
    """A ROM with overlay 12 (its pointer to the Options' process), overlay 140 (the process and a
    distinct first word at every function it could name) and `pages`: (number, process) overlays
    loaded where 140 is."""
    def screen(number, words):
        data = bytearray(0x3000)
        for addr in (INIT, MAIN, EXIT, MOVED_MAIN, MOVED_EXIT, PAGE_INIT, PAGE_MAIN, PAGE_EXIT):
            struct.pack_into('<I', data, addr - OV140, first(addr, number))
        struct.pack_into('<III', data, PROC - OV140, *words)
        return data
    ov12 = bytearray(0x1000)
    struct.pack_into('<I', ov12, POINTER - OV12, pointer)
    overlays = [(12, OV12, ov12), (140, OV140, screen(140, proc))] + [(n, OV140, screen(n, w)) for n, w in pages]
    table = b''.join(struct.pack('<8I', n, ram, len(data), 0, 0, 0, i, 0) for i, (n, ram, data) in enumerate(overlays))
    fat_at = 0x200 + len(table)
    data_at = (fat_at + 8 * len(overlays) + 0xFF) & ~0xFF
    fat, at = b'', data_at
    for _, _, data in overlays:
        fat += struct.pack('<II', at, at + len(data))
        at += len(data)
    header = bytearray(0x200)
    struct.pack_into('<4I', header, 0x48, fat_at, len(fat), 0x200, len(table))
    path.write_bytes(bytes(header) + table + fat + b'\0' * (data_at - fat_at - len(fat)) + b''.join(bytes(d) for _, _, d in overlays))


class Bw2RelocateTests(unittest.TestCase):
    @unittest.skipUnless(shutil.which('c++'), 'C++ compiler required')
    def test_moved_options_functions_and_pages_are_followed(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            (tmp / 'check.cpp').write_text(CHECK)
            exe = tmp / 'check'
            subprocess.run(['c++', '-std=c++17', '-I' + str(ROOT / 'frontend'), str(tmp / 'check.cpp'), '-o', str(exe)],
                           check=True, capture_output=True, text=True)
            funcs = tmp / 'funcs.txt'
            funcs.write_text('# Black 2 (US)\n'
                             '%08X t ov140 ? ConfigPanel_Init\n%08X t ov140 ? ConfigPanel_Main\n'
                             '%08X t ov140 ? ConfigPanel_Exit\n02005000 a arm9 - FieldMain\n' % (INIT, MAIN, EXIT))

            def run(proc, pointer=PROC, pages=()):
                rom = tmp / 'game.nds'
                build_rom(rom, proc, pointer, pages)
                out = subprocess.run([str(exe), str(funcs), str(rom)], check=True, capture_output=True, text=True).stdout
                words = out.split()
                return int(words[1]), int(words[3]), dict(w.split('=') for w in words[4:])

            def at(addr, overlay=140, alias='-'):
                return '%08X/1/1/%08X/%s' % (addr, first(addr, overlay), alias)

            # Black 2's own: nothing moves or is added, and the first bytes come from the ROM as before.
            moved, added, funcs_at = run((INIT | 1, MAIN | 1, EXIT | 1))
            self.assertEqual((moved, added), (0, 0))
            self.assertEqual(funcs_at['ConfigPanel_Main'], at(MAIN))
            self.assertEqual(funcs_at['ConfigPanel_Main@ov344'], 'none')
            # The Definitive Edition's: Main and Exit move, with their own first bytes; Init stays.
            hack = (INIT | 1, MOVED_MAIN | 1, MOVED_EXIT | 1)
            moved, added, funcs_at = run(hack)
            self.assertEqual((moved, added), (2, 0))
            self.assertEqual(funcs_at['ConfigPanel_Init'], at(INIT))
            self.assertEqual(funcs_at['ConfigPanel_Main'], at(MOVED_MAIN))
            self.assertEqual(funcs_at['ConfigPanel_Exit'], at(MOVED_EXIT))
            self.assertEqual(funcs_at['FieldMain'], '02005000/0/0/00000000/-')
            # Its second page, overlay 344 where 140 is, its process in the same place: watched as the
            # screen's functions, by their own first bytes. A Black 2 overlay there (100) is not a page.
            page = (PAGE_INIT | 1, PAGE_MAIN | 1, PAGE_EXIT | 1)
            moved, added, funcs_at = run(hack, pages=((344, page), (100, page)))
            self.assertEqual((moved, added), (5, 3))
            self.assertEqual(funcs_at['ConfigPanel_Main'], at(MOVED_MAIN))
            self.assertEqual(funcs_at['ConfigPanel_Main@ov344'], at(PAGE_MAIN, 344, 'ConfigPanel_Main'))
            self.assertEqual(funcs_at['ConfigPanel_Main@ov100'], 'none')
            # A page whose words there are not a process (not inside it): not watched.
            moved, added, funcs_at = run(hack, pages=((344, (PAGE_INIT | 1, 0x02100001, PAGE_EXIT | 1)),))
            self.assertEqual((moved, added), (2, 0))
            # A pointer or a process that does not lead into the overlay: left as Black 2 has it.
            moved, added, funcs_at = run(hack, pointer=0x02400000, pages=((344, page),))
            self.assertEqual((moved, added), (0, 0))
            moved, added, funcs_at = run((INIT | 1, 0x02100001, MOVED_EXIT | 1))
            self.assertEqual((moved, added), (0, 0))
            self.assertEqual(funcs_at['ConfigPanel_Main'], at(MAIN))


if __name__ == '__main__':
    unittest.main()
