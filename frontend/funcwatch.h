// Which of a game's functions ran recently, for games that are not recompiled (Pokemon Black 2,
// from the pokebw2 decompilation's function map; see tools/bw2/funcmap.py). It plays the part
// ssrecomp's recompiler probes play for SoulSilver, on melonDS's interpreter or its JIT: the
// core reports jumps into (interpreter) and blocks starting at (JIT) addresses marked in a
// bitmap of function starts (melonDS/src/SsrWatch.h).
//
// Many overlays are loaded at the same addresses, so a function in an overlay counts as entered
// only when the first bytes in memory are its own. A table made without a ROM (the one built
// into the Switch's program) has ? for them, and they are read from the player's ROM
// (FillFirstBytes).
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "ndsoverlays.h"

#ifndef FULLDEX_NO_MELONDS // (the native build has no melonDS: LoadNames and Entered there)
#include "ARM.h"
#include "NDS.h"
#include "SsrWatch.h"
#endif

class FuncWatch
{
public:
    struct Func
    {
        uint32_t addr;
        bool thumb;
        bool check;      // compare the first bytes (overlay functions)
        bool pending;    // those bytes still to be read from the ROM (? in the table)
        uint32_t first;  // those bytes, as a little-endian word
        std::string module;
        std::string name;
        int alias = -1;  // the function that runs when this one does (AddAlias), or -1
    };

    bool Load(const std::string& path)
    {
        std::ifstream f(path);
        std::string line;
        while (std::getline(f, line))
        {
            const size_t begin = line.find_first_not_of(" \t\r");
            if (begin == std::string::npos || line[begin] == '#') continue;
            std::istringstream ss(line);
            std::string addr, kind, module, first, name;
            if (!(ss >> addr >> kind >> module >> first >> name)) continue;
            if (first != "-" && first != "?" &&
                (first.size() != 8 || first.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)) continue;
            Func fn;
            fn.addr = (uint32_t)strtoul(addr.c_str(), nullptr, 16);
            fn.thumb = kind == "t";
            fn.check = first != "-";
            fn.pending = first == "?";
            fn.first = 0;
            if (fn.check && !fn.pending)
                for (int i = 0; i < 4; i++)
                    fn.first |= (uint32_t)strtoul(first.substr(i * 2, 2).c_str(), nullptr, 16) << (i * 8);
            fn.module = module;
            fn.name = name;
            if (fn.addr < Base || fn.addr >= End) continue; // outside the watched range
            Funcs.push_back(fn);
        }
        Last.assign(Funcs.size(), 0);
        Bitmap.assign(((End - Base) >> 1) / 8 + 1, 0);
        for (size_t i = 0; i < Funcs.size(); i++)
        {
            const uint32_t a = Funcs[i].addr;
            const uint32_t bit = (a - Base) >> 1;
            Bitmap[bit >> 3] |= 1 << (bit & 7);
            ByAddr[a].push_back((int)i);
            ByName.emplace(Funcs[i].name, (int)i);
        }
        fprintf(stderr, "[funcwatch] %zu functions from %s\n", Funcs.size(), path.c_str());
        return !Funcs.empty() && FillFirstBytes(RomPath);
    }

    // The ROM whose overlays FillFirstBytes reads, when Load finds a table that needs it.
    static inline std::string RomPath;

    // Reads the first bytes the table left to the ROM (?) from the player's ROM: the overlay is
    // taken from the module's name (ovNNN). False when a ROM was needed and could not be read.
    // (Load does this, from RomPath.)
    bool FillFirstBytes(const std::string& romPath)
    {
        size_t pending = 0, filled = 0;
        for (const Func& fn : Funcs) pending += fn.pending;
        if (!pending) return true;
        NdsOverlays rom;
        if (!rom.Open(romPath))
        {
            fprintf(stderr, "[funcwatch] could not read the overlays of %s\n", romPath.c_str());
            return false;
        }
        for (Func& fn : Funcs)
        {
            if (!fn.pending) continue;
            fn.pending = false;
            // (A function the ROM's overlay does not reach is not checked, as funcmap.py writes -.)
            fn.check = false;
            if (fn.module.size() < 3 || fn.module.compare(0, 2, "ov") != 0) continue;
            char* end = nullptr;
            const unsigned long id = strtoul(fn.module.c_str() + 2, &end, 10);
            if (!end || *end) continue;
            const NdsOverlays::Overlay* ov = rom.Get((uint32_t)id);
            if (!ov || fn.addr < ov->ram || fn.addr - ov->ram + 4 > ov->data.size()) continue;
            memcpy(&fn.first, &ov->data[fn.addr - ov->ram], 4);
            fn.check = true;
            filled++;
        }
        fprintf(stderr, "[funcwatch] first bytes of %zu of %zu overlay functions from %s\n", filled, pending, romPath.c_str());
        return true;
    }

