#include "native_library.h"
#include <cassert>
#include <fstream>

int main(int argc, char** argv)
{
    assert(argc == 2);
    namespace fs = std::filesystem;
    const fs::path root = argv[1], dir = root / "roms/gen4", app = root / "app";
    const std::string name = "fulldex-native-heartgold";
    auto find = [&](uint64_t fp) {
        return NativeLibrary::Android(dir / "renamed.nds", app, name, [=] { return fp; });
    };
    const auto kit = [&](const fs::path& folder, const char* manifest) {
        fs::create_directories(folder);
        std::ofstream(folder / "roms.txt") << manifest;
        auto lib = folder / (name + ".so");
        std::ofstream(lib) << "";
        return lib.string();
    };
    assert(find(1).empty());
    auto legacy = kit(dir / name, "IPKE 1\n");
    auto fallback = kit(app / "ds/native" / name, "IPKE 3\nIPKE 2\n");
    assert(find(1) == legacy && find(2) == fallback);
    auto variant = kit(dir.parent_path() / name / "0000000000000002", "IPKE 2\n");
    assert(find(2) == variant);
    kit(dir / name / "0000000000000002", "IPKE ff\n");
    assert(find(2) == variant && find(0).empty() && find(5).empty());
    auto local = kit(dir / name / "0000000000000002", "IPKE 2\n");
    assert(find(2) == local && find(1) == legacy);
}
