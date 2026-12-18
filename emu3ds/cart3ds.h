// FullDex 3DS emulator: what the field tools need from the player's own cart image (a decrypted .3ds / .cci, or a .cxi),
// read once: each species' level-up moves (RELEARN), which machines it can use (TMs from the bag) and the machines' moves
// from the game's code. After PokeDaisy 1.7.2-beta.1's RomFs / Gen6Text.garcFiles / Gen6Dex / Gen6Code (GPL-3.0): the
// NCSD's first NCCH, its RomFS (IVFC level 3) files by path, GARC archives' files, and its ExeFS's .code (BLZ-packed or
// not) searched for the machines' list by its contents.
#pragma once
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>
#include <map>
#include <filesystem>
#include "icons3ds_tables.h"
#include "item_icons3ds.h"

namespace Cart3ds
{
inline uint32_t U32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
inline uint16_t U16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }

enum Family { F_NONE, F_XY, F_ORAS, F_SM };
inline Family FamilyOf(uint64_t id)
{
    switch (id)
    {
    case 0x0004000000055D00ull: case 0x0004000000055E00ull: return F_XY;
    case 0x000400000011C400ull: case 0x000400000011C500ull: return F_ORAS;
    case 0x0004000000164800ull: case 0x0004000000175E00ull: case 0x00040000001B5000ull: case 0x00040000001B5100ull: return F_SM;
    default: return F_NONE;
    }
}