    // Moves function `name` to where the player's ROM has it, for a ROM hack that rewrote its
    // overlay (frontend/bw2_relocate.h): its address, whether it is Thumb code, and its first
    // bytes there. Before Attach. False when the name is not in the table or the address is
    // outside the watched range.
    bool Relocate(const std::string& name, uint32_t addr, bool thumb, uint32_t first)
    {
        auto named = ByName.find(name);
        if (named == ByName.end() || addr < Base || addr >= End) return false;
        const int i = named->second;
        Func& fn = Funcs[i];
        auto old = ByAddr.find(fn.addr);
        if (old != ByAddr.end())
        {
            old->second.erase(std::remove(old->second.begin(), old->second.end(), i), old->second.end());
            if (old->second.empty())
            {
                // (Another function at the old address, in another overlay, keeps its mark.)
                const uint32_t bit = (fn.addr - Base) >> 1;
                Bitmap[bit >> 3] &= (uint8_t)~(1 << (bit & 7));
                ByAddr.erase(old);
            }
        }
        fn.addr = addr;
        fn.thumb = thumb;
        fn.check = true;
        fn.pending = false;
        fn.first = first;
        const uint32_t bit = (addr - Base) >> 1;
        Bitmap[bit >> 3] |= 1 << (bit & 7);
        ByAddr[addr].push_back(i);
        return true;
    }

    // Watches one more function as `name`: entering it counts as entering `name` (Ran, LastFrame,
    // AddOnEnter). For a ROM hack that put a page of a screen in an overlay of its own, loaded where
    // the screen's is and run by the same process (frontend/bw2_relocate.h): its address, whether it
    // is Thumb code, its first bytes, and the module it is in (its name in Dump: name@module). Before
    // Attach. False when the name is not in the table or the address is outside the watched range.
    bool AddAlias(const std::string& name, uint32_t addr, bool thumb, uint32_t first, const std::string& module)
    {
        const int target = Find(name);
        if (target < 0 || addr < Base || addr >= End) return false;
        Func fn;
        fn.addr = addr;
        fn.thumb = thumb;
        fn.check = true;
        fn.pending = false;
        fn.first = first;
        fn.module = module;
        fn.name = name + "@" + module;
        fn.alias = target;
        const int i = (int)Funcs.size();
        Funcs.push_back(fn);
        Last.push_back(0);
        const uint32_t bit = (addr - Base) >> 1;
        Bitmap[bit >> 3] |= 1 << (bit & 7);
        ByAddr[addr].push_back(i);
        ByName.emplace(fn.name, i);
        return true;
    }

    // Watches the functions named; with no names, every function in the table (for
    // --trace-funcs, which costs more). With the JIT only these become block boundaries, so it
    // keeps its optimisations elsewhere.
#ifndef FULLDEX_NO_MELONDS // (the native build has no melonDS: LoadNames and Entered there)
    void Attach(melonDS::NDS& nds, const std::vector<std::string>& names)
    {
        Nds = &nds;
        const std::vector<uint8_t>* bitmap = &Bitmap;
        if (!names.empty())
        {
            JitBitmap.assign(Bitmap.size(), 0);
            size_t n = 0;
            std::vector<char> named(Funcs.size(), 0);
            auto mark = [&](size_t f) {
                const uint32_t bit = (Funcs[f].addr - Base) >> 1;
                JitBitmap[bit >> 3] |= 1 << (bit & 7);
                n++;
            };
            for (const std::string& name : names)
            {
                auto range = ByName.equal_range(name);
                for (auto it = range.first; it != range.second; ++it)
                {
                    named[it->second] = 1;
                    mark(it->second);
                }
            }
            // (And the functions that count as them: AddAlias.)
            for (size_t f = 0; f < Funcs.size(); f++)
                if (Funcs[f].alias >= 0 && named[Funcs[f].alias] && !named[f]) mark(f);
            bitmap = &JitBitmap;
            fprintf(stderr, "[funcwatch] watching %zu functions\n", n);
        }
        else
            fprintf(stderr, "[funcwatch] watching all %zu functions\n", Funcs.size());
        melonDS::SsrWatch.Bitmap = bitmap->data();
        melonDS::SsrWatch.Base = Base;
        melonDS::SsrWatch.End = End;
        melonDS::SsrWatch.Hook = &FuncWatch::JitHook;
        melonDS::SsrWatch.User = this;
    }
#endif

