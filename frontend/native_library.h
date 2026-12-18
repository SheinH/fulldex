#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace NativeLibrary
{
inline bool IsFingerprintDir(const std::string& name)
{
    if (name.size() != 16) return false;
    for (unsigned char c : name)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')))
            return false;
    return true;
}

// FNV-1a over a DS ROM's ARM9, ARM7, overlay tables and every overlay. 0 when it cannot be read.
inline uint64_t Fingerprint(const std::filesystem::path& rom)
{
    std::ifstream f(rom, std::ios::binary);
    if (!f) return 0;
    uint64_t h = 0xcbf29ce484222325ull;
    std::vector<uint8_t> buf;
    auto part = [&](uint64_t off, uint32_t size) {
        if (size > 64u * 1024 * 1024) return false;
        buf.resize(size);
        f.seekg((std::streamoff)off, std::ios::beg);
        if (!f) return false;
        if (size && !f.read(reinterpret_cast<char*>(buf.data()), (std::streamsize)size)) return false;
        for (uint8_t b : buf) { h ^= b; h *= 0x100000001b3ull; }
        return true;
    };
    uint8_t hd[0x60];
    bool ok = (bool)f.read(reinterpret_cast<char*>(hd), sizeof hd);
    auto u32 = [&](int o) { return (uint32_t)hd[o] | ((uint32_t)hd[o + 1] << 8) | ((uint32_t)hd[o + 2] << 16) | ((uint32_t)hd[o + 3] << 24); };
    ok = ok && part(u32(0x20), u32(0x2C)) && part(u32(0x30), u32(0x3C));
    const uint64_t fat = ok ? (uint64_t)u32(0x48) : 0;
    for (int tab = 0x50; ok && tab <= 0x58; tab += 8)
    {
        const uint32_t o = u32(tab), sz = u32(tab + 4);
        if (!part(o, sz)) { ok = false; break; }
        std::vector<uint8_t> table(buf);
        for (uint32_t i = 0; ok && i + 32 <= sz; i += 32)
        {
            const uint32_t id = (uint32_t)table[i + 0x18] | ((uint32_t)table[i + 0x19] << 8) | ((uint32_t)table[i + 0x1A] << 16) | ((uint32_t)table[i + 0x1B] << 24);
            uint8_t e[8];
            f.seekg((std::streamoff)(fat + (uint64_t)id * 8), std::ios::beg);
            ok = (bool)f.read(reinterpret_cast<char*>(e), 8);
            if (!ok) break;
            const uint32_t fs = (uint32_t)e[0] | ((uint32_t)e[1] << 8) | ((uint32_t)e[2] << 16) | ((uint32_t)e[3] << 24);
            const uint32_t fe = (uint32_t)e[4] | ((uint32_t)e[5] << 8) | ((uint32_t)e[6] << 16) | ((uint32_t)e[7] << 24);
            ok = fe >= fs && part(fs, fe - fs);
        }
    }
    return ok ? h : 0;
}

inline uint64_t Fingerprint(const std::string& rom)
{
    return Fingerprint(std::filesystem::u8path(rom));
}

inline bool Matches(const std::filesystem::path& manifest, uint64_t fingerprint)
{
    if (!fingerprint) return false;
    std::ifstream file(manifest);
    if (!file) return false;
    std::string line;
    unsigned long long value;
    while (std::getline(file, line))
        if (std::sscanf(line.c_str(), "%*15s %llx", &value) == 1 && value == fingerprint)
            return true;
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
        if (!fs::is_directory(root, ec)) { ec.clear(); continue; }
        if (!fp)
        {
            fp = fingerprint();
            if (!fp) return "";
            std::snprintf(key, sizeof key, "%016llx", (unsigned long long)fp);
        }
        for (const auto& folder : {root / key, root})
        {
            const auto library = folder / (name + ".so");
            if (fs::is_regular_file(library, ec) && Matches(folder / "roms.txt", fp)) return library.u8string();
            ec.clear();
        }
    }
    return "";
}

struct AndroidCacheEntry
{
    uint64_t stamp = 0;
    std::string resolved;
};

// Lightweight state stamp across all flat and fingerprinted .so builds under the 3 Android roots.
// Returns false when no candidate .so exists in any root (so callers can skip ROM fingerprinting).
inline bool AndroidCandidateStamp(const std::filesystem::path& rom,
                                  const std::filesystem::path& app,
                                  const std::string& name,
                                  uint64_t& outStamp)
{
    namespace fs = std::filesystem;
    const auto dir = rom.parent_path();
    const std::string libName = name + ".so";
    std::error_code ec;
    uint64_t h = 0xcbf29ce484222325ull;
    auto mixBytes = [&](const void* data, size_t len) {
        const auto* p = static_cast<const uint8_t*>(data);
        for (size_t i = 0; i < len; i++) { h ^= p[i]; h *= 0x100000001b3ull; }
    };
    auto mixStr = [&](const std::string& s) { mixBytes(s.data(), s.size()); uint8_t z = 0; mixBytes(&z, 1); };
    auto mixU64 = [&](uint64_t v) { mixBytes(&v, sizeof v); };
    bool found = false;
    auto checkFolder = [&](const fs::path& folder) {
        const fs::path lib = folder / libName;
        const auto t = fs::last_write_time(lib, ec);
        if (ec) { ec.clear(); return; }
        found = true;
        mixStr(lib.u8string());
        mixU64((uint64_t)t.time_since_epoch().count());
        const auto mt = fs::last_write_time(folder / "roms.txt", ec);
        if (!ec) mixU64((uint64_t)mt.time_since_epoch().count());
        else { ec.clear(); mixU64(0); }
    };
    for (const auto& root : {dir / name, dir.parent_path() / name, app / "ds/native" / name})
    {
        if (!fs::is_directory(root, ec)) { ec.clear(); continue; }
        checkFolder(root);
        std::vector<std::string> subdirs;
        for (const auto& entry : fs::directory_iterator(root, ec))
        {
            if (ec) break;
            std::error_code ec2;
            if (!entry.is_directory(ec2)) continue;
            const std::string sub = entry.path().filename().u8string();
            if (IsFingerprintDir(sub)) subdirs.push_back(sub);
        }
        ec.clear();
        std::sort(subdirs.begin(), subdirs.end());
        for (const auto& sub : subdirs) checkFolder(root / fs::u8path(sub));
    }
    outStamp = found ? (h ? h : 1) : 0;
    return found;
}

