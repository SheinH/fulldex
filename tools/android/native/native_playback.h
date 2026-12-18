#pragma once

#include "../../../frontend/controls.h"
#include "../../../gba/frontend/fast_forward_button.h"
#include <algorithm>
#include <atomic>
#include <sstream>
#include "../../../frontend/ds_playback.h"
#include <cstdio>
#include <cstdlib>

namespace NativePlayback
{
// Advance from the last deadline, so a long draw can borrow time from a repeat.
// A speed change or a long interruption starts a new schedule. Zero means Max.
struct Schedule
{
    uint64_t due = 0;
    int last = 0;
    bool late = false;

    uint64_t Deadline(uint64_t now, int speed, uint64_t resyncNs = 2 * 16600000)
    {
        const uint64_t step = speed ? 16600000 / speed : 0;
        late = speed == last && due && now > due;
        if (!step || !due || speed != last || now > due + resyncNs) due = now;
        last = speed;
        const uint64_t result = std::max(now, due);
        due += step;
        return result;
    }
};

// Sample the game on every vblank, even when no picture was drawn. A game
// step in HGSS takes two vblanks. A menu or text wins over movement.
struct SmartFast
{
    unsigned remaining = 0;
    bool Update(unsigned events)
    {
        if (events & 2) remaining = 0;
        else if (events & 1) remaining = 2;
        else if (remaining) --remaining;
        return remaining != 0;
    }
};

struct Playback : DsPlayback
{
    FastForwardButton button;
    Controls::Bindings controls;
    bool startMenu = true;
    int PadAction(int input) const
    {
        if (input < 0 || input >= Controls::IN_COUNT) return -1;
        int action = controls.ActionOfPad(input, controls.byLabel);
        if (action == Controls::START && startMenu) return Controls::MENU;
        if (action < 0 && input == Controls::IN_LS) return Controls::MENU;
        return action;
    }
    bool held = false, paused = false, focused = true;
    std::string path;
    DsPlayback base;
    bool perGame = false;

    bool saveFailed = false;
    bool saveDirty = false;
    void MarkDirty() { saveDirty = true; }
    void Flush()
    {
        if (!saveDirty) return;
        Persist();
    }
    void Persist()
    {
        saveDirty = false;
        saveFailed = !Save();
        if (saveFailed) {
            fprintf(stderr, "[playback] could not write %s\n", path.c_str());
        }
    }
    void Input(bool down)
    {
        held = down;
        if (button.Update(fastButtonToggle, down, focused && !paused, fastLock))
            MarkDirty();
    }
    void Pause(bool open)
    {
        paused = open;
        Input(held);
        Flush();
    }
    int Speed(bool allowed) const
    {
        if (paused || !focused || (smartFast && !allowed) || !button.Requested(fastButtonToggle, held, fastLock)) return 1;
        return nativeFastMax ? 0 : fastSpeed;
    }
    // Read the same override beside the battery save as the emulated DS.
    bool Load(const std::string& global, const std::string& game)
    {
        *this = Playback{};
        auto read = [&](const std::string& file) {
            return ConfigLines::ForEach(file, [&](const std::string& line) {
                const auto pos = line.find('=');
                if (pos == std::string::npos) return;
                const auto k = line.substr(0, pos), v = line.substr(pos + 1);
                if (k == "start_button") startMenu = v != "ds";
                else if (k == "buttons") controls.byLabel = v != "positions";
                else if (!controls.Apply(k, v)) ApplyPlayback(k, v);
            });
        };
        if (global.empty()) return false;
        path = global;
        if (!read(global)) return false;
        std::error_code ec;
        if (!game.empty() && std::filesystem::exists(game, ec)) {
            base = *this;
            perGame = true;
            path = game;
            if (!read(game)) return false;
        }
        return !ec;
    }
    // Keep unknown settings and comments. Per-game files only contain
    // differences from the global defaults, like Settings::SaveGame.
    bool Save() const
    {
        if (path.empty()) return false;
        std::vector<std::string> lines;
        if (!ConfigLines::Read(path, lines)) return false;
        std::error_code ec;
        const auto filePath = std::filesystem::u8path(path);
        const auto parent = filePath.parent_path();
        if (!parent.empty()) {
            std::filesystem::create_directories(parent, ec);
            if (ec) return false;
        }
        const auto tmp = path + ".native.tmp";
        std::ofstream out(std::filesystem::u8path(tmp));
        DsPlayback known;
        for (const auto& line : lines) {
            auto eq = line.find('=');
            if (eq == line.npos || !known.ApplyPlayback(line.substr(0, eq), line.substr(eq + 1)))
                out << line << '\n';
        }
        std::ostringstream global, mine;
        if (perGame) base.WritePlayback(global);
        WritePlayback(mine);
        ConfigLines::WriteOverrides(out, mine.str(), global.str());
        out.close();
        if (out && std::rename(tmp.c_str(), path.c_str()) == 0) return true;
        std::remove(tmp.c_str());
        return false;
    }
};

inline std::string GlobalConfigPath()
{
    const char* cfg = getenv("FDX_CONFIG");
    return (cfg && *cfg) ? std::string(cfg) : std::string("../../../settings.cfg");
}

inline Playback& Current()
{
    static Playback playback = [] {
        Playback p;
        const char* save = getenv("FULLDEX_SAVE");
        if (!p.Load(GlobalConfigPath(), save ? std::string(save) + ".settings.cfg" : ""))
            fprintf(stderr, "[playback] could not read settings: %s\n", p.path.c_str());
        if (const char* mode = getenv("FULLDEX_FAST_BUTTON")) p.fastButtonToggle = !strcmp(mode, "toggle");
        return p;
    }();
    static const bool flushOnExit = (std::atexit([] { playback.Flush(); }), true);
    (void)flushOnExit;
    return playback;
}

// Only the final gain crosses to the audio thread. The game sequencer keeps
// running even when silent, so returning to normal speed needs no buffer reset.
inline std::atomic<int> gain{100};
}
