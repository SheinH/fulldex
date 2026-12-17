// Black 2 (US) ROM hacks that rewrote a screen's overlay, so that the screen's functions no
// longer start where Black 2's do. The function watch (funcwatch.h) goes by Black 2's addresses,
// and a function that has moved is never seen to run: its screen then gets no layout of its own.
// Boundless Black 2's Definitive Edition, for one, replaced the Options screen (overlay 140, with
// a JUKEBOX added): its main function is at 0219D7A0, where Black 2's is at 0219D0EC, and the
// screen flipped between one screen and two, as for a screen FullDex does not know.
//
// Such a screen is still started the way Black 2 starts it: the overworld's menu hands its
// process (Init, Main and Exit, three words) to the game, from a pointer at the same place. So
// the process is read from the player's ROM through that pointer, and the watched names are
// moved to where it points.
//
// A hack can also give the screen pages of its own: the Definitive Edition's Options has a second
// page (R: SHINY SPARKLE to MAIN SPEED SWITCH, BATTLE INFO among them) in an overlay it added (344,
// and 345 beside it), loaded where the screen's own is, its process in the same place, which the
// running process goes on with. Each such overlay's process counts as the screen's (FuncWatch::
// AddAlias), checked by its own first bytes, so that a page is the same screen as the first.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "funcwatch.h"
#include "ndsoverlays.h"

namespace Bw2Relocate
{
// A screen's process: the pointer to it (in overlay `from`, at `at`), the overlay that holds the
// process and its functions, the names of those functions in Black 2's table, and the number of
// overlays Black 2 has (those from it on are a hack's own, where pages of the screen may be).
struct Proc
{
    uint32_t from, at;
    uint32_t overlay;
    const char* names[3]; // Init, Main, Exit
    uint32_t added;
};

// Options: the overworld's menu (overlay 12) points at it (0219EECC in overlay 140). Black 2 has
// 344 overlays.
inline constexpr Proc Procs[] = {
    { 12, 0x0216CC14, 140, { "ConfigPanel_Init", "ConfigPanel_Main", "ConfigPanel_Exit" }, 344 },
};

// The pointer to a process: false when it is not in overlay `from` or does not lead into `ov`.
inline bool ReadPointer(NdsOverlays& rom, const Proc& p, uint32_t& proc)
{
    const NdsOverlays::Overlay* from = rom.Get(p.from);
    const NdsOverlays::Overlay* ov = rom.Get(p.overlay);
    if (!from || !ov || p.at < from->ram || p.at - from->ram + 4 > from->data.size()) return false;
    memcpy(&proc, &from->data[p.at - from->ram], 4);
    return proc >= ov->ram && proc - ov->ram + 12 <= ov->data.size();
}

// The functions of the process at `proc` in overlay `ov`, each at an address of its own in it:
// false for anything else (not a function's), which leaves the names where they are.
inline bool ReadProcAt(const NdsOverlays::Overlay* ov, uint32_t proc, uint32_t out[3])
{
    if (!ov || proc < ov->ram || proc - ov->ram + 12 > ov->data.size()) return false;
    memcpy(out, &ov->data[proc - ov->ram], 12);
    for (int i = 0; i < 3; i++)
        if ((out[i] & ~1u) < ov->ram || (out[i] & ~1u) - ov->ram + 4 > ov->data.size()) return false;
    return true;
}

inline bool ReadProc(NdsOverlays& rom, const Proc& p, uint32_t out[3])
{
    uint32_t proc;
    return ReadPointer(rom, p, proc) && ReadProcAt(rom.Get(p.overlay), proc, out);
}

// Moves the names of every process whose functions this ROM has elsewhere, and watches the
// processes of the pages a hack added as theirs; the number of functions moved or added.
inline int Apply(FuncWatch& watch, const std::string& romPath)
{
    NdsOverlays rom;
    if (!rom.Open(romPath)) return 0;
    int moved = 0;
    for (const Proc& p : Procs)
    {
        uint32_t proc, fn[3];
        if (!ReadPointer(rom, p, proc)) continue;
        const NdsOverlays::Overlay* ov = rom.Get(p.overlay);
        if (ReadProcAt(ov, proc, fn))
            for (int i = 0; i < 3; i++)
            {
                const int f = watch.Find(p.names[i]);
                const uint32_t addr = fn[i] & ~1u;
                if (f < 0 || watch.Get(f).addr == addr) continue;
                const uint32_t was = watch.Get(f).addr;
                uint32_t first;
                memcpy(&first, &ov->data[addr - ov->ram], 4);
                if (watch.Relocate(p.names[i], addr, fn[i] & 1, first))
                {
                    fprintf(stderr, "[funcwatch] %s is at %08X in this ROM (Black 2: %08X)\n", p.names[i], addr, was);
                    moved++;
                }
            }
        // The hack's own overlays loaded where the screen's is, with a process in the same place.
        const uint32_t ram = ov->ram;
        for (const auto& [id, at] : rom.List())
        {
            if (id < p.added || at != ram) continue;
            const NdsOverlays::Overlay* page = rom.Get(id);
            uint32_t pf[3];
            if (!ReadProcAt(page, proc, pf)) continue;
            const std::string module = "ov" + std::to_string(id);
            for (int i = 0; i < 3; i++)
            {
                const uint32_t addr = pf[i] & ~1u;
                uint32_t first;
                memcpy(&first, &page->data[addr - page->ram], 4);
                if (watch.AddAlias(p.names[i], addr, pf[i] & 1, first, module))
                {
                    fprintf(stderr, "[funcwatch] %s also at %08X (overlay %u, a page of the hack's)\n", p.names[i], addr, id);
                    moved++;
                }
            }
        }
    }
    return moved;
}
}