template<class CacheMap, class GetFingerprint>
std::string AndroidResolveCached(CacheMap& cache,
                                 const std::filesystem::path& rom,
                                 const std::filesystem::path& app,
                                 const std::string& name,
                                 GetFingerprint fingerprint)
{
    uint64_t stamp = 0;
    const std::string key = rom.u8string();
    if (!AndroidCandidateStamp(rom, app, name, stamp))
    {
        cache.erase(key);
        return "";
    }
    auto it = cache.find(key);
    if (it != cache.end() && it->second.stamp == stamp)
        return it->second.resolved;
    std::string resolved = Android(rom, app, name, fingerprint);
    cache[key] = AndroidCacheEntry{stamp, resolved};
    return resolved;
}

// Private app-storage destination for dlopen on Android, keyed by fingerprint when present.
inline std::filesystem::path AndroidInternalLoadPath(const std::filesystem::path& internalDir,
                                                     const std::filesystem::path& lib)
{
    const std::string parent = lib.parent_path().filename().u8string();
    if (IsFingerprintDir(parent))
        return internalDir / "native" / std::filesystem::u8path(parent) / lib.filename();
    return internalDir / "native" / lib.filename();
}

// Copy an Android native .so into app private storage only when size or mtime changed.
inline std::string AndroidStageLibrary(const std::filesystem::path& internalDir,
                                       const std::filesystem::path& src,
                                       bool* copied = nullptr)
{
    namespace fs = std::filesystem;
    if (copied) *copied = false;
    std::error_code ec;
    const fs::path to = AndroidInternalLoadPath(internalDir, src);
    const auto srcSize = fs::file_size(src, ec);
    if (ec) return src.u8string();
    const auto srcTime = fs::last_write_time(src, ec);
    if (ec) return src.u8string();
    if (fs::is_regular_file(to, ec) && !ec)
    {
        std::error_code ec2;
        const auto dstSize = fs::file_size(to, ec2);
        const auto dstTime = !ec2 ? fs::last_write_time(to, ec2) : fs::file_time_type{};
        if (!ec2 && dstSize == srcSize && dstTime == srcTime)
            return to.u8string();
    }
    ec.clear();
    fs::create_directories(to.parent_path(), ec);
    ec.clear();
    if (fs::copy_file(src, to, fs::copy_options::overwrite_existing, ec))
    {
        std::error_code ecTime;
        fs::last_write_time(to, srcTime, ecTime);
        if (copied) *copied = true;
        return to.u8string();
    }
    return src.u8string();
}

// Safely remove a resolved Android native build without wiping sibling fingerprinted variants
// or app runtime files when deleting a legacy flat <root>/<name>.so build.
inline bool DeleteAndroidBuild(const std::filesystem::path& lib,
                               const std::filesystem::path& internalDir = {},
                               std::error_code* outEc = nullptr)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path folder = lib.parent_path();
    const bool fingerprinted = IsFingerprintDir(folder.filename().u8string());
    if (fingerprinted)
    {
        fs::remove_all(folder, ec);
    }
    else
    {
        fs::remove(lib, ec);
        if (!ec)
        {
            bool hasFingerprintedSubdir = false;
            std::error_code ec2;
            for (const auto& entry : fs::directory_iterator(folder, ec2))
            {
                if (ec2) break;
                std::error_code ec3;
                if (entry.is_directory(ec3) && IsFingerprintDir(entry.path().filename().u8string()))
                {
                    hasFingerprintedSubdir = true;
                    break;
                }
            }
            if (!hasFingerprintedSubdir)
            {
                ec2.clear();
                fs::remove(folder / "roms.txt", ec2);
            }
            ec2.clear();
            if (fs::is_empty(folder, ec2) && !ec2)
                fs::remove(folder, ec2);
        }
    }
    if (!internalDir.empty())
    {
        std::error_code ec2;
        const fs::path staged = AndroidInternalLoadPath(internalDir, lib);
        fs::remove(staged, ec2);
        if (fingerprinted)
        {
            ec2.clear();
            if (fs::is_empty(staged.parent_path(), ec2) && !ec2)
                fs::remove(staged.parent_path(), ec2);
        }
    }
    if (outEc) *outEc = ec;
    return !ec;
}
}