    void NextFrame() { Frame++; }
    uint32_t CurrentFrame() const { return Frame; }

    int Find(const std::string& name) const
    {
        auto it = ByName.find(name);
        return it == ByName.end() ? -1 : it->second;
    }
    // True if the function was entered within the last `frames` frames (0: this frame only).
    bool Ran(int f, unsigned frames) const { return f >= 0 && Last[f] && Last[f] + frames >= Frame; }
    bool Ran(const std::string& name, unsigned frames) const { return Ran(Find(name), frames); }
    uint32_t LastFrame(int f) const { return f >= 0 ? Last[f] : 0; }
    const Func& Get(int f) const { return Funcs[f]; }
    size_t Count() const { return Funcs.size(); }

    // The native build (eidos's host/fdx_view.cpp), which has no emulator to watch: the functions known by name only,
    // in the module's order, and their entries told each frame (Entered) by the module.
    void LoadNames(const std::vector<std::string>& names)
    {
        Funcs.clear();
        ByName.clear();
        for (const std::string& n : names)
        {
            Func fn = {};
            fn.name = n;
            ByName.emplace(n, (int)Funcs.size());
            Funcs.push_back(fn);
        }
        Last.assign(Funcs.size(), 0);
    }
    void Entered(int f) { if (f >= 0 && f < (int)Last.size()) Last[f] = Frame; }

    // Writes "module name" for every function entered in the last `frames` frames.
    void Dump(const std::string& path, unsigned frames) const
    {
        std::ofstream out(path);
        for (size_t i = 0; i < Funcs.size(); i++)
            if (Last[i] && Last[i] + frames >= Frame) out << Funcs[i].module << " " << Funcs[i].name << "\n";
    }

private:
    // Main RAM and the ITCM below it, where the game's code runs.
    static constexpr uint32_t Base = 0x01FF8000, End = 0x02400000;

    static void JitHook(void* user, uint32_t addr, bool thumb) { static_cast<FuncWatch*>(user)->Hit(addr, thumb); }

    void Hit(uint32_t addr, bool thumb)
    {
        auto it = ByAddr.find(addr);
        if (it == ByAddr.end()) return;
        for (int i : it->second)
        {
            const Func& fn = Funcs[i];
            if (fn.thumb != thumb) continue;
            if (fn.check)
            {
                if (addr < 0x02000000) continue;
#ifndef FULLDEX_NO_MELONDS // (the native build has no melonDS: LoadNames and Entered there)
                uint32_t mem;
                memcpy(&mem, &Nds->MainRAM[addr & Nds->MainRAMMask], 4);
                if (mem != fn.first) continue;
#endif
            }
            Last[i] = Frame;
            if (fn.alias >= 0) Last[fn.alias] = Frame;
            for (const Enter& e : Enters)
                if (e.func == i || (fn.alias >= 0 && e.func == fn.alias)) e.fn(e.user);
        }
    }

public:
    // `fn` is called at once, from the emulated processor, whenever function `f` is entered,
    // before its first instruction (what Black 2's wider map needs, frontend/bw2map.h). The
    // function must also be among those watched.
    void AddOnEnter(int f, void (*fn)(void*), void* user)
    {
        if (f >= 0) Enters.push_back({ f, fn, user });
    }

private:
    struct Enter { int func; void (*fn)(void*); void* user; };
    std::vector<Enter> Enters;

    std::vector<Func> Funcs;
    std::vector<uint32_t> Last;
    std::vector<uint8_t> Bitmap, JitBitmap;
    std::unordered_map<uint32_t, std::vector<int>> ByAddr;
    std::unordered_multimap<std::string, int> ByName;
#ifndef FULLDEX_NO_MELONDS // (the native build has no melonDS: LoadNames and Entered there)
    melonDS::NDS* Nds = nullptr;
#endif
    uint32_t Frame = 1;
};
