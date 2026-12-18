#!/usr/bin/env python3
"""Make frontend/hub_event_flags.h: the named event flags of the Gen 3 to 7 games, from PKHeX's lists.

Usage: python3 tools/hub/mkflags.py <PKHeX checkout> [out.h]

PKHeX (kwsch and contributors, GPL-3.0) names many of the games' event flags in
PKHeX.Core/Resources/text/script/genN/flags_<game>_<lang>.txt: a flag's number (decimal, or hex with 0x), a type letter
and its name. Only the kinds a player may want to change are kept: story (s), gifts and trades (g), events (e),
legendary Pokemon and rematches (r) and useful ones (*). Languages: PKHeX's own; the others use the English names.
"""
import os, sys

GAMES = [('gen3', 'rs'), ('gen3', 'e'), ('gen3', 'frlg'), ('gen4', 'dp'), ('gen4', 'pt'), ('gen4', 'hgss'), ('gen5', 'bw'), ('gen5', 'b2w2'), ('gen6', 'xy'), ('gen6', 'oras'), ('gen7', 'sm'), ('gen7', 'usum')]
LANGS = [('en', 'en'), ('es', 'es'), ('fr', 'fr'), ('ja', 'ja'), ('ko', 'ko'), ('zh', 'zh-Hans')]
KEEP = 'sger*'


def read(path):
    out = []
    if not os.path.exists(path):
        return out
    for line in open(path, encoding='utf-8'):
        f = line.rstrip('\r\n').split('\t')
        if len(f) < 3 or f[1] not in KEEP or not f[2].strip():
            continue
        n = int(f[0], 16) if f[0].lower().startswith('0x') else int(f[0])
        out.append((n, f[1], f[2].strip()))
    return out


def c_string(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"').replace('\t', '\\t').replace('\n', '\\n') + '"'


def main():
    root = os.path.join(sys.argv[1], 'PKHeX.Core', 'Resources', 'text', 'script')
    out = sys.argv[2] if len(sys.argv) > 2 else 'frontend/hub_event_flags.h'
    w = ['#pragma once',
         '// THE NAMED EVENT FLAGS of Ruby to Ultra Moon, for the Hub\'s Event Flags (made by tools/hub/mkflags.py: do not edit).',
         '// The names are PKHeX\'s (kwsch and contributors, GPL-3.0, PKHeX.Core/Resources/text/script). Each line: the flag\'s',
         '// number, a tab, its kind (s story, g gifts and trades, e events, r legendary Pokemon and rematches, * useful), a',
         '// tab and its name. A language PKHeX has no names in: nullptr (the English names are used).',
         '#include <cstring>',
         'inline const char* HubEventFlagNames(const char* game, const char* lang)',
         '{']
    for gen, game in GAMES:
        en = read(os.path.join(root, gen, 'flags_%s_en.txt' % game))
        known = {n for n, _, _ in en}
        for code, pk in LANGS:
            rows = read(os.path.join(root, gen, 'flags_%s_%s.txt' % (game, pk)))
            rows = [r for r in rows if r[0] in known]
            if not rows or (code != 'en' and len(rows) < len(en) * 0.9):
                continue
            w.append('    if (!strcmp(game, "%s") && !strcmp(lang, "%s"))' % (game, code))
            w.append('        return')
            for n, t, name in rows:
                w.append('            ' + c_string('%d\t%s\t%s\n' % (n, t, name)))
            w[-1] += ';'
    w.append('    return nullptr;')
    w.append('}')
    open(out, 'w', encoding='utf-8', newline='\n').write('\n'.join(w) + '\n')
    print('wrote', out)


main()
