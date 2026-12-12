#pragma once
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>

namespace NativeLibrary
{
inline bool Matches(const std::filesystem::path& manifest, uint64_t fingerprint)
{
    if (!fingerprint) return false;
    FILE* file = std::fopen(manifest.string().c_str(), "r");
    if (!file) return false;
    char line[128];
    unsigned long long value;
    while (std::fgets(line, sizeof line, file))
        if (std::sscanf(line, "%*15s %llx", &value) == 1 && value == fingerprint)
        {
            std::fclose(file);
            return true;
        }
    std::fclose(file);
    return false;
}

// Prefer the matching variant in each location. A legacy kit for another
// ROM must not hide a matching one in a parent folder or in app storage.
template<class GetFingerprint>
std::string Android(const std::filesystem::path& rom, const std::filesystem::path& app,
                    const std::string& name, GetFingerprint fingerprint)
{
    namespace fs = std::filesystem;
    const auto dir = rom.parent_path();
    std::error_code ec;
    char key[17] = {};
    uint64_t fp = 0;
    for (const auto& root : {dir / name, dir.parent_path() / name, app / "ds/native" / name})
    {
        if (!fs::is_directory(root, ec)) continue;
        if (!fp)
        {
            fp = fingerprint();
            if (!fp) return "";
            std::snprintf(key, sizeof key, "%016llx", (unsigned long long)fp);
        }
        for (const auto& folder : {root / key, root})
        {
            const auto library = folder / (name + ".so");
            if (fs::is_regular_file(library, ec) && Matches(folder / "roms.txt", fp)) return library.string();
        }
    }
    return "";
}
}
