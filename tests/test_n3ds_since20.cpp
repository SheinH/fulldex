// Pokemon Sun and Moon (since20 in n3ds.h) are listed only where the 3DS program here has them
// (titles/<title id>): with an older download's program, a dump is not listed and the list says why, and the
// game's tile says Coming Soon, not Add ROM. Synthetic dumps and a synthetic program only.
#include "n3ds.h"
#include <cassert>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

static void Put64(std::string& d, size_t at, uint64_t v) { for (int i = 0; i < 8; i++) d[at + i] = (char)(v >> (8 * i)); }
static void Put32(std::string& d, size_t at, uint32_t v) { for (int i = 0; i < 4; i++) d[at + i] = (char)(v >> (8 * i)); }
static uint64_t Get64(const std::string& d, size_t at) { uint64_t v = 0; for (int i = 7; i >= 0; i--) v = v << 8 | (unsigned char)d[at + i]; return v; }

// (Layout: NCSD header; the first partition at 0x4000: NCCH header, extended header (0x800), ExeFS at 0xA00
// into the partition (.code 0x200, icon 0x36C0), then 0x2000 bytes standing for the RomFS.)
const size_t kNcch = 0x4000, kExefs = kNcch + 0xA00, kCode = kExefs + 0x200, kIcon = kCode + 0x200, kData = kIcon + 0x36C0;
static std::string MakeDump(uint64_t id, const char* product, const std::u16string& title, char code, char data)
{
    std::string d(kData + 0x2000, '\0');
    memcpy(&d[0x100], "NCSD", 4);
    Put64(d, 0x108, id);
    Put32(d, 0x120, (uint32_t)(kNcch / 0x200));
    Put32(d, 0x124, (uint32_t)((d.size() - kNcch) / 0x200));
    Put64(d, 0x190, id);
    memcpy(&d[kNcch + 0x100], "NCCH", 4);
    Put64(d, kNcch + 0x108, id);
    Put64(d, kNcch + 0x118, id);
    memcpy(&d[kNcch + 0x150], product, strlen(product));
    Put32(d, kNcch + 0x180, 0x400);
    d[kNcch + 0x18F] = 4; // (decrypted, marked so)
    Put32(d, kNcch + 0x1A0, (uint32_t)((kExefs - kNcch) / 0x200));
    Put64(d, kNcch + 0x200 + 0x1C8, id);
    Put64(d, kNcch + 0x200 + 0x200, id);
    Put64(d, kNcch + 0x200 + 0x600, id);
    {
        Sha256 s;
        s.Add((const uint8_t*)&d[kNcch + 0x200], 0x400);
        uint8_t h[32];
        s.Digest(h);
        memcpy(&d[kNcch + 0x160], h, 32);
    }
    memcpy(&d[kExefs], ".code", 5);
    Put32(d, kExefs + 8, 0);
    Put32(d, kExefs + 12, 0x200);
    if (!title.empty())
    {
        memcpy(&d[kExefs + 16], "icon", 4);
        Put32(d, kExefs + 16 + 8, 0x200);
        Put32(d, kExefs + 16 + 12, 0x36C0);
        memcpy(&d[kIcon], "SMDH", 4);
        for (size_t i = 0; i < title.size(); i++) { d[kIcon + 0x208 + 2 * i] = (char)(title[i] & 0xFF); d[kIcon + 0x209 + 2 * i] = (char)(title[i] >> 8); }
    }
    memset(&d[kCode], code, 0x200);
    d[kExefs + 0x1E0] = code; // (the header's hash of .code changes with it)
    memset(&d[kData], data, 0x2000);
    return d;
}
static void Write(const fs::path& p, const std::string& d) { std::ofstream(p, std::ios::binary).write(d.data(), (std::streamsize)d.size()); }

