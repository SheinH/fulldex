#include "hack_names.h"
#include <cassert>
#include <string>
#include <vector>
#include <cstdio>
int main()
{
    const HackNames::Hack* rr = HackNames::ForPatch("radicalred");
    assert(rr && HackNames::ForPatch("unbound") && !HackNames::ForPatch("firered") && !HackNames::ForPatch(""));
    // Radical Red: by its file name, or a known build under any name.
    assert(HackNames::IsThatHack(*rr, "0", "Radical Red 4.1.gba"));
    assert(HackNames::IsThatHack(*rr, "0", "radicalred.ips"));
    assert(HackNames::IsThatHack(*rr, "964f951a0fdaf209e4ea1344883ef0d557bb3a80", "rr.gba"));
    // Another FireRed-engine hack that fits Radical Red's patch is not called Radical Red (frostbytez0).
    assert(!HackNames::IsThatHack(*rr, "1111111111111111111111111111111111111111", "FireRed Ultimate.gba"));
    assert(!HackNames::IsThatHack(*rr, "0", "Pokemon Fire Red Plus.gba"));
    const HackNames::Hack* mono = HackNames::ForPatch("monomyth");
    assert(HackNames::IsThatHack(*mono, "eb660caffbc26e1f09f86714d03af4c3eccd9e4d", "x.gba"));
    assert(HackNames::IsThatHack(*HackNames::ForPatch("inclement"), "0", "Pokemon Inclement Emerald 1.13.gba"));
// (By contents: a ROM with Radical Red's two marks is Radical Red, whatever its file; one mark is not enough.)
    {
        std::vector<uint8_t> rom(4096, 0xFF);
        const std::vector<uint8_t> a = HackNames::Gen3Bytes("Burning Bul."), b = HackNames::Gen3Bytes("Banned Spell");
        std::copy(a.begin(), a.end(), rom.begin() + 100);
        assert(HackNames::ByContents(rom) == nullptr);
        std::copy(b.begin(), b.end(), rom.begin() + 900);
        const HackNames::Hack* h = HackNames::ByContents(rom);
        assert(h && std::string(h->patch) == "radicalred");
        assert(HackNames::IsThatHack(*h, "0", "game.gba", "Radical Red"));
        assert(!HackNames::IsThatHack(*h, "0", "game.gba", "GAME"));
    }
        std::puts("GBA hack names: only the hack itself takes its name and picture.");
}
