#include <cstdlib>
#include "../frontend/launcher.h"
#include <cassert>
#include <fstream>
#include <array>
int main(int argc, char** argv)
{
    setenv("SSR_NO_GAME_FOLDERS", "1", 1); // (the hack's own save name, without one folder per game)
    assert(argc >= 2);
    std::array<uint8_t, 512> h{};
    std::memcpy(h.data(), "POKEMON B2", 10);
    std::memcpy(h.data() + 12, "IMWE", 4);
    const auto* p = DsHackProfiles::Match(h.data(), h.size());
    assert(p && std::string(p->base) == "IREO");
    assert(DsHackProfiles::CartridgeCode(*p) == 0x4F455249u);
    assert(p->saveMemType == 7); // Preserve the hack's expanded flash, not vanilla's 512 KiB.
    assert(!DsHackProfiles::Match(nullptr, h.size()));
    assert(!DsHackProfiles::Match(h.data(), 16));
    assert(BaseGameCode("IMWE") == "IREO");
    assert(DsHackProfiles::FunctionCode("IMWE") == "IREO");
    assert(DsHackProfiles::FunctionCode("IREF") == "IREF");
    assert(DsHackProfiles::FunctionCode("UNKNOWN") == "UNKNOWN");
    assert(Launcher::Known("IMWE"));
    // Expanded saves are healthy only for this named hack. Vanilla DS checks,
    // blank-save rejection, and the distinction from 3DS save-state UI remain.
    Launcher::Game healthGame;
    healthGame.platform = Launcher::DS; healthGame.known = true; healthGame.code = "IMWE";
    std::vector<unsigned char> expanded(1048576, 0); expanded[0] = 1;
    assert(Launcher::DsSaveBytes(healthGame) == 1048576);
    assert(Launcher::SaveHealthOfData(expanded, true, true, Launcher::DsSaveBytes(healthGame)).state == 1);
    for (const char* code : {"IPKE", "IPGE", "IREO", "IRDO", "IRBO", "IRAO", "CPUE", "ADAE", "APAE"}) {
        healthGame.code = code;
        assert(Launcher::Known(code));
        assert(Launcher::DsSaveBytes(healthGame) == 524288);
        assert(Launcher::SaveHealthOfData(expanded, true, true, Launcher::DsSaveBytes(healthGame)).state == 2);
    }
    Launcher::SavesState healthState; healthState.ds = true; healthState.dsBytes = 1048576;
    assert(Launcher::SavesWant(healthState) == 1048576 && !healthState.want);
    std::vector<unsigned char> blank(1048576, 0);
    assert(Launcher::SaveHealthOfData(blank, true, true, 1048576).state == 2);

    assert(!Launcher::Known("XXXX"));
    const std::string file = std::string(argv[1]) + "/renamed.nds";
    auto write = [&]() { std::ofstream f(file, std::ios::binary); f.write((const char*)h.data(), h.size()); };
    write();
    Launcher::Game game;
    assert(Launcher::ReadGame(file, argv[1], game));
    assert(game.known && game.hack && game.code == "IMWE");
    assert(game.saveName == "boundless-black2.sav");
    RomHacks::Cache cache;
    assert(RomHacks::CheckDs(file, "IMWE", cache, true) == RomHacks::Kind::Modified);
    // The real non-Pokemon IMWE cartridge must not become Boundless.
    std::memset(h.data(), 0, 12);
    std::memcpy(h.data(), "WALK WITH ME", 12);
    assert(!DsHackProfiles::Match(h.data(), h.size()));
    write();
    assert(Launcher::ReadGame(file, argv[1], game));
    assert(!game.known && !game.hack);
    assert(RomHacks::CheckDs(file, "IMWE", cache, true) == RomHacks::Kind::Unknown);
    // Existing clean Black 2 recognition is unchanged.
    std::memset(h.data(), 0, 12);
    std::memcpy(h.data(), "POKEMON B2", 10);
    std::memcpy(h.data() + 12, "IREO", 4);
    write();
    assert(Launcher::ReadGame(file, argv[1], game));
    assert(game.known && !game.hack && game.saveName == "black2.sav");
    if (argc == 3) {
        assert(Launcher::ReadGame(argv[2], argv[1], game));
        assert(game.known && game.hack && game.code == "IMWE");
        assert(game.saveName == "boundless-black2.sav");
    }
}
