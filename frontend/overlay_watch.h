#pragma once
// BATTLE BY ITS OVERLAY (an idea from 1Screen Convert by rob-nrv): whether the game's battle overlay is in memory,
// from a few words of the player's own ROM's overlay compared with RAM where it loads. FuncWatch knows a battle by
// its functions' addresses (data/funcs/<code>.txt), which a ROM hack can move; the overlay is found in the hack itself,
// so its battles are known too. Used only when the battle function's address doesn't match (main.cpp).

#include "ndsoverlays.h"
#include "NDS.h"
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

class OverlayWatch
{
public:
    // The battle overlay of a DS game by its code: Black/White 93, Black 2/White 2 167, Platinum 16; -1 none.
    static int BattleOverlay(const std::string& code)
    {
        const std::string g = code.substr(0, 3);
        if (g == "IRE" || g == "IRD") return 167;
        if (g == "IRB" || g == "IRA") return 93;
        if (g == "CPU") return 16;
        return -1;
    }
    bool Init(const std::string& romPath, int id)
    {
        sig.clear();
        if (id < 0) return false;
        NdsOverlays rom;
        const NdsOverlays::Overlay* ov = rom.Open(romPath) ? rom.Get((uint32_t)id) : nullptr;
        if (!ov || ov->data.size() < 1024) return false;
        // (Eight words spread over it, none zero: zero is what free memory holds.)
        for (int i = 1; i <= 12 && sig.size() < 8; i++)
        {
            const size_t off = (ov->data.size() * i / 14) & ~(size_t)3;
            uint32_t w;
            memcpy(&w, &ov->data[off], 4);
            if (w != 0 && w != 0xFFFFFFFFu) sig.push_back({ ov->ram + (uint32_t)off, w });
        }
        if (sig.size() < 6) sig.clear();
        return !sig.empty();
    }
    bool Ready() const { return !sig.empty(); }
    bool Loaded(melonDS::NDS& nds) const
    {
        if (sig.empty()) return false;
        for (const auto& s : sig)
        {
            uint32_t v;
            memcpy(&v, &nds.MainRAM[s.first & nds.MainRAMMask], 4);
            if (v != s.second) return false;
        }
        return true;
    }

private:
    std::vector<std::pair<uint32_t, uint32_t>> sig;
};