struct Image
{
    std::ifstream f;
    uint64_t ncch = 0, level3 = 0, data = 0;
    std::vector<uint8_t> dirs, files;
    bool ok = false;
    std::vector<uint8_t> Read(uint64_t at, size_t n)
    {
        std::vector<uint8_t> b(n);
        f.clear();
        f.seekg((std::streamoff)at);
        if (!f.read((char*)b.data(), (std::streamsize)n)) b.clear();
        return b;
    }
    bool Open(const std::string& path)
    {
        f.open(std::filesystem::u8path(path), std::ios::binary);
        if (!f) return false;
        std::vector<uint8_t> h = Read(0, 0x200);
        if (h.size() < 0x200) return false;
        const bool bare = !memcmp(&h[0x100], "NCCH", 4);
        if (!bare && memcmp(&h[0x100], "NCSD", 4)) return false;
        ncch = bare ? 0 : (uint64_t)U32(&h[0x120]) * 0x200;
        std::vector<uint8_t> n = Read(ncch, 0x200);
        if (n.size() < 0x200 || memcmp(&n[0x100], "NCCH", 4)) return false;
        const uint64_t romfs = ncch + (uint64_t)U32(&n[0x1B0]) * 0x200;
        std::vector<uint8_t> iv = Read(romfs, 0x60);
        if (iv.size() < 0x60 || memcmp(iv.data(), "IVFC", 4)) return false;
        const uint64_t master = U32(&iv[8]), block = 1ull << U32(&iv[0x4C]);
        level3 = romfs + (0x60 + master + block - 1) / block * block;
        std::vector<uint8_t> l3 = Read(level3, 0x28);
        if (l3.size() < 0x28) return false;
        dirs = Read(level3 + U32(&l3[0x0C]), U32(&l3[0x10]));
        files = Read(level3 + U32(&l3[0x1C]), U32(&l3[0x20]));
        data = level3 + U32(&l3[0x24]);
        ok = !dirs.empty() && !files.empty();
        return ok;
    }
    static std::string Name(const std::vector<uint8_t>& meta, uint32_t o, uint32_t lenOff)
    {
        const uint32_t len = U32(&meta[o + lenOff]);
        std::string s;
        for (uint32_t i = 0; i + 1 < len && o + lenOff + 4 + i + 1 < meta.size(); i += 2) s += (char)meta[o + lenOff + 4 + i];
        return s;
    }
    // (a RomFS file by its path, "a/0/1/7", whole)
    std::vector<uint8_t> File(const std::string& path)
    {
        if (!ok) return {};
        uint32_t dir = 0;
        size_t from = 0;
        while (true)
        {
            const size_t slash = path.find('/', from);
            const std::string part = path.substr(from, slash == std::string::npos ? std::string::npos : slash - from);
            if (slash == std::string::npos)
            {
                for (uint32_t file = U32(&dirs[dir + 0x0C]); file != 0xFFFFFFFF; file = U32(&files[file + 0x04]))
                    if (Name(files, file, 0x1C) == part)
                    {
                        uint64_t off = U32(&files[file + 0x08]) | ((uint64_t)U32(&files[file + 0x0C]) << 32);
                        uint64_t size = U32(&files[file + 0x10]) | ((uint64_t)U32(&files[file + 0x14]) << 32);
                        if (size > 64u * 1024 * 1024) return {};
                        return Read(data + off, (size_t)size);
                    }
                return {};
            }
            uint32_t child = U32(&dirs[dir + 0x08]);
            while (child != 0xFFFFFFFF && Name(dirs, child, 0x14) != part) child = U32(&dirs[child + 0x04]);
            if (child == 0xFFFFFFFF) return {};
            dir = child;
            from = slash + 1;
        }
    }
    // (the ExeFS's .code, unpacked when its extended header says it's packed)
    std::vector<uint8_t> Code()
    {
        std::vector<uint8_t> n = Read(ncch, 0x400);
        if (n.size() < 0x400) return {};
        const bool packed = (n[0x200 + 0x0D] & 1) != 0;
        const uint64_t exefs = ncch + (uint64_t)U32(&n[0x1A0]) * 0x200;
        std::vector<uint8_t> h = Read(exefs, 0x200);
        if (h.size() < 0x200) return {};
        for (int i = 0; i < 10; i++)
            if (!memcmp(&h[i * 16], ".code", 6))
            {
                std::vector<uint8_t> c = Read(exefs + 0x200 + U32(&h[i * 16 + 8]), U32(&h[i * 16 + 12]));
                return packed ? Unpack(c) : c;
            }
        return {};
    }
    // (the backward LZ the 3DS packs code with)
    static std::vector<uint8_t> Unpack(std::vector<uint8_t> in)
    {
        if (in.size() < 8) return {};
        const uint32_t n = (uint32_t)in.size();
        const uint32_t topBottom = U32(&in[n - 8]), add = U32(&in[n - 4]);
        std::vector<uint8_t> out(in);
        out.resize((size_t)n + add);
        uint32_t src = n - (topBottom >> 24), dst = n + add;
        const uint32_t end = n - (topBottom & 0xFFFFFF);
        while (src > end)
        {
            uint8_t flags = out[--src];
            for (int i = 0; i < 8 && src > end; i++, flags <<= 1)
            {
                if (flags & 0x80)
                {
                    src -= 2;
                    const uint32_t v = out[src] | (out[src + 1] << 8);
                    uint32_t len = (v >> 12) + 3;
                    const uint32_t disp = (v & 0xFFF) + 3;
                    while (len-- && dst > 0) { out[dst - 1] = out[dst - 1 + disp]; dst--; }
                }
                else out[--dst] = out[--src];
            }
        }
        return out;
    }
};

// (a GARC's files: each entry's first sub-file)
inline std::vector<std::vector<uint8_t>> Garc(const std::vector<uint8_t>& b)
{
    std::vector<std::vector<uint8_t>> out;
    if (b.size() < 0x1C || memcmp(b.data(), "CRAG", 4)) return out;
    const uint32_t dataOff = U32(&b[0x10]);
    uint32_t o = U32(&b[4]);
    if (o + 8 > b.size() || memcmp(&b[o], "OTAF", 4)) return out;
    o += U32(&b[o + 4]);
    if (o + 12 > b.size() || memcmp(&b[o], "BTAF", 4)) return out;
    const uint32_t count = U32(&b[o + 8]);
    uint32_t p = o + 12;
    for (uint32_t i = 0; i < count && p + 4 <= b.size(); i++)
    {
        const uint32_t bits = U32(&b[p]); p += 4;
        bool first = true;
        std::vector<uint8_t> f;
        for (int bit = 0; bit < 32; bit++)
            if ((bits >> bit) & 1)
            {
                if (p + 12 > b.size()) return out;
                const uint32_t s = U32(&b[p]), e = U32(&b[p + 4]);
                if (first && e >= s && (uint64_t)dataOff + e <= b.size()) f.assign(b.begin() + dataOff + s, b.begin() + dataOff + e);
                first = false;
                p += 12;
            }
        out.push_back(f);
    }
    return out;
}

