#pragma once
#include <cstdint>
// The Pokémon hub: moving Pokémon between the player's own games, by the rules the real games
// kept (Pal Park, Poké Transfer, Poké Transporter and Pokémon Bank, and trades within a
// generation). Saves are read and written with PKSM-Core (FlagBrew, GPL-3.0, much of it from
// PKHeX), in third_party/PKSM-Core.
//
//   Gen 3  Ruby, Sapphire, Emerald, FireRed, LeafGreen
//   Gen 4  Diamond, Pearl, Platinum, HeartGold, SoulSilver
//   Gen 5  Black, White, Black 2, White 2
//   Gen 6  X, Y, Omega Ruby, Alpha Sapphire
//   Gen 7  Sun, Moon, Ultra Sun, Ultra Moon
//
// Within a generation a Pokémon goes either way, as in a trade; between generations only
// forward, as the real games allowed. A Pokémon is moved, never copied: it leaves the first
// game as it arrives in the second. Before either save is written, both are copied into the
// backups folder beside them, where RESTORE BACKUP finds them.
//
// Nothing here draws anything: the launcher's screens (to come) ask, show, and confirm.
#include <memory>
#include <string>
#include <vector>

namespace PokemonHub
{
// A species for the combined Pokédex's entries (dex_page.h): its English name, types (as PKSM-Core numbers
// them, -1 none) and base stats (HP, Attack, Defense, Sp. Atk, Sp. Def, Speed), from Ultra Sun and Ultra Moon's data.
struct DexSpecies { std::string name; int type1 = -1, type2 = -1; int stats[6] = {}; };
DexSpecies DexSpeciesInfo(int species);


struct Mon
{
    int box = -1, slot = -1;             // 0-based
    int species = 0, form = 0, level = 0;
    std::string nickname, trainer;
    std::string speciesName;             // in English capitals: "SWAMPERT"
    bool shiny = false, egg = false;
    int heldItem = 0;
    unsigned pid = 0;                    // its personality value: nothing the hub does may change it
    int ability = 0;
};

class Save
{
public:
    ~Save();
    // romHack: the game is a ROM hack (Ultra Violet): read-only until its format is known.
    static std::unique_ptr<Save> Open(const std::string& path, std::string& error, bool romHack = false);
    // THE BANK (as PKForge's and Pokemon Bank's idea): boxes of the player's own outside every game, in a folder
    // (<saves>/bank), each Pokemon a file of its own (box-01/07.pk5, its generation in the name) and each box's name
    // in its name.txt. Opened as a Save, so moving in and out is moving between games, by the same checks: a
    // Pokemon keeps the generation it came from, and leaves the Bank only for a game of that generation or newer.
    // There is always an empty box at the end. Open() of a path that is a folder, or ends in "bank", opens it.
    static std::unique_ptr<Save> OpenBank(const std::string& folder, std::string& error);
    // ROM HACKS ON THE CFRU ENGINE (Radical Red, Unbound; PKForge's idea, FullDex's own code): their saves keep
    // Pokemon in their own layout and numbering, so they are read from it, with names from the player's own ROM
    // (SetHackRom: the ROM a hack's save goes with). Read-only. HackLayout(): "" or the layout's name.
    static void SetHackRom(const std::string& savePath, const std::string& romPath);
    std::string HackLayout() const;
    bool IsBank() const;
    bool RenameBox(int box, const std::string& name); // (the Bank's; written at the next Commit)
    const std::string& Path() const;
    int Generation() const;              // 1 to 7
    std::string GameName() const;        // "HeartGold / SoulSilver", "Black 2", "Omega Ruby"
    std::string Trainer() const;
    bool ReadOnly() const;
    int Boxes() const;
    int BoxSlots() const;                // the places in a box: 20 in Red to Crystal, else 30
    std::string BoxName(int box) const;
    int Wallpaper(int box) const;        // the box's wallpaper as the game numbers it; -1 none (the Bank, a ROM hack's own save)
    std::vector<Mon> Box(int box) const; // the Pokémon in it (empty slots left out)
    bool FirstEmpty(int& box, int& slot) const;
    // The game's own Pokedex (the COMBINED POKEDEX page, #165): seen and caught for a National
    // Pokedex number, and the highest number the game knows.
    bool DexSeen(int species) const;
    bool DexCaught(int species) const;
    int MaxSpecies() const;
    bool Changed() const;

