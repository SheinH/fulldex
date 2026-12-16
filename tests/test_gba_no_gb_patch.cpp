// A GBA ROM never takes a Game Boy game's wide patch. Those patches (red, blue, yellow, gold,
// silver, crystal: wide-patches/<game>-wide.ips) have empty .safety lists, as each is for one
// cartridge found by its SHA-1, and an empty list "fits" any ROM: in 1.9.2 and 1.9.3 a GBA hack
// that fitted none of the GBA patches took gold-wide.ips, showed Gold's box art and started to a
// white screen. A synthetic ROM (zeros under an Emerald header, no game data) stands for such a hack.
#include "games.h"
#include <cassert>
#include <cstring>
#include <string>

int main()
{
    int gbPatches = 0;
    for (const WidePatch& p : kWidePatches)
    {
        const bool empty = !p.safety || !*p.safety;
        if (empty) gbPatches++;
        assert(gbaw::Games::PatchCanFit(p) == !empty);
    }
    assert(gbPatches > 0); // (the Game Boy patches are in this build's list)

    std::vector<uint8_t> rom(16 << 20, 0);
    memcpy(&rom[0xA0], "POKEMON EMERBPEE01", 18);
    gbaw::Games::Game g;
    g.rom = "synthetic.gba";
    g.fileName = "synthetic.gba";
    gbaw::Games::Identify(g, rom);
    for (const char* gb : { "red", "blue", "yellow", "green", "gold", "silver", "crystal" })
        assert(g.patch.rfind(gb, 0) != 0);
    assert(!g.known);

    // Lists from 1.9.2 and 1.9.3 (format 6) that kept "gold" for a hack are looked at again.
    assert(gbaw::Games::ScanCacheVersion().rfind("7-", 0) == 0);
    return 0;
}
