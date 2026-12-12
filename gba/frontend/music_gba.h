// MUSIC for the GBA and Game Boy games: how loud the game's music is, on its own, as the DS games have it.
//
//   GBA (the m4a sound engine: Ruby to LeafGreen and the hacks made from them): the BGM player's tracks each keep an
//     outside volume, volX (0 to 64), the one m4aMPlayVolumeControl and the game's own fades set. What the game last
//     put there is kept and scaled by MUSIC, then written back with the flag that has the engine apply it
//     (MPT_FLG_VOLCHG). At 100% nothing is written. The player is found as fast forward's music finds it
//     (GbaFfMusic::BgmPlayer). Sound effects and cries are on the other players and are left alone.
//   Game Boy (Red, Blue, Yellow, Gold, Silver, Crystal, from pret's decompilations): the four sound channels are
//     shared, a sound effect taking a channel from the music while it plays. With MUSIC off, a channel is heard only
//     while one of the effect channels (5 to 8) has it: Red, Blue and Yellow's wChannelSoundIDs ($C026, the effect
//     channels from $C02A, but for the music's drums, which are sounds there too), Gold and Silver's and Crystal's channel structs (wChannel5 on, 50 bytes each,
//     CHANNEL_FLAGS1 bit 0 SOUND_CHANNEL_ON; wChannel1 at $C001 in Gold and Silver, $C101 in Crystal, after its
//     stack). There the music is on or off: any MUSIC above OFF is all of it.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <string>

class GameMusicVolume
{
public:
    // Once a game has started: which kind it is (a GBA game, a known Game Boy game, or neither).
    void Start(struct mCore* c)
    {
        *this = GameMusicVolume();
        if (!c) return;
        if (c->platform(c) == mPLATFORM_GBA) { kind = Gba; return; }
        if (c->platform(c) != mPLATFORM_GB) return;
        char t[17] = {};
        for (int i = 0; i < 16; i++) t[i] = (char)c->busRead8(c, 0x134 + i);
        const std::string title(t);
        if (title.rfind("POKEMON RED", 0) == 0 || title.rfind("POKEMON BLUE", 0) == 0 || title.rfind("POKEMON YELLOW", 0) == 0) kind = GbRby;
        else if (title.rfind("POKEMON_GLD", 0) == 0 || title.rfind("POKEMON_SLV", 0) == 0) kind = GbGs;
        else if (title.rfind("PM_CRYSTAL", 0) == 0) kind = GbCrystal;
    }
    bool Known() const { return kind != None; }
    bool GameBoy() const { return kind == GbRby || kind == GbGs || kind == GbCrystal; }

    // After each of the game's frames: MUSIC as a percentage (0 to 100).
    void Frame(struct mCore* c, int percent)
    {
        percent = std::max(0, std::min(100, percent));
        if (!c || kind == None) return;
        if (kind == Gba) GbaFrame(c, percent);
        else GameBoyFrame(c, percent);
    }

private:
    enum Kind { None, Gba, GbRby, GbGs, GbCrystal } kind = None;
    // (GBA: the player seen last, and per track what the game put there and what we did.)
    uint32_t player = 0;
    uint8_t game[16] = {}, ours[16] = {};
    bool have[16] = {};
    // (Game Boy: the channels as we last set them.)
    bool on[4] = { true, true, true, true };

    void GbaFrame(struct mCore* c, int percent)
    {
        const uint32_t p = GbaFfMusic::BgmPlayer(c);
        if (p != player) { player = p; std::memset(have, 0, sizeof have); }
        if (!p) return;
        const uint32_t tracks = c->busRead32(c, p + 0x2C);
        const int n = std::min<int>(c->busRead8(c, p + 8), 16);
        if (!GbaFfMusic::InRam(tracks)) return;
        for (int i = 0; i < n; i++)
        {
            const uint32_t t = tracks + (uint32_t)i * 0x50;
            const uint8_t flags = (uint8_t)c->busRead8(c, t);
            if (!(flags & 0x80)) { have[i] = false; continue; } // (MPT_FLG_EXIST: a track the song has)
            const uint8_t v = (uint8_t)c->busRead8(c, t + 0x13);
            if (!have[i] || v != ours[i]) { game[i] = v; have[i] = true; } // (the game's own: a new song, or a fade)
            const uint8_t want = (uint8_t)(game[i] * percent / 100);
            if (want != v)
            {
                c->busWrite8(c, t + 0x13, want);
                c->busWrite8(c, t, (uint8_t)(flags | 0x03)); // (MPT_FLG_VOLCHG)
            }
            ours[i] = want;
        }
    }

    bool EffectOn(struct mCore* c, int ch) const
    {
        if (kind == GbRby)
        {
            // (Red, Blue and Yellow play the music's drums as sounds on the noise channel, CHAN8: SFX_NOISE_INSTRUMENT01
            // to 19, ids 1 to 19. Those are the music's own.)
            const uint8_t id = (uint8_t)c->busRead8(c, 0xC026 + 4 + ch);
            return id != 0 && !(ch == 3 && id <= 19);
        }
        const uint32_t first = kind == GbGs ? 0xC001 : 0xC101;
        return (c->busRead8(c, first + (uint32_t)(4 + ch) * 50 + 3) & 1) != 0;
    }

    void GameBoyFrame(struct mCore* c, int percent)
    {
        for (int ch = 0; ch < 4; ch++)
        {
            const bool want = percent > 0 || EffectOn(c, ch);
            if (want == on[ch]) continue; // (all on as the game starts)
            c->enableAudioChannel(c, (size_t)ch, want);
            on[ch] = want;
        }
    }
};