static std::vector<Launcher::Game> List(const fs::path& roms, const fs::path& root, bool tiles)
{
    std::vector<Launcher::Game> games;
    if (tiles) Launcher::AddComingSoon(games);
    N3ds::AddPc({ roms.string() }, root.string(), games);
    if (tiles) N3ds::DropPlaceholders(games);
    return games;
}
static const Launcher::Game* Find(const std::vector<Launcher::Game>& games, const char* code, bool comingSoon)
{
    for (const Launcher::Game& g : games)
        if (g.code == code && g.comingSoon == comingSoon) return &g;
    return nullptr;
}

int main(int argc, char** argv)
{
    assert(argc == 2);
    const fs::path root = fs::absolute(argv[1]);
    // An older download's program (1.9.3's): X, Y, Omega Ruby, Alpha Sapphire, Ultra Sun and Ultra Moon.
    const fs::path program = root / "3ds/program/pokemon-oras";
    fs::create_directories(program.parent_path());
    std::ofstream(program) << "#!/bin/sh\nexit 0\n";
    fs::permissions(program, fs::perms::owner_all);
    for (const char* id : { "0004000000055D00", "0004000000055E00", "000400000011C400", "000400000011C500", "00040000001B5000", "00040000001B5100" })
        fs::create_directories(root / "3ds/program/titles" / id);
    const fs::path roms = root / "roms";
    fs::create_directories(roms);
    Write(roms / "Pokemon X.3ds", MakeDump(0x0004000000055D00ull, "CTR-P-EKJA", u"Pokémon X", 1, 1));
    Write(roms / "Pokemon Sun.3ds", MakeDump(0x0004000000164800ull, "CTR-P-BNDA", u"Pokémon Sun", 2, 2));

    // (The dump is a 3DS game FullDex knows: the check is the program's, not the dump's.)
    {
        std::string p = (roms / "Pokemon Sun.3ds").string();
        const N3ds::Title* t = N3ds::Check(p);
        assert(t && std::string(t->code) == "BNDA" && t->since20);
    }

    // Older program: X listed, Sun not, and the list says why.
    {
        const auto games = List(roms, root, false);
        assert(games.size() == 1 && games[0].code == "EKJA");
        assert(N3ds::SkipNote() == "Pokemon Sun.3ds: THIS GAME NEEDS A NEWER 3DS FOLDER FROM THE FULLDEX DOWNLOAD");
        UiLang::Set("es");
        assert(UiLang::Tr(N3ds::SkipNote()) == "Pokemon Sun.3ds: ESTE JUEGO NECESITA UNA CARPETA 3DS MÁS NUEVA DE LA DESCARGA DE FULLDEX");
        UiLang::Set("en");
    }
    // (SHOW GAMES NOT INSTALLED on: Sun and Moon say Coming Soon, the others Add ROM; X, found, is itself.)
    {
        Launcher::ShowMissingGames() = true;
        const auto games = List(roms, root, true);
        for (const char* code : { "BNDA", "BNEA" })
        {
            const Launcher::Game* g = Find(games, code, true);
            assert(g && !g->addRom && !Find(games, code, false));
        }
        const Launcher::Game* us = Find(games, "A2AA", true);
        assert(us && us->addRom);
        assert(Find(games, "EKJA", false) && !Find(games, "EKJA", true));
        Launcher::ShowMissingGames() = false;
        for (const Launcher::Game& g : List(roms, root, true)) assert(!g.comingSoon);
    }

    // A program that has Sun (FullDex 2.0's): Sun listed; Moon, not in this one, still Coming Soon.
    fs::create_directories(root / "3ds/program/titles/0004000000164800");
    {
        const auto games = List(roms, root, false);
        assert(games.size() == 2 && Find(games, "BNDA", false));
        assert(Find(games, "BNDA", false)->folder == (root / "3ds/0004000000164800").string());
        Launcher::ShowMissingGames() = true;
        const auto tiles = List(roms, root, true);
        assert(Find(tiles, "BNDA", false) && !Find(tiles, "BNDA", true));
        const Launcher::Game* moon = Find(tiles, "BNEA", true);
        assert(moon && !moon->addRom);
        Launcher::ShowMissingGames() = false;
    }
    std::cout << "since20 ok\n";
    return 0;
}