struct LevelMove { int move, level; };
struct Data
{
    bool tried = false, ok = false;
    Family family = F_NONE;
    std::vector<std::vector<uint8_t>> personal;   // (a record each: species, then forms)
    std::vector<std::vector<LevelMove>> levelUp; // (by the personal records' numbering)
    std::vector<int> machines;                    // (machine index -> move: TM01.. then the HMs, the personal bits' order)
    std::vector<uint8_t> moveTypes;               // (each move's type, the games' numbers: 0 Normal .. 17 Fairy; 0xFF unknown)
    std::vector<std::vector<uint8_t>> icons;      // (the box icons, packed as the cart keeps them: Icon() unpacks one)
    std::vector<std::vector<uint8_t>> itemIcons;  // (the items' icons, packed as the cart keeps them: ItemIcon() unpacks one)
    bool ultra = false;                           // (Ultra Sun / Ultra Moon: their own icons' order)
};

inline Data& Get() { static Data d; return d; }

// (the personal record of a species in a form: forms past the first are counted from the record's +0x1C)
inline int PersonalIndex(const Data& d, int species, int form)
{
    if (species <= 0 || species >= (int)d.personal.size()) return -1;
    const std::vector<uint8_t>& r = d.personal[species];
    if (form <= 0 || r.size() < 0x22) return species;
    const int first = U16(&r[0x1C]), count = r[0x20];
    return first && form < count && first + form - 1 < (int)d.personal.size() ? first + form - 1 : species;
}

