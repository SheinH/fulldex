#include <cstdlib>
// Boundless Black 2 (IMWE), a hack with a game code of its own: the list plays it as a hack of Black 2,
// by its file's name, with a save of its own and Black 2's function table. A synthetic header only.
#include "../frontend/launcher.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

int main(int argc, char** argv)
{
    setenv("SSR_NO_GAME_FOLDERS", "1", 1); // (the hack's own save name, without one folder per game)
    assert(argc == 2);
    const std::string path = argv[1];
    assert(std::string(OwnCodeHackBase("IMWE")) == "IREO");
    assert(!OwnCodeHackBase("IREO") && !OwnCodeHackBase("IREJ"));
    assert(BaseGameCode("IMWE") == "IREO" && IsGame("IMWE", "IREO"));
    assert(FuncsCode("IMWE") == "IREO" && FuncsCode("IREO") == "IREO" && FuncsCode("IREJ") == "IREJ");
    assert(Launcher::Order("IMWE") == Launcher::Order("IREO"));
    assert(Launcher::Known("IMWE"));
    const std::string folder = path.substr(0, path.find_last_of("/\\"));
    Launcher::BeginScan(folder);
    Launcher::Game game;
    assert(Launcher::ReadGame(path, folder, game));
    Launcher::EndScan();
    assert(game.code == "IMWE");
    assert(game.known && game.hack);
    assert(game.baseSave.empty()); // (never Black 2's save: AdoptHackSaves leaves it alone)
    assert(game.saveName == "boundless-black2.sav"); // (same as the previous Windows integration)
    assert(game.name == "BOUNDLESS BLACK 2 V1.0");
    assert(Launcher::IsHack(game));
    // Its save is 1 MB (a 1 MB flash cartridge's code): healthy at that size, before Play too.
    assert(DsSaveBytes("IMWE") == 0x100000 && DsSaveBytes("IREO") == 0x80000);
    assert(Launcher::SavesWantOf(game) == 0x100000);
    std::vector<unsigned char> data(0x100000, 0x5A);
    assert(Launcher::SaveHealthOfData(data, true, true, Launcher::SavesWantOf(game)).state == 1);
    data.resize(0x80000);
    assert(Launcher::SaveHealthOfData(data, true, true, Launcher::SavesWantOf(game)).state == 2);
    const std::string save = folder + "/bb2_test.sav";
    if (FILE* f = fopen(save.c_str(), "wb")) { data.resize(0x100000, 0x5A); fwrite(data.data(), 1, data.size(), f); fclose(f); }
    assert(!Launcher::SavesPlayCheck(game, save));
    remove(save.c_str());
}
