#pragma once
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <atomic>
#include <thread>

namespace AutoState
{
inline bool Present(const std::string& path)
{
    std::error_code ec;
    const bool exists = std::filesystem::exists(std::filesystem::u8path(path), ec);
    return exists || bool(ec); // An empty, unreadable or damaged state must not be silently replaced.
}
inline std::string Path(const std::string& quick, uint32_t crc, size_t bytes)
{
    char identity[48];
    std::snprintf(identity, sizeof identity, ".auto-%08x-%llu", crc, (unsigned long long)bytes);
    return quick + identity;
}
struct Timer
{
    uint32_t since = 0;
    bool armed = false;
    bool Due(uint32_t now, bool enabled, bool paused)
    {
        if (!enabled) { armed = false; return false; }
        if (!armed) { since = now; armed = true; return false; }
        if (paused || uint32_t(now - since) < 60000) return false;
        since = now;
        return true;
    }
    void Saved(uint32_t now) { since = now; armed = true; }
};
// AUTO SAVE STATE's minute-by-minute state, written to the file on a thread of its own (main.cpp, saveAutomatic):
// the console's state is taken at once, in memory, and the slow part, the file, while the game goes on. On the
// Switch's SD card that write stopped the game for about a second each time (Discord: Boundless Black 2's
// one-second freezes, gone with AUTO SAVE STATE off). Joined before the next one and as the program ends.
struct Writer
{
    std::thread t;
    std::atomic<int> failed { 0 };
    void Join() { if (t.joinable()) t.join(); }
    ~Writer() { Join(); }
};
inline Writer& Background() { static Writer w; return w; }
}
