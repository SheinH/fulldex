#include "native_library.h"
#include <cassert>
#include <fstream>
#include <map>

int main(int argc, char** argv)
{
    assert(argc == 2);
    namespace fs = std::filesystem;
    const fs::path root = argv[1], dir = root / "roms/gen4", app = root / "app", internal = root / "internal";
    const std::string name = "fulldex-native-heartgold";
    auto find = [&](uint64_t fp) {
        return NativeLibrary::Android(dir / "renamed.nds", app, name, [=] { return fp; });
    };
    const auto kit = [&](const fs::path& folder, const char* manifest, const char* body = "so-data") {
        fs::create_directories(folder);
        std::ofstream(folder / "roms.txt") << manifest;
        auto lib = folder / (name + ".so");
        std::ofstream(lib) << body;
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

    // Regression 1: Game Options detection (AndroidCandidateStamp + AndroidResolveCached)
    // with ONLY a fingerprinted build (no flat <root>/<name>.so present).
    {
        const fs::path fpDir = root / "fp_only/roms";
        const fs::path fpApp = root / "fp_only/app";
        fs::create_directories(fpDir);
        const fs::path rom = fpDir / "hg.nds";
        std::map<std::string, NativeLibrary::AndroidCacheEntry> cache;
        int fpCalls = 0;
        auto resolve = [&](uint64_t fp) {
            return NativeLibrary::AndroidResolveCached(cache, rom, fpApp, name, [&] {
                fpCalls++;
                return fp;
            });
        };
        // Nothing built yet -> skips ROM fingerprinting.
        assert(resolve(0x0123456789abcdefull).empty() && fpCalls == 0);
        const auto fpLib = kit(fpApp / "ds/native" / name / "0123456789abcdef", "IPKE 0123456789abcdef\n");
        // Fingerprinted-only build is detected cleanly and cached.
        assert(resolve(0x0123456789abcdefull) == fpLib && fpCalls == 1);
        assert(resolve(0x0123456789abcdefull) == fpLib && fpCalls == 1);
        // Deleting the fingerprinted build removes only the fingerprint directory and preserves runtime files.
        std::ofstream(fpApp / "ds/native" / name / "firmware.bin") << "fw";
        bool copied = false;
        const std::string staged = NativeLibrary::AndroidStageLibrary(internal, fs::u8path(fpLib), &copied);
        assert(copied && fs::is_regular_file(fs::u8path(staged)));
        // Second stage with matching size+mtime skips copy_file.
        const std::string staged2 = NativeLibrary::AndroidStageLibrary(internal, fs::u8path(fpLib), &copied);
        assert(!copied && staged2 == staged);
        assert(NativeLibrary::DeleteAndroidBuild(fs::u8path(fpLib), internal));
        assert(!fs::exists(fpApp / "ds/native" / name / "0123456789abcdef"));
        assert(!fs::exists(fs::u8path(staged)));
        assert(fs::is_regular_file(fpApp / "ds/native" / name / "firmware.bin"));
        assert(resolve(0x0123456789abcdefull).empty());
    }

    // Regression 2: Safe deletion of a legacy flat build sitting beside a fingerprinted variant
    // and app runtime files in ds/native/<name>/: sibling variant and runtime files must survive.
    {
        const fs::path mixDir = root / "mixed/roms";
        const fs::path mixApp = root / "mixed/app";
        fs::create_directories(mixDir);
        const fs::path rom = mixDir / "hg.nds";
        const fs::path nativeRoot = mixApp / "ds/native" / name;
        const auto flatLib = kit(nativeRoot, "IPKE 000000000000000a\n", "flat-so");
        const auto siblingLib = kit(nativeRoot / "000000000000000b", "IPKE 000000000000000b\n", "fp-so");
        std::ofstream(nativeRoot / "native.log") << "log";
        std::ofstream(nativeRoot / "header.bin") << "hdr";
        std::ofstream(nativeRoot / "firmware.bin") << "fw";
        bool copiedFlat = false, copiedSibling = false;
        const std::string stagedFlat = NativeLibrary::AndroidStageLibrary(internal, fs::u8path(flatLib), &copiedFlat);
        const std::string stagedSibling = NativeLibrary::AndroidStageLibrary(internal, fs::u8path(siblingLib), &copiedSibling);
        assert(copiedFlat && copiedSibling && stagedFlat != stagedSibling);

        std::map<std::string, NativeLibrary::AndroidCacheEntry> cache;
        assert(NativeLibrary::AndroidResolveCached(cache, rom, mixApp, name, [] { return 0x0aull; }) == flatLib);
        assert(NativeLibrary::DeleteAndroidBuild(fs::u8path(flatLib), internal));
        cache.erase(rom.u8string());

        // Flat .so and its staged copy are gone, while fingerprinted variant, its staged copy, and runtime files survive.
        assert(!fs::exists(fs::u8path(flatLib)));
        assert(!fs::exists(fs::u8path(stagedFlat)));
        assert(fs::is_regular_file(fs::u8path(siblingLib)));
        assert(fs::is_regular_file(fs::u8path(stagedSibling)));
        assert(fs::is_regular_file(nativeRoot / "native.log"));
        assert(fs::is_regular_file(nativeRoot / "header.bin"));
        assert(fs::is_regular_file(nativeRoot / "firmware.bin"));
        assert(NativeLibrary::AndroidResolveCached(cache, rom, mixApp, name, [] { return 0x0aull; }).empty());
        const fs::path romB = mixDir / "hg_hack.nds";
        assert(NativeLibrary::AndroidResolveCached(cache, romB, mixApp, name, [] { return 0x0bull; }) == siblingLib);
    }

    // Regression 3: Deleting a standalone flat build (no sibling variants, no runtime files) cleans up roms.txt and empty folder.
    {
        const fs::path flatOnly = root / "flat_only/roms" / name;
        const auto flatLib = kit(flatOnly, "IPKE 000000000000000c\n");
        assert(NativeLibrary::DeleteAndroidBuild(fs::u8path(flatLib), internal));
        assert(!fs::exists(flatOnly));
    }

    // Regression 4: Shared NativeLibrary::Fingerprint hashes a synthetic DS ROM header + ARM9 + ARM7 + overlay.
    {
        const fs::path romPath = root / "synthetic.nds";
        std::vector<uint8_t> rom(0x400, 0);
        auto put32 = [&](size_t off, uint32_t v) {
            rom[off] = (uint8_t)v; rom[off + 1] = (uint8_t)(v >> 8);
            rom[off + 2] = (uint8_t)(v >> 16); rom[off + 3] = (uint8_t)(v >> 24);
        };
        put32(0x20, 0x100); put32(0x2C, 0x20); // ARM9
        put32(0x30, 0x120); put32(0x3C, 0x10); // ARM7
        put32(0x48, 0x200);                    // FAT
        put32(0x50, 0x140); put32(0x54, 0x20); // ARM9 overlay table (1 entry)
        put32(0x58, 0x160); put32(0x5C, 0x00); // ARM7 overlay table (empty)
        put32(0x140 + 0x18, 0);                // overlay file id 0
        put32(0x200, 0x220); put32(0x204, 0x230); // FAT[0] = [0x220, 0x230)
        for (size_t i = 0x100; i < 0x130; i++) rom[i] = (uint8_t)(i & 0xFF);
        for (size_t i = 0x220; i < 0x230; i++) rom[i] = (uint8_t)(0xA0 + (i - 0x220));
        std::ofstream(romPath, std::ios::binary).write(reinterpret_cast<const char*>(rom.data()), (std::streamsize)rom.size());
        const uint64_t fp1 = NativeLibrary::Fingerprint(romPath);
        assert(fp1 != 0 && fp1 == NativeLibrary::Fingerprint(romPath.u8string()));
        rom[0x225] ^= 0xFF;
        std::ofstream(romPath, std::ios::binary).write(reinterpret_cast<const char*>(rom.data()), (std::streamsize)rom.size());
        const uint64_t fp2 = NativeLibrary::Fingerprint(romPath);
        assert(fp2 != 0 && fp2 != fp1);
    }
}
