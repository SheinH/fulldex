// emu3ds: the in-game menus on the one screen, as FullDex's built 3DS games lay them out (omega-nx's menus.rs, ported):
// parts of the two screens cut out to their own shapes and laid out over the panel, the screen a menu does not need left
// out. Which menu is up comes from the modules the game has loaded (scene3ds.h) and the textures it draws with (the
// core's fulldex_watch). A touch on a piece touches the bottom screen where it came from. Every layout is drawn on a
// 1280 x 720 canvas scaled to the area. Omega Ruby, Alpha Sapphire, X and Y here; the X menu is xmenu3ds.h.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <cstdint>
#include <string>
#include <vector>
#include "menu_gl.h"

namespace Menus3ds {

using MenuGL::Look;
using MenuGL::Piece;

// ---- the textures watched for (menus.rs): each by its hash, at its size where noted there, else at the sizes a small
// picture of the game could be
enum Mark { CHOICES, CHOICES_XY0, CHOICES_XY1, CHOICES_XY2, BRACKETS, CONTEST, MEMO, MOVE_CHECK0, MOVE_CHECK1, PC_TEXT, PARTY_US0, PARTY_US1,
            DEX_HOME, DEX_ENTRY, DEX_HABITAT, DEX_SEEN, DEX_BOX, XY_DEX_HOME, XY_DEX_HABITAT, PHOTO_XY, HOLO_LIST0, HOLO_LIST1, MAISON_LIST, MAISON_CARD,
            TEAM_PICK0, TEAM_PICK1, TEAM_PICK2, KEYBOARD0, KEYBOARD1, RIDE_US0, RIDE_US1, ROTOM_US0, ROTOM_US1, DEX_SEARCH, NAV_BACK, BATTLE_BAG_US0, BATTLE_BAG_US1, BATTLE_BAG_US2, ROTO_PAGE_US0, ROTO_PAGE_US1, BATTLE_DETAIL_US,
            XMENU_SM0, XMENU_SM1, PARTY_SM0, PARTY_SM1, SAVE_SM0, SAVE_SM1, BATTLE_DETAIL_SM0, BATTLE_DETAIL_SM1, BATTLE_BAG_SM0, BATTLE_BAG_SM1,
            LOTO0, LOTO1, LOTO2, LOTO3, LINK0, LINK1, MARKS };
// each mark's last frame and its draws then, the frame now
struct Marks
{
    uint64_t now = 0, last[MARKS] = {};
    uint32_t times[MARKS] = {};
    bool Recent(int m, uint64_t window = 6) const { return last[m] != 0 && now - last[m] <= window; }
};
struct Watch { uint64_t hash; uint32_t w, h; int mark; };
inline const std::vector<Watch>& Watched()
{
    static std::vector<Watch> v;
    if (!v.empty()) return v;
    v.push_back({ 0x2a491fed85b227ddull, 32, 32, CHOICES });       // the party's choices (32x32 RGBA4)
    v.push_back({ 0x3fb29fdb5e10665bull, 16, 16, CHOICES_XY0 });   // X and Y's party choices (16x16 RGBA8 pieces)
    v.push_back({ 0xb06a1f5a9fc2949bull, 16, 16, CHOICES_XY1 });
    v.push_back({ 0xccb26de9f5f403d7ull, 16, 16, CHOICES_XY2 });
    v.push_back({ 0xdd78e61b2d267d31ull, 32, 32, BRACKETS });      // the cursor's corner brackets (32x32 RGBA4)
    static const uint32_t sizes[8][2] = { { 16, 16 }, { 32, 16 }, { 32, 32 }, { 64, 32 }, { 64, 64 }, { 128, 32 }, { 128, 64 }, { 256, 64 } };
    const std::pair<uint64_t, int> unsized[5] = { { 0x1b4e72a9e79b5acbull, CONTEST }, { 0xf65090b44a98c6b4ull, MEMO }, { 0x46b4cc30bc8a3d50ull, MOVE_CHECK0 },
                                                   { 0x5771d2ab181ec502ull, MOVE_CHECK1 }, { 0xceca8ad672151900ull, PC_TEXT } };
    for (const auto& u : unsized) for (const auto& s : sizes) v.push_back({ u.first, s[0], s[1], u.second });
    // the Pokedex's (Omega Ruby and Alpha Sapphire): its opening device, an entry, the Habitat page (pictures, so the same in
    // every language; sizes not noted), a Pokemon seen but not caught (64x32), the opening's see-through box (256x128,
    // drawn twice with the National Pokedex's)
    const std::pair<uint64_t, int> dex[3] = { { 0xecf9f9fee1be4356ull, DEX_HOME }, { 0x129bdaa4ffb791aeull, DEX_ENTRY }, { 0x0bbd89c2b1b915bbull, DEX_HABITAT } };
    for (const auto& u : dex) for (const auto& s : sizes) v.push_back({ u.first, s[0], s[1], u.second });
    for (const auto& s : { std::array<uint32_t, 2>{ 128, 128 }, std::array<uint32_t, 2>{ 256, 128 }, std::array<uint32_t, 2>{ 256, 256 } })
        for (const auto& u : dex) v.push_back({ u.first, s[0], s[1], u.second });
    v.push_back({ 0x1db4deee886fdf6eull, 64, 32, DEX_SEEN });
    v.push_back({ 0xb31b9d7eea7fe091ull, 256, 128, DEX_BOX });
    // X and Y's Pokedex opening (512x256) and habitat (256x32); X and Y's photo spot camera (128x64); X and Y's Holo
    // Caster list (32x64); the Battle Maison's list of formats (32x64) and its rules card (256x256); a battle facility's
    // team list (64x32)
    v.push_back({ 0x594c3c2004926a81ull, 512, 256, XY_DEX_HOME });
    v.push_back({ 0x132415feb4e453daull, 256, 32, XY_DEX_HABITAT });
    v.push_back({ 0x16bbfb13f4cdcbedull, 128, 64, PHOTO_XY });
    v.push_back({ 0x5ae6b1a422ac3102ull, 32, 64, HOLO_LIST0 });
    v.push_back({ 0xd89685b3265e82acull, 32, 64, HOLO_LIST1 });
    v.push_back({ 0x1da0701d666aec64ull, 32, 64, MAISON_LIST });
    v.push_back({ 0xf9608a06a7c8a5f1ull, 256, 256, MAISON_CARD });
    v.push_back({ 0xa15cd055334dc37dull, 64, 32, TEAM_PICK0 });
    v.push_back({ 0xca918de997680457ull, 64, 32, TEAM_PICK1 });
    v.push_back({ 0x203acbf8d26e20b5ull, 64, 32, TEAM_PICK2 });
    // Ultra Sun and Moon: the name keyboard's two textures (256x512 RGB8 and LA8); the Ride Pager's list and Rotom talking
    // on the bottom screen (sizes not noted)
    v.push_back({ 0x73d331bf3fd735f1ull, 256, 512, KEYBOARD0 });
    v.push_back({ 0xc42ee4af953ca2ebull, 256, 512, KEYBOARD1 });
    const std::pair<uint64_t, int> us[4] = { { 0x5194f7157964675aull, RIDE_US0 }, { 0x60abe6d311b6ba0full, RIDE_US1 }, { 0x4580d7dbfbe50119ull, ROTOM_US0 }, { 0x541b1c8c1286a31eull, ROTOM_US1 } };
    for (const auto& u : us) for (const auto& s : sizes) v.push_back({ u.first, s[0], s[1], u.second });
    // Roto Loto on the bottom screen (its window and the reel's pictures) and Quick Link's prompt (its console picture and
    // finger): sizes not noted
    {
        const std::pair<uint64_t, int> ll[6] = { { 0xcb48077bd473680aull, LOTO0 }, { 0x83976da7a499c01eull, LOTO1 }, { 0x83e0a683b024a7a6ull, LOTO2 },
                                                 { 0xf8e42c79ef4dac16ull, LOTO3 }, { 0x342062fd68b8a830ull, LINK0 }, { 0xa10340ffa26d23e7ull, LINK1 } };
        for (const auto& u : ll) for (const auto& s : sizes) v.push_back({ u.first, s[0], s[1], u.second });
    }
    // Omega Ruby and Alpha Sapphire's PlayNav: the DexNav's search dial, and the round back button of the pages that fill
    // the bottom screen while walking (Pokemon-Amie, Super Training, the PSS) (sizes not noted)
    const std::pair<uint64_t, int> nav[2] = { { 0xc5ebbe6ee4455e8full, DEX_SEARCH }, { 0x2af4da61f4ef6029ull, NAV_BACK } };
    for (const auto& u : nav) for (const auto& s : sizes) v.push_back({ u.first, s[0], s[1], u.second });
    // Ultra Sun and Moon in a battle: the bag (its strip, 256x16, and two pocket tabs, 32x64: found by halving the sizes
    // watched, probe-bag.sh), its Roto Boost page (its row's pieces, 32x16), a Pokemon picked from the party (the screen's
    // 256x256 atlas)
    v.push_back({ 0x2b75fc017af80601ull, 256, 16, BATTLE_BAG_US0 });
    v.push_back({ 0x388263e80ea3bfe1ull, 32, 64, BATTLE_BAG_US1 });
    v.push_back({ 0x645b58bb032c818bull, 32, 64, BATTLE_BAG_US2 });
    v.push_back({ 0x532530b21ad15d6cull, 32, 16, ROTO_PAGE_US0 });
    v.push_back({ 0x84803d4ce0f2ea23ull, 32, 16, ROTO_PAGE_US1 });
    v.push_back({ 0x4a728830aca23d70ull, 256, 256, BATTLE_DETAIL_US });
    // Ultra Sun and Moon's party, which loads no module the scene knows: its big list pictures say it is up
    static const uint32_t big[10][2] = { { 64, 64 }, { 128, 64 }, { 128, 128 }, { 256, 64 }, { 256, 128 }, { 256, 256 }, { 512, 256 }, { 256, 512 }, { 512, 512 }, { 128, 256 } };
    for (const auto& s : big) { v.push_back({ 0x3cd12611ed2d4db5ull, s[0], s[1], PARTY_US0 }); v.push_back({ 0xec2913f6463273bcull, s[0], s[1], PARTY_US1 }); }
    return v;
}

// Sun and Moon's own list (sm: their X menu, party, save card and battle screens are drawn with pictures of their own, not
// Ultra Sun and Moon's; the keyboard, the Ride Pager and Rotom as Ultra Sun and Moon's). Sizes not noted: each at the
// small sizes, and the party's also at the big ones
inline const std::vector<Watch>& WatchedSm()
{
    static std::vector<Watch> v;
    if (!v.empty()) return v;
    static const uint32_t sizes[8][2] = { { 16, 16 }, { 32, 16 }, { 32, 32 }, { 64, 32 }, { 64, 64 }, { 128, 32 }, { 128, 64 }, { 256, 64 } };
    v.push_back({ 0x73d331bf3fd735f1ull, 256, 512, KEYBOARD0 });
    v.push_back({ 0xc42ee4af953ca2ebull, 256, 512, KEYBOARD1 });
    const std::pair<uint64_t, int> us[4] = { { 0x5194f7157964675aull, RIDE_US0 }, { 0x60abe6d311b6ba0full, RIDE_US1 }, { 0x4580d7dbfbe50119ull, ROTOM_US0 }, { 0x541b1c8c1286a31eull, ROTOM_US1 } };
    for (const auto& u : us) for (const auto& s : sizes) v.push_back({ u.first, s[0], s[1], u.second });
    // Roto Loto on the bottom screen (its window and the reel's pictures) and Quick Link's prompt (its console picture and
    // finger): sizes not noted
    {
        const std::pair<uint64_t, int> ll[6] = { { 0xcb48077bd473680aull, LOTO0 }, { 0x83976da7a499c01eull, LOTO1 }, { 0x83e0a683b024a7a6ull, LOTO2 },
                                                 { 0xf8e42c79ef4dac16ull, LOTO3 }, { 0x342062fd68b8a830ull, LINK0 }, { 0xa10340ffa26d23e7ull, LINK1 } };
        for (const auto& u : ll) for (const auto& s : sizes) v.push_back({ u.first, s[0], s[1], u.second });
    }
    const std::pair<uint64_t, int> sm[10] = { { 0x64110a8f43d9e231ull, XMENU_SM0 }, { 0x934928cf82e4e802ull, XMENU_SM1 }, { 0x762444c86087b744ull, PARTY_SM0 },
                                              { 0xea519f96a6669394ull, PARTY_SM1 }, { 0x8308f45698c77109ull, SAVE_SM0 }, { 0x1fad1f498d43be1aull, SAVE_SM1 },
                                              { 0x92936632393d7b0cull, BATTLE_DETAIL_SM0 }, { 0x50fcfafdc79a6e98ull, BATTLE_DETAIL_SM1 },
                                              { 0x383b0e01ed2bd7ebull, BATTLE_BAG_SM0 }, { 0x87a2d8c8b36b36e3ull, BATTLE_BAG_SM1 } };
    // (the X menu's, the party's and the save card's at the sizes they are drawn at, found by halving the sizes watched:
    // probe-sm.sh; the battle bag's the same way; a Pokemon picked in a battle at the small sizes and the tall ones)
    v.push_back({ sm[0].first, 32, 128, XMENU_SM0 });
    v.push_back({ sm[1].first, 32, 64, XMENU_SM1 });
    v.push_back({ sm[2].first, 64, 256, PARTY_SM0 });
    v.push_back({ sm[3].first, 32, 32, PARTY_SM1 });
    v.push_back({ sm[4].first, 256, 256, SAVE_SM0 });
    v.push_back({ sm[5].first, 256, 512, SAVE_SM1 });
    static const uint32_t tall[4][2] = { { 32, 64 }, { 32, 128 }, { 64, 128 }, { 64, 256 } };
    v.push_back({ sm[8].first, 64, 32, BATTLE_BAG_SM0 });
    v.push_back({ sm[9].first, 256, 128, BATTLE_BAG_SM1 });
    for (int i = 6; i < 8; i++)
    {
        for (const auto& s : sizes) v.push_back({ sm[i].first, s[0], s[1], sm[i].second });
        for (const auto& s : tall) v.push_back({ sm[i].first, s[0], s[1], sm[i].second });
    }
    return v;
}

enum Screen { NONE, PARTY, CHOICES_UP, SUMMARY, SUMMARY_CONTEST, SUMMARY_MEMO, SUMMARY_MOVES, OPTIONS, SAVE, BOXES, PC_MENU, PC_TEXT_UP, BAG,
              US_PASSPORT, US_TOWNMAP, US_VIDEO, US_SUMMARY, US_DEX, US_BOX, US_OPTIONS, US_BAG, US_PARTY, US_PELAGO,
              CARD, CARD_BADGES, SOAR, DEX_HOME_ONE, DEX_HOME_TWO, DEX_LIST, DEX_ENTRY_UP, DEX_HABITAT_UP, DEX_SEEN_UP, MAISON_TALK, MAISON_CARD_UP, TEAM_PICK,
              XY_TOWNMAP, XY_DEX_HOME_UP, XY_DEX_HABITAT_UP, XY_PAIR_DEX, XY_PAIR_CAMERA, XY_PAIR_FITTING, XY_PAIR_TUTORIAL, XY_PAIR_PHOTOS, XY_HOLO,
              US_KEYBOARD, US_TOP_ONLY, US_RIDE, US_ROTOM, US_PLAZA, US_BESIDE, US_RANK_PICK, US_TEAM_LIST, US_TEAM_PICK,
              NAV_AREA, NAV_SEARCH, NAV_PAGE, XY_SIDE, US_BATTLE_PARTY, US_BATTLE_DETAIL, US_BATTLE_BAG, US_BATTLE_ROTO, SM_XMENU, SM_BATTLE_BAG };
inline const char* Name(Screen s)
{
    static const char* n[] = { "none", "party", "party's choices", "summary", "summary (contest)", "summary (memo)", "summary (a move)", "options", "save", "boxes",
                               "PC's choices", "PC talking", "bag", "Trainer Passport", "Town Map", "Battle Video", "summary", "Pokedex", "PC boxes", "options", "bag",
                               "party", "Poke Pelago", "trainer card", "badges", "soaring", "Pokedex opening", "Pokedex opening (National)", "Pokedex list",
                               "Pokedex entry", "Pokedex habitat", "Pokedex entry (seen)", "Battle Maison desk", "Battle Maison formats", "team choice", "Town Map",
                               "Pokedex opening", "Pokedex habitat", "Pokedex", "camera", "fitting room", "tutorial", "photos", "Holo Caster",
                               "name keyboard", "the top screen alone", "Ride Pager", "Rotom", "Festival Plaza", "side by side", "rank list", "team list", "team choice",
                               "PlayNav", "DexNav search", "PlayNav page", "side by side, bars filled", "battle party", "battle party's Pokemon", "battle bag", "battle bag (Roto Boost)", "X menu (Sun and Moon)", "battle bag (Sun and Moon)" };
    return n[s];
}

// what is up now: from the modules loaded and the marks seen lately; picking: a battle facility's team choice is on (its
// module loaded since the field, or its list's pictures drawn); xy: X and Y
template <class Has> inline Screen Pick(Has has, const Marks& m, bool xy, bool picking)
{
    if (has("DllStatus"))
        return m.Recent(MOVE_CHECK0) || m.Recent(MOVE_CHECK1) ? SUMMARY_MOVES : m.Recent(MEMO) ? SUMMARY_MEMO : m.Recent(CONTEST) ? SUMMARY_CONTEST : SUMMARY;
    if (has("DllPokeList") && picking) return TEAM_PICK;
    if (xy && has("DllTownmap") && !has("DllZukan")) return XY_TOWNMAP;
    if (has("DllPokeList")) return m.Recent(CHOICES) || (xy && m.Recent(CHOICES_XY0)) ? CHOICES_UP : PARTY;
    if (has("DllConfig")) return OPTIONS;
    if (has("DllBox")) return BOXES;
    if (has("DllPCMenu")) return m.Recent(PC_TEXT) ? PC_TEXT_UP : PC_MENU;
    if (xy && has("DllHologramMail")) return m.Recent(HOLO_LIST0) || m.Recent(HOLO_LIST1) ? SAVE : XY_HOLO;
    if (has("DllBag")) return BAG;
    if (has("DllTrainerCase")) return m.Recent(BRACKETS) ? CARD_BADGES : CARD;
    if (has("DllSangoZukan"))
    {
        if (m.Recent(DEX_ENTRY) || m.Recent(DEX_HABITAT)) return m.Recent(DEX_HABITAT) ? DEX_HABITAT_UP : m.Recent(DEX_SEEN) ? DEX_SEEN_UP : DEX_ENTRY_UP;
        if (m.Recent(DEX_HOME)) return m.times[DEX_BOX] >= 2 ? DEX_HOME_TWO : DEX_HOME_ONE;
        return DEX_LIST; // (the list's own pictures are not drawn every frame)
    }
    if (has("DllTrialDownload")) return m.Recent(MAISON_CARD) || m.Recent(MAISON_LIST) ? MAISON_CARD_UP : MAISON_TALK;
    if (xy && has("DllSubScreenTutorial")) return XY_PAIR_TUTORIAL;
    if (xy && has("DllPhotoViewer")) return XY_PAIR_PHOTOS;
    if (has("DllZukan") && m.Recent(XY_DEX_HABITAT, 30)) return XY_DEX_HABITAT_UP;
    if (has("DllZukan") && m.Recent(XY_DEX_HOME)) return XY_DEX_HOME_UP;
    if (has("DllZukan")) return XY_PAIR_DEX;
    if (xy && has("DllKisekae")) return XY_PAIR_FITTING;
    if (has("DllSkyTrip")) return SOAR;
    if (has("DllReport")) return SAVE;
    if (xy && has("DllField") && m.Recent(PHOTO_XY, 30)) return XY_PAIR_CAMERA;
    // X and Y: any other menu (Super Training's, the shops, ...) side by side with the bars filled rather than black (James:
    // no black bars): the modules scene.rs counts as menus. Their PSS stays out: it is the bottom screen while walking.
    if (xy)
    {
        static const char* const menus[] = { "DllBag", "DllPokeList", "DllStatus", "DllBox", "DllBoxSearch", "DllSangoZukan", "DllZkUtil", "DllConfig",
            "DllTrainerCase", "DllStrInput", "DllNumberInput", "DllWazaOboe", "DllWazaOmoidashi", "DllPCMenu", "DllPokeViewer", "DllTownmap",
            "DllHologramMail", "DllPorocCase", "DllNuts", "DllTradelist", "DllPoke3Select", "DllBattlePartySelect", "DllSubScreenTutorial",
            "DllSparringMenu", "DllTrialDownload", "DllZukan", "DllKisekae", "DllKawaigariArrange", "DllPhotoViewer" };
        for (const char* n : menus) if (has(n)) return XY_SIDE;
    }
    return NONE;
}

// Ultra Sun and Moon's, from their modules (and the party from its pictures), as menus.rs tells them
template <class Has> inline Screen PickUs(Has has, const Marks& m, bool sm = false)
{
    // the battle facilities (Battle Royal, Battle Tree): the team choice, the rank list and the team list before it
    if (has("FieldBattleInstEvent") && !has("FieldRo") && !has("TeamSelect") && !has("RegulationSelect")) return US_TEAM_PICK;
    if (has("RegulationSelect")) return US_RANK_PICK;
    if (has("TeamSelect")) return US_TEAM_LIST;
    if (has("Zukan")) return US_DEX;
    if (has("TownMap")) return US_TOWNMAP;
    if (has("Status") || has("StatusUpper")) return US_SUMMARY;
    if (has("Box")) return US_BOX;
    if (has("Config")) return US_OPTIONS;
    // the QR Scanner: both screens side by side (its questions' Yes and No in view)
    if (has("QRReader")) return US_BESIDE;
    // the name keyboard, and the opening's questions that go with it; a shop (all on the top screen)
    if (has("StrInput") && !has("Zukan") && (m.Recent(KEYBOARD0) || m.Recent(KEYBOARD1))) return US_KEYBOARD;
    if (has("StrInput") && !has("Zukan") && !has("FieldMenu")) return US_TOP_ONLY;
    if (has("Bag")) return US_BAG;
    if (has("TrainerPass")) return US_PASSPORT;
    if (has("Resort")) return US_PELAGO;
    if (has("BattleVideoPlayer")) return US_VIDEO;
    if (has("Shop") && !sm) return US_TOP_ONLY;
    // Sun and Moon: the X menu, cut out as Ultra Sun and Moon's; the party. Their save card stays the touch screen in the
    // corner (James liked it better than in a panel)
    if (sm && has("FieldMenu") && m.Recent(XMENU_SM0) && m.Recent(XMENU_SM1)) return SM_XMENU;
    if (sm && has("FieldMenu") && (m.Recent(SAVE_SM0) || m.Recent(SAVE_SM1))) return NONE;
    if (sm && m.Recent(PARTY_SM0) && m.Recent(PARTY_SM1) && !has("Battle")) return US_PARTY;
    // the Ride Pager and Rotom talking on the bottom screen: the bottom screen in a panel over the world (James chose A)
    if (has("FieldMenu") && ((m.Recent(RIDE_US0) && m.Recent(RIDE_US1)) || (m.Recent(LINK0) && m.Recent(LINK1)))) return US_RIDE;
    if (has("FieldMenu") && ((m.Recent(ROTOM_US0) && m.Recent(ROTOM_US1)) || m.Recent(LOTO0) || m.Recent(LOTO1) || m.Recent(LOTO2) || m.Recent(LOTO3))) return US_ROTOM;
    // Festival Plaza: its menu always up in a panel (James chose it)
    if (has("JoinFestaSubScreen")) return US_PLAZA;
    if (m.Recent(PARTY_US0) && m.Recent(PARTY_US1)) return US_PARTY;
    return NONE;
}

// Ultra Sun and Moon in a battle (menus.rs): the party, a Pokemon picked from it (not while its moves are up: the battle
// buttons have those), the bag
inline Screen PickUsBattle(const Marks& m, bool movesUp, bool sm = false)
{
    if (sm)
    {
        // (Sun and Moon: their party laid out as Ultra Sun and Moon's; their bag with its pockets' tabs over the items)
        if (m.Recent(BATTLE_DETAIL_SM0) && m.Recent(BATTLE_DETAIL_SM1)) return US_BATTLE_DETAIL;
        if (m.Recent(PARTY_SM0) && m.Recent(PARTY_SM1)) return US_BATTLE_PARTY;
        if (m.Recent(BATTLE_BAG_SM0) && m.Recent(BATTLE_BAG_SM1)) return SM_BATTLE_BAG;
        return NONE;
    }
    if (m.Recent(PARTY_US0) && m.Recent(PARTY_US1)) return US_BATTLE_PARTY;
    if (m.Recent(BATTLE_DETAIL_US) && !movesUp) return US_BATTLE_DETAIL;
    if (m.Recent(BATTLE_BAG_US0) && (m.Recent(BATTLE_BAG_US1) || m.Recent(BATTLE_BAG_US2)))
        return m.Recent(ROTO_PAGE_US0) || m.Recent(ROTO_PAGE_US1) ? US_BATTLE_ROTO : US_BATTLE_BAG;
    return NONE;
}

// an area of the window that touches the bottom screen: at a point, or, with a region, where the touch falls in that
// part of the bottom screen
struct Button { int area[4]; float at[2]; bool region = false; float r[4] = {}; };

constexpr bool TOP = true, BOTTOM = false;

struct Canvas
{
    float k, ox, oy;
    std::vector<Piece> pieces;
    std::vector<Button> buttons;
    Canvas(const float area[4])
    {
        k = std::min(area[2] / 1280.0f, area[3] / 720.0f);
        ox = std::round(area[0] + std::max(0.0f, (area[2] - 1280 * k) / 2));
        oy = std::round(area[1] + std::max(0.0f, (area[3] - 720 * k) / 2));
    }
    void Rect(const float to[4], int out[4]) const
    {
        const int x = (int)std::lround(ox + to[0] * k), y = (int)std::lround(oy + to[1] * k);
        out[0] = x; out[1] = y;
        out[2] = (int)std::lround(ox + (to[0] + to[2]) * k) - x;
        out[3] = (int)std::lround(oy + (to[1] + to[3]) * k) - y;
    }
    // part of a screen into a rectangle, with a look (its radius in canvas units)
    void Put(bool top, const float from[4], const float to[4], Look look = Look())
    {
        Piece p; p.top = top;
        std::copy(from, from + 4, p.from);
        Rect(to, p.to);
        look.radius *= k;
        p.look = look;
        pieces.push_back(p);
    }
    void Put(bool top, std::initializer_list<float> from, std::initializer_list<float> to, Look look = Look())
    {
        float a[4], b[4]; std::copy(from.begin(), from.end(), a); std::copy(to.begin(), to.end(), b); Put(top, a, b, look);
    }
    // a plain colour, rounded
    void Fill(const float to[4], int r, int g, int b, float radius)
    {
        Look l; l.radius = radius; l.fill[0] = r / 255.0f; l.fill[1] = g / 255.0f; l.fill[2] = b / 255.0f; l.fill[3] = 1;
        const float from[4] = { 0, 0, 1, 1 };
        Put(TOP, from, to, l);
    }
    // part of the bottom screen into a rectangle that touches the bottom screen at its middle
    void Btn(const float from[4], const float to[4], Look look = Look())
    {
        Put(BOTTOM, from, to, look);
        Button b; Rect(to, b.area); b.at[0] = from[0] + from[2] / 2; b.at[1] = from[1] + from[3] / 2;
        buttons.push_back(b);
    }
    // a rectangle that touches the bottom screen where the touch falls in a part of it
    void Region(const float to[4], const float r[4])
    {
        Button b; Rect(to, b.area); b.region = true; std::copy(r, r + 4, b.r);
        buttons.push_back(b);
    }
    // the game's red cursor brackets round a place, kept alone (only what is near their red), at the same scale as a
    // piece put there: shows them wherever the game has its cursor, without measuring where
    void Brackets(const float from[4], const float to[4])
    {
        const float sx = to[2] / from[2], sy = to[3] / from[3];
        const float x0 = std::max(0.0f, from[0]), y0 = std::max(0.0f, from[1]);
        const float x1 = std::min(320.0f, from[0] + from[2]), y1 = std::min(240.0f, from[1] + from[3]);
        const float t[4] = { to[0] + (x0 - from[0]) * sx, to[1] + (y0 - from[1]) * sy, (x1 - x0) * sx, (y1 - y0) * sy };
        const float f[4] = { x0, y0, x1 - x0, y1 - y0 };
        Look l; l.key[0] = 0.86f; l.key[1] = 0.1f; l.key[2] = 0.1f; l.key[3] = -0.28f;
        Put(BOTTOM, f, t, l);
    }
};

inline Look Round(float r) { Look l; l.radius = r; return l; }
inline Look Keyed(float r, float g, float b, float within) { Look l; l.key[0] = r; l.key[1] = g; l.key[2] = b; l.key[3] = within; return l; }

// the world over the whole canvas: the top screen less the rows a 16:9 panel has no room for, at its own shape
inline void World(Canvas& c, float rows)
{
    const float wide = rows * 400 / 240;
    c.Put(TOP, { (400 - wide) / 2, 0, wide, rows }, { 0, 0, 1280, 720 });
}

// ---- the party: the six slots three across and two down, the chosen one with the game's red corners, the Switch and
// Item buttons and the back arrow in the lower right corner, no X (James chose C, rounded). Every slot keeps its size
// here (the built games raise the chosen one where they can measure the cursor's draws).
// where the game's red cursor corners are on the bottom screen (min x, min y, max x, max y), read from its pixels a few
// times a second while the party is up: the chosen slot is raised (bigger and moved) and is cut there (ok: read)
struct Cursor { bool ok = false; float b[4] = {}; };
inline Cursor& PartyCursor() { static Cursor c; return c; }
// the cursor's corners in the bottom screen's pixels (320 x 240 RGB, top row first): the game's red (X and Y's a dark
// red, Omega Ruby and Alpha Sapphire's pure), found near all four corners of one slot (so a red symbol, a Pokemon's
// colours or the background's stripes do not count), the box round the red near those corners; false when no slot has
// them all
inline bool MeasureCursor(const uint8_t* px, const float (*slots)[4], int count, float out[4])
{
    if (!px) return false;
    auto red = [&](int x, int y)
    {
        const uint8_t* p = px + (y * 320 + x) * 3;
        return p[0] > 170 && ((p[1] < 45 && p[2] < 45) || (p[1] < 80 && std::abs(p[1] - p[2]) < 14 && p[0] - p[1] > 110));
    };
    for (int i = 0; i < count; i++)
    {
        const float* sl = slots[i];
        const int cx[2] = { (int)sl[0], (int)(sl[0] + sl[2]) }, cy[2] = { (int)sl[1], (int)(sl[1] + sl[3]) };
        int x0 = 320, y0 = 240, x1 = -1, y1 = -1, corners = 0;
        for (int k = 0; k < 4; k++)
        {
            int n = 0;
            for (int y = std::max(0, cy[k / 2] - 14); y <= std::min(204, cy[k / 2] + 14); y++)
                for (int x = std::max(0, cx[k % 2] - 14); x <= std::min(319, cx[k % 2] + 14); x++)
                    if (red(x, y)) { n++; x0 = std::min(x0, x); x1 = std::max(x1, x); y0 = std::min(y0, y); y1 = std::max(y1, y); }
            if (n >= 6) corners++;
        }
        if (corners == 4 && x1 - x0 > 100 && y1 - y0 > 30)
        {
            out[0] = (float)x0; out[1] = (float)y0; out[2] = (float)x1; out[3] = (float)y1;
            return true;
        }
    }
    return false;
}

constexpr float PARTY_SLOTS[6][4] = { { 0, 5, 160, 66 }, { 163, 17, 155, 58 }, { 2, 74, 156, 57 }, { 163, 83, 155, 56 }, { 2, 138, 156, 57 }, { 163, 147, 155, 56 } };
inline void Party(Canvas& c)
{
    c.Put(BOTTOM, { 300, 120, 1, 1 }, { 0, 0, 1280, 720 });
    const float s = 2.4f, cw = 384, ch = 158, x0 = (1280 - (3 * cw + 2 * 16)) / 2;
    for (int i = 0; i < 6; i++)
    {
        const float* slot = PARTY_SLOTS[i];
        // (the chosen slot, raised: cut where the cursor's corners are, the pill just inside them)
        float raised[4];
        static const float slot0[4] = { 2, 7, 156, 57 }; // (the first slot not chosen: PARTY_SLOTS has it raised, as it starts)
        const Cursor& cu = PartyCursor();
        bool chosen = !cu.ok;
        if (cu.ok && i == 0) slot = slot0;
        const float mx = (cu.b[0] + cu.b[2]) / 2, my = (cu.b[1] + cu.b[3]) / 2;
        if (cu.ok && mx >= slot[0] - 4 && mx <= slot[0] + slot[2] + 4 && my >= slot[1] - 6 && my <= slot[1] + slot[3] + 6)
        {
            raised[0] = std::max(0.0f, cu.b[0] + 1); raised[1] = std::max(0.0f, cu.b[1] - 4);
            raised[2] = std::min(320.0f, cu.b[2] - 1) - raised[0]; raised[3] = cu.b[3] - cu.b[1] + 7;
            slot = raised;
            chosen = true;
        }
        const float column = (float)(i % 3), row = (float)(i / 3);
        const float w = slot[2] * s, h = slot[3] * s;
        const float x = x0 + column * (cw + 16) + (cw - w) / 2, y = 120 + row * (ch + 20) + (ch - h) / 2;
        const float to[4] = { x, y, w, h };
        c.Btn(slot, to, Round(16));
        const float inx = 6, iny = 5;
        const float bf[4] = { slot[0] - inx, slot[1] - iny, slot[2] + 2 * inx, slot[3] + 2 * iny };
        const float bt[4] = { x - inx * s, y - iny * s, w + 2 * inx * s, h + 2 * iny * s };
        if (chosen && cu.ok)
        {
            // (the cursor read: its four corners alone, each a small square where the red is, at the slot's scale, so
            // nothing of the background round the slot comes with them)
            const float q = 15;
            const float cs[4][2] = { { cu.b[0] - 1, cu.b[1] - 1 }, { cu.b[2] + 1 - q, cu.b[1] - 1 }, { cu.b[0] - 1, cu.b[3] + 1 - q }, { cu.b[2] + 1 - q, cu.b[3] + 1 - q } };
            for (const auto& k : cs)
            {
                const float f[4] = { k[0], k[1], q, q };
                const float t[4] = { x + (k[0] - slot[0]) * s, y + (k[1] - slot[1]) * s, q * s, q * s };
                c.Brackets(f, t);
            }
        }
        else if (chosen) c.Brackets(bf, bt);
    }
    const float back[4] = { 282.5f, 211, 25.5f, 27 };
    const float pills[2][4] = { { 12.5f, 212.5f, 56, 25.5f }, { 82.5f, 212.5f, 55, 25.5f } };
    const float bs = 2.4f, bw = back[2] * bs, bh = back[3] * bs, bx = 1280 - 28 - bw, by = 720 - 28 - bh;
    const float bto[4] = { bx, by, bw, bh };
    c.Btn(back, bto, Round(std::min(bw, bh) / 2));
    float x = bx - 24;
    for (int i = 1; i >= 0; i--)
    {
        const float w = pills[i][2] * bs, h = pills[i][3] * bs;
        x -= w;
        const float to[4] = { x, by + (bh - h) / 2, w, h };
        c.Btn(pills[i], to, Round(h / 2));
        x -= 16;
    }
}

// ---- the party's choices: the party's green, the question at the bottom left like a text box and the choices in a
// column in the lower right (James chose 2). The game sizes the buttons to their longest word and stacks them up from
// the bottom: here as the built games take them when they cannot measure them (220 and six), the column's left edge
// read from the bottom screen where it can be (left, rows).
inline void Choices(Canvas& c, float left, int rows)
{
    const float all[4] = { 0, 0, 1280, 720 };
    c.Fill(all, 32, 73, 41, 0);
    const float s = 2.2f, h = 28 * s, pitch = 30 * s, bottom = 720 - 22, top = bottom - (5 * pitch + h);
    const float w = (319 - left) * s;
    for (int i = 6 - rows; i < 6; i++)
    {
        const float from[4] = { left, 61 + 30.0f * i, 319 - left, 28 };
        const float to[4] = { 1280 - 22 - w, top + pitch * i, w, h };
        c.Btn(from, to, Round(4.5f * s));
        const float bf[4] = { from[0] - 3, from[1] - 3, from[2] + 6, from[3] + 6 };
        const float bt[4] = { to[0] - 3 * s, to[1] - 3 * s, to[2] + 6 * s, to[3] + 6 * s };
        c.Brackets(bf, bt);
    }
    const float qs = 2.0f;
    const float q[4] = { 22, bottom - 55 * qs, 317 * qs, 55 * qs };
    c.Fill(q, 221, 80, 70, 7 * qs);
    const float qi[4] = { q[0] + 3 * qs, q[1] + 3 * qs, q[2] - 6 * qs, q[3] - 6 * qs };
    c.Fill(qi, 89, 134, 130, 5 * qs);
    // the question's words, white, kept alone over the solid box
    const float words[4] = { 8, 6, 300, 48 };
    const float wto[4] = { q[0] + 6 * qs, q[1] + 3 * qs, words[2] * qs, words[3] * qs };
    c.Put(BOTTOM, words, wto, Keyed(1, 1, 1, -0.35f));
}

// ---- a Pokemon's summary: the top screen's panels flush left, the Pokemon on the right, the four moves two by two
// under the panels, the round buttons under the Pokemon (James chose B); on the memo page the memo bigger, and checking
// a move, back alone and the order hint under the moves
inline void Summary(Canvas& c, Screen page)
{
    c.Put(TOP, { 399, 8, 1, 150 }, { 0, 0, 1280, 720 });
    const bool contest = page == SUMMARY_CONTEST, memo = page == SUMMARY_MEMO, moves = page == SUMMARY_MOVES;
    const Look key = contest ? Keyed(0.95f, 0.56f, 0.58f, 0.1f) : memo ? Keyed(0.94f, 0.74f, 0.25f, 0.12f) : Keyed(0.53f, 0.62f, 0.91f, 0.1f);
    if (memo)
    {
        c.Put(TOP, { 0, 0, 400, 8 }, { 0, 0, 800, 16 });
        const float m[4] = { 52, 13, 296, 200 };
        const float s = std::min(820 / m[2], 640 / m[3]), w = m[2] * s, h = m[3] * s;
        const float to[4] = { (857 - w) / 2, (720 - h) / 2, w, h };
        c.Put(TOP, m, to, key);
    }
    else
    {
        c.Put(TOP, { 0, 8, 400, 232 }, { 0, 16, 800, 464 }, key);
        for (int i = 0; i < 4; i++)
        {
            const float from[4] = { 140, 10 + 50.0f * i, 176, 40 };
            const float to[4] = { 16 + (i % 2) * 368.0f, 484 + (i / 2) * 92.0f, 352, 80 };
            c.Btn(from, to, Round(10));
        }
    }
    c.Put(BOTTOM, { 0, 0, 137, 210 }, { 873, 20, 391, 600 }, Round(23));
    const float icons[5][3] = { { 21, 225, 14.5f }, { 54.5f, 224.5f, 12.5f }, { 90.5f, 224.5f, 12.5f }, { 255, 225, 13 }, { 295, 225, 13 } };
    const float s = 1.9f;
    float total = (3 * 10 + 24) * s;
    for (const auto& ic : icons) total += 2 * ic[2] * s;
    float x = 873 + (391 - total) / 2;
    for (int i = 0; i < 5; i++)
    {
        const float d = 2 * icons[i][2] * s;
        if (!moves || i == 4)
        {
            const float from[4] = { icons[i][0] - icons[i][2], icons[i][1] - icons[i][2], 2 * icons[i][2], 2 * icons[i][2] };
            const float to[4] = { x, 660 - d / 2, d, d };
            c.Btn(from, to, Round(d / 2));
        }
        x += d + (i == 2 ? 24 : 10) * s;
    }
    if (moves)
    {
        const float bar[4] = { 2, 213, 276, 24 };
        const float w = bar[2] * 2, h = bar[3] * 2;
        const float to[4] = { 16 + (720 + 16 - w) / 2, 664, w, h };
        c.Put(BOTTOM, bar, to, Round(20));
    }
}

// a screen part stretched wider by repeating one column at x in each band (y0, y1, x) (menus.rs dragged)
inline void Dragged(Canvas& c, bool top, const float from[4], const std::vector<std::array<float, 3>>& bands, const float to[4])
{
    const float s = to[3] / from[3], extra = to[2] / s - from[2];
    for (const auto& b : bands)
    {
        const float y = to[1] + (b[0] - from[1]) * s, h = (b[1] - b[0]) * s, x = b[2];
        c.Put(top, { from[0], b[0], x - from[0], b[1] - b[0] }, { to[0], y, (x - from[0]) * s, h });
        c.Put(top, { x, b[0], 1, b[1] - b[0] }, { to[0] + (x - from[0]) * s, y, extra * s, h });
        c.Put(top, { x, b[0], from[0] + from[2] - x, b[1] - b[0] }, { to[0] + (x - from[0] + extra) * s, y, (from[0] + from[2] - x) * s, h });
    }
}

// ---- the options: the list dragged wide across the top (rows longer between the name and the arrows), the help box
// along the bottom
inline void Options(Canvas& c)
{
    const float s = 2.4f;
    const float b[4] = { 0, 0, 320, 240 }, bto[4] = { 0, 0, 1280, 240 * s };
    Dragged(c, BOTTOM, b, { { 0, 206, 150 }, { 206, 240, 86 } }, bto);
    const float t[4] = { 0, 178, 400, 62 }, tto[4] = { 0, 720 - 62 * s, 1280, 62 * s };
    Dragged(c, TOP, t, { { 178, 240, 385 } }, tto);
    const float extra = 1280 / s - 320;
    auto push = [&](float tx0, float tx1, float y, float hh, float ax, float ay)
    {
        const float to[4] = { tx0, y, tx1 - tx0, hh };
        Button bt; c.Rect(to, bt.area); bt.at[0] = ax; bt.at[1] = ay; c.buttons.push_back(bt);
    };
    for (int i = 0; i < 5; i++)
    {
        const float y = 42 + 30.0f * i;
        push(0, 150 * s, y * s, 28 * s, 75, y + 14);
        push((150 + extra) * s, (320 + extra) * s, y * s, 28 * s, 235, y + 14);
    }
    // the buttons bar: X on the left, CONFIRM and QUIT moved right
    const float bar[3][2] = { { 48, 26 }, { 103, 105 }, { 212, 105 } };
    for (const auto& bb : bar)
    {
        const float x = bb[0] < 86 ? bb[0] * s : (bb[0] + extra) * s;
        push(x, x + bb[1] * s, 210 * s, 28 * s, bb[0] + bb[1] / 2, 224);
    }
}

// ---- saving: the world over the whole canvas, the save panel on it on the right, rounded (James chose it)
inline void Save(Canvas& c)
{
    World(c, 240);
    const float s = 1280.0f / 720, w = 320 * s, h = 240 * s;
    const float to[4] = { 1280 - w - 12, (720 - h) / 2, w, h };
    const float all[4] = { 0, 0, 320, 240 };
    c.Put(BOTTOM, all, to, Round(12));
    c.Region(to, all);
}

// ---- the boxes: side by side, the bars above and below filled with each screen's own colours (James chose A)
inline void Boxes(Canvas& c, bool xy)
{
    const float s = 1280.0f / 720, tw = 400 * s, h = 240 * s, y = (720 - h) / 2;
    c.Put(TOP, { 395, 1, 1, 1 }, { 0, 0, tw, y + 1 });
    c.Put(TOP, { 200, 239, 1, 1 }, { 0, y + h - 1, tw, 720 - y - h + 1 });
    c.Put(BOTTOM, { 160, 239, 1, 1 }, { tw, 0, 1280 - tw, 720 });
    if (xy)
    {
        // X and Y: the bar above the box in the box's own colours, split where they meet under the buttons
        const float sb = (1280 - tw) / 320, split = 207 * sb;
        c.Put(BOTTOM, { 75, 6, 1, 1 }, { tw, 0, split, y + 1 });
        c.Put(BOTTOM, { 300, 6, 1, 1 }, { tw + split, 0, 1280 - tw - split, y + 1 });
    }
    c.Put(TOP, { 0, 0, 400, 240 }, { 0, y, tw, h });
    const float to[4] = { tw, y, 1280 - tw, h }, all[4] = { 0, 0, 320, 240 };
    c.Put(BOTTOM, all, to);
    c.Region(to, all);
}

// ---- the PC's choices: its plain background over the canvas, the question at the bottom left, the choices in a column
// at the bottom right (their pale green round them left out)
inline void PcMenu(Canvas& c, bool choices)
{
    c.Put(TOP, { 0, 0, 390, 120 }, { 0, 0, 1280, 720 });
    const float s = 1.65f;
    const float q[4] = { 2, 184, 396, 53 };
    const float qto[4] = { 16, 720 - q[3] * s - 16, q[2] * s, q[3] * s };
    c.Put(TOP, q, qto, Round(8 * s));
    if (choices)
    {
        const float list[4] = { 14, 20, 292, 202 };
        const float w = list[2] * s, h = list[3] * s;
        const float to[4] = { 1280 - 16 - w, 720 - 16 - h, w, h };
        c.Put(BOTTOM, list, to, Keyed(0.65f, 0.8f, 0.72f, 0.12f));
        c.Region(to, list);
    }
}

// ---- the bag: the top screen's flap and box stretched across the canvas (more zipper teeth), the description made
// longer through its words, the touch screen at the bottom right with its list's rows made longer, a seam of green
// round it. choicesUp: X and Y with an item's choices up (USE, GIVE, ...), the panel made longer at its left edge
inline void Bag(Canvas& c, bool choicesUp)
{
    const float s = 1.69f, wide = std::round((1280 - 20) / s), n = wide - 400;
    c.Put(TOP, { 120, 200, 210, 40 }, { 0, 0, 1280, 720 });
    c.Put(TOP, { 0, 0, 310, 240 }, { 0, 0, 310 * s, 240 * s });
    for (float x = 310; x < 310 + n; x += 10)
    {
        const float w = std::min(310 + n - x, 10.0f);
        c.Put(TOP, { 310, 0, w, 240 }, { x * s, 0, w * s, 240 * s });
    }
    c.Put(TOP, { 310, 0, 90, 180 }, { (310 + n) * s, 0, 90 * s, 180 * s });
    c.Put(TOP, { 310, 180, 40, 60 }, { (310 + n) * s, 180 * s, 40 * s, 60 * s });
    c.Put(TOP, { 340, 180, 1, 60 }, { (350 + n) * s, 180 * s, 50 * s, 60 * s });
    // the banner and the item's name back in the middle of the flap
    c.Put(TOP, { 310, 0, 1, 97 }, { 96 * s, 0, 208 * s, 97 * s });
    c.Put(TOP, { 96, 0, 208, 97 }, { (wide - 208) / 2 * s, 0, 208 * s, 97 * s });
    // the description: its inside laid again from a plain column at its right end, the words put back whole, the box's
    // blue left out
    const float words[4] = { 48.6f, 106, 308.4f, 54 };
    c.Put(TOP, { 356.5f, words[1], 1, words[3] }, { words[0] * s, words[1] * s, (words[2] + 1.5f + n) * s, words[3] * s });
    const float wto[4] = { words[0] * s, words[1] * s, words[2] * s, words[3] * s };
    c.Put(TOP, words, wto, Keyed(0.565f, 0.89f, 0.953f, 0.1f));
    // the touch screen at the bottom right, rounded, a seam of green round it
    const float m = wide - 320, bw = wide * s, bh = 240 * s, bx = 1280 - bw, by = 720 - bh;
    const float seam[4] = { bx - 6, by - 6, bw + 6, bh + 6 };
    c.Fill(seam, 155, 218, 106, 14);
    const float bands[2][3] = { { choicesUp ? 0.0f : 0.0f, choicesUp ? 52.0f : 209.0f, choicesUp ? 286.0f : 286.0f },
                                { choicesUp ? 52.0f : 209.0f, 240, choicesUp ? 8.0f : 238.0f } };
    for (const auto& b : bands)
    {
        const float y0 = b[0], y1 = b[1], at = b[2], y = by + y0 * s, h = (y1 - y0) * s;
        const float f1[4] = { 0, y0, at, y1 - y0 }, t1[4] = { bx, y, at * s, h };
        const float f2[4] = { at, y0, 1, y1 - y0 }, t2[4] = { bx + at * s, y, m * s, h };
        const float f3[4] = { at, y0, 320 - at, y1 - y0 }, t3[4] = { bx + (at + m) * s, y, (320 - at) * s, h };
        c.Put(BOTTOM, f1, t1); c.Put(BOTTOM, f2, t2); c.Put(BOTTOM, f3, t3);
        const float r2[4] = { at - 1, y0, 1, y1 - y0 };
        c.Region(t1, f1); c.Region(t2, r2); c.Region(t3, f3);
    }
}

// the party's choices as the game draws them this time, read from the bottom screen (320 x 240 RGB, the top row first):
// their left edge, the dark outline of the last (BACK) button along its middle (the picture 1.5 left of the button, as
// the built games measure it), and how many there are, counted up from the bottom while a button's dark lower edge is
// there just inside its left end (the party behind them is lighter). False: not read, kept as it was.
inline bool MeasureChoices(const uint8_t* px, float& left, int& rows)
{
    if (!px) return false;
    auto luma = [&](int x, int y) { const uint8_t* q = px + ((size_t)y * 320 + x) * 3; return (q[0] * 299 + q[1] * 587 + q[2] * 114) / 1000; };
    int l = -1;
    for (int x = 150; x < 300; x++) if (luma(x, 225) < 60) { l = x; break; }
    if (l < 0 || l + 5 >= 320) return false;
    int n = 0;
    for (int i = 5; i >= 0; i--)
    {
        int lo = 255;
        // (stopping above the next one's cursor brackets, 3 over it)
        for (int y = 61 + 30 * i + 16; y <= 61 + 30 * i + 25; y++) lo = std::min(lo, luma(l + 5, y));
        if (lo < 125) n++; else break;
    }
    if (n < 1) return false;
    left = (float)l + 1.5f; rows = n;
    return true;
}

// ---- Ultra Sun and Moon
// a part of the bottom screen into a rectangle, touched where it falls in that part
inline void Part(Canvas& c, const float from[4], const float to[4], float radius)
{
    c.Put(BOTTOM, from, to, Round(radius));
    c.Region(to, from);
}
inline void Part(Canvas& c, std::initializer_list<float> from, std::initializer_list<float> to, float radius)
{
    float a[4], b[4]; std::copy(from.begin(), from.end(), a); std::copy(to.begin(), to.end(), b); Part(c, a, b, radius);
}
// a framed panel's rim and the shadow under it, drawn before the panel itself
inline void Rim(Canvas& c, const float r[4], float radius)
{
    const float sh[4] = { r[0] + 4, r[1] + 6, r[2] + 2, r[3] + 2 }, rim[4] = { r[0] - 4, r[1] - 4, r[2] + 8, r[3] + 8 };
    c.Fill(sh, 8, 24, 64, radius + 2);
    c.Fill(rim, 232, 244, 250, radius + 4);
}
// both screens whole at one scale (1.7), framed and lined up over a backdrop from the game's own screen: the Trainer
// Passport (0), the Town Map and Fly (1), the Battle Video (2), the Summary (3), the Pokedex (4) (James approved them)
inline void PairUs(Canvas& c, int which)
{
    switch (which)
    {
    case 0: c.Put(TOP, { 0, 214, 400, 26 }, { 0, 0, 1280, 720 }); break;
    case 1: c.Put(BOTTOM, { 250, 60, 60, 120 }, { 0, 0, 1280, 720 }); break;
    case 3: c.Put(TOP, { 330, 0, 70, 12 }, { 0, 0, 1280, 720 }); break;
    case 4: c.Put(TOP, { 0, 120, 8, 120 }, { 0, 0, 1280, 720 }); break;
    default: c.Put(BOTTOM, { 0, 140, 320, 60 }, { 0, 0, 1280, 720 }); break;
    }
    const float s = 1.7f, tw = 400 * s, th = 240 * s, bw = 320 * s, g = (1280 - tw - bw) / 3, y = (720 - th) / 2;
    const float top[4] = { g, y, tw, th };
    Rim(c, top, 14);
    const float allTop[4] = { 0, 0, 400, 240 };
    c.Put(TOP, allTop, top, Round(14));
    const float bottom[4] = { 2 * g + tw, y, bw, th };
    Rim(c, bottom, 14);
    const float all[4] = { 0, 0, 320, 240 };
    Part(c, all, bottom, 14);
}
// the PC boxes: the bottom screen (box and party) the panel's height on the right, the top screen's table and its model
// with the moves in a column on the left, over the top screen's pale backdrop
inline void BoxUs(Canvas& c)
{
    c.Put(TOP, { 392, 0, 8, 2 }, { 0, 0, 320, 720 });
    Look r8 = Round(8), r10 = Round(10);
    c.Put(TOP, { 0, 0, 247, 240 }, { 3, 8, 314, 305 }, r8);
    c.Put(TOP, { 247, 0, 153, 240 }, { 34, 318, 252, 396 }, r10);
    const float to[4] = { 320, 0, 960, 720 }, all[4] = { 0, 0, 320, 240 };
    c.Put(BOTTOM, all, to);
    c.Region(to, all);
}
// the options: the water backdrop over the panel, the list big in the middle, the description under it, back and
// Confirm in the corners (James approved it)
inline void OptionsUs(Canvas& c)
{
    c.Put(TOP, { 0, 2, 400, 185 }, { 0, 0, 1280, 720 });
    Part(c, { 0, 3, 320, 162 }, { 213, 24, 853, 432 }, 16);
    c.Put(TOP, { 0, 198, 400, 41 }, { 142, 472, 995, 102 }, Round(12));
    Part(c, { 0, 212, 40, 28 }, { 24, 640, 92, 65 }, 10);
    Part(c, { 229, 212, 91, 28 }, { 1045, 640, 211, 65 }, 10);
}
// the bag (way 1, as the built games have it): the top screen at 1.5 in the corner, the whole touch screen at twice its
// size in the lower right, over the bag's dark green
inline void BagUs(Canvas& c)
{
    const float all[4] = { 0, 0, 1280, 720 };
    c.Fill(all, 28, 44, 40, 0);
    c.Put(TOP, { 0, 0, 400, 240 }, { 12, 12, 400 * 1.5f, 240 * 1.5f }, Round(12));
    Part(c, { 0, 0, 320, 240 }, { 1280 - 640 - 12, 720 - 480 - 12, 640, 480 }, 12);
}
// the party: the top screen's green over the whole panel, the bottom screen flush to the right and bottom at the
// panel's height, a dark band and a white line along its left edge (James: style B)
inline void PartyUs(Canvas& c)
{
    c.Put(TOP, { 0, 0, 400, 240 }, { 0, 0, 1280, 720 });
    const int band[5][3] = { { 160, 215, 85 }, { 135, 190, 75 }, { 105, 160, 62 }, { 75, 130, 50 }, { 50, 100, 42 } };
    for (int i = 0; i < 5; i++) { const float r[4] = { 320 - 7.0f * (5 - i), 0, 7, 720 }; c.Fill(r, band[i][0], band[i][1], band[i][2], 0); }
    const float to[4] = { 320, 0, 960, 720 }, all[4] = { 0, 0, 320, 240 };
    c.Put(BOTTOM, all, to);
    c.Region(to, all);
    const float line[4] = { 318, 0, 3, 720 };
    c.Fill(line, 255, 255, 255, 0);
}
// Poke Pelago: the map filling the panel's height on the right, the band left of it its own left edge stretched, the
// island scene cut out top left (James chose it)
inline void PelagoUs(Canvas& c)
{
    c.Put(BOTTOM, { 0, 0, 3, 240 }, { 0, 0, 320, 720 });
    Part(c, { 0, 0, 320, 240 }, { 320, 0, 960, 720 }, 0);
    c.Put(TOP, { 0, 0, 400, 240 }, { 16, 16, 512, 288 }, Round(16));
}

// ---- Omega Ruby, Alpha Sapphire, X and Y: more of their menus (menus.rs)
inline void Btn(Canvas& c, std::initializer_list<float> from, std::initializer_list<float> to, Look look = Look())
{
    float a[4], b[4]; std::copy(from.begin(), from.end(), a); std::copy(to.begin(), to.end(), b); c.Btn(a, b, look);
}
// a button cut out that is touched where the touch falls in it (not at its middle)
inline void BtnRegion(Canvas& c, const float from[4], const float to[4], Look look = Look())
{
    c.Put(BOTTOM, from, to, look);
    c.Region(to, from);
}
// the trainer card big on the left on the case's own grey, the badge case top right with its buttons under it; on the
// badges page the picture without the game's black bars and only back (James approved both)
inline void Card(Canvas& c, bool badges)
{
    const float all[4] = { 0, 0, 1280, 720 };
    c.Fill(all, 64, 64, 64, 0);
    const float cs = 2.12f, cw = 400 * cs, ch = 240 * cs, cy = (720 - ch) / 2;
    if (badges) c.Put(TOP, { 0, 20, 400, 200 }, { 12, cy + 20 * cs, cw, 200 * cs }, Round(10 * cs));
    else c.Put(TOP, { 0, 0, 400, 240 }, { 12, cy, cw, ch }, Round(10 * cs));
    const float kase[4] = { 0, 0, 320, 193 }, w = 320 * 1.2f, h = 193 * 1.2f, x = 1280 - w - 12;
    const float kto[4] = { x, cy, w, h };
    BtnRegion(c, kase, kto);
    const float s = 1.9f, by = cy + h + 40;
    if (!badges)
    {
        Btn(c, { 6, 212, 112, 26 }, { x + 10, by - 13 * s, 112 * s, 26 * s }, Round(13 * s));
        Btn(c, { 242, 212, 26, 26 }, { x + w - 110 - 13 * s, by - 13 * s, 26 * s, 26 * s }, Round(13 * s));
    }
    Btn(c, { 282, 212, 26, 26 }, { x + w - 40 - 13 * s, by - 13 * s, 26 * s, 26 * s }, Round(13 * s));
}
// soaring: the sky full screen and the touch screen's map of Hoenn over it on the right, centred down, 1.45 times
inline void Soar(Canvas& c)
{
    World(c, 240);
    const float w = 320 * 1.45f, h = 240 * 1.45f;
    const float to[4] = { 1280 - w - 16, (720 - h) / 2, w, h }, all[4] = { 0, 0, 320, 240 };
    c.Put(BOTTOM, all, to, Round(12));
    c.Region(to, all);
}
// the Pokedex's opening device, its screen made wide enough for the see-through box (the device widened in the
// middle), the box's words on a solid screen, the parts the box hid carried on from beside it (James chose it)
inline void DexHome(Canvas& c)
{
    c.Put(TOP, { 20, 0, 1, 240 }, { 0, 0, 1280, 720 });
    const float s = 2.85f, n = 112, y0 = 20, rows = 183, top = (720 - rows * s) / 2 - 30;
    const Look blue = Keyed(0.02f, 0.38f, 0.75f, 0.14f);
    auto part = [&](std::initializer_list<float> f, float wx, float wide, Look look)
    {
        float a[4]; std::copy(f.begin(), f.end(), a);
        const float to[4] = { wx * s, top + (a[1] - y0) * s, wide * s, a[3] * s };
        c.Put(BOTTOM, a, to, look);
    };
    part({ 0, y0, 160, rows }, 0, 160, blue);
    part({ 160, y0, 1, rows }, 160, n, blue);
    part({ 161, y0, 159, rows }, 160 + n, 159, blue);
    auto place = [&](std::initializer_list<float> f, float wx, float row, float wide, float rws)
    {
        float a[4]; std::copy(f.begin(), f.end(), a);
        const float to[4] = { wx * s, top + (row - y0) * s, wide * s, rws * s };
        c.Put(BOTTOM, a, to);
    };
    const float b0 = 62, b1 = 157;
    place({ 62, b0, 1, b1 - b0 }, 64, b0, 92 - 64, b1 - b0);
    place({ 92, 60, 9, 1 }, 92, b0, 9, b1 - b0);
    place({ 222, 60, 8, 1 }, 222 + n, b0, 8, b1 - b0);
    place({ 312, b0, 1, b1 - b0 }, 230 + n, b0, 312 - 230, b1 - b0);
    place({ 92, 166, 68, 9 }, 92, 157, 68, 9);
    place({ 160, 166, 1, 9 }, 160, 157, n, 9);
    place({ 161, 166, 69, 9 }, 161 + n, 157, 69, 9);
    place({ 62, 148, 1, 1 }, 52, 150, 92 - 52, 18);
    place({ 312, 148, 1, 1 }, 230 + n, 150, 312 - 230, 16);
    const float screen[4] = { 101, 60, 222 - 101 + n, 113 };
    const float sto[4] = { screen[0] * s, top + (screen[1] - y0) * s, screen[2] * s, screen[3] * s };
    c.Fill(sto, 62, 186, 218, 4 * s);
    const float words[4] = { 76, 74, 222, 76 };
    const float wx = screen[0] + (screen[2] - words[2]) / 2, wy = screen[1] + (screen[3] - words[3]) / 2;
    const float wto[4] = { wx * s, top + (wy - y0) * s, words[2] * s, words[3] * s };
    c.Put(BOTTOM, words, wto, Keyed(0.3f, 0.72f, 0.8f, 0.16f));
    const float d = 26 * 2.6f;
    Btn(c, { 242, 212, 26, 26 }, { 1280 - 150 - d / 2, 660 - d / 2, d, d }, Round(d / 2));
    Btn(c, { 282, 212, 26, 26 }, { 1280 - 55 - d / 2, 660 - d / 2, d, d }, Round(d / 2));
}
// with the National Pokedex: the device as the game draws it, flush left at 3x, its boxes and the game's own cursor on
// them; close and back where the one-box layout has them
inline void DexHomeTwo(Canvas& c)
{
    c.Put(TOP, { 20, 0, 1, 240 }, { 0, 0, 1280, 720 });
    const float s = 3;
    const float device[4] = { 0, 0, 320, 207 }, to[4] = { 0, (720 - device[3] * s) / 2, device[2] * s, device[3] * s };
    c.Put(BOTTOM, device, to, Keyed(0.02f, 0.38f, 0.75f, 0.14f));
    c.Region(to, device);
    const float d = 26 * 2.6f;
    Btn(c, { 242, 212, 26, 26 }, { 1280 - 150 - d / 2, 660 - d / 2, d, d }, Round(d / 2));
    Btn(c, { 282, 212, 26, 26 }, { 1280 - 55 - d / 2, 660 - d / 2, d, d }, Round(d / 2));
}
// the Pokedex's list: the touch screen at 3x flush left, its bars and the selection carried on to the right edge
inline void DexList(Canvas& c)
{
    const float to[4] = { 0, 0, 960, 720 }, all[4] = { 0, 0, 320, 240 };
    c.Put(BOTTOM, all, to);
    c.Put(BOTTOM, { 319, 0, 1, 240 }, { 960, 0, 320, 720 });
    c.Region(to, all);
}
// an entry's Info or Habitat button: the pill alone, cut to its round ends, the cursor's red corners kept round it
inline void DexPill(Canvas& c, const float from[4], const float to[4])
{
    const float s = to[2] / from[2];
    const float body[4] = { from[0] + 0.5f, from[1] + 5.5f, from[2] - 1, 23.5f };
    const float at[4] = { to[0] + 0.5f * s, to[1] + 5.5f * s, body[2] * s, body[3] * s };
    c.Btn(body, at, Round(at[3] / 2));
    c.Brackets(from, to);
}
// the entry of a Pokemon seen but not caught: the card big in the middle over the top screen, the buttons under it
inline void DexSeen(Canvas& c)
{
    c.Put(TOP, { 0, 0, 400, 240 }, { 0, 0, 1280, 720 });
    const float card[4] = { 0, 0, 320, 171 }, cw = card[2] * 2.9f, ch = card[3] * 2.9f;
    const float cto[4] = { (1280 - cw) / 2, 40, cw, ch };
    BtnRegion(c, card, cto, Round(16));
    const float bs = 2.2f, cy = 40 + ch + (720 - 40 - ch) / 2;
    const float parts[6][4] = { { 2, 212, 25, 26 }, { 31, 212, 25, 26 }, { 58, 207, 92, 33 }, { 150, 207, 91, 33 }, { 242, 212, 26, 26 }, { 282, 212, 26, 26 } };
    const bool circle[6] = { true, true, false, false, true, true };
    float total = 14 * 5;
    for (const auto& f : parts) total += f[2] * bs;
    float x = (1280 - total) / 2;
    for (int i = 0; i < 6; i++)
    {
        const float w = parts[i][2] * bs, h = parts[i][3] * bs;
        const float to[4] = { x, cy - h / 2, w, h };
        if (circle[i]) c.Btn(parts[i], to, Round(h / 2)); else DexPill(c, parts[i], to);
        x += w + 14;
    }
}
// a Pokedex entry: the top screen's backdrop and model big on the left, the description (or the habitat's bar) along
// the bottom, the card (or the habitat map) top right, the buttons under it (James chose G)
inline void DexEntry(Canvas& c, bool habitat)
{
    const float split = habitat ? 203.0f : 166.0f, dh = (240 - split) * 1280 / 400, s = (720 - dh + 0.15f * dh) / split;
    const float ox = 330 - 200 * s, x0 = -ox / s, wide = 400 - x0;
    c.Put(TOP, { x0, 0, wide, split }, { 0, 0, wide * s, split * s });
    c.Put(TOP, { 399, 0, 1, split }, { wide * s - 1, 0, 1281 - wide * s, split * s });
    const float df[4] = { 0, split, 400, 240 - split }, dto[4] = { 0, 720 - dh, 1280, dh };
    c.Put(TOP, df, dto, Keyed(0.04f, 0.44f, 0.79f, 0.12f));
    const float card[4] = { 0, 0, 320, habitat ? 210.0f : 171.0f }, cw = card[2] * 2, ch = card[3] * 2;
    const float cto[4] = { 1280 - cw, 0, cw, ch };
    BtnRegion(c, card, cto, Round(14));
    const float bs = 1.85f, gap = 8 * bs, total = (25 + 25 + 92 + 91 + 26 + 26) * bs + gap * 3.8f, cy = ch + (720 - dh - ch) / 2;
    float x = 1280 - cw + (cw - total) / 2;
    for (const auto& cr : { std::array<float, 2>{ 15, 12.5f }, std::array<float, 2>{ 44, 12.5f } })
    {
        const float d = 2 * cr[1] * bs;
        Btn(c, { cr[0] - cr[1], 225 - cr[1], 2 * cr[1], 2 * cr[1] }, { x, cy - d / 2, d, d }, Round(d / 2));
        x += d + gap;
    }
    x -= gap * 0.6f;
    const float pills[2][4] = { { 58, 207, 92, 33 }, { 150, 207, 91, 33 } };
    for (const auto& f : pills)
    {
        const float w = f[2] * bs, h = f[3] * bs;
        const float to[4] = { x, cy - h / 2 + 1.5f * bs, w, h };
        DexPill(c, f, to);
        x += w;
    }
    x += gap;
    for (float cx : { 255.0f, 295.0f })
    {
        const float d = 26 * bs;
        Btn(c, { cx - 13, 212, 26, 26 }, { x, cy - d / 2, d, d }, Round(d / 2));
        x += d + gap;
    }
}
// the Battle Maison's desk: its list of formats or Participate / Info / Quit as two rounded cards on the top screen's
// orange darkened (James picked it), else its message over the top screen
inline void Maison(Canvas& c, bool card)
{
    if (card)
    {
        Look dark; dark.shade = 0.55f;
        c.Put(TOP, { 2, 120, 1, 1 }, { 0, 0, 1280, 720 }, dark);
        const float gap = 22, k = (1280 - 3 * gap) / 720, tw = 400 * k, bw = 320 * k, h = 240 * k, y = (720 - h) / 2;
        for (int i = 0; i < 2; i++)
        {
            const bool top = i == 0;
            const float x = top ? gap : gap + tw + gap, w = top ? tw : bw;
            const float r1[4] = { x - 7, y - 5, w + 14, h + 14 }, r2[4] = { x - 4, y - 4, w + 8, h + 8 };
            c.Fill(r1, 70, 26, 8, 20);
            c.Fill(r2, 255, 236, 214, 18);
            const float from[4] = { 0, 0, top ? 400.0f : 320.0f, 240 }, to[4] = { x, y, w, h };
            c.Put(top, from, to, Round(14));
        }
        const float bto[4] = { gap + tw + gap, y, bw, h }, all[4] = { 0, 0, 320, 240 };
        c.Region(bto, all);
        return;
    }
    c.Put(TOP, { 0, 0, 400, 240 }, { 0, 0, 1280, 720 });
    const float s = 2.3f, message[4] = { 0, 0, 320, 57 }, w = message[2] * s, h = message[3] * s;
    const float to[4] = { (1280 - w) / 2, 720 - 16 - h, w, h };
    c.Put(BOTTOM, message, to, Round(9 * s));
    c.Region(to, message);
}
// a battle facility's team choice: the top screen as the background, the touch screen filling the panel's height on the
// right, the seam cleaned with a soft dark edge and a light rim
inline void TeamPick(Canvas& c)
{
    c.Put(TOP, { 0, 0, 400, 240 }, { 0, 0, 1280, 720 });
    const float w = 320 * 3.0f, x = 1280 - w;
    const float e1[4] = { x - 14, 0, 14, 720 }, e2[4] = { x - 6, 0, 6, 720 };
    c.Fill(e1, 14, 30, 20, 0);
    c.Fill(e2, 226, 238, 228, 0);
    const float to[4] = { x, 0, w, 720 }, all[4] = { 0, 0, 320, 240 };
    c.Put(BOTTOM, all, to);
    c.Region(to, all);
}
// X and Y's town map (Fly): the map big on the right with its bar under it, the place name and its words on the left
inline void XyTownMap(Canvas& c)
{
    c.Put(TOP, { 380, 100, 1, 1 }, { 0, 0, 1280, 720 });
    const float s = 2.3f, map[4] = { 0, 0, 320, 209 }, mw = map[2] * s, mh = map[3] * s;
    const float mx = 1280 - mw - 20, my = (720 - (mh + 12 + 31 * s)) / 2;
    const float mto[4] = { mx, my, mw, mh };
    BtnRegion(c, map, mto, Round(18));
    const float bar[4] = { 0, 209, 320, 31 }, bto[4] = { mx, my + mh + 12, mw, bar[3] * s };
    BtnRegion(c, bar, bto, Round(14));
    const float name[4] = { 0, 0, 400, 34 }, ns = (mx - 20) / name[2];
    const float nto[4] = { 0, my, name[2] * ns, name[3] * ns };
    c.Put(TOP, name, nto);
    const float words[4] = { 4, 183, 392, 55 }, ws = (mx - 32) / words[2];
    const float wto[4] = { 12, my + name[3] * ns + 24, words[2] * ws, words[3] * ws };
    c.Put(TOP, words, wto, Round(10));
}
// X and Y's Pokedex opening: the device over the panel, the list of Pokedexes cut out and laid over its top (James chose it)
inline void XyDexHome(Canvas& c)
{
    c.Put(TOP, { 0, 7.5f, 400, 225 }, { 0, 0, 1280, 720 });
    const float list[4] = { 0, 64, 320, 108 }, k = 2;
    const float to[4] = { (1280 - list[2] * k) / 2, 26, list[2] * k, list[3] * k };
    BtnRegion(c, list, to, Round(18));
}
// X and Y's Pokedex habitat: the Pokemon over the panel, the map on the right, the seven buttons under it (James chose it)
inline void XyDexHabitat(Canvas& c)
{
    c.Put(TOP, { 0, 7.5f, 400, 225 }, { 0, 0, 1280, 720 });
    const float map[4] = { 0, 0, 320, 210 }, k = 2.35f, mw = map[2] * k, mh = map[3] * k, mx = 1280 - mw - 20, my = 84;
    const float mto[4] = { mx, my, mw, mh };
    BtnRegion(c, map, mto, Round(18));
    const float b[7][4] = { { 4.5f, 212, 23.5f, 26 }, { 32.5f, 212, 24.5f, 26 }, { 72.5f, 212, 55, 26 }, { 130, 212, 50, 26 }, { 185, 212, 50, 26 }, { 242.5f, 212, 25.5f, 26 }, { 282.5f, 212, 25.5f, 26 } };
    const float bk = 1.9f, x0 = mx + 10, x1 = 1280 - 30;
    float total = 0;
    for (const auto& f : b) total += f[2] * bk;
    const float gap = (x1 - x0 - total) / 6;
    float x = x0;
    const float y = my + mh + 16;
    for (const auto& f : b)
    {
        const float w = f[2] * bk, h = f[3] * bk, to[4] = { x, y, w, h };
        c.Btn(f, to, Round(h / 2));
        x += w + gap;
    }
}
// X and Y: both screens whole at one scale, framed and lined up over a backdrop from the game's own screen: the
// Pokedex's list and entry pages (0), the camera (1), the fitting room and the boutiques (2), the Habitat page (3), the
// tutorials (4), the photo viewer (5) (James approved the mockups)
inline void PairXy(Canvas& c, int which)
{
    const float K = 400.0f / 427;
    float from[4], tw, back[4];
    auto set = [&](std::array<float, 4> f, float t, std::array<float, 4> b) { std::copy(f.begin(), f.end(), from); tw = t; std::copy(b.begin(), b.end(), back); };
    switch (which)
    {
    case 1: set({ 26 * K, 11, 375 * K, 217 }, 375, { 100 * K, 30, 100 * K, 40 }); break;
    case 2: set({ 4 * K, 0, 423 * K, 240 }, 423, { 380 * K, 60, 30 * K, 60 }); break;
    case 3: set({ 0, 0, 400, 240 }, 427, { 408 * K, 230, 16 * K, 8 }); break;
    case 4: set({ 0, 0, 400, 240 }, 427, { 160 * K, 1, 40 * K, 8 }); break;
    case 5: set({ 12, 11, 380, 217 }, 405.7f, { 150, 190, 20, 6 }); break;
    default: set({ 0, 0, 400, 240 }, 427, { 408 * K, 110, 16 * K, 30 }); break;
    }
    const float all[4] = { 0, 0, 1280, 720 };
    c.Put(which == 5 ? BOTTOM : TOP, back, all);
    const float th = from[3], s = std::min((1280 - 84) / (tw + 320), 660 / std::max(th, 240.0f)), g = (1280 - (tw + 320) * s) / 3;
    const float top[4] = { g, (720 - th * s) / 2, tw * s, th * s };
    Rim(c, top, 14);
    c.Put(TOP, from, top, Round(14));
    const float bottom[4] = { 2 * g + tw * s, (720 - 240 * s) / 2, 320 * s, 240 * s }, b[4] = { 0, 0, 320, 240 };
    Rim(c, bottom, 14);
    Part(c, b, bottom, 14);
}

// ---- Ultra Sun and Moon: more of their menus
// the world over the panel with the whole bottom screen in a rounded panel on it, touched where it is
inline void PanelUs(Canvas& c, std::initializer_list<float> to, float radius)
{
    World(c, 240);
    float t[4]; std::copy(to.begin(), to.end(), t);
    const float all[4] = { 0, 0, 320, 240 };
    c.Put(BOTTOM, all, t, Round(radius));
    c.Region(t, all);
}
// the name keyboard (a: the world over the panel, the keyboard in the lower right corner, rounded)
inline void KeyboardUs(Canvas& c)
{
    World(c, 240);
    const float k = 1.8f, w = 320 * k, h = 240 * k, to[4] = { 1280 - w - 12, 12, w, h }, all[4] = { 0, 0, 320, 240 };
    c.Put(BOTTOM, all, to, Round(12));
    c.Region(to, all);
}
// two screens side by side, the bars above and below filled by stretching each screen's own top or bottom edge
inline void BesideUs(Canvas& c)
{
    const float h = 1280.0f / 720 * 240, y = (720 - h) / 2, w = 1280.0f / 720 * 400;
    c.Put(TOP, { 0, 0, 400, 3 }, { 0, 0, w, y });
    c.Put(TOP, { 0, 0, 400, 3 }, { 0, y + h, w, y });
    c.Put(TOP, { 330, 0, 8, 3 }, { w, 0, 1280 - w, y });
    c.Put(TOP, { 330, 0, 8, 3 }, { w, y + h, 1280 - w, y });
    c.Put(TOP, { 0, 0, 400, 240 }, { 0, y, w, h });
    const float to[4] = { w, y, 1280 - w, h }, all[4] = { 0, 0, 320, 240 };
    c.Put(BOTTOM, all, to);
    c.Region(to, all);
}
// a battle facility's rank list: the bottom screen's water over the panel, the rank list framed on the left and the
// rules (the whole top screen) framed on the right, back in the lower left corner (James approved it)
inline void RankPickUs(Canvas& c)
{
    c.Put(BOTTOM, { 0, 60, 320, 140 }, { 0, 0, 1280, 720 });
    const float rules[4] = { 548, 126, 700, 420 };
    Rim(c, rules, 14);
    c.Put(TOP, { 0, 0, 400, 240 }, { rules[0], rules[1], rules[2], rules[3] }, Round(14));
    const float list[4] = { 32, 126, 488, 339 };
    Rim(c, list, 14);
    Part(c, { 14, 0, 288, 200 }, { list[0], list[1], list[2], list[3] }, 14);
    Part(c, { 0, 206, 41, 34 }, { 0, 645, 90, 75 }, 0);
}
// a battle facility's team list: the top screen's water over the panel, the whole touch screen the panel's height in
// the middle, framed (James approved it)
inline void TeamListUs(Canvas& c)
{
    c.Put(TOP, { 0, 60, 400, 140 }, { 0, 0, 1280, 720 });
    const float f1[4] = { 150, 0, 980, 720 }, f2[4] = { 156, 0, 968, 720 };
    c.Fill(f1, 8, 24, 64, 0);
    c.Fill(f2, 232, 244, 250, 0);
    Part(c, { 0, 0, 320, 240 }, { 160, 0, 960, 720 }, 0);
}

// the pieces and buttons of a screen over the area (x, y, w, h in window pixels)
// ---- walking around on the one screen (menus.rs): the touch screen is left out, and a click of the left stick brings the
// PlayNav up compact in the top right corner over the world (Omega Ruby and Alpha Sapphire), or the page that fills the
// bottom screen (X and Y's PSS, Pokemon-Amie, Super Training) with a pointer on it. James approved the built games' look.
struct Nav
{
    bool up = false;          // brought up over the world
    int at = 0;               // the cursor: the three apps (0 to 2), the six shortcuts (3 to 8)
    int press = 0;            // frames left of A's touch on the chosen one
    int back = 0;             // frames left of B's touch on a page's back button
    uint64_t since = 0;       // the frame it was last brought up
    float px = 160, py = 120; // a page's pointer, bottom screen pixels
    int search = 0;           // a DexNav search: 1 seen, 2 seen and the PlayNav brought up for it
};
inline Nav& N() { static Nav n; return n; }
inline void Corners(Canvas& c, const float to[4])
{
    const float l = 16, t = 5, x = to[0] - 6, y = to[1] - 6, w = to[2] + 12, h = to[3] + 12;
    const float cs[4][4] = { { x, y, 1, 1 }, { x + w, y, -1, 1 }, { x, y + h, 1, -1 }, { x + w, y + h, -1, -1 } };
    for (const auto& k : cs)
    {
        const float across[4] = { std::min(k[0], k[0] + k[2] * l), std::min(k[1], k[1] + k[3] * t), l, t };
        const float down[4] = { std::min(k[0], k[0] + k[2] * t), std::min(k[1], k[1] + k[3] * l), t, l };
        c.Fill(across, 228, 20, 20, 0);
        c.Fill(down, 228, 20, 20, 0);
    }
}
// the PlayNav's AreaNav page: the map, the three apps in a column beside it, the six shortcuts under it
struct NavItem { float from[4], to[4], radius; };
inline std::vector<NavItem> NavItems()
{
    static const float tiles[3][4] = { { 254, 24, 66, 56 }, { 254, 86, 66, 59 }, { 254, 146, 66, 50 } };
    const float s = 1.3f, mw = 246 * s, mh = 193 * s, tw = 66 * s, x0 = 1280 - 14 - tw - 10 - mw, y0 = 14;
    std::vector<NavItem> items;
    float ty = y0 + 17 * s;
    for (const auto& f : tiles)
    {
        const float h = f[3] * s;
        items.push_back({ { f[0], f[1], f[2], f[3] }, { x0 + mw + 10, ty, tw, h }, 5 * s });
        ty += h + 8;
    }
    const float iw = 24 * s, gap = 10;
    float ix = x0 + (mw + 10 + tw - (6 * iw + 5 * gap)) / 2;
    for (int k = 0; k < 6; k++)
    {
        items.push_back({ { std::round(47.5f + 40.0f * k), 210, 24, 25 }, { ix, y0 + mh + 10, iw, 25 * s }, 4 * s });
        ix += iw + gap;
    }
    return items;
}
inline void AreaNav(Canvas& c, int chosen)
{
    World(c, 240);
    const float s = 1.3f, mw = 246 * s, tw = 66 * s, x0 = 1280 - 14 - tw - 10 - mw;
    const float map[4] = { 0, 5, 246, 193 }, to[4] = { x0, 14, mw, 193 * s };
    Look l = Keyed(1.0f, 0.63f, 0.27f, 0.12f); l.radius = 10;
    c.Put(BOTTOM, map, to, l);
    c.Region(to, map);
    const auto items = NavItems();
    for (size_t i = 0; i < items.size(); i++)
    {
        c.Btn(items[i].from, items[i].to, Round(items[i].radius));
        if ((int)i == chosen) Corners(c, items[i].to);
    }
}
// the DexNav's search: the whole panel (dial, what it has found, its back button) where the map and apps are, the six
// shortcuts under it; no cursor (the controller still walks: the player creeps up on the Pokemon)
inline void NavSearch(Canvas& c)
{
    World(c, 240);
    const float s = 1.3f, from[4] = { 0, 0, 320, 207 }, to[4] = { 1280 - 14 - 320 * s, 14, 320 * s, 207 * s };
    c.Put(BOTTOM, from, to, Round(10));
    c.Region(to, from);
    const float iw = 24 * s, gap = 10;
    float ix = to[0] + (to[2] - (6 * iw + 5 * gap)) / 2;
    for (int k = 0; k < 6; k++)
    {
        const float f[4] = { std::round(47.5f + 40.0f * k), 210, 24, 25 }, t[4] = { ix, to[1] + to[3] + 10, iw, 25 * s };
        c.Btn(f, t, Round(4 * s));
        ix += iw + gap;
    }
}
// a page that fills the bottom screen, whole and half as big again, with the controller's pointer: a white dot ringed dark
inline void NavPage(Canvas& c, float px, float py)
{
    World(c, 240);
    const float s = 1.5f, from[4] = { 0, 0, 320, 240 }, to[4] = { 1280 - 14 - 320 * s, 14, 320 * s, 240 * s };
    c.Put(BOTTOM, from, to, Round(10));
    c.Region(to, from);
    const float x = to[0] + px * s, y = to[1] + py * s;
    const float ring[4] = { x - 9, y - 9, 18, 18 }, dot[4] = { x - 6, y - 6, 12, 12 };
    c.Fill(ring, 30, 30, 30, 9);
    c.Fill(dot, 255, 255, 255, 6);
}
// the controller with the PlayNav up: the D-pad moves the cursor over the three apps (a column) and the six shortcuts (a
// row under the map), A presses the one chosen (the bottom screen touched there a few frames), B puts it away
enum NavKey { NK_UP, NK_DOWN, NK_LEFT, NK_RIGHT, NK_A, NK_B };
inline void NavPress(NavKey key)
{
    Nav& n = N();
    if (!n.up) return;
    const int at = n.at;
    int next = at;
    switch (key)
    {
    case NK_UP: next = at > 0 && at < 3 ? at - 1 : at >= 3 ? 2 : at; break;
    case NK_DOWN: next = at < 2 ? at + 1 : at == 2 ? 8 : at; break;
    case NK_LEFT: next = at > 3 ? at - 1 : at; break;
    case NK_RIGHT: next = at >= 3 && at < 8 ? at + 1 : at == 8 ? 2 : at; break;
    case NK_A: n.press = 8; break;
    case NK_B: n.up = false; break;
    }
    n.at = next;
}
// while A presses the chosen one (or B a page's back button), where to touch the bottom screen this frame
inline bool NavTouch(bool page, float& x, float& y)
{
    Nav& n = N();
    if (!n.up) { n.press = n.back = 0; return false; }
    if (n.back > 0) { n.back--; x = 308; y = 230; return true; }
    if (n.press > 0 && !page)
    {
        n.press--;
        const NavItem it = NavItems()[std::clamp(n.at, 0, 8)];
        x = it.from[0] + it.from[2] / 2; y = it.from[1] + it.from[3] / 2;
        return true;
    }
    n.press = 0;
    return false;
}

// ---- Ultra Sun and Moon in a battle: the battle over the panel, the party, the Pokemon picked or the bag cut out in the
// lower right corner (James chose them); a piece touched where the touch falls on it
inline void BattlePartyUs(Canvas& c)
{
    World(c, 240);
    Part(c, { 0, 2, 320, 207 }, { 743, 311, 523, 342 }, 16);
    Part(c, { 0, 209, 320, 29 }, { 743, 659, 523, 47 }, 12);
}
inline void BattleDetailUs(Canvas& c)
{
    World(c, 240);
    Part(c, { 0, 0, 320, 240 }, { 743, 314, 523, 392 }, 16);
}
inline void BattleBagUs(Canvas& c, bool roto)
{
    World(c, 240);
    Part(c, { 0, 3, 146, 207 }, { 1020, 302, 246, 350 }, 14);
    if (roto) Part(c, { 148.5f, 3, 168.5f, 30 }, { 727, 302, 285, 50 }, 14); // (Roto Boost's one row)
    else Part(c, { 148.5f, 3, 168.5f, 207 }, { 727, 302, 285, 350 }, 14);
    Part(c, { 103.5f, 209, 216.5f, 29 }, { 900, 658, 366, 48 }, 12);
    Part(c, { 0, 209, 42, 29 }, { 824, 658, 70, 48 }, 10);
}

inline void BattleBagSm(Canvas& c)
{
    World(c, 240);
    Part(c, { 0, 3, 146, 207 }, { 1020, 302, 246, 350 }, 14);
    Part(c, { 148.5f, 3, 168.5f, 207 }, { 727, 302, 285, 350 }, 14);
    Part(c, { 0, 209, 42, 29 }, { 1196, 658, 70, 48 }, 10);
}
// ---- Sun and Moon's X menu cut out as Ultra Sun and Moon's (James chose that look): the six buttons two by two in the
// lower right corner, back under them, the game's page marker above between L and R plates
constexpr float X_SM[7][4] = { { 26, 40, 124, 54 }, { 175, 40, 118, 54 }, { 26, 96, 124, 54 }, { 175, 96, 118, 54 }, { 26, 152, 124, 54 }, { 175, 152, 118, 54 }, { 0, 208, 38, 32 } };
inline void LrLetter(Canvas& c, char ch, float x, float y, float w, float h)
{
    static const char* L[7] = { "#....", "#....", "#....", "#....", "#....", "#....", "#####" };
    static const char* R[7] = { "####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#" };
    const char** g = ch == 'L' ? L : R;
    for (int r = 0; r < 7; r++)
        for (int k = 0; k < 5; )
        {
            if (g[r][k] != '#') { k++; continue; }
            int e = k; while (e < 5 && g[r][e] == '#') e++;
            const float b[4] = { x + k * w / 5, y + r * h / 7, (e - k) * w / 5, h / 7 };
            c.Fill(b, 41, 43, 51, 0);
            k = e;
        }
}
inline void XMenuSm(Canvas& c)
{
    World(c, 240);
    const float s = 1.3f, gap = 6, rowGap = 3, edge = 12;
    const float* back = X_SM[6];
    const float bw = back[2] * s, bh = back[3] * s, backY = 720 - edge - bh;
    const float bto[4] = { 1280 - edge - bw, backY, bw, bh };
    c.Btn(back, bto, Round(14));
    const float w1 = X_SM[1][2] * s, w0 = X_SM[0][2] * s, x1 = 1280 - edge - w1, x0 = x1 - gap - w0;
    float y = backY - gap - 3 * X_SM[0][3] * s - 2 * rowGap;
    const float mark[4] = { 133, 13, 55, 16 };
    const float pw = 40, ph = 34, lh = mark[3] * s, top = y - gap - ph;
    const float mto[4] = { x0 + pw + 6, top + (ph - lh) / 2, mark[2] * s, lh };
    c.Put(BOTTOM, mark, mto, Round(10));
    const float px[2] = { x0, x0 + pw + 12 + mark[2] * s };
    for (int i = 0; i < 2; i++)
    {
        const float plate[4] = { px[i], top, pw, ph };
        c.Fill(plate, 232, 236, 240, 9);
        const float lw = ph * 0.38f, lhh = ph * 0.54f;
        LrLetter(c, i ? 'R' : 'L', px[i] + (pw - lw) / 2, top + (ph - lhh) / 2, lw, lhh);
    }
    for (int r = 0; r < 3; r++)
    {
        for (int k = 0; k < 2; k++)
        {
            const float* b = X_SM[r * 2 + k];
            const float to[4] = { k == 0 ? x0 : x1, y, b[2] * s, b[3] * s };
            c.Btn(b, to, Round(14));
        }
        y += X_SM[r * 2][3] * s + rowGap;
    }
}

// X and Y's other menus: the two screens side by side at the panel's height, the bars above and below each filled with one
// colour from its own edge (the top screen's top and bottom rows' middle, the bottom screen's left edge and last row's middle)
inline void SideFilled(Canvas& c)
{
    const float s = 1280.0f / 720.0f, tw = 400 * s, h = 240 * s, y = (720 - h) / 2, bw = 1280 - tw;
    c.Put(TOP, { 200, 2, 1, 1 }, { 0, 0, tw, y + 1 });
    c.Put(TOP, { 200, 237, 1, 1 }, { 0, y + h - 1, tw, 720 - y - h + 1 });
    c.Put(BOTTOM, { 0, 120, 1, 1 }, { tw, 0, bw, y + 1 });
    c.Put(BOTTOM, { 160, 238, 1, 1 }, { tw, y + h - 1, bw, 720 - y - h + 1 });
    c.Put(TOP, { 0, 0, 400, 240 }, { 0, y, tw, h });
    Part(c, { 0, 0, 320, 240 }, { tw, y, bw, h }, 0);
}

inline void Layout(Screen sc, const float area[4], bool xy, bool xyChoices, float choiceLeft, int choiceRows, std::vector<Piece>& pieces, std::vector<Button>& buttons)
{
    Canvas c(area);
    switch (sc)
    {
    case PARTY: Party(c); break;
    case CHOICES_UP: Choices(c, choiceLeft, choiceRows); break;
    case SUMMARY: case SUMMARY_CONTEST: case SUMMARY_MEMO: case SUMMARY_MOVES: Summary(c, sc); break;
    case OPTIONS: Options(c); break;
    case SAVE: Save(c); break;
    case BOXES: Boxes(c, xy); break;
    case PC_MENU: PcMenu(c, true); break;
    case PC_TEXT_UP: PcMenu(c, false); break;
    case BAG: Bag(c, xyChoices); break;
    case US_PASSPORT: PairUs(c, 0); break;
    case US_TOWNMAP: PairUs(c, 1); break;
    case US_VIDEO: PairUs(c, 2); break;
    case US_SUMMARY: PairUs(c, 3); break;
    case US_DEX: PairUs(c, 4); break;
    case US_BOX: BoxUs(c); break;
    case US_OPTIONS: OptionsUs(c); break;
    case US_BAG: BagUs(c); break;
    case US_PARTY: PartyUs(c); break;
    case US_PELAGO: PelagoUs(c); break;
    case CARD: Card(c, false); break;
    case CARD_BADGES: Card(c, true); break;
    case SOAR: Soar(c); break;
    case DEX_HOME_ONE: DexHome(c); break;
    case DEX_HOME_TWO: DexHomeTwo(c); break;
    case DEX_LIST: DexList(c); break;
    case DEX_ENTRY_UP: DexEntry(c, false); break;
    case DEX_HABITAT_UP: DexEntry(c, true); break;
    case DEX_SEEN_UP: DexSeen(c); break;
    case MAISON_TALK: Maison(c, false); break;
    case MAISON_CARD_UP: Maison(c, true); break;
    case TEAM_PICK: TeamPick(c); break;
    case XY_TOWNMAP: XyTownMap(c); break;
    case XY_DEX_HOME_UP: XyDexHome(c); break;
    case XY_DEX_HABITAT_UP: PairXy(c, 3); break; // (the framed pair, as the built games now have it over XyDexHabitat)
    case XY_PAIR_DEX: PairXy(c, 0); break;
    case XY_PAIR_CAMERA: PairXy(c, 1); break;
    case XY_PAIR_FITTING: PairXy(c, 2); break;
    case XY_PAIR_TUTORIAL: PairXy(c, 4); break;
    case XY_PAIR_PHOTOS: PairXy(c, 5); break;
    case XY_HOLO: World(c, 240); break;
    case US_KEYBOARD: KeyboardUs(c); break;
    case US_TOP_ONLY: World(c, 240); break;
    case US_RIDE: PanelUs(c, { 636, 40, 624, 468 }, 18); break;
    case US_ROTOM: PanelUs(c, { 833, 20, 427, 320 }, 16); break;
    case US_PLAZA: PanelUs(c, { 918, 20, 342, 256 }, 14); break;
    case US_BESIDE: BesideUs(c); break;
    case US_RANK_PICK: RankPickUs(c); break;
    case US_TEAM_LIST: TeamListUs(c); break;
    case US_TEAM_PICK: TeamPick(c); break;
    case NAV_AREA: AreaNav(c, N().at); break;
    case NAV_SEARCH: NavSearch(c); break;
    case NAV_PAGE: NavPage(c, N().px, N().py); break;
    case US_BATTLE_PARTY: BattlePartyUs(c); break;
    case US_BATTLE_DETAIL: BattleDetailUs(c); break;
    case US_BATTLE_BAG: BattleBagUs(c, false); break;
    case US_BATTLE_ROTO: BattleBagUs(c, true); break;
    case SM_XMENU: XMenuSm(c); break;
    case XY_SIDE: SideFilled(c); break;
    case SM_BATTLE_BAG: BattleBagSm(c); break;
    default: break;
    }
    pieces = std::move(c.pieces);
    buttons = std::move(c.buttons);
}

// where a tap at (x, y) of the window touches the bottom screen (false: on no button)
inline bool Touched(const std::vector<Button>& buttons, float x, float y, float& bx, float& by)
{
    for (const Button& b : buttons)
        if (x >= b.area[0] && y >= b.area[1] && x < b.area[0] + b.area[2] && y < b.area[1] + b.area[3])
        {
            if (b.region) { bx = b.r[0] + (x - b.area[0]) / b.area[2] * b.r[2]; by = b.r[1] + (y - b.area[1]) / b.area[3] * b.r[3]; }
            else { bx = b.at[0]; by = b.at[1]; }
            return true;
        }
    return false;
}

} // namespace Menus3ds
