#include "../frontend/romhacks.h"
#include <cassert>
#include <cstring>

// A DS hack's xdelta larger than 64 MiB makes its hack (Boundless Black 2's is 73 MiB: a hack
// that rewrites most of its ROM is mostly new data in its patch). The synthetic patch has no
// LZMA sections, so the stream functions are stubs.
extern "C" void* romhacks_lzma2_open(unsigned char) { return nullptr; }
extern "C" int romhacks_lzma2_next(void*, const unsigned char*, size_t, unsigned char*, size_t) { return 0; }
extern "C" void romhacks_lzma2_close(void*) {}

int main(int argc, char** argv)
{
    assert(argc == 6);
    const std::string patchDir = argv[1], cleanRom = argv[2], outDir = argv[3];
    RomHacks::Cache cache;
    std::vector<RomHacks::Problem> problems;
    const std::vector<std::string> made =
        RomHacks::MakeDsHacks({ patchDir }, { cleanRom }, outDir, cache, problems, true);
    for (const RomHacks::Problem& p : problems) fprintf(stderr, "%s: %s\n", p.patch.c_str(), p.why.c_str());
    assert(problems.empty());
    assert(made.size() == 1);
    std::vector<uint8_t> hack, rom;
    assert(RomHacks::ReadAll(made[0], hack, 1ull << 30));
    assert(RomHacks::ReadAll(cleanRom, rom, 1ull << 30));
    // The first window copies the ROM's last MiB; the rest is the patch's own data.
    assert(hack.size() == (73ull << 20));
    assert(rom.size() == (36ull << 20));
    assert(!memcmp(hack.data(), rom.data() + (35ull << 20), 1u << 20));
    // Another dump of the ROM (a byte changed where the patch copies): the problem says the
    // dump is wrong, not that the ROM is missing, and a later look says it from the cache.
    const std::string otherDump = argv[4], outDir2 = argv[5];
    const char* wrongDump = "NONE OF YOUR ROMS IS THE DUMP THIS PATCH WAS MADE FOR";
    RomHacks::Cache second;
    for (int look = 0; look < 2; look++)
    {
        problems.clear();
        assert(RomHacks::MakeDsHacks({ patchDir }, { otherDump }, outDir2, second, problems, true).empty());
        assert(problems.size() == 1 && problems[0].why == wrongDump);
    }
}