    struct Impl;
    std::unique_ptr<Impl> d;

private:
    Save();
};

enum class Verdict
{
    Ok,
    Backwards,      // to an older generation: the real games never allowed it
    NotInGame,      // its species, form, a move, ability, item or ball is not in that game
    Egg,            // eggs only move within a generation
    Empty,          // no Pokémon there
    ReadOnly,       // a ROM hack's save, or a format not written yet
    Full,           // no free box space in the other game
    LastInParty,    // the party's last Pokémon: a game needs one
    Taken,          // that place has a Pokémon in it
    NoEvolution,    // (CanEvolve) not one that evolves by trading, or not holding what it needs
    Locked,         // the box is locked (BOX LOCK)
};

struct Check
{
    Verdict verdict = Verdict::Empty;
    std::string reason;                  // for the player, when not Ok
    std::vector<std::string> losses;     // what it gives up on the way ("FORGETS SURF (HM)")
    int evolvesTo = 0;                   // a trade evolution it could take (0: none)
    std::string evolution;               // "KADABRA WILL EVOLVE INTO ALAKAZAM"
};

// What would happen if the Pokémon at from's box/slot went to `to`.
Check CanMove(const Save& from, int box, int slot, const Save& to);

// Moves it (in memory only, until Commit). evolve: take the trade evolution if there is one.
// toBox/toSlot -1: the first free place.
bool Move(Save& from, int box, int slot, Save& to, bool evolve, std::string& error, int toBox = -1, int toSlot = -1);
// RELEASE (PKForge's batch tools): the Pokemon gone from the save (its place left empty, as the game leaves it).
// Not in a save only read, not an empty place, not the party's last Pokemon that is not an egg. Written at Commit.
bool Release(Save& save, int box, int slot, std::string& error);
// BOX LOCK (PKForge's box tools): a locked box is left as it is. Nothing moves in or out of it, nothing in it is swapped,
// released, edited or sorted, and a search for a free place passes it by. Kept per save file in the file given
// (one "box<TAB>save path" a line), so it lasts between starts. Not the party.
void SetBoxLockFile(const std::string& file);
bool BoxLocked(const Save& save, int box);
void LockBox(const Save& save, int box, bool on);
// WALLPAPER (PKForge's box tools): the box's wallpaper, as the game numbers it (written at Commit). Not in a save only
// read, the Bank or a locked box.
bool SetWallpaper(Save& save, int box, int wallpaper, std::string& error);

// EVOLVE AS IF TRADED, without moving it: a shortcut the real games never had, so the launcher
// offers it only when the player has turned it on. Same rules as a trade: the right held item
// (used up), and an Everstone stops it. (Karrablast and Shelmet need each other: not this way.)
Check CanEvolve(const Save& save, int box, int slot);
bool Evolve(Save& save, int box, int slot, std::string& error);
// Writes one changed save, backed up first.
bool Commit(Save& save, std::string& error, std::vector<std::string>* backups = nullptr);

// Writes the changed saves, each backed up first; when the second cannot be written, the first
// is put back, so a Pokémon is never in both games or in neither.
bool Commit(Save& a, Save& b, std::string& error, std::vector<std::string>* backups = nullptr);


// ---- Added for the launcher's Move Pokémon page and trades -------------------------------------

// A Pokémon's place: a box and its slot, or the party (box PARTY, slot 0 to 5). As a place to go,
// box ANY_BOX means the first free place in the boxes, TO_PARTY the end of the party.
const int PARTY = -1;
const int ANY_BOX = -1;
const int TO_PARTY = -2;

// The party (box PARTY in each Mon), and whether a place is free.
std::vector<Mon> Party(const Save& save);
bool Free(const Save& save, int box, int slot);
bool PartyFull(const Save& save);

// Moving to a chosen place (CanMove above checks the Pokémon; this, the place too).
Check CanMoveTo(const Save& from, int box, int slot, const Save& to, int toBox, int toSlot);

// SWAP: one Pokémon each way between two of the player's games, as a trade (so both games must
// let the other's in: in practice the same generation). Karrablast and Shelmet traded for each
// other both evolve, as they do in Black and White.
Check CanSwap(const Save& a, int boxA, int slotA, const Save& b, int boxB, int slotB);
bool Swap(Save& a, int boxA, int slotA, Save& b, int boxB, int slotB, bool evolve, std::string& error);

// A Pokémon as sent to another device (a friend's trade, or the player's own other device):
// its generation and bytes, and what it is, to show before it is accepted.
struct Packed
{
    int generation = 0;
    std::vector<uint8_t> data;
    Mon mon;
    std::string game; // the game it comes from
};
bool Pack(const Save& save, int box, int slot, Packed& out, std::string& error);
// tradedFor: the species going the other way in a trade (0: none), for Karrablast and Shelmet.
Check CanReceive(const Packed& p, const Save& to, int tradedFor = 0);
bool Receive(Save& to, const Packed& p, bool evolve, int tradedFor, std::string& error, int toBox = ANY_BOX, int toSlot = -1);
// SUMMARY (the Hub's inspector, as PKForge's): what a Pokemon is, in a language PKSM-Core has names in ("en", "ja",
// "fr", "it", "de", "es", "ko", "zh"; others: English). Stats in the order HP, Attack, Defense, Sp. Atk, Sp. Def, Speed.
struct MonDetails
{
    bool ok = false, shiny = false, egg = false, pokerus = false;
    std::string species, nickname, nature, ability, item, trainer, ball, met, game, hiddenPower;
    int level = 0, tid = 0, sid = 0, metLevel = 0, friendship = 0, generation = 0;
    int stats[6] = {}, ivs[6] = {}, evs[6] = {};
    std::string moves[4];
    int pp[4] = {};
    std::vector<std::string> problems; // (CHECK: what a game or PKHeX would not let be, in English capitals; empty: nothing found)
};
MonDetails Details(const Save& save, int box, int slot, const std::string& lang);
// The Pokemon as Pokemon Showdown's text (English names), for sharing a set.
std::string Showdown(const Save& save, int box, int slot);
// EDIT (as PKForge's editor, its first tools; the launcher keeps it off until the player turns it on). Box Pokemon
// only. Nature and ability only from Generation 5, where they are not tied to the Pokemon's personality value.
enum class Edit { MaxIvs, ClearEvs, Level100, MaxFriendship, NextNature, OtherAbility };
bool EditMon(Save& save, int box, int slot, Edit what, std::string& error);
// THE FULL EDITOR's choices (PKForge's editor): the moves (kind 0) or held items (kind 1) the Pokemon's game has whose
// names, in the language given, hold `query` (case and accents aside; those starting with it first), at most `max`, as
// (number, name). Then SetMove (index 0 to 3), SetHeldItem (0: none) and SetLevel (1 to 100). Box Pokemon only.
std::vector<std::pair<int, std::string>> EditChoices(const Save& save, int box, int slot, int kind, const std::string& query, const std::string& lang, size_t max);
bool SetMove(Save& save, int box, int slot, int index, int move, std::string& error);
bool SetHeldItem(Save& save, int box, int slot, int item, std::string& error);
bool SetLevel(Save& save, int box, int slot, int level, std::string& error);
// Typed IVs (0 to 31) or EVs (at most 255 each in Gen 3 to 5, 252 from Gen 6, 510 in all): six numbers in the order
// HP, Attack, Defense, Sp. Atk, Sp. Def, Speed, or one number for all six.
bool SetStats(Save& save, int box, int slot, bool evs, const std::vector<int>& values, std::string& error);
// PKHeX's editor ideas, the next ones: 0 shiny on or off (the personality value made again with the same nature,
// gender, ability and form), 1 the next ball the game has, 2 give Pokerus, 3 take it away. Then the original trainer's
// name (1 to 7 letters to Gen 5, 12 after) and the level it was met at (0 to 100; 0 for a hatched egg).
bool EditDetail(Save& save, int box, int slot, int what, std::string& error);
bool SetTrainerName(Save& save, int box, int slot, const std::string& name, std::string& error);
bool SetMetLevel(Save& save, int box, int slot, int level, std::string& error);
// Where and when it was met: EditChoices kind 2 lists the places of its generation; the date as text, "2008-03-15"
// (year 2000 to 2099; Gen 3 keeps none). MetDateText: its date that way, empty for Gen 3.
bool SetMetPlace(Save& save, int box, int slot, int place, std::string& error);
int PlaceByName(const Save& save, int box, int slot, const std::string& name); // (the met place number its game gives that name; -1 none)
bool SetMetDate(Save& save, int box, int slot, const std::string& text, std::string& error);
std::string MetDateText(const Save& save, int box, int slot);
// The numbers behind a Pokemon, for the checks the launcher makes on the game's own data: national species, form,
// level, moves (0: none), generation (3 to 7) and whether it is an egg. False if no Pokemon is there.
// FIX IT (the legality check's safe fixes): an ability it cannot have becomes its first, a gender its personality
// value does not give gets a personality value that gives it (same nature, ability, shininess), a ball its game
// does not have becomes a Poke Ball. Moves, met places and the rest are left for the player. Box Pokemon only.
// fixed: how many things changed (0: nothing to fix).
bool FixLegal(Save& save, int box, int slot, int& fixed, std::string& error);
// CAUGHT AS THE GAME CATCHES (Gen 3 and 4, a wild Pokémon; Gen 3 as Method H): its personality value and IVs made to follow from one random seed
// the way Diamond, Pearl and Platinum (Method J; hgss: HeartGold and SoulSilver's Method K) make a wild Pokémon, so a
// checker such as PKHeX finds how it was caught. Its nature, ability, gender and not being shiny stay; its IVs stay too,
// or are lowered as little as can be (3 a stat at most). A shiny one is left. dropped: the IV points it lost. False with
// nothing changed when it already follows from a seed, or none was found.
bool FixPidIv(Save& save, int box, int slot, bool hgss, int& dropped, std::string& error);
// (A national species number as the GBA games number them inside: Treecko 277, Bulbasaur 1.)
int Gen3Species(int national);
// (And back: the GBA games' own number to the national one; 0 for none.)
int NationalFromGen3(int gen3);
// (A Gen 6 or 7 met location's name in a language, "en" and so on; English when it has none; "" none.)
std::string LocationName(int gen, int id, const std::string& lang);
bool Basics(const Save& save, int box, int slot, int& species, int& form, int& level, int moves[4], int& gen, bool& egg);
// Within one save (or the Bank): a Pokemon to another place, swapped with what is there. Boxes only.
bool MoveInside(Save& save, int box, int slot, int toBox, int toSlot, std::string& error);
// A new nickname (12 letters at most; the species' own name: none).
bool Nickname(Save& save, int box, int slot, const std::string& name, std::string& error);

// MYSTERY GIFT: Wonder Card files the player has (.pcd or .wc4 for Gen 4, .pgf for Gen 5), given to a save as the
// game's Mystery Gift does (the deliveryman hands it over). Only cards of the save's generation are listed.
struct Gift { std::string file, title; int generation = 0, species = 0; bool pokemon = false; };
std::vector<Gift> GiftsIn(const std::string& folder, const std::string& savePath);
bool GiveGiftFile(const std::string& savePath, const std::string& file, std::string& title, std::string& error);

// NUZLOCKE REPORT: the save's Pokemon (party and boxes) by where they were met, each place's first and the others,
// in the language given. lines: one a place ("Route 201: Starly, Lv 3   +2: Bidoof, Kricketot"); places and
// pokemon: the counts.
struct Report { std::vector<std::string> lines; int places = 0, pokemon = 0; };
Report NuzlockeReport(const std::string& savePath, const std::string& lang);

// TRAINER CARD: what the save says of its trainer, and its bag's count. Tools (with editing on): money to the most,
// and every item the bag has (not key items, TMs or mail) to 99.
struct TrainerCard { bool ok = false; std::string name; int tid = 0, sid = 0, badges = 0, hours = 0, minutes = 0, items = 0, kinds = 0; long long money = 0; };
TrainerCard TrainerOf(const std::string& savePath);
enum class SaveTool { MaxMoney, RefillItems, HatchEggs }; // (HatchEggs: every egg in the boxes hatches after a few steps)
// THE BAG (PKHeX's bag editor): a game's pockets and what is in them (national item numbers), in a language.
struct BagItem { int slot = 0, id = 0, count = 0; std::string name; };
struct BagPouch { int pouch = 0; std::string name; int slots = 0, most = 0; std::vector<BagItem> items; };
std::vector<BagPouch> Bag(const Save& save, const std::string& lang);
// How many in a pocket's place (0: takes it away, the rest closing up); an item into its own pocket (to its stack, or
// the first free place); the items the game has whose names hold `query`; an item's name; its pocket (-1: none).
bool SetBagCount(Save& save, int pouch, int slot, int count, std::string& error);
bool AddBagItem(Save& save, int id, int count, std::string& error, int* added = nullptr);
std::vector<std::pair<int, std::string>> BagChoices(const Save& save, const std::string& query, const std::string& lang, size_t max);
std::string ItemName(int id, const std::string& lang);
std::string SpeciesIn(int species, const std::string& lang); // (a species' name in the player's language)
int BagPouchOf(const Save& save, int id);
// LIVING DEX AUTOPILOT (PKForge's): the whole Bank in Pokedex order, one of each kind in its own place (box 1 holds
// numbers 1 to 30, and so on), every other one after, as they are (a ROM hack's Pokemon too). Up to the end of the
// newest generation it holds. missing: the numbers it has none of.
bool LivingDex(Save& bank, int& placed, int& extra, std::vector<int>& missing, std::string& error);
bool UseSaveTool(const std::string& savePath, SaveTool what, int& changed, std::string& error);
// (Tests, SSR_EGG_TEST: box 1's first Pokémon made an egg with 40 cycles to go, Hatch Eggs Soon, then read again.)
std::string EggSelfTest(const std::string& savePath);
// HALL OF FAME, ROAMING POKEMON, THE DAY CARE AND EVENT FLAGS of Ruby to Ultra Moon (the official games' saves; Ruby to
// LeafGreen's Hall of Fame and roamer are read by the Saves page itself; Sun to Ultra Moon keep no Hall of Fame PKHeX
// knows). The flags' names are PKHeX's.
struct HofMon { int species = 0, level = 0; };
struct HofTeam { std::vector<HofMon> mons; int year = 0, month = 0, day = 0; };
std::vector<HofTeam> HallOfFame(const std::string& savePath); // (Diamond to Alpha Sapphire: the teams that became Champion and when, the oldest first)
struct Roamer { int species = 0, level = 0; bool active = false; };
std::vector<Roamer> Roamers(const std::string& savePath); // (Diamond to Alpha Sapphire)
struct DaycareMon { int species = 0, level = 0, levelNow = 0, gender = 2; std::string nickname; };
struct Daycare { bool ok = false; std::vector<DaycareMon> mons; bool eggWaiting = false, canBreed = false; };
int DaycarePlaces(const std::string& savePath); // (Omega Ruby and Alpha Sapphire: 2, Route 117 and the Battle Resort; the others 1)
Daycare DaycareOf(const std::string& savePath, int place = 0);
bool DaycareEggNow(const std::string& savePath, std::string& error, int place = 0); // (an egg waits at the Day Care, as if found: backed up first)
struct EventFlag { int number = 0; char kind = 0; std::string name; bool on = false; }; // (kind: s story, g gifts and trades, e events, r legendary Pokemon, * useful)
std::vector<EventFlag> EventFlags(const std::string& savePath, const std::string& lang);
bool SetEventFlag(const std::string& savePath, int number, bool on, std::string& error);
std::string ExtrasSelfTest(const std::string& savePath);
std::string GbSelfTest(const std::string& savePath, const std::string& other); // (a test, on copies: a save described; the first Pokemon checked against, and with SSR_GB_MOVE moved to, the other)
std::string DaycareSelfTest(const std::string& savePath); // (a test, on a copy: two from the boxes put in the Day Care, then Egg Ready Now)

// SORT a box (not the party): by National Pokedex number, level, IVs in all, type, or the order they were caught in.
enum class SortBy { Dex, Level, Ivs, Type, Caught };
bool SortBox(Save& save, int box, SortBy by, std::string& error);

// SHOWDOWN IMPORT (PKForge's): a set as Pokemon Showdown writes it (English names; the first set in the text), made a
// Pokemon of the save's generation, its trainer the save's, in `box` (its first free place) or, ANY_BOX, the first free
// place. Not into the Bank, a save only read or a locked box. Written at Commit. On success name is the species
// ("GARCHOMP") and toBox / toSlot where it went; on failure error is one of: UNKNOWN or NOT IN GAME or NOT ITS ABILITY
// (name: what, as written) or a sentence in capitals.
bool ImportShowdown(Save& save, const std::string& text, int box, std::string& name, int& toBox, int& toSlot, std::string& error);
// Takes it out (once the other side has it). Not the last Pokémon of the party.
Check CanRemove(const Save& save, int box, int slot);
bool Remove(Save& save, int box, int slot, std::string& error);

}