inline const Data& Load(const std::string& rom, uint64_t titleId)
{
    Data& d = Get();
    if (d.tried) return d;
    d.tried = true;
    d.family = FamilyOf(titleId);
    if (d.family == F_NONE) return d;
    Image img;
    if (!img.Open(rom)) return d;
    const char* personal = d.family == F_XY ? "a/2/1/8" : d.family == F_ORAS ? "a/1/9/5" : "a/0/1/7";
    const char* levels = d.family == F_XY ? "a/2/1/4" : d.family == F_ORAS ? "a/1/9/1" : "a/0/1/3";
    d.personal = Garc(img.File(personal));
    for (const auto& f : Garc(img.File(levels)))
    {
        std::vector<LevelMove> l;
        for (size_t o = 0; o + 4 <= f.size(); o += 4)
        {
            const int m = U16(&f[o]), lv = U16(&f[o + 2]);
            if (m == 0xFFFF) break;
            l.push_back({ m, lv });
        }
        d.levelUp.push_back(l);
    }
    // (the machines' moves in the code: TM02 to TM06 are the same five moves in all three families)
    const std::vector<uint8_t> code = img.Code();
    const int count = d.family == F_XY ? 105 : d.family == F_ORAS ? 107 : 100;
    for (size_t o = 0; o + 2 * count <= code.size() && d.machines.empty(); o += 2)
        if (U16(&code[o + 2]) == 337 && U16(&code[o + 4]) == 473 && U16(&code[o + 6]) == 347 && U16(&code[o + 8]) == 46 && U16(&code[o + 10]) == 92)
        {
            std::vector<int> raw;
            bool good = true;
            for (int i = 0; i < count; i++) { const int m = U16(&code[o + 2 * i]); good = good && m >= 1 && m <= 1000; raw.push_back(m); }
            if (!good) continue;
            // (the code lists them in the items' order; the personal records' bits go every TM, then the HMs)
            auto part = [&](int a, int b) { return std::vector<int>(raw.begin() + a, raw.begin() + b); };
            std::vector<int> m;
            auto add = [&](const std::vector<int>& v) { m.insert(m.end(), v.begin(), v.end()); };
            if (d.family == F_XY) { add(part(0, 92)); add(part(97, 105)); add(part(92, 97)); }
            else if (d.family == F_ORAS) { add(part(0, 92)); add(part(98, 106)); add(part(92, 98)); add(part(106, 107)); }
            else m = raw;
            d.machines = m;
        }
    // (each move's type, its record's first byte: X / Y a file a move; Omega Ruby / Alpha Sapphire and Sun / Moon one
    // packed file, "WD", its count and then where each record starts)
    if (d.family == F_XY) for (const auto& f : Garc(img.File("a/2/1/2"))) d.moveTypes.push_back(f.empty() ? 0xFF : f[0]);
    else
    {
        const auto g = Garc(img.File(d.family == F_ORAS ? "a/1/8/9" : "a/0/1/1"));
        if (!g.empty() && g[0].size() > 8 && g[0][0] == 'W' && g[0][1] == 'D')
        {
            const std::vector<uint8_t>& w = g[0];
            const int n = U16(&w[2]);
            for (int i = 0; i < n && 8 + 4 * i <= (int)w.size(); i++) { const uint32_t o = U32(&w[4 + 4 * i]); d.moveTypes.push_back(o < w.size() ? w[o] : 0xFF); }
        }
    }
    d.ultra = titleId == 0x00040000001B5000ull || titleId == 0x00040000001B5100ull;
    d.icons = Garc(img.File(d.family == F_XY ? "a/0/9/3" : d.family == F_ORAS ? "a/0/9/1" : "a/0/6/2"));
    d.itemIcons = Garc(img.File(d.family == F_XY ? "a/0/9/4" : d.family == F_ORAS ? "a/0/9/2" : "a/0/6/1"));
    d.ok = d.personal.size() > 700 && !d.levelUp.empty();
    return d;
}

