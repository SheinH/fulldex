// FAST FORWARD MUSIC for the GBA games, the PokeDaisy way (adapted from PokeDaisy by Lidor Itzhari -
// https://github.com/lidor30/pokedaisy, GPL 3: FfMusicRenderer.kt, M4aSongs.kt, FfMusicKey.kt, M4aLoop.kt, pk_call.c).
// While the game fast forwards, the song it is playing is heard at its own speed: a clip of it, recorded beforehand on
// a second copy of the game that nobody sees or plays (no save, no input), played in a seamless loop.
//   Songs:    where the ROM's m4a sound engine keeps its songs (m4aSongNumStart and gSongTable), found by its code.
//   Key:      the song the background-music player is really playing (its song header, a ROM pointer).
//   Renderer: the second copy, on a thread of its own. It boots the game, parks its main loop on a `b .` (the VBlank
//             interrupt keeps the sound engine running), then for each song asked for calls m4aSongNumStart itself and
//             records it, cut where the sound engine loops (LoopWatch: the first track's GOTO back) into an intro and
//             a loop. Clips are kept on disk per ROM, so each song is recorded once.
// Nothing of the player's running game or save is touched.
#pragma once
#include <algorithm>
#include <cmath>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include <mgba/core/core.h>
#include <mgba/core/config.h>
#include <mgba-util/audio-buffer.h>
#include <mgba-util/audio-resampler.h>
#include <mgba-util/vfs.h>
#include "pokedaisy/pk_call_lite.h"
#include "pokedaisy/pk_call_gb.h"
#if defined(__SWITCH__)
#include <switch.h>
#elif defined(__linux__) || defined(__ANDROID__)
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace GbaFfMusic
{
// ---- Where the songs are -----------------------------------------------------------------------------------------
struct Songs
{
    uint32_t numStart = 0;   // m4aSongNumStart (Thumb, +1)
    uint32_t idle = 0;       // a `b .` in the ROM
    uint32_t headerXor = 0;  // (Monomyth stores the headers top bit flipped)
    std::map<uint32_t, int> ids; // song header (ROM offset) -> song number
    std::map<int, uint32_t> headers; // song number -> its header (ROM offset)
    std::vector<int> bgm;        // every song the table plays on the BGM player (`ms` 0), once each, in table order
    bool ok = false;
};

inline Songs Locate(const std::vector<uint8_t>& rom)
{
    struct Sig { const char* pattern; int tableLdr; uint32_t headerXor; };
    // (m4aSongNumStart: agbcc's, gcc's (Emerald Rogue), newer expansion's with its ident check, Monomyth's. Heart and
    // Soul's alternate table is left out.)
    static const Sig sigs[] = {
        { "00b50004074a0849400b401883885900c918890089180a680168101c00f0a2fb", 6, 0 },
        { "00b5..4b0004400bc018828853009b18..4a9b000168d058........01bc0047", 2, 0 },
        { "00b5..4a03045b0b9b1899884a005218..4992008858..4a416b914202d11968........01bc0047", 2, 0 },
        { "00b50004..4a..49400b401883885900c918890089180a680168802000064140101c", 6, 0x80000000u },
    };
    Songs s;
    auto u16 = [&](size_t o) { return (uint32_t)(rom[o] | rom[o + 1] << 8); };
    auto u32 = [&](size_t o) { return rom[o] | rom[o + 1] << 8 | rom[o + 2] << 16 | (uint32_t)rom[o + 3] << 24; };
    for (const Sig& sig : sigs)
    {
        const size_t n = strlen(sig.pattern) / 2;
        std::vector<int> val(n), mask(n);
        for (size_t k = 0; k < n; k++)
        {
            auto nib = [](char c) { return c == '.' ? 0 : c <= '9' ? c - '0' : c - 'a' + 10; };
            const char a = sig.pattern[k * 2], b = sig.pattern[k * 2 + 1];
            val[k] = nib(a) << 4 | nib(b);
            mask[k] = (a == '.' ? 0 : 0xF0) | (b == '.' ? 0 : 0x0F);
        }
        long at = -1;
        for (size_t i = 0; i + n <= rom.size() && at < 0; i += 2)
        {
            size_t j = 0;
            while (j < n && (rom[i + j] & mask[j]) == val[j]) j++;
            if (j == n) at = (long)i;
        }
        if (at < 0) continue;
        const size_t ins = at + sig.tableLdr;
        if (u16(ins) >> 11 != 0x09) return s;
        const size_t lit = ((ins + 4) & ~(size_t)3) + (u16(ins) & 0xFF) * 4;
        if (lit + 4 > rom.size()) return s;
        const uint32_t table = u32(lit);
        if (table < 0x08000000 || table - 0x08000000 >= rom.size()) return s;
        const size_t t = table - 0x08000000;
        for (int k = 0; k < 4096 && t + k * 8 + 8 <= rom.size(); k++)
        {
            const uint32_t h = u32(t + k * 8) ^ sig.headerXor;
            if (h < 0x08000000 || h - 0x08000000 >= rom.size()) break;
            const bool fresh = s.ids.emplace(h - 0x08000000, k).second;
            s.headers.emplace(k, h - 0x08000000);
            if (fresh && k > 0 && u16(t + k * 8 + 4) == 0) s.bgm.push_back(k);
        }
        s.numStart = 0x08000000 + (uint32_t)at + 1;
        s.headerXor = sig.headerXor;
        for (size_t i = 0; i + 2 <= rom.size(); i += 2)
            if (rom[i] == 0xFE && rom[i + 1] == 0xE7) { s.idle = 0x08000000 + (uint32_t)i; break; }
        s.ok = !s.ids.empty() && s.idle;
        return s;
    }
    return s;
}

// ---- The songs recorded ahead, in the background (FfMusicRenderer.prefetchList) ------------------------------------
// Retail FireRed / LeafGreen and Emerald: each map's field music and every battle theme (PokeDaisy's generated
// MapMusicFireRed / MapMusicEmerald, from the decompilations); any other game: every song its table plays on the BGM
// player.
inline std::vector<int> BackgroundSongs(const std::vector<uint8_t>& rom, const Songs& s)
{
    static const int fireRed[] = { 264, 274, 279, 280, 287, 288, 289, 291, 292, 293, 294, 295, 296, 297, 298, 299, 300, 304,
                                   306, 307, 308, 309, 313, 314, 327, 331, 333, 334, 335, 336, 337, 339, 340, 341, 344 };
    static const int emerald[] = { 359, 360, 361, 362, 363, 366, 374, 381, 382, 384, 386, 398, 399, 401, 402, 404, 405, 406,
                                   408, 411, 418, 422, 427, 428, 429, 430, 432, 433, 437, 438, 445, 470, 471, 472, 474, 475,
                                   476, 477, 478, 479, 480, 481, 482, 483, 543 };
    const std::string code = rom.size() >= 0xB0 ? std::string((const char*)&rom[0xAC], 4) : "";
    const bool retail = rom.size() <= (16u << 20);
    if (retail && (code.rfind("BPR", 0) == 0 || code.rfind("BPG", 0) == 0)) return std::vector<int>(std::begin(fireRed), std::end(fireRed));
    if (retail && code.rfind("BPE", 0) == 0) return std::vector<int>(std::begin(emerald), std::end(emerald));
    return s.bgm;
}

// ---- What is playing ---------------------------------------------------------------------------------------------
inline bool InRam(uint32_t a) { return (a >= 0x02000000 && a < 0x02040000) || (a >= 0x03000000 && a < 0x03008000); }
// The BGM player's MusicPlayerInfo (the tail of SoundInfo's chain of players), or 0.
inline uint32_t BgmPlayer(struct mCore* c)
{
    const uint32_t info = c->busRead32(c, 0x03007FF0);
    if (!InRam(info)) return 0;
    uint32_t p = c->busRead32(c, info + 0x24), bgm = 0;
    for (int n = 0; p; n++)
    {
        if (!InRam(p) || n >= 12) return 0;
        bgm = p;
        p = c->busRead32(c, p + 0x3C);
    }
    return bgm;
}
// The song playing as a key (its header's ROM offset + 1), or 0 for none.
inline uint32_t CurrentKey(struct mCore* c)
{
    const uint32_t bgm = BgmPlayer(c);
    if (!bgm || !(c->busRead32(c, bgm + 4) & 0xFFFF)) return 0;
    const uint32_t h = c->busRead32(c, bgm);
    return h >= 0x08000000 && h < 0x0A000000 ? h - 0x08000000 + 1 : 0;
}


// ---- The Game Boy games (PokeDaisy's Gen1Music.kt, Gen1Loop.kt: pret's symbols) --------------------------------------
// Gen 1 plays a song through its four music channels (wChannelSoundIDs, CHAN1-4) from one of several audio banks
// (wAudioROMBank): a song is its (bank, id), started by PlayMusic (A = id, C = bank). Gen 2 (Gold, Silver, Crystal): a
// song is its id, read off the first music channel that is on (each channel struct's Flags1 bit 0, its MusicID the word
// three bytes before), and PlayMusic takes it in DE. The copy parks on `spin`, a `jr @` in bank 0 nothing jumps to (Red
// and Blue have none: two WRAM bytes the main loop writes but never reads).
struct GbTables
{
    const char* sha1;
    uint16_t playMusic, spin;
    bool crystal;               // Gen 2's engine
    uint16_t channel1;          // Gen 2: wChannel1 (structs 0x32 bytes apart)
    int lastSong;               // Gen 2: songs 1..lastSong
    int songSet;                // Gen 1: 0 Yellow's songs, 1 Red and Blue's
};
inline const std::vector<GbTables>& GbGames()
{
    static const std::vector<GbTables> t = {
        { "cc7d03262ebfaf2f06772c1a480c7d9d5f4a38e1", 0x2211, 0x1757, false, 0, 0, 0 }, // Yellow
        { "42f3714eec6eca25200d42461ff08d57c98f6d1d", 0x2216, 0x1757, false, 0, 0, 0 }, // Yellow (German)
        { "0aceec0ef7aa2ca5aa831554598d91f61a925591", 0x220D, 0x1754, false, 0, 0, 0 }, // Yellow (French)
        { "05bb8e99f24d498613930949730afa8024e77d08", 0x2211, 0x1757, false, 0, 0, 0 }, // Yellow (Italian)
        { "1dc242039218fba50928d1afb66b70565b6b9daf", 0x2210, 0x1757, false, 0, 0, 0 }, // Yellow (Spanish)
        { "ea9bcae617fdf159b045185467ae58b2e4a48b9a", 0x23A1, 0xCD39, false, 0, 0, 1 }, // Red
        { "d7037c83e1ae5b39bde3c30787637ba1d4c48ce2", 0x23A1, 0xCD39, false, 0, 0, 1 }, // Blue
        { "87d523fe1a0c548db7c5477b451ddec1eb083c06", 0x23A1, 0xCD39, false, 0, 0, 1 }, // Red (German)
        { "20e72dc6f41493eee1fdd0cef54214e6c3389688", 0x23A1, 0xCD39, false, 0, 0, 1 }, // Blue (German)
        { "47a7622fa30e6402a3891fe65b3a930bf9bd7aec", 0x239D, 0xCD39, false, 0, 0, 1 }, // Red (French)
        { "47faa910d0e073c600665bf9c83b6bd17babdf8a", 0x239D, 0xCD39, false, 0, 0, 1 }, // Blue (French)
        { "65b97cf8f2f1cff711a6d08c6c894c8ce65ce522", 0x23A1, 0xCD39, false, 0, 0, 1 }, // Red (Italian)
        { "f69ed1a1332f04c24c7db899a09019bb045fa8b3", 0x23A1, 0xCD39, false, 0, 0, 1 }, // Blue (Italian)
        { "fc17c5b904d551b1b908054ccd1c493f755f832a", 0x23A0, 0xCD39, false, 0, 0, 1 }, // Red (Spanish)
        { "7715e7b133e8634df48918b9138374110212a108", 0x23A0, 0xCD39, false, 0, 0, 1 }, // Blue (Spanish)
        { "f4cd194bdee0d04ca4eac29e09b8e4e9d818c133", 0x3B97, 0x28B2, true, 0xC101, 0x66, 0 }, // Crystal
        { "f2f52230b536214ef7c9924f483392993e226cfb", 0x3B97, 0x28B2, true, 0xC101, 0x66, 0 }, // Crystal (rev 1)
        { "a0fc810f1d4e124434f7be2c989ab5b5892ddf36", 0x3B97, 0x28B2, true, 0xC101, 0x66, 0 }, // Crystal (Australia)
        { "accb584293ba056152f1fd908439b019017ff2fe", 0x3B81, 0x289C, true, 0xC101, 0x66, 0 }, // Crystal (German)
        { "c055992b16b7399c687647725cdd1f4f13a2f75c", 0x3B68, 0x2893, true, 0xC101, 0x66, 0 }, // Crystal (French)
        { "6cee05e5b95beeae74b8365ad18ec4a07a8c4af8", 0x3B85, 0x2894, true, 0xC101, 0x66, 0 }, // Crystal (Italian)
        { "889a06fc0bb863666865aa69def0adf97945ac2a", 0x3B65, 0x2890, true, 0xC101, 0x66, 0 }, // Crystal (Spanish)
        { "d8b8a3600a465308c9953dfa04f0081c05bdcb94", 0x3D98, 0x29A3, true, 0xC001, 0x5C, 0 }, // Gold
        { "49b163f7e57702bc939d642a18f591de55d92dae", 0x3D98, 0x29A3, true, 0xC001, 0x5C, 0 }, // Silver
        { "9254195d461ea942eaaa08cc4b83de3cf82aea0d", 0x3D8F, 0x29D0, true, 0xC001, 0x5C, 0 }, // Gold (German)
        { "8ecc58d621faaedf2a934bd2583d527220df7bb9", 0x3D8F, 0x29D0, true, 0xC001, 0x5C, 0 }, // Silver (German)
        { "c147c0d8c2b71b7628a7233436f5c052b5b17081", 0x3D27, 0x29B5, true, 0xC001, 0x5C, 0 }, // Gold (French)
        { "a4a7e8079b7a53e4d9ef43382bbb1090b9d45d1a", 0x3D27, 0x29B5, true, 0xC001, 0x5C, 0 }, // Silver (French)
        { "032608fe8947b627584a4a0eccc7bf9ad3588426", 0x3D87, 0x29C8, true, 0xC001, 0x5C, 0 }, // Gold (Italian)
        { "c9eca9d0a837beb9137bb7d779e469c54e9f8d77", 0x3D87, 0x29C8, true, 0xC001, 0x5C, 0 }, // Silver (Italian)
        { "162ea54c6a3cff374642e6dd842f9bffac847e7b", 0x3D39, 0x29C7, true, 0xC001, 0x5C, 0 }, // Gold (Spanish)
        { "05bd978ab2cb104b0aff3f696896e30885203a18", 0x3D39, 0x29C7, true, 0xC001, 0x5C, 0 }, // Silver (Spanish)
    };
    return t;
}
// Gen 1's songs as (bank, id): (address - SFX_Headers_N) / 3 in each song's bank (constants/music_constants.asm).
inline std::vector<std::pair<int, int>> GbSongs(const GbTables& t)
{
    std::vector<std::pair<int, int>> r;
    if (t.crystal) { for (int id = 1; id <= t.lastSong; id++) r.push_back({ 0, id }); return r; }
    for (int id : { 186, 189, 192, 195, 199, 202, 205, 208, 212, 216, 219, 222, 225, 229, 232, 235, 239, 243, 247, 251 }) r.push_back({ 2, id });
    for (int id : { 234, 237, 240, 243, 246, 249, 252 }) r.push_back({ 8, id });
    if (t.songSet == 0)
    {
        for (int id : { 195, 199, 202, 205, 208, 210, 214, 217, 220, 223, 227, 231, 235, 239, 242, 245, 248, 251 }) r.push_back({ 0x1F, id });
        for (int id : { 153, 156, 159, 163 }) r.push_back({ 0x20, id });
    }
    else
        for (int id : { 195, 199, 202, 205, 208, 210, 214, 217, 220, 224, 228, 232, 236, 240, 243, 246, 249, 252 }) r.push_back({ 0x1F, id });
    return r;
}
inline uint32_t GbKey(int bank, int id) { return ((uint32_t)bank << 8 | (uint32_t)id) + 1; }
// The song the game's music channels play, as a key, or 0.
inline uint32_t GbCurrentKey(struct mCore* c, const GbTables& t)
{
    if (t.crystal)
    {
        for (int ch = 0; ch < 4; ch++)
        {
            const uint32_t flags = t.channel1 + 0x32u * ch + 3;
            if (!(c->busRead8(c, flags) & 1)) continue;
            const int id = c->busRead8(c, flags - 3) | c->busRead8(c, flags - 2) << 8;
            return id >= 1 && id <= 0xFF ? GbKey(0, id) : 0;
        }
        return 0;
    }
    for (int ch = 0; ch < 4; ch++)
        if (const int id = c->busRead8(c, 0xC026 + ch)) return GbKey(c->busRead8(c, 0xC0EF), id);
    return 0;
}
// The music channels' state: command pointers, return addresses, sound ids, note delays and loop counters (Gen 1);
// flags, music address, note duration and loop count (Gen 2). The first frame it repeats an earlier one's, the song
// has come round (Gen1LoopWatch).
inline std::string GbState(struct mCore* c, const GbTables& t)
{
    std::string st;
    auto add = [&](uint32_t a, int n) { for (int i = 0; i < n; i++) st.push_back((char)c->busRead8(c, a + i)); };
    if (t.crystal)
        for (int ch = 0; ch < 4; ch++) { const uint32_t b = t.channel1 + 0x32u * ch; add(b + 3, 1); add(b + 6, 4); add(b + 0x15, 1); add(b + 0x18, 1); }
    else { add(0xC006, 8); add(0xC016, 8); add(0xC026, 4); add(0xC0B6, 4); add(0xC0BE, 4); }
    return st;
}
// SHA-1, to tell the carts apart (the tables are pret's builds, byte for byte the retail ones).
inline std::string Sha1(const std::vector<uint8_t>& d)
{
    uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    std::vector<uint8_t> m(d);
    const uint64_t bits = (uint64_t)d.size() * 8;
    m.push_back(0x80);
    while (m.size() % 64 != 56) m.push_back(0);
    for (int i = 7; i >= 0; i--) m.push_back((uint8_t)(bits >> (i * 8)));
    auto rol = [](uint32_t x, int n) { return (x << n) | (x >> (32 - n)); };
    for (size_t o = 0; o < m.size(); o += 64)
    {
        uint32_t w[80];
        for (int i = 0; i < 16; i++) w[i] = (uint32_t)m[o + i * 4] << 24 | (uint32_t)m[o + i * 4 + 1] << 16 | (uint32_t)m[o + i * 4 + 2] << 8 | m[o + i * 4 + 3];
        for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], cc = h[2], dd = h[3], e = h[4];
        for (int i = 0; i < 80; i++)
        {
            uint32_t f, k;
            if (i < 20) { f = (b & cc) | (~b & dd); k = 0x5A827999; }
            else if (i < 40) { f = b ^ cc ^ dd; k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b & cc) | (b & dd) | (cc & dd); k = 0x8F1BBCDC; }
            else { f = b ^ cc ^ dd; k = 0xCA62C1D6; }
            const uint32_t t = rol(a, 5) + f + e + k + w[i];
            e = dd; dd = cc; cc = rol(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += cc; h[3] += dd; h[4] += e;
    }
    char out[41];
    for (int i = 0; i < 5; i++) snprintf(out + i * 8, 9, "%08x", h[i]);
    return out;
}
inline const GbTables* GbTablesFor(const std::vector<uint8_t>& rom)
{
    if (rom.size() < 0x150 || (rom.size() > 0xB2 && rom[0xB2] == 0x96 && rom.size() >= (1u << 20) && rom[0x104] != 0xCE)) return nullptr;
    const std::string h = Sha1(rom);
    for (const GbTables& t : GbGames()) if (h == t.sha1) return &t;
    return nullptr;
}

// ---- Where a song loops, from the sound engine itself (M4aLoop.kt) --------------------------------------------------
class LoopWatch
{
public:
    explicit LoopWatch(struct mCore* c, const GbTables* gb = nullptr) : c(c), gb(gb) {}
    int startFrame = -1, endFrame = -1;
    bool Found() const { return endFrame >= 0; }
    bool Ended() const { return still >= 90; } // (Game Boy: the channels stopped moving - the song ended by itself)
    void OnFrame()
    {
        if (gb)
        {
            // (Game Boy: the first frame whose channel state an earlier frame had, two seconds or more before.)
            const int f = frames++;
            if (Found()) return;
            const std::string st = GbState(c, *gb);
            still = st == last ? still + 1 : 0;
            last = st;
            const auto it = seen.find(st);
            if (it == seen.end()) { seen.emplace(st, f); return; }
            if (f - it->second >= 120 && !Ended()) { startFrame = it->second; endFrame = f; }
            return;
        }
        const int f = (int)history.size();
        const long main = MainPos();
        history.push_back(main);
        if (Found() || f == 0) return;
        const long prev = history[f - 1];
        if (main < 0 || prev < 0 || main >= prev) return;
        const long target = GotoTarget((uint32_t)prev, (uint32_t)main);
        if (target < 0) return;
        int crossed = -1;
        for (int i = 0; i < f; i++)
            if (history[i] > target) { crossed = i; break; }
        if (crossed > 0 && history[crossed - 1] >= 0 && history[crossed - 1] <= target) { startFrame = crossed; endFrame = f; }
        else if (firstGoto >= 0) { startFrame = firstGoto; endFrame = f; }
        else firstGoto = f;
    }

private:
    struct mCore* c;
    const GbTables* gb = nullptr;
    std::map<std::string, int> seen;
    std::string last;
    int still = 0, frames = 0;
    std::vector<long> history;
    int track = -1, firstGoto = -1;
    long MainPos()
    {
        const uint32_t bgm = BgmPlayer(c);
        if (!bgm) return -1;
        const uint32_t tracks = c->busRead32(c, bgm + 0x2C);
        if (!InRam(tracks)) return -1;
        if (track < 0)
        {
            const int count = std::min<int>(c->busRead8(c, bgm + 0x08), 16);
            for (int i = 0; i < count && track < 0; i++)
                if (c->busRead8(c, tracks + i * 0x50) & 0x80) track = i;
            if (track < 0) return -1;
        }
        const uint32_t t = tracks + track * 0x50;
        const uint32_t pos = c->busRead8(c, t + 2) == 0 ? c->busRead32(c, t + 0x40) : c->busRead32(c, t + 0x44);
        return pos >= 0x08000000 && pos < 0x0A000000 ? (long)pos : -1;
    }
    long GotoTarget(uint32_t prev, uint32_t now)
    {
        for (int i = 0; i + 5 <= 128; i++)
        {
            if (c->busRead8(c, prev + i) != 0xB2) continue;
            uint32_t ptr = 0; // (byte by byte: the pointer isn't aligned, and the bus reads a word at an aligned address)
            for (int k = 0; k < 4; k++) ptr |= (uint32_t)c->busRead8(c, prev + i + 1 + k) << (8 * k);
            if (ptr >= 0x08000000 && ptr < 0x0A000000 && ptr <= now && ptr < prev + i) return ptr;
        }
        return -1;
    }
};

// A seamless loop out of a recording (M4aLoopSplice): starts a second into the loop, its length tuned to the sample.
inline bool Splice(const std::vector<int16_t>& pcm, size_t len, size_t loopStart, size_t loopEnd, int rate, size_t& from, size_t& count)
{
    const long total = (long)len / 2, start = (long)loopStart / 2, p0 = ((long)loopEnd - (long)loopStart) / 2;
    const long w = rate / 10, r = rate / 60 * 3;
    if (p0 <= r + w) return false;
    long s = start + rate;
    if (s + p0 + r + w > total) s = total - p0 - r - w;
    if (s < start) return false;
    long best = p0;
    long long bestErr = -1;
    for (long p = p0 - r; p <= p0 + r; p++)
    {
        long long err = 0;
        for (long i = 0; i < w * 2 && (bestErr < 0 || err < bestErr); i++)
        {
            const long long d = (long long)pcm[s * 2 + i] - pcm[(s + p) * 2 + i];
            err += d * d;
        }
        if (bestErr < 0 || err < bestErr) { bestErr = err; best = p; }
    }
    from = (size_t)s * 2;
    count = (size_t)best * 2;
    return true;
}

// ---- Calling the game's own function on the parked copy (pk_call_lite.c) -------------------------------------------
inline bool Call(struct mCore* core, uint32_t fn, const uint32_t args[4]) { return pk_lite_call(core, fn, args) != 0; }

// ---- A song's clip ----------------------------------------------------------------------------------------------
struct Clip
{
    std::vector<int16_t> intro, loop; // stereo, interleaved, at the renderer's rate
};

// ---- The second copy, recording songs --------------------------------------------------------------------------------
class Renderer
{
public:
    ~Renderer() { Stop(); }
    // rom: the game as it runs; rate: the device's; dir: where its clips are kept (one folder per ROM).
    void Start(const std::vector<uint8_t>& rom, int rate, const std::string& dir)
    {
        Stop();
        gbt = GbTablesFor(rom);
        if (gbt)
        {
            // (A Game Boy game: its songs from the tables, each a key, its place in GbSongs as its number.)
            songs = Songs();
            const auto list = GbSongs(*gbt);
            for (int i = 0; i < (int)list.size(); i++) { songs.ids[GbKey(list[i].first, list[i].second) - 1] = i; songs.headers[i] = GbKey(list[i].first, list[i].second) - 1; }
            songs.idle = gbt->spin;
            songs.ok = true;
        }
        else songs = Locate(rom);
        if (!songs.ok) return;
        romCopy = rom;
        this->rate = rate;
        this->dir = dir;
        stop = false;
        Log("songs found: %u, m4aSongNumStart %08x", (unsigned)songs.ids.size(), songs.numStart);
        // (Each song once, ahead of fast forward: a song first heard while the game races then has its clip, where it
        // was silent until it was recorded. Done once per game: `prefetched` in its folder.)
        std::error_code ec;
        if (!dir.empty() && !std::filesystem::exists(dir + "/prefetched", ec))
            for (int id : gbt ? std::vector<int>() : BackgroundSongs(rom, songs))
                if (auto h = songs.headers.find(id); h != songs.headers.end()) background.push_back(h->second + 1);
        if (gbt && !dir.empty() && !std::filesystem::exists(dir + "/prefetched", ec))
            for (const auto& h : songs.headers) background.push_back(h.second + 1);
        backgroundFull = false;
        Log("background songs to record: %u", (unsigned)background.size());
        worker = std::thread([this] { Run(); });
    }
    void Stop()
    {
        {
            std::lock_guard<std::mutex> l(m);
            stop = true;
        }
        cv.notify_all();
        if (worker.joinable()) worker.join();
        std::lock_guard<std::mutex> l(m);
        queue.clear();
        background.clear();
        clips.clear();
        failed.clear();
        asked.clear();
    }
    bool Supported() const { return songs.ok; }
    // The song the game plays now, as a key (0: none): the m4a engine's, or a Game Boy game's channels'.
    uint32_t Current(struct mCore* c) const
    {
        if (!gbt) return CurrentKey(c);
        const uint32_t k = GbCurrentKey(c, *gbt);
        return k && songs.ids.count(k - 1) ? k : 0;
    }
    // Record this song soon (the one the game plays now goes first).
    void Request(uint32_t key)
    {
        if (!songs.ok || !key) return;
        {
            std::lock_guard<std::mutex> l(m);
            if (!asked.count(key) && !clips.count(key) && !failed.count(key)) Log("asked for song %07x", key - 1);
        }
        std::lock_guard<std::mutex> l(m);
        if (clips.count(key) || failed.count(key) || asked.count(key)) return;
        asked.insert(key);
        queue.push_front(key);
        cv.notify_all();
    }
    std::shared_ptr<const Clip> Get(uint32_t key)
    {
        std::lock_guard<std::mutex> l(m);
        auto it = clips.find(key);
        return it == clips.end() ? nullptr : it->second;
    }
    // Whether this song's clip is or will be there (fast forward then waits silent rather than rushing the music).
    bool WillHave(uint32_t key)
    {
        std::lock_guard<std::mutex> l(m);
        return songs.ok && !failed.count(key) && (clips.count(key) || asked.count(key)) && songs.ids.count(key - 1);
    }

private:
    Songs songs;
    const GbTables* gbt = nullptr; // (a Game Boy game)
    std::vector<uint8_t> romCopy;
    int rate = 48000;
    std::string dir;
    std::thread worker;
    std::mutex m;
    std::condition_variable cv;
    bool stop = false;
    std::deque<uint32_t> queue;
    std::deque<uint32_t> background; // (recorded only while nothing is asked for: an asked song stops one mid-way)
    std::map<uint32_t, std::shared_ptr<const Clip>> clips;
    std::set<uint32_t> failed, asked;
    bool backgroundFull = false;

    // A line in the folder's log.txt (what was recorded, what wasn't and why).
    void Log(const char* fmt, unsigned a = 0, unsigned b = 0, unsigned c = 0)
    {
        if (dir.empty()) return;
        if (FILE* f = fopen((dir + "/log.txt").c_str(), "a"))
        {
            fprintf(f, fmt, a, b, c);
            fputc('\n', f);
            fclose(f);
        }
    }
    std::string FileOf(uint32_t key) const
    {
        char b[32];
        snprintf(b, sizeof b, "/%07x.ffm2", (unsigned)(key - 1));
        return dir + b;
    }
    bool LoadFile(uint32_t key)
    {
        FILE* f = fopen(FileOf(key).c_str(), "rb");
        if (!f) return false;
        uint32_t h[4] = {};
        bool ok = fread(h, 4, 4, f) == 4 && h[0] == 0x314D4646 && (int)h[1] == rate && h[2] < (1u << 26) && h[3] < (1u << 26) && h[3] > 0;
        auto c = std::make_shared<Clip>();
        if (ok)
        {
            c->intro.resize(h[2]);
            c->loop.resize(h[3]);
            ok = fread(c->intro.data(), 2, h[2], f) == h[2] && fread(c->loop.data(), 2, h[3], f) == h[3];
        }
        fclose(f);
        if (!ok) return false;
        std::error_code ec;
        std::filesystem::last_write_time(FileOf(key), std::filesystem::file_time_type::clock::now(), ec); // (played now)
        std::lock_guard<std::mutex> l(m);
        clips[key] = c;
        return true;
    }
    // The clips of every game together are kept within a budget (PokeDaisy's FfMusicBudget): a quarter of the room
    // the clips and the free space make, 1.5 GB at most. The ones played longest ago go first.
    uintmax_t ClipBytes()
    {
        namespace fs = std::filesystem;
        std::error_code ec;
        uintmax_t total = 0;
        for (auto it = fs::recursive_directory_iterator(fs::path(dir).parent_path(), ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
            if (it->is_regular_file(ec) && it->path().extension() == ".ffm") total += it->file_size(ec);
        return total;
    }
    uintmax_t Budget(uintmax_t clipBytes)
    {
        std::error_code ec;
        const auto space = std::filesystem::space(dir, ec);
        const uintmax_t room = ec ? 0 : space.available;
        return std::min<uintmax_t>(1536ull << 20, (clipBytes + room) / 4);
    }
    // Whether the background pass may record another song: only into free room, 32 MB kept spare.
    bool RoomForBackground()
    {
        const uintmax_t used = ClipBytes();
        return used + (32ull << 20) < Budget(used);
    }
    void Trim()
    {
        namespace fs = std::filesystem;
        std::error_code ec;
        const fs::path root = fs::path(dir).parent_path();
        std::vector<std::pair<fs::file_time_type, fs::path>> files;
        uintmax_t total = 0;
        for (auto it = fs::recursive_directory_iterator(root, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
            if (it->is_regular_file(ec) && it->path().extension() == ".ffm")
            {
                total += it->file_size(ec);
                files.push_back({ it->last_write_time(ec), it->path() });
            }
        std::sort(files.begin(), files.end());
        const uintmax_t budget = Budget(total);
        for (size_t i = 0; i < files.size() && total > budget; i++)
        {
            const uintmax_t size = fs::file_size(files[i].second, ec);
            if (fs::remove(files[i].second, ec)) total -= size;
        }
    }
    void SaveFile(uint32_t key, const Clip& c)
    {
        if (dir.empty()) return;
        Trim();
        if (FILE* f = fopen(FileOf(key).c_str(), "wb"))
        {
            const uint32_t h[4] = { 0x314D4646, (uint32_t)rate, (uint32_t)c.intro.size(), (uint32_t)c.loop.size() };
            fwrite(h, 4, 4, f);
            fwrite(c.intro.data(), 2, c.intro.size(), f);
            fwrite(c.loop.data(), 2, c.loop.size(), f);
            fclose(f);
        }
    }

    // The copy of the game, booted and parked; nullptr if it would not.
    struct Core
    {
        struct mCore* core = nullptr;
        std::vector<uint32_t> video;
        struct mAudioResampler resampler{};
        struct mAudioBuffer out{};
        bool parked = false;
        ~Core()
        {
            if (core)
            {
                mAudioResamplerDeinit(&resampler);
                mAudioBufferDeinit(&out);
                core->deinit(core);
            }
        }
    };
    std::unique_ptr<Core> Boot()
    {
        auto c = std::make_unique<Core>();
        c->core = mCoreCreate(gbt ? mPLATFORM_GB : mPLATFORM_GBA);
        if (!c->core || !c->core->init(c->core)) { c->core = nullptr; return nullptr; }
        mCoreInitConfig(c->core, nullptr);
        struct mCoreOptions opts{};
        opts.useBios = false;
        opts.skipBios = true;
        opts.volume = 0x100;
        opts.sampleRate = 48000;
        opts.audioBuffers = 4096;
        mCoreConfigLoadDefaults(&c->core->config, &opts);
        mCoreLoadConfig(c->core);
        c->video.assign((size_t)1024 * 512, 0); // (never looked at; room for any width the core draws)
        c->core->setVideoBuffer(c->core, c->video.data(), 1024);
        c->core->setAudioBufferSize(c->core, 4096);
        struct VFile* vf = VFileMemChunk(romCopy.data(), romCopy.size());
        if (!vf || !c->core->loadROM(c->core, vf)) { c->core->deinit(c->core); c->core = nullptr; return nullptr; }
        c->core->reset(c->core); // (no save: never the player's)
        mAudioBufferInit(&c->out, 16384, 2);
        mAudioResamplerInit(&c->resampler, mINTERPOLATOR_SINC);
        // Boot past the logos until the title music plays (the engine is set up then), then park the main loop.
        // (A Game Boy game: ten seconds, past the logos and the intro to the title screen.)
        for (int i = 0; i < (gbt ? 600 : 1800) && !Stopping(); i++)
        {
            Frame(*c, nullptr);
            if (!gbt && i >= 300 && CurrentKey(c->core)) break;
        }
        c->parked = gbt ? pk_gb_park(c->core, (uint16_t)songs.idle) != 0 : pk_lite_park(c->core, songs.idle) != 0;
        return c->parked ? std::move(c) : nullptr;
    }
    bool Stopping()
    {
        std::lock_guard<std::mutex> l(m);
        return stop;
    }
    // One frame of the copy; its sound, at `rate`, added to buf (or dropped).
    void Frame(Core& c, std::vector<int16_t>* buf)
    {
        c.core->runFrame(c.core);
        struct mAudioBuffer* src = c.core->getAudioBuffer(c.core);
        mAudioResamplerSetSource(&c.resampler, src, c.core->audioSampleRate(c.core) / mCoreCalculateFramerateRatio(c.core, 60), true);
        mAudioResamplerSetDestination(&c.resampler, &c.out, rate);
        mAudioResamplerProcess(&c.resampler);
        int16_t tmp[4096];
        size_t n;
        while ((n = mAudioBufferRead(&c.out, tmp, 2048)) > 0)
            if (buf) buf->insert(buf->end(), tmp, tmp + n * 2);
    }
    bool Force(Core& c, int number)
    {
        if (gbt)
        {
            // (Crystal's PlayMusic restarts only the channels the new song has: PlayMusic(0) silences the rest first.)
            const auto list = GbSongs(*gbt);
            if (number < 0 || number >= (int)list.size()) return false;
            if (gbt->crystal && !pk_gb_call(c.core, gbt->playMusic, 0, 0, gbt->spin)) return false;
            const int bank = list[number].first, id = list[number].second;
            return pk_gb_call(c.core, gbt->playMusic, (uint8_t)id, (uint8_t)(gbt->crystal ? id : bank), gbt->spin) != 0;
        }
        const uint32_t args[4] = { (uint32_t)number, 0, 0, 0 };
        for (int i = 0; i < 60; i++)
        {
            if (Call(c.core, songs.numStart, args)) return true;
            Frame(c, nullptr);
        }
        return false;
    }
    // Records one song: 1 recorded, 0 failed (interrupted, never started, or ended by itself).
    bool Asked()
    {
        std::lock_guard<std::mutex> l(m);
        return !queue.empty();
    }
    int Record(Core& c, uint32_t key, std::vector<int16_t>& buf, bool inBackground = false)
    {
        auto it = songs.ids.find(key - 1);
        if (it == songs.ids.end()) return 0;
        const size_t cap = (size_t)rate * 2 * 100; // (100 seconds at most)
        for (int attempt = 0; attempt < 2; attempt++)
        {
            if (!Force(c, it->second))
            {
                int thumb = 0, mode = 0, halted = 0;
                const uint32_t pc = pk_lite_where(c.core, &thumb, &mode, &halted);
                Log("song %u: m4aSongNumStart couldn't be called (pc %08x, thumb and mode %x)", it->second, pc, (unsigned)(thumb << 8 | mode | halted << 12));
                return 0;
            }
            uint32_t now = 0;
            for (int i = 0; i < 30 && now != key; i++) { Frame(c, nullptr); now = Current(c.core); }
            if (now != key) { Log("song %u: playing %07x instead", it->second, now ? now - 1 : 0); return 0; }
            buf.clear();
            LoopWatch loop(c.core, gbt);
            std::vector<size_t> starts;
            size_t stopAt = cap;
            bool spoiled = false;
            while (buf.size() < stopAt && starts.size() < 100 * 60 + 60 && !Stopping())
            {
                if (inBackground && (starts.size() & 63) == 0 && Asked()) return -1; // (a song the player hears now first)
                starts.push_back(buf.size());
                Frame(c, &buf);
                if (const uint32_t k2 = Current(c.core); k2 != key)
                {
                    Log("song %07x: after %u frames the copy plays %07x", key - 1, (unsigned)starts.size(), k2 ? k2 - 1 : 0);
                    spoiled = true;
                    break;
                }
                loop.OnFrame();
                if (starts.size() == 120 && !gbt && getenv("GBAW_FFM_DEBUG"))
                    if (const uint32_t p = BgmPlayer(c.core))
                        Log("song %07x in the copy: tempo D %u U %u", key - 1, c.core->busRead16(c.core, p + 0x1C), c.core->busRead16(c.core, p + 0x1E));
                if (loop.Ended()) { spoiled = true; break; }
                if (loop.Found() && stopAt == cap) stopAt = std::min(cap, buf.size() + (size_t)rate * 2 * 3);
            }
            if (Stopping()) return 0;
            if (spoiled && (!Current(c.core) || loop.Ended()))
            {
                // (It ended by itself: kept to its end, then a second of silence over and over.)
                if (buf.size() < (size_t)rate) return 0;
                auto clip = std::make_shared<Clip>();
                clip->intro.assign(buf.begin(), buf.end());
                clip->loop.assign((size_t)rate * 2, 0);
                Log("song %07x ends by itself: recorded %u frames of it", key - 1, (unsigned)(buf.size() / 2));
                SaveFile(key, *clip);
                std::lock_guard<std::mutex> l(m);
                clips[key] = clip;
                return 1;
            } // (it ended by itself: a fanfare, nothing to loop)
            if (spoiled) continue;
            Log("recorded %u frames of sound, loop %u", (unsigned)(buf.size() / 2), loop.Found() ? 1u : 0u);
            auto clip = std::make_shared<Clip>();
            size_t from = 0, count = 0;
            if (loop.Found() && Splice(buf, buf.size(), starts[loop.startFrame], starts[loop.endFrame], rate, from, count))
            {
                clip->intro.assign(buf.begin(), buf.begin() + from);
                clip->loop.assign(buf.begin() + from, buf.begin() + from + count);
            }
            else if (buf.size() >= cap)
                clip->loop.assign(buf.begin(), buf.end());
            else continue;
            SaveFile(key, *clip);
            std::lock_guard<std::mutex> l(m);
            clips[key] = clip;
            return 1;
        }
        return 0;
    }
    // The second copy never stands in the game's way: below the game in priority, and on the Switch off the game's
    // core. (A thread starts on the program's own core there, so the copy recording songs ahead shared the core the
    // game runs on: the game fell behind and its sound crackled at normal speed, though fast forward, playing the
    // recorded clips, sounded right. #296)
    static void GiveWay()
    {
#if defined(__SWITCH__)
        svcSetThreadCoreMask(CUR_THREAD_HANDLE, 1, 1u << 1);
        svcSetThreadPriority(CUR_THREAD_HANDLE, 0x3F);
#elif defined(__linux__) || defined(__ANDROID__)
        setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 15);
#endif
    }
    void Run()
    {
        GiveWay();
        std::unique_ptr<Core> core;
        std::vector<int16_t> buf;
        for (;;)
        {
            uint32_t key = 0;
            bool inBackground = false;
            {
                std::unique_lock<std::mutex> l(m);
                cv.wait(l, [&] { return stop || !queue.empty() || (!background.empty() && !backgroundFull); });
                if (stop) break;
                if (!queue.empty()) { key = queue.front(); queue.pop_front(); }
                else { key = background.front(); background.pop_front(); inBackground = true; }
            }
            if (inBackground)
            {
                // (Already on disk, heard already, or asked for: nothing to do. Loaded only when heard, not now.)
                std::error_code ec;
                bool skip = std::filesystem::exists(FileOf(key), ec);
                {
                    std::lock_guard<std::mutex> l(m);
                    skip = skip || clips.count(key) || failed.count(key) || asked.count(key);
                }
                if (!skip && !RoomForBackground())
                {
                    Log("background: the clips' budget is full, no more songs this time");
                    std::lock_guard<std::mutex> l(m);
                    backgroundFull = true;
                    continue;
                }
                if (!skip)
                {
                    if (!core)
                    {
                        core = Boot();
                        Log(core ? "copy booted and parked on %08x" : "the copy didn't boot or park", songs.idle);
                    }
                    const int got = core ? Record(*core, key, buf, true) : 0;
                    if (got < 0)
                    {
                        std::lock_guard<std::mutex> l(m);
                        background.push_front(key); // (again after the asked song)
                        continue;
                    }
                    Log(got ? "background song %07x recorded" : "background song %07x not recorded", key - 1);
                    if (got) { std::lock_guard<std::mutex> l(m); clips.erase(key); } // (on disk; in memory when heard)
                    buf.clear();
                    buf.shrink_to_fit();
                    // (a breath between songs recorded ahead: a slow phone or the Switch keeps a core for the game)
                    std::unique_lock<std::mutex> l(m);
                    cv.wait_for(l, std::chrono::milliseconds(250), [&] { return stop || !queue.empty(); });
                }
                bool done;
                {
                    std::lock_guard<std::mutex> l(m);
                    done = background.empty() && !backgroundFull;
                }
                if (done && !dir.empty())
                    if (FILE* f = fopen((dir + "/prefetched").c_str(), "w")) { fputs("1\n", f); fclose(f); }
                continue;
            }
            if (LoadFile(key)) continue;
            if (!core)
            {
                core = Boot();
                Log(core ? "copy booted and parked on %08x" : "the copy didn't boot or park", songs.idle);
            }
            const int ok = core ? Record(*core, key, buf) : 0;
            Log(ok ? "song %07x recorded" : "song %07x not recorded", key - 1);
            if (!ok)
            {
                std::lock_guard<std::mutex> l(m);
                failed.insert(key);
            }
            buf.shrink_to_fit();
        }
    }
};

// ---- Playing a clip during fast forward ---------------------------------------------------------------------------
// Where in the song it is, a stereo frame at a time: the intro once, then the loop over and over.
struct Player
{
    std::shared_ptr<const Clip> clip;
    uint32_t key = 0;
    size_t at = 0; // stereo frames since the song's top
    int fadeIn = 0;
    void Begin(std::shared_ptr<const Clip> c, uint32_t k, size_t from)
    {
        clip = std::move(c);
        key = k;
        at = from;
        fadeIn = 240;
    }
    // Where in the recording `tail` (n stereo frames, just heard, ending at `end` frames into the song by the count)
    // really ends: `end` moved by up to 60 ms (at 48 kHz) to where the recording matches it best. `match`: how well
    // (0..1). Worked on every 4th frame, then to the frame around the best.
    static size_t Align(const Clip& c, const int16_t* tail, size_t n, size_t end, int rate, double& match)
    {
        match = 0;
        const size_t intro = c.intro.size() / 2, loop = c.loop.size() / 2;
        auto mono = [&](size_t at) -> float {
            const int16_t* s = at < intro ? &c.intro[at * 2] : loop ? &c.loop[((at - intro) % loop) * 2] : nullptr;
            return s ? (s[0] + s[1]) * 0.5f : 0.f;
        };
        const long reach = rate * 60 / 1000;
        if (n < 2048 || end < n + (size_t)reach) return end;
        std::vector<float> t(n);
        double tt = 0;
        for (size_t i = 0; i < n; i++) { t[i] = (tail[i * 2] + tail[i * 2 + 1]) * 0.5f; tt += (double)t[i] * t[i]; }
        if (tt < 1e3 * n) return end; // (quiet: nothing to match)
        auto score = [&](long d, int step) {
            double xy = 0, yy = 0;
            const size_t from = end - n + d;
            for (size_t i = 0; i < n; i += step) { const float y = mono(from + i); xy += t[i] * y; yy += (double)y * y; }
            return yy > 0 ? xy / std::sqrt(yy * tt / step) : 0.0;
        };
        long best = 0;
        double bs = -2;
        for (long d = -reach; d <= reach; d += 4) if (const double v = score(d, 4); v > bs) { bs = v; best = d; }
        bs = score(best, 1);
        const long coarse = best;
        for (long d = coarse - 3; d <= coarse + 3; d++) if (const double v = score(d, 1); v > bs) { bs = v; best = d; }
        match = bs;
        return bs > 0.5 ? end + best : end;
    }
    // n stereo frames into out, at gain (0..256).
    void Fill(int16_t* out, int n, int gain)
    {
        const size_t intro = clip->intro.size() / 2, loop = clip->loop.size() / 2;
        for (int i = 0; i < n; i++, at++)
        {
            const int16_t* s = at < intro ? &clip->intro[at * 2] : loop ? &clip->loop[((at - intro) % loop) * 2] : nullptr;
            int g = gain;
            if (fadeIn > 0) g = g * (240 - fadeIn--) / 240;
            out[i * 2] = s ? (int16_t)(s[0] * g / 256) : 0;
            out[i * 2 + 1] = s ? (int16_t)(s[1] * g / 256) : 0;
        }
    }
};
} // namespace GbaFfMusic