// (the bag item of machine i, 0 = TM01: TM01-92 328.., TM93-95 618.., TM96-100 690.., the HMs 420.., Omega Ruby /
// Alpha Sapphire's HM07 737); -1 = none
inline int MachineOfItem(int item, Family f)
{
    if (item >= 328 && item < 420) return item - 328;
    if (item >= 618 && item <= 620) return 92 + item - 618;
    if (item >= 690 && item <= 694) return 95 + item - 690;
    if (f != F_SM && item >= 420 && item <= 425) return 100 + item - 420;
    if (f == F_ORAS && item == 737) return 106;
    return -1;
}
inline bool CanLearnMachine(const Data& d, int species, int form, int machine)
{
    const int i = PersonalIndex(d, species, form);
    if (i < 0 || machine < 0) return false;
    const std::vector<uint8_t>& r = d.personal[i];
    return r.size() >= 0x28 + 16 && ((r[0x28 + machine / 8] >> (machine % 8)) & 1);
}
// (the HMs' moves, which a Pokemon can't forget for a new one: none in Sun / Moon)
inline bool IsHm(Family f, int move)
{
    if (f == F_SM) return false;
    if (move == 15 || move == 19 || move == 57 || move == 70 || move == 127) return true;
    return f == F_ORAS && (move == 249 || move == 291);
}
// ---- the places' names (NUZLOCKE's areas): the cart's own text in FullDex's language, and each zone's place
inline std::vector<uint8_t> Lz11(const std::vector<uint8_t>& in)
{
    if (in.size() < 4 || in[0] != 0x11) return in;
    size_t size = in[1] | (in[2] << 8) | (in[3] << 16), p = 4;
    if (!size && in.size() >= 8) { size = U32(&in[4]); p = 8; }
    std::vector<uint8_t> out;
    out.reserve(size);
    while (out.size() < size && p < in.size())
    {
        uint8_t flags = in[p++];
        for (int i = 0; i < 8 && out.size() < size && p < in.size(); i++, flags <<= 1)
        {
            if (!(flags & 0x80)) { out.push_back(in[p++]); continue; }
            if (p + 1 >= in.size()) return {};
            const int b1 = in[p], ind = b1 >> 4;
            size_t len, disp;
            if (ind == 0) { if (p + 2 >= in.size()) return {}; len = (((b1 & 0xF) << 4) | (in[p + 1] >> 4)) + 0x11; disp = (((in[p + 1] & 0xF) << 8) | in[p + 2]) + 1; p += 3; }
            else if (ind == 1) { if (p + 3 >= in.size()) return {}; len = (((b1 & 0xF) << 12) | (in[p + 1] << 4) | (in[p + 2] >> 4)) + 0x111; disp = (((in[p + 2] & 0xF) << 8) | in[p + 3]) + 1; p += 4; }
            else { len = ind + 1; disp = (((b1 & 0xF) << 8) | in[p + 1]) + 1; p += 2; }
            if (disp > out.size()) return {};
            for (size_t k = 0; k < len && out.size() < size; k++) out.push_back(out[out.size() - disp]);
        }
    }
    return out;
}
// ---- a Pokemon's box icon from the cart, 40 x 40 ARGB (the 40 x 30 picture in the middle, so a square draws it
// unstretched; empty: none). X / Y and Omega Ruby / Alpha Sapphire keep them
// as CLIM images of 16 or 256 colours (a count, then the colours, then the pixels in 8 x 8 tiles, Z-ordered); Sun / Moon
// as FLIM images, 64 x 32 colours turned a quarter, the icon at (12, 1). Which file is which: icons3ds_tables.h.
inline int IconFile(const Data& d, int species, int form, bool female, bool egg)
{
    using namespace Icons3dsTables;
    const Entry* t = d.family == F_XY ? kXY : d.family == F_ORAS ? kORAS : d.ultra ? kUSUM : kSM;
    const int n = d.family == F_XY ? kXYCount : d.family == F_ORAS ? kORASCount : d.ultra ? kUSUMCount : kSMCount;
    if (d.family == F_NONE) return -1;
    if (egg) return d.family == F_XY ? kXYEgg : d.family == F_ORAS ? kORASEgg : d.ultra ? kUSUMEgg : kSMEgg;
    int base = -1, same = -1;
    for (int i = 0; i < n; i++)
    {
        if (t[i].species != species) continue;
        if (t[i].form == form && t[i].female == (female ? 1 : 0)) return t[i].file;
        if (t[i].form == form && !t[i].female) same = t[i].file;
        if (t[i].form == 0 && !t[i].female) base = t[i].file;
    }
    return same >= 0 ? same : base;
}
inline std::vector<uint32_t> Icon(const Data& d, int species, int form, bool female, bool egg)
{
    const int f = IconFile(d, species, form, female, egg);
    if (f < 0 || f >= (int)d.icons.size()) return {};
    const std::vector<uint8_t> b = Lz11(d.icons[f]);
    if (b.size() < 0x40) return {};
    auto c5551 = [](uint16_t v) -> uint32_t
    {
        if (!(v & 1)) return 0;
        const uint32_t r = ((v >> 11) & 31) * 255 / 31, g = ((v >> 6) & 31) * 255 / 31, bl = ((v >> 1) & 31) * 255 / 31;
        return 0xFF000000u | r << 16 | g << 8 | bl;
    };
    auto tiled = [](int x, int y, int w) { int m = 0; for (int k = 0; k < 3; k++) m |= ((x >> k) & 1) << (2 * k) | ((y >> k) & 1) << (2 * k + 1); return ((y / 8) * (w / 8) + x / 8) * 64 + m; };
    std::vector<uint32_t> out(40 * 40, 0);
    const char* tail = (const char*)&b[b.size() - 0x28];
    if (!memcmp(tail, "CLIM", 4))
    {
        const int count = U16(&b[2]);
        if (U16(&b[0]) != 2 || count < 1 || count > 256 || 4 + 2 * count + 2048 > (int)b.size()) return {};
        const int start = 4 + 2 * count;
        for (int y = 0; y < 30; y++)
            for (int x = 0; x < 40; x++)
            {
                const int i = tiled(x, y, 64);
                int v = count <= 16 ? (i & 1 ? b[start + i / 2] & 15 : b[start + i / 2] >> 4) : b[start + i];
                if (v >= count) v = count - 1;
                out[(y + 5) * 40 + x] = c5551(U16(&b[4 + 2 * v]));
            }
        return out;
    }
    if (!memcmp(tail, "FLIM", 4) && b.size() >= 4096)
    {
        // (stored 32 wide and 64 high, a quarter turned: the picture's (x, y) is the stored column 31 - y, row x)
        for (int y = 0; y < 30; y++)
            for (int x = 0; x < 40; x++)
            {
                const int sx = 31 - (y + 1), sy = x + 12;
                out[(y + 5) * 40 + x] = c5551(U16(&b[2 * tiled(sx, sy, 32)]));
            }
        return out;
    }
    return {};
}
// ---- an item's icon from the cart, 32 x 32 ARGB (empty: none). X / Y and Omega Ruby / Alpha Sapphire keep them as
// CLIM images of 16 or 256 colours, 32 x 32 in 8 x 8 tiles; Sun / Moon as FLIM images, 32 x 32 colours turned a quarter.
// A machine (moveType >= 0) shows its move's type's disc, as the games' bags do (hm: an HM's).
inline std::vector<uint32_t> ItemIcon(const Data& d, int item, int moveType = -1, bool hm = false)
{
    using namespace ItemIcons3ds;
    if (d.family == F_NONE) return {};
    const bool xy = d.family == F_XY, oras = d.family == F_ORAS, us = d.family == F_SM && d.ultra;
    int f = -1;
    if (moveType >= 0 && moveType < 18)
        f = (hm ? (xy ? kXYHm : oras ? kORASHm : us ? kUSUMHm : kSMHm) : (xy ? kXYTm : oras ? kORASTm : us ? kUSUMTm : kSMTm))[moveType];
    else
    {
        const uint16_t* t = xy ? kXY : oras ? kORAS : us ? kUSUM : kSM;
        const int n = xy ? kXYCount : oras ? kORASCount : us ? kUSUMCount : kSMCount;
        if (item > 0 && item < n && t[item] != 0xFFFF) f = t[item];
    }
    if (f < 0 || f >= (int)d.itemIcons.size()) return {};
    const std::vector<uint8_t> b = Lz11(d.itemIcons[f]);
    if (b.size() < 0x40) return {};
    auto c5551 = [](uint16_t v) -> uint32_t
    {
        if (!(v & 1)) return 0;
        const uint32_t r = ((v >> 11) & 31) * 255 / 31, g = ((v >> 6) & 31) * 255 / 31, bl = ((v >> 1) & 31) * 255 / 31;
        return 0xFF000000u | r << 16 | g << 8 | bl;
    };
    auto tiled = [](int x, int y) { int m = 0; for (int k = 0; k < 3; k++) m |= ((x >> k) & 1) << (2 * k) | ((y >> k) & 1) << (2 * k + 1); return ((y / 8) * 4 + x / 8) * 64 + m; };
    std::vector<uint32_t> out(32 * 32, 0);
    const char* tail = (const char*)&b[b.size() - 0x28];
    if (!memcmp(tail, "CLIM", 4))
    {
        const int count = U16(&b[2]);
        if (U16(&b[0]) != 2 || count < 1 || count > 256 || 4 + 2 * count + (count <= 16 ? 512 : 1024) > (int)b.size()) return {};
        const int start = 4 + 2 * count;
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++)
            {
                const int i = tiled(x, y);
                int v = count <= 16 ? (i & 1 ? b[start + i / 2] & 15 : b[start + i / 2] >> 4) : b[start + i];
                if (v >= count) v = count - 1;
                out[y * 32 + x] = c5551(U16(&b[4 + 2 * v]));
            }
        return out;
    }
    if (!memcmp(tail, "FLIM", 4) && b.size() >= 2048)
    {
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) out[y * 32 + x] = c5551(U16(&b[2 * tiled(31 - y, x)]));
        return out;
    }
    return {};
}
// (a Gen 6 / 7 text file's lines, UTF-8; the game's variables left out)
inline std::vector<std::string> TextLines(const std::vector<uint8_t>& f)
{
    std::vector<std::string> out;
    if (f.size() < 0x10) return out;
    const int lines = U16(&f[2]);
    const uint32_t base = U32(&f[0x0C]);
    uint16_t key = 0x7C89;
    for (int i = 0; i < lines; i++)
    {
        if (base + 8 + i * 8 + 2 > f.size()) break;
        const uint32_t off = U32(&f[base + 4 + i * 8]);
        const int len = U16(&f[base + 8 + i * 8]);
        std::string s;
        uint16_t k = key;
        bool skip = false;
        int skipN = 0;
        for (int j = 0; j < len && base + off + j * 2 + 1 < f.size(); j++)
        {
            const uint32_t c = U16(&f[base + off + j * 2]) ^ k;
            k = (uint16_t)((k << 3) | (k >> 13));
            if (skipN > 0) { skipN--; continue; }
            if (skip) { skipN = (int)c; skip = false; continue; }
            if (c == 0) break;
            if (c == 0x10) { skip = true; continue; }
            if (c < 0x80) s += (char)c;
            else if (c < 0x800) { s += (char)(0xC0 | (c >> 6)); s += (char)(0x80 | (c & 0x3F)); }
            else { s += (char)(0xE0 | (c >> 12)); s += (char)(0x80 | ((c >> 6) & 0x3F)); s += (char)(0x80 | (c & 0x3F)); }
        }
        key = (uint16_t)(key + 0x2983);
        out.push_back(s);
    }
    return out;
}
// (the games' language number for FullDex's language code, and the text archive it reads: X / Y a/0/7/3..,
// Omega Ruby / Alpha Sapphire a/0/7/2.., Sun / Moon a/0/3/1..)
inline std::string TextArchive(Family f, const std::string& lang)
{
    const int l = lang.compare(0, 2, "ja") == 0 ? 1 : lang.compare(0, 2, "fr") == 0 ? 3 : lang.compare(0, 2, "it") == 0 ? 4
        : lang.compare(0, 2, "de") == 0 ? 5 : lang.compare(0, 2, "es") == 0 ? 7 : lang.compare(0, 2, "ko") == 0 ? 8 : 2;
    static const int xy[9] = { 0, 3, 4, 5, 6, 7, 0, 8, 9 }, oras[9] = { 0, 2, 3, 4, 5, 6, 0, 7, 8 }, sm[9] = { 0, 1, 2, 3, 4, 5, 0, 6, 7 };
    const int* t = f == F_XY ? xy : f == F_ORAS ? oras : sm;
    return std::string(f == F_SM ? "a/0/3/" : "a/0/7/") + std::to_string(t[l]);
}
// ---- what the game says of each item (its bag's words), read once: X / Y's text file 99, Omega Ruby / Alpha Sapphire's
// 117, Sun / Moon's 35, Ultra Sun / Ultra Moon's 39
inline const std::vector<std::string>& ItemDescs(const std::string& rom, uint64_t titleId, const std::string& lang)
{
    static std::vector<std::string> d;
    static std::string key;
    const std::string k = rom + "|" + lang;
    if (k == key) return d;
    key = k; d.clear();
    const Family f = FamilyOf(titleId);
    if (f == F_NONE) return d;
    const bool ultra = titleId == 0x00040000001B5000ull || titleId == 0x00040000001B5100ull;
    const int file = f == F_XY ? 99 : f == F_ORAS ? 117 : ultra ? 39 : 35;
    Image img;
    if (!img.Open(rom)) return d;
    const auto texts = Garc(img.File(TextArchive(f, lang)));
    if (file < (int)texts.size()) d = TextLines(texts[file]);
    for (auto& s : d) for (char& c : s) if (c == '\n' || c == '\r') c = ' ';
    return d;
}
struct Places { bool tried = false; std::vector<int> zonePlace; std::vector<std::string> names; };
inline Places& GetPlaces() { static Places p; return p; }
// (FullDex's language code -> the games' language number: 1 Japanese, 2 English, 3 French, 4 Italian, 5 German, 7 Spanish, 8 Korean)
inline const Places& LoadPlaces(const std::string& rom, uint64_t titleId, const std::string& lang)
{
    Places& pl = GetPlaces();
    if (pl.tried) return pl;
    pl.tried = true;
    const Family f = FamilyOf(titleId);
    if (f == F_NONE) return pl;
    const bool ultra = titleId == 0x00040000001B5000ull || titleId == 0x00040000001B5100ull;
    const int l = lang.compare(0, 2, "ja") == 0 ? 1 : lang.compare(0, 2, "fr") == 0 ? 3 : lang.compare(0, 2, "it") == 0 ? 4
        : lang.compare(0, 2, "de") == 0 ? 5 : lang.compare(0, 2, "es") == 0 ? 7 : lang.compare(0, 2, "ko") == 0 ? 8 : 2;
    // (the text archive a language reads: X / Y a/0/7/3.., Omega Ruby / Alpha Sapphire a/0/7/2.., Sun / Moon a/0/3/1..)
    static const int xy[9] = { 0, 3, 4, 5, 6, 7, 0, 8, 9 }, oras[9] = { 0, 2, 3, 4, 5, 6, 0, 7, 8 }, sm[9] = { 0, 1, 2, 3, 4, 5, 0, 6, 7 };
    const int* t = f == F_XY ? xy : f == F_ORAS ? oras : sm;
    const std::string text = std::string(f == F_SM ? "a/0/3/" : "a/0/7/") + std::to_string(t[l]);
    const int placesFile = f == F_XY ? 72 : f == F_ORAS ? 90 : ultra ? 72 : 67;
    Image img;
    if (!img.Open(rom)) return pl;
    const auto texts = Garc(img.File(text));
    if (placesFile < (int)texts.size()) pl.names = TextLines(texts[placesFile]);
    // (the zones' records: X / Y the archive's last file, Omega Ruby / Alpha Sapphire its last but one, 0x38 bytes each with
    // the place at +0x1C, 9 bits; Sun / Moon its first, 0x54 bytes each, a u16)
    const auto zones = Garc(img.File(f == F_XY ? "a/0/1/2" : f == F_ORAS ? "a/0/1/3" : "a/0/7/7"));
    const int at = f == F_XY ? (int)zones.size() - 1 : f == F_ORAS ? (int)zones.size() - 2 : 0;
    const size_t rec = f == F_SM ? 0x54 : 0x38;
    const int mask = f == F_SM ? 0xFFFF : 0x1FF;
    if (at >= 0 && at < (int)zones.size())
    {
        const std::vector<uint8_t> all = Lz11(zones[at]);
        if (!all.empty() && all.size() % rec == 0)
            for (size_t z = 0; z < all.size() / rec; z++) pl.zonePlace.push_back(U16(&all[z * rec + 0x1C]) & mask);
    }
    return pl;
}
inline std::string PlaceOf(const Places& pl, int zone)
{
    if (zone < 0 || zone >= (int)pl.zonePlace.size()) return std::string();
    const int line = pl.zonePlace[zone];
    return line >= 0 && line < (int)pl.names.size() ? pl.names[line] : std::string();
}
} // namespace Cart3ds
