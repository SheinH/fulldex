#include "folders.h"
#include "memory_link.h"
// MANAGE SAVES (a game's menu): one game's saves on a page of their own, the Hub's page 3 (HubMode
// 3), its list on the left and its save states on the right (below, on an upright phone).
//  - Game Save: when it was saved, its size, whether it looks right (Health) and how it stands with
//    the cloud; A on it: sync now, choose which save to keep, or go back to the newest good backup.
//  - Restore A Backup (the backups folder beside the saves, as the game makes them), Export Save (a
//    copy in the exports folder), Import Save (from the import folder, or a file chosen on Windows),
//    Memory Link (Black 2 and White 2: a Black or White save's memories, memory_link.h),
//    Play From Quick Save, Undo Delete (a slot deleted here), Open Saves Folder, Delete Save.
//  - The ten slots of the game's SAVE and LOAD pages as cards, with their pictures: Play From Slot
//    starts the game straight from one (--state-load), Delete Slot keeps it as .deleted until Undo.
// Nothing here changes a ROM. A save is backed up before anything replaces or deletes it, and a
// save changed here goes up to the cloud at once when cloud saves are on (a deleted one is taken
// out of the cloud too: Google Drive keeps it in its bin). Save states stay on each device.
// The platform does what only it can (Saves().request): open a folder, choose a file (Windows),
// start the game from a state (PlayState). Included by launcher.h, inside namespace Launcher.

enum { SV_SAVE, SV_RESTORE, SV_EXPORT, SV_IMPORT, SV_QUICK, SV_UNDO, SV_FOLDER, SV_DELETE, SV_LINK, SV_INFO, SV_GIFT, SV_NUZLOCKE, SV_TRAINER, SV_SNAPSHOT, SV_HOF, SV_ROAMER, SV_DAYCARE, SV_FLAGS };
struct SaveHealth { int state = 0; std::string label, why; }; // 0 no save yet, 1 looks right, 2 a problem
struct SavesState
{
    std::string rom, name, save, cloudKey; // the game's ROM and name, its save, that save as cloud saves name it
    bool ds = true;
    bool link = false;      // Black 2 or White 2: the Memory Link row
    bool hack = false;      // a ROM hack: the Hub's tools only read its save (its items and data may be its own)
    size_t dsBytes = 524288; // Named DS hacks may expand their cartridge flash.
    size_t want = 0;        // the save's size when not a DS or GBA game's (a 3DS game's: X and Y 405 KB, Omega Ruby and Alpha Sapphire 472 KB, Sun and Moon 431 KB, Ultra Sun and Ultra Moon 435 KB)
    int listFirst = 0;      // the first of the rows shown, when they do not all fit
    std::string deleted;    // the slot deleted last (kept as <slot>.deleted until Undo Delete)
    std::string gameSave;   // a 3DS game's own save (its folder's data/user/savedata/<title id>/main), "" for the others
    std::string request;    // for the platform: "#folder:<dir>", "#play:<state>", "#replay" ("" nothing)
    std::string msg;        // what the last thing done here came to
    std::string playAnyway; // a ROM played once more without the save check (Play Anyway)
    // (The slots as drawn, for taps and the arrows: columns, where the first card is, a card's size.)
    int cols = 5, gx = 0, gy = 0, cw = 0, ch = 0, cg = 0, firstRow = 0, visRows = 2;
    bool stacked = false;
    Glass::Picture thumb[10];
    long long thumbAt[10] = {};
    long long healthAt = -2; SaveHealth health; // (worked out again when the save changes)
    long long linkAt = -2; std::string linkSub;  // (the Memory Link row's line, the same way)
};
// Keep vanilla health checks unchanged; only the verified named hack's profile
// uses the expanded flash. A DS save size is separate from `want`, which also
// marks 3DS saves as having no emulator save-state slots in this UI.
inline size_t DsSaveBytes(const Game& g)
{
    const auto* profile = g.platform == DS && g.known ? DsHackProfiles::Find(g.code) : nullptr;
    return profile && profile->saveMemType == 7 ? 1048576 : 524288;
}
inline size_t SavesWant(const SavesState& s) { return s.ds ? s.dsBytes : s.want; }
inline SavesState& Saves() { static SavesState s; return s; }
// A 3DS game's save size (X and Y, Omega Ruby and Alpha Sapphire, Sun and Moon, Ultra Sun and Moon); 0 for any other
// game. (Play's check used to take every game that is not a DS one for a GBA one: Ultra Moon's 435 KB save said
// "this game's saves are 128 KB".)
inline size_t SavesWant3ds(const Game& g)
{
    if (g.platform != N3DS) return 0;
    return (g.code == "EKJA" || g.code == "EK2A" ? 0x65600 : g.code == "A2AA" || g.code == "A2BA" ? 0x6CC00 : g.code == "BNDA" || g.code == "BNEA" ? 0x6BE00 : 0x76000);
}
// A game's save size for the save checks: a DS game's (DsSaveBytes: 512 KB, Boundless Black 2's 1 MB), a 3DS
// game's (SavesWant3ds), 0 a GBA game's (SaveHealthOfData's 128 KB). (PR #281)
inline size_t SavesWantOf(const Game& g) { return g.platform == DS ? DsSaveBytes(g) : SavesWant3ds(g); }
inline bool SavesDs() { return Saves().ds; }
// The state Play From Slot starts a game from (taken by the platform's launch, then cleared).
inline std::string& PlayState() { static std::string s; return s; }

inline long long SvTime(const std::string& p)
{
    std::error_code ec;
    const auto t = std::filesystem::last_write_time(std::filesystem::u8path(p), ec);
    return ec ? 0 : (long long)t.time_since_epoch().count();
}
inline bool SvExists(const std::string& p) { std::error_code ec; return std::filesystem::is_regular_file(std::filesystem::u8path(p), ec); }
inline long long SvSize(const std::string& p) { std::error_code ec; const auto n = std::filesystem::file_size(std::filesystem::u8path(p), ec); return ec ? -1 : (long long)n; }
inline std::string SvDir(const std::string& save) { return std::filesystem::u8path(save).parent_path().u8string(); }
inline std::string SvKB(long long n) { return n >= 1024 ? std::to_string(n / 1024) + " KB" : std::to_string(n) + " bytes"; }
inline std::string SavesStatePath() { return FolderSet::StateOf(Saves().save); } // (FOLDERS)
inline std::string SavesSlot(int i) { return StateSlots::Path(SavesStatePath(), i); }
// "4 Nov 2026, 12:44" from a backup's "2026-11-04 12:44:55".
inline std::string SvBackupWhen(const std::string& l)
{
    static const char* months[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    if (l.size() < 16) return l;
    const int m = std::max(1, std::min(12, atoi(l.substr(5, 2).c_str())));
    return std::to_string(atoi(l.substr(8, 2).c_str())) + " " + months[m - 1] + " " + l.substr(0, 4) + ", " + l.substr(11, 5);
}

// Whether a save looks right for the game: the size it uses (DS Pokemon: 512 KB; GBA: 128 KB, and
// 16 bytes more with a clock), and not blank. (What is in it is the game's to check.)
inline SaveHealth SaveHealthOfData(const std::vector<unsigned char>& d, bool ds, bool exists, size_t own = 0)
{
    SaveHealth h;
    if (d.empty())
    {
        if (exists) { h.state = 2; h.label = "Problem"; h.why = "It is empty or cannot be read."; }
        else h.label = "No Save Yet";
        return h;
    }
    const size_t want = own ? own : ds ? 524288 : 131072;
    if (d.size() != want && !(!ds && !own && d.size() == want + 16))
    {
        h.state = 2; h.label = "Problem";
        h.why = "It is " + SvKB((long long)d.size()) + ", but this game's saves are " + SvKB((long long)want) + ".";
        return h;
    }
    bool ff = true, zero = true;
    for (size_t i = 0; i < want && (ff || zero); i++) { ff = ff && d[i] == 0xFF; zero = zero && d[i] == 0; }
    if (ff || zero) { h.state = 2; h.label = "Problem"; h.why = "It is blank: nothing has been saved in it."; return h; }
    h.state = 1; h.label = "Healthy"; h.why = "It is the size this game uses, with a game saved in it.";
    return h;
}
inline SaveHealth SaveHealthOf(const std::string& save, bool ds, size_t own = 0)
{
    SaveHealth h = SaveHealthOfData(SaveBackups::Read(save), ds, SvExists(save), own);
    // (Blank, and no backup ever had a game in it: a new game not saved yet (a GBA game makes its
    // blank save at once), not a lost one, so no "Problem" and no question before Play.)
    if (h.state == 2 && h.why.rfind("It is blank", 0) == 0)
    {
        for (const SaveBackups::Entry& e : SaveBackups::List(save))
            if (SaveHealthOfData(SaveBackups::Read(e.path), ds, true, own).state == 1) return h;
        h = SaveHealth();
        h.label = "No Save Yet";
    }
    return h;
}
inline const SaveHealth& SavesHealth()
{
    SavesState& s = Saves();
    const long long at = SvTime(s.save) ^ SvSize(s.save);
    if (at != s.healthAt) { s.healthAt = at; s.health = SaveHealthOf(s.save, s.ds, SavesWant(s)); }
    return s.health;
}
// The newest backup that looks right ("" none), and when it was made.
inline std::string SavesBestBackup(std::string& when)
{
    for (const SaveBackups::Entry& e : SaveBackups::List(Saves().save))
        if (SaveHealthOf(e.path, Saves().ds, SavesWant(Saves())).state == 1) { when = SvBackupWhen(e.label); return e.path; }
    return "";
}
// A copy of the save in the backups folder, named as the game names its own (so Restore A Backup
// lists it): <name>-YYYYMMDD-HHMMSS.sav. "" if it could not be made (or there is no save).
inline std::string SavesBackUp(const std::string& save)
{
    namespace fs = std::filesystem;
    const std::vector<unsigned char> d = SaveBackups::Read(save);
    if (d.empty()) return "";
    const fs::path p = fs::u8path(save), dir = p.parent_path() / "backups";
    std::error_code ec;
    fs::create_directories(dir, ec);
    const time_t t = time(nullptr);
    std::tm lt{};
    if (const std::tm* p = std::localtime(&t)) lt = *p;
    char when[32];
    strftime(when, sizeof when, "%Y%m%d-%H%M%S", &lt);
    const std::string out = (dir / fs::u8path(p.stem().u8string() + "-" + when + ".sav")).u8string();
    std::string error;
    if (SvExists(out)) return out; // (made this second: the same save)
    if (FILE* f = fopen(out.c_str(), "wb"))
    {
        const bool ok = fwrite(d.data(), 1, d.size(), f) == d.size();
        if (fclose(f) == 0 && ok) return out;
    }
    remove(out.c_str());
    return "";
}

// SNAPSHOTS (PKForge's idea): copies of the save the player takes and keeps, in snapshots/ beside the saves, named
// <save>-YYYYMMDD-HHMMSS.sav. Backups come and go; a snapshot stays until the player deletes it. Newest first,
// with when it was taken as SvBackupWhen reads it ("YYYY-MM-DD HH:MM:SS").
struct SvSnapshot { std::string path, label; };
inline std::string SavesSnapshotDir(const std::string& save) { return SvDir(save) + "/snapshots"; }
inline std::vector<SvSnapshot> SavesSnapshots(const std::string& save)
{
    namespace fs = std::filesystem;
    std::vector<SvSnapshot> out;
    const std::string stem = fs::u8path(save).stem().u8string() + "-";
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(fs::u8path(SavesSnapshotDir(save)), ec))
    {
        const std::string n = e.path().filename().u8string();
        if (n.size() != stem.size() + 19 || n.compare(0, stem.size(), stem) || n.compare(n.size() - 4, 4, ".sav")) continue;
        const std::string t = n.substr(stem.size(), 15); // YYYYMMDD-HHMMSS
        if (t[8] != '-') continue;
        out.push_back({ e.path().u8string(), t.substr(0, 4) + "-" + t.substr(4, 2) + "-" + t.substr(6, 2) + " " + t.substr(9, 2) + ":" + t.substr(11, 2) + ":" + t.substr(13, 2) });
    }
    std::sort(out.begin(), out.end(), [](const SvSnapshot& a, const SvSnapshot& b) { return a.label > b.label; });
    return out;
}
inline std::string SavesTakeSnapshot(const std::string& save)
{
    namespace fs = std::filesystem;
    const std::vector<unsigned char> d = SaveBackups::Read(save);
    if (d.empty()) return "";
    std::error_code ec;
    fs::create_directories(fs::u8path(SavesSnapshotDir(save)), ec);
    const time_t t = time(nullptr);
    std::tm lt{};
    if (const std::tm* p = std::localtime(&t)) lt = *p;
    char when[32];
    strftime(when, sizeof when, "%Y%m%d-%H%M%S", &lt);
    const std::string out = SavesSnapshotDir(save) + "/" + fs::u8path(save).stem().u8string() + "-" + when + ".sav";
    if (SvExists(out)) return out;
    std::string error;
    return SaveBackups::Replace(out, d, error) ? out : "";
}

// The cloud, for this game's save: 0 off, 1 synced, 2 different from the cloud's, 3 not synced
// yet (or not reached), 4 syncing.
inline int SavesCloud(std::string& label)
{
    HubLoad();
    HubState& h = Hub();
    std::lock_guard<std::mutex> l(h.m);
    if (!HubOnLocked(h)) { label = "Cloud Off"; return 0; }
    if (h.busy) { label = "Syncing"; return 4; }
    const auto it = h.results.find(Saves().cloudKey);
    if (it != h.results.end() && it->second.outcome == CloudSaves::Outcome::Conflict) { label = "Different"; return 2; }
    if (it != h.results.end() && it->second.outcome == CloudSaves::Outcome::Failed) { label = "Not Reached"; return 3; }
    if (h.synced.count(GameFolders::FileKey(Saves().cloudKey))) { label = "Synced"; return 1; }
    label = "Not Synced"; return 3;
}
inline bool SavesCloudOn() { HubLoad(); HubState& h = Hub(); std::lock_guard<std::mutex> l(h.m); return HubOnLocked(h); }
inline std::string SavesProvider() { HubLoad(); HubState& h = Hub(); std::lock_guard<std::mutex> l(h.m); return HubProvider(h.set.provider); }
// Sync this save now (resolve -1), or keep this device's (0) or the cloud's (1).
inline bool SavesSync(int resolve)
{
    HubState& h = Hub();
    std::lock_guard<std::mutex> l(h.m);
    if (h.busy || !HubOnLocked(h)) return false;
    h.busy = 2; h.cancel = false; h.msg = "Syncing..."; h.version++;
    const std::vector<std::string> paths = { Saves().cloudKey };
    HubStart([paths, resolve] { HubSyncJob(paths, resolve); });
    return true;
}
// (On the worker: the save taken out of the cloud, after it was deleted here.)
inline void SavesForgetJob(std::string path)
{
    HubState& h = Hub();
    CloudSaves::Settings s;
    std::string dir;
    { std::lock_guard<std::mutex> l(h.m); s = h.set; dir = h.dir; }
    std::unique_ptr<CloudSaves::Sync> sync = CloudSaves::FromSettings(s, dir + "/cloud-state.txt", HubDevice());
    CloudSaves::Result r;
    if (sync) r = sync->Forget(path);
    std::lock_guard<std::mutex> l(h.m);
    h.busy = 0;
    h.results.erase(path);
    HubReadState(h);
    h.msg = !sync ? "Deleted here. Cloud saves are not set up."
          : r.outcome == CloudSaves::Outcome::Failed ? "Deleted here, but not in the cloud: " + r.message + ". Delete it again when it can be reached."
          : "Deleted here and in " + std::string(HubProvider(s.provider)) + ".";
    h.version++;
}
inline void SavesSay(const std::string& m) { Saves().msg = m; Hub().version++; }

// The size a game's save should be (SavesState::want): a DS game's by its code, a 3DS game's; 0 a GBA game's.
// Fills in the game the page is for (also for the check before Play, from the game list).
inline void SavesFor(const Game& g, const std::string& save)
{
    SavesState& s = Saves();
    if (s.rom != g.rom || s.save != save) { s.deleted.clear(); for (long long& t : s.thumbAt) t = -1; s.healthAt = -2; s.linkAt = -2; }
    s.rom = g.rom; s.name = ShortName(g); s.save = save; s.cloudKey = HubSavePath(g); s.ds = g.platform == DS; s.dsBytes = DsSaveBytes(g); s.want = SavesWant3ds(g);
    s.link = g.platform == DS && (g.code.rfind("IRE", 0) == 0 || g.code.rfind("IRD", 0) == 0);
    s.hack = IsHack(g) && !(HubWritableHack(g) && g.platform == DS); // (GBA hacks: the Bank only, for now)
    s.gameSave.clear();
    if (g.platform == N3DS && !g.folder.empty())
    {
        static const char* const ids[][2] = { { "EKJA", "0004000000055D00" }, { "EK2A", "0004000000055E00" }, { "ECRA", "000400000011C400" },
                                             { "ECLA", "000400000011C500" }, { "BNDA", "0004000000164800" },
                                             { "BNEA", "0004000000175E00" }, { "A2AA", "00040000001B5000" }, { "A2BA", "00040000001B5100" } };
        for (const auto& id : ids)
            if (g.code == id[0]) s.gameSave = g.folder + "/data/user/savedata/" + id[1] + "/main";
    }
}
// Manage Saves chosen in a game's menu: its page.
inline void OpenSaves(const Game& g, const std::string& save)
{
    SavesFor(g, save);
    SavesState& s = Saves();
    s.request.clear(); s.msg.clear(); s.firstRow = 0;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(SvDir(save) + "/import"), ec); // (where Import Save looks)
    GlassFocus& F = Focus();
    F.page = SIDE_HUB; F.side = -1; F.popup = -1; F.banner = 0; F.prow = 0; F.pact = -1; F.rScroll = 0; F.nScroll = 0; F.dScroll = 0;
    Mover().open = false;
    HubMode() = 3;
    HubLoad();
    { HubState& h = Hub(); std::lock_guard<std::mutex> l(h.m); if (!h.busy) h.msg.clear(); }
    Hub().version++;
}

// HALL OF FAME (Ruby to LeafGreen): the teams that became Champion, kept in the save's sectors 28 and 29 (3968 bytes of
// each: 50 teams of 6, each a trainer ID, a personality value, species (9 bits) and level (7), and a nickname), the
// latest last. Read only. Empty: none, or not a GBA game's save.
struct SvHofMon { int species = 0, level = 0; };
// (A Gen 3 species number as a national one: the Hub's table, so none in a build without the Hub.)
inline int HubNationalFromGen3(int g3)
{
#ifdef SSR_POKEMON_HUB
    return PokemonHub::NationalFromGen3(g3);
#else
    (void)g3;
    return 0;
#endif
}
inline std::vector<std::vector<SvHofMon>> SavesHallOfFame(const std::string& path)
{
    std::vector<std::vector<SvHofMon>> teams;
    std::vector<unsigned char> d;
    if (FILE* f = fopen(path.c_str(), "rb"))
    {
        d.resize(0x20000);
        if (fread(d.data(), 1, d.size(), f) != d.size()) d.clear();
        fclose(f);
    }
    auto u32 = [&](size_t o) { return (uint32_t)d[o] | (uint32_t)d[o + 1] << 8 | (uint32_t)d[o + 2] << 16 | (uint32_t)d[o + 3] << 24; };
    if (d.size() < 0x20000 || u32(0x1CFF8) != 0x08012025u || u32(0x1DFF8) != 0x08012025u) return teams;
    std::vector<unsigned char> h(d.begin() + 0x1C000, d.begin() + 0x1C000 + 0xF80);
    h.insert(h.end(), d.begin() + 0x1D000, d.begin() + 0x1D000 + 0xF80);
    for (int t = 0; t < 50; t++)
    {
        std::vector<SvHofMon> team;
        for (int m = 0; m < 6; m++)
        {
            const size_t o = (size_t)t * 120 + m * 20;
            const int v = h[o + 8] | h[o + 9] << 8, sp = v & 0x1FF, lv = v >> 9 & 0x7F;
            const int nat = sp ? HubNationalFromGen3(sp) : 0;
            if (nat > 0 && lv > 0) team.push_back({ nat, lv });
        }
        if (team.empty()) break;
        teams.push_back(team);
    }
    return teams;
}
// ROAMING POKEMON (Ruby to LeafGreen): the legendary that roams the region, in the save's large block (sectors 1 to 4
// of the newer of its two slots, 3968 bytes each): IVs, personality value, species, HP, level, status, contest stats and
// whether it still roams, at 0x3144 (Ruby, Sapphire), 0x31DC (Emerald) or 0x30D0 (FireRed, LeafGreen), as PKHeX reads
// it. Read only. species 0: none (or not a GBA game's save).
struct SvRoamer { int species = 0, level = 0, hp = 0; bool active = false; };
inline SvRoamer SavesRoamer(const std::string& save, const std::string& rom)
{
    SvRoamer r;
    char code[4] = {};
    if (FILE* f = fopen(rom.c_str(), "rb")) { if (fseek(f, 0xAC, SEEK_SET) != 0 || fread(code, 1, 4, f) != 4) code[0] = 0; fclose(f); }
    const std::string c(code, 3);
    const size_t at = c == "AXV" || c == "AXP" ? 0x3144 : c == "BPE" ? 0x31DC : c == "BPR" || c == "BPG" ? 0x30D0 : 0;
    if (!at) return r;
    std::vector<unsigned char> d(0x20000);
    if (FILE* f = fopen(save.c_str(), "rb")) { if (fread(d.data(), 1, d.size(), f) != d.size()) d.clear(); fclose(f); } else d.clear();
    if (d.size() < 0x1C000) return r;
    auto u16 = [&](size_t o) { return (int)(d[o] | d[o + 1] << 8); };
    auto u32 = [&](size_t o) { return (uint32_t)d[o] | (uint32_t)d[o + 1] << 8 | (uint32_t)d[o + 2] << 16 | (uint32_t)d[o + 3] << 24; };
    // (The newer slot: its sectors signed, the larger save count.)
    int slot = -1;
    uint32_t best = 0;
    for (int s = 0; s < 2; s++)
    {
        const size_t base = (size_t)s * 14 * 0x1000;
        if (u32(base + 0xFF8) != 0x08012025u) continue;
        const uint32_t count = u32(base + 0xFFC);
        if (slot < 0 || count > best) { slot = s; best = count; }
    }
    if (slot < 0) return r;
    std::vector<unsigned char> large(4 * 0xF80);
    int have = 0;
    for (int k = 0; k < 14; k++)
    {
        const size_t sec = ((size_t)slot * 14 + k) * 0x1000;
        const int id = u16(sec + 0xFF4);
        if (id < 1 || id > 4 || u32(sec + 0xFF8) != 0x08012025u) continue;
        std::copy(d.begin() + sec, d.begin() + sec + 0xF80, large.begin() + (id - 1) * 0xF80);
        have++;
    }
    if (have < 4 || at + 0x14 > large.size()) return r;
    const unsigned char* q = large.data() + at;
    const int g3 = q[8] | q[9] << 8;
    r.species = g3 ? HubNationalFromGen3(g3) : 0;
    r.hp = q[10] | q[11] << 8;
    r.level = q[12];
    r.active = q[0x13] == 1;
    if (r.level < 1 || r.level > 100) r.species = 0;
    return r;
}
#ifdef SSR_POKEMON_HUB
// (Which of the Hall of Fame, Roaming Pokemon, Day Care and Event Flags rows this save has: each opens the save, and the
// rows are asked for every frame, so it is found once while the save stays the same file.)
struct SvExtras { std::string key; bool hof = false, roam = false, day = false, flags = false; };
// (The save these read and change: a 3DS game's own save where it has one, else the save Fulldex keeps.)
inline std::string SvExtrasPath() { const SavesState& s = Saves(); return s.gameSave.empty() ? s.save : s.gameSave; }
inline const SvExtras& SavesExtras()
{
    static SvExtras e;
    const SavesState& s = Saves();
    std::error_code ec;
    const std::filesystem::path p = std::filesystem::u8path(SvExtrasPath());
    const uintmax_t size = std::filesystem::file_size(p, ec);
    const long long when = ec ? 0 : (long long)std::filesystem::last_write_time(p, ec).time_since_epoch().count();
    const std::string key = s.save + "|" + s.rom + "|" + std::to_string(ec ? 0 : size) + "|" + std::to_string(when) + "|" + (s.hack ? "h" : "") + (s.ds ? "d" : "") + std::to_string(s.want) + s.gameSave;
    if (key == e.key) return e;
    e = SvExtras();
    e.key = key;
    const std::string sp = SvExtrasPath();
    const bool gba = !s.ds && !s.want;
    if (!SvExists(sp)) return e;
    if (gba) e.hof = !SavesHallOfFame(sp).empty(); // (the GBA games' Hall of Fame: a hack's too)
    if (s.hack) return e;
    if (gba) e.roam = SavesRoamer(sp, s.rom).species != 0;
    else { e.hof = !PokemonHub::HallOfFame(sp).empty(); e.roam = !PokemonHub::Roamers(sp).empty(); }
    e.day = PokemonHub::DaycareOf(sp).ok;
    e.flags = !PokemonHub::EventFlags(sp, "en").empty();
    return e;
}
#endif
inline std::vector<int> SavesRowIds()
{
    const SavesState& s = Saves();
    std::vector<int> r = { SV_SAVE, SV_RESTORE, SV_SNAPSHOT, SV_EXPORT, SV_IMPORT };
    if (s.link) r.push_back(SV_LINK);
#ifdef SSR_POKEMON_HUB
    // (MYSTERY GIFT: the Gen 4 and Gen 5 DS games, whose Wonder Cards the Hub can give.)
    if (s.ds && s.gameSave.empty() && !s.hack) r.push_back(SV_GIFT);
    if (SvExists(s.save)) r.push_back(SV_TRAINER);
    if (SvExists(s.save)) r.push_back(SV_NUZLOCKE);
    const SvExtras& ex = SavesExtras();
    if (ex.hof) r.push_back(SV_HOF);
    if (ex.roam) r.push_back(SV_ROAMER);
    if (ex.day) r.push_back(SV_DAYCARE);
    if (ex.flags) r.push_back(SV_FLAGS);
#endif
    if (s.ds && StateSlots::Exists(SavesStatePath())) r.push_back(SV_QUICK);
    if (!s.deleted.empty() && SvExists(s.deleted + ".deleted")) r.push_back(SV_UNDO);
    r.push_back(SV_INFO);
    r.push_back(SV_FOLDER);
    r.push_back(SV_DELETE);
    return r;
}
inline int SavesRows() { return (int)SavesRowIds().size(); }
inline int SavesRowId(int row) { const std::vector<int> r = SavesRowIds(); return row >= 0 && row < (int)r.size() ? r[row] : -1; }
inline bool SavesCanPick()
{
#if defined(_WIN32) || defined(SSR_IOS)
    return true;
#else
    return false;
#endif
}
inline void SavesDialog(int d, const std::string& t, const std::string& m, std::vector<std::string> items, std::vector<std::string> paths, int first)
{
    GlassFocus& F = Focus();
    F.dTitle = t; F.dMsg = m; F.dItems = std::move(items); F.dPaths = std::move(paths); F.dialog = d; F.drow = first;
}
#ifdef SSR_POKEMON_HUB
// THE RIGHT-HAND PANEL of Manage Saves for Hall Of Fame, Roaming Pokemon, Day Care and Event Flags: while one of
// those rows is chosen it takes the save states' place, as the Bag and the Pokedex fill theirs. Read once per save
// file (and language). What can be chosen in it (Focus().pact): Event Flags' kinds and its search (0 on) and its flags
// (100 on); the Hall of Fame's teams (0 on); the Day Care's button (0). Roaming Pokemon only shows.
struct SvPanel
{
    std::string key;
    int loaded = 0; // (bits: 1 flags, 2 Hall of Fame, 4 roamers, 8 Day Care)
    std::vector<PokemonHub::EventFlag> flags;
    std::vector<std::vector<SvHofMon>> hof; // (the newest first)
    std::vector<std::string> hofDate;       // (when each became Champion, "18 Sep 2021"; "" not kept)
    std::vector<PokemonHub::Roamer> roamers;
    PokemonHub::Daycare dc;
    int place = 0, places = 1; // (the Day Care shown: Omega Ruby and Alpha Sapphire have two)
    char tab = 0;      // (Event Flags' kind shown; 0: the first it has)
    std::string query; // (Event Flags' search: every kind, by name)
    std::string msg;   // (what the last thing done here came to)
    int first = 0;     // (the first row of the list shown)
    struct Hit { int x, y, w, h, act; };
    std::vector<Hit> hits;
};
inline SvPanel& SvP() { static SvPanel p; return p; }
inline int SvPanelId()
{
    const int id = SavesRowId(Focus().prow);
    return id == SV_HOF || id == SV_ROAMER || id == SV_DAYCARE || id == SV_FLAGS ? id : 0;
}
inline void SvPanelLoad(int id)
{
    SvPanel& p = SvP();
    const SavesState& s = Saves();
    const std::string key = SavesExtras().key + "|" + HubLangCode();
    if (key != p.key) { p.key = key; p.loaded = 0; }
    const int bit = id == SV_FLAGS ? 1 : id == SV_HOF ? 2 : id == SV_ROAMER ? 4 : 8;
    if (p.loaded & bit) return;
    p.loaded |= bit;
    const std::string sp = SvExtrasPath();
    const bool gba = !s.ds && !s.want;
    if (id == SV_FLAGS) p.flags = PokemonHub::EventFlags(sp, HubLangCode());
    else if (id == SV_HOF)
    {
        p.hof.clear();
        p.hofDate.clear();
        // (The date in the player's language: "18 Sep 2021", "18 sept. 2021", "2021年9月18日".)
        auto when = [](int y, int m, int d) -> std::string {
            const std::string l = HubLangCode(), Y = std::to_string(y), M = std::to_string(m), D = std::to_string(d);
            if (l == "ja" || l == "zh") return Y + "å¹´" + M + "æ" + D + "æ¥";
            if (l == "ko") return Y + "ë " + M + "ì " + D + "ì¼";
            static const char* const en[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
            static const char* const es[] = { "ene", "feb", "mar", "abr", "may", "jun", "jul", "ago", "sept", "oct", "nov", "dic" };
            static const char* const it[] = { "gen", "feb", "mar", "apr", "mag", "giu", "lug", "ago", "set", "ott", "nov", "dic" };
            static const char* const fr[] = { "janv.", "fÃ©vr.", "mars", "avr.", "mai", "juin", "juil.", "aoÃ»t", "sept.", "oct.", "nov.", "dÃ©" "c." };
            static const char* const de[] = { "Jan.", "Feb.", "MÃ¤rz", "Apr.", "Mai", "Juni", "Juli", "Aug.", "Sept.", "Okt.", "Nov.", "Dez." };
            static const char* const pt[] = { "jan.", "fev.", "mar.", "abr.", "mai.", "jun.", "jul.", "ago.", "set.", "out.", "nov.", "dez." };
            const char* const* t = l == "es" ? es : l == "it" ? it : l == "fr" ? fr : l == "de" ? de : l == "pt" ? pt : en;
            return (l == "de" ? D + ". " : D + " ") + t[m - 1] + " " + Y;
        };
        if (gba) { p.hof = SavesHallOfFame(sp); p.hofDate.resize(p.hof.size()); }
        else
            for (const auto& t : PokemonHub::HallOfFame(sp))
            {
                p.hof.emplace_back();
                for (const auto& m : t.mons) p.hof.back().push_back({ m.species, m.level });
                p.hofDate.push_back(t.month ? when(t.year, t.month, t.day) : std::string());
            }
        std::reverse(p.hof.begin(), p.hof.end());
        std::reverse(p.hofDate.begin(), p.hofDate.end());
    }
    else if (id == SV_ROAMER)
    {
        p.roamers.clear();
        if (!gba) p.roamers = PokemonHub::Roamers(sp);
        else { const SvRoamer ro = SavesRoamer(sp, s.rom); if (ro.species) p.roamers.push_back({ ro.species, ro.level, ro.active }); }
    }
    else
    {
        p.places = std::max(1, PokemonHub::DaycarePlaces(sp));
        p.place = std::max(0, std::min(p.place, p.places - 1));
        p.dc = PokemonHub::DaycareOf(sp, p.place);
    }
}
inline const char* SvFlagKinds() { return "rsge*"; }
inline std::string SvFlagKindName(char k)
{
    return k == 'r' ? "Legendary Pok\xC3\xA9mon" : k == 's' ? "Story" : k == 'g' ? "Gifts And Trades" : k == 'e' ? "Events" : "Useful";
}
inline std::string SvLower(std::string t) { for (char& ch : t) ch = (char)tolower((unsigned char)ch); return t; }
// (The kinds this game has flags of, in order.)
inline std::string SvFlagTabs()
{
    const SvPanel& p = SvP();
    std::string t;
    for (const char* k = SvFlagKinds(); *k; k++)
        for (const auto& f : p.flags) if (f.kind == *k) { t += *k; break; }
    return t;
}
// (The flags shown: the kind's, or what the search finds in every kind.)
inline std::vector<int> SvFlagView()
{
    SvPanel& p = SvP();
    const std::string tabs = SvFlagTabs();
    if (!p.tab || tabs.find(p.tab) == std::string::npos) p.tab = tabs.empty() ? 0 : tabs[0];
    std::vector<int> v;
    const std::string q = SvLower(p.query);
    for (int i = 0; i < (int)p.flags.size(); i++)
        if (q.empty() ? p.flags[i].kind == p.tab : SvLower(p.flags[i].name).find(q) != std::string::npos) v.push_back(i);
    return v;
}
inline bool SvCanEgg() { const SavesState& s = Saves(); const SvPanel& p = SvP(); return HubEditing() && !s.hack && p.dc.canBreed && !p.dc.eggWaiting; }
// (Where A first lands in the panel: -1, nothing to choose.)
inline int SvPanelFirst(int id)
{
    SvPanelLoad(id);
    const SvPanel& p = SvP();
    if (id == SV_FLAGS) { SvFlagView(); const std::string tabs = SvFlagTabs(); const size_t k = tabs.find(p.tab); return p.query.empty() && k != std::string::npos ? (int)k : (int)tabs.size(); }
    if (id == SV_HOF) return p.hof.empty() ? -1 : 0;
    if (id == SV_DAYCARE) return p.places > 1 ? 20 + p.place : SvCanEgg() ? 0 : -1;
    return -1;
}
inline void SavesFlagSearch(const std::string& t)
{
    SvPanel& p = SvP();
    p.query = t;
    p.first = 0;
    p.msg = !t.empty() && SvFlagView().empty() ? "Nothing matches " + t + "." : std::string();
    Focus().pact = SvFlagView().empty() ? (int)SvFlagTabs().size() : 100;
    Hub().version++;
}
inline bool SvPanelMove(int id, int dir)
{
    GlassFocus& F = Focus();
    SvPanel& p = SvP();
    SvPanelLoad(id);
    if (F.pact < 0)
    {
        const bool in = (dir == 2 && !Saves().stacked) || (dir == 4 && Saves().stacked && F.prow >= SavesRows() - 1);
        const int at = SvPanelFirst(id);
        if (!in || at < 0) return false;
        F.pact = at; Hub().version++;
        return true;
    }
    if (id == SV_FLAGS)
    {
        const std::string tabs = SvFlagTabs();
        const int nt = (int)tabs.size(), n = (int)SvFlagView().size();
        if (F.pact < 100)
        {
            if (dir == 1) { if (F.pact == 0) F.pact = -1; else F.pact--; }
            else if (dir == 2) F.pact = std::min(nt, F.pact + 1);
            else if (dir == 4 && n > 0) F.pact = 100 + std::min(p.first, n - 1);
            else if (dir == 3 && Saves().stacked) F.pact = -1;
            if (F.pact >= 0 && F.pact < nt && (tabs[F.pact] != p.tab || !p.query.empty())) { p.tab = tabs[F.pact]; p.query.clear(); p.first = 0; p.msg.clear(); }
        }
        else
        {
            if (dir == 3) { if (F.pact == 100) { const size_t k = tabs.find(p.tab); F.pact = p.query.empty() && k != std::string::npos ? (int)k : nt; } else F.pact--; }
            else if (dir == 4) F.pact = std::min(100 + n - 1, F.pact + 1);
            else if (dir == 1) F.pact = -1;
        }
    }
    else if (id == SV_HOF)
    {
        if (dir == 3) { if (F.pact > 0) F.pact--; else if (Saves().stacked) F.pact = -1; }
        else if (dir == 4) F.pact = std::min((int)p.hof.size() - 1, F.pact + 1);
        else if (dir == 1) F.pact = -1;
    }
    else if (id == SV_DAYCARE && p.places > 1)
    {
        // (Omega Ruby and Alpha Sapphire: the two Day Cares as chips, Egg Ready Now under them.)
        if (F.pact >= 20)
        {
            if (dir == 1) { if (F.pact == 20) F.pact = -1; else F.pact--; }
            else if (dir == 2) F.pact = std::min(20 + p.places - 1, F.pact + 1);
            else if (dir == 4 && SvCanEgg()) F.pact = 0;
            if (F.pact >= 20 && F.pact - 20 != p.place) { p.place = F.pact - 20; p.loaded &= ~8; p.msg.clear(); SvPanelLoad(id); }
        }
        else if (dir == 3) F.pact = 20 + p.place;
        else if (dir == 1) F.pact = -1;
    }
    else if (dir == 1 || dir == 3) F.pact = -1;
    Hub().version++;
    return true;
}
// A in the panel.
inline void SvPanelDo(int id, int act)
{
    SvPanel& p = SvP();
    const SavesState& s = Saves();
    GlassFocus& F = Focus();
    SvPanelLoad(id);
    F.pact = act;
    if (id == SV_FLAGS)
    {
        const std::string tabs = SvFlagTabs();
        if (act >= 0 && act < (int)tabs.size()) { p.tab = tabs[act]; p.query.clear(); p.first = 0; p.msg.clear(); }
        else if (act == (int)tabs.size()) { F.kbFor = 24; F.text = p.query; F.dialog = 3; F.drow = 0; }
        else if (act >= 100)
        {
            const std::vector<int> v = SvFlagView();
            if (act - 100 >= (int)v.size()) return;
            const PokemonHub::EventFlag f = p.flags[v[act - 100]];
            std::string error;
            if (s.hack || !HubEditing()) p.msg = "To change one, turn on editing: Bank, a Pok\xC3\xA9mon, Edit.";
            else if (!PokemonHub::SetEventFlag(SvExtrasPath(), f.number, !f.on, error)) p.msg = "Not changed: " + SettingSentence(error);
            else
            {
                p.loaded = 0; // (read again: the save is a new file now)
                if (SavesCloudOn()) SavesSync(-1);
                p.msg = (f.on ? "Turned off: " : "Turned on: ") + f.name + ". Your save before it is in the backups.";
            }
        }
    }
    else if (id == SV_DAYCARE && act >= 20 && act - 20 < p.places) { p.place = act - 20; p.loaded &= ~8; p.msg.clear(); SvPanelLoad(id); }
    else if (id == SV_DAYCARE && act == 0 && SvCanEgg())
    {
        std::string error;
        if (!PokemonHub::DaycareEggNow(SvExtrasPath(), error, p.place)) p.msg = "Not changed: " + SettingSentence(error);
        else
        {
            p.loaded = 0;
            if (SavesCloudOn()) SavesSync(-1);
            p.msg = "An egg is waiting: take it from the Day Care man. Your save before it is in the backups.";
            F.pact = -1;
        }
    }
    Hub().version++;
}
inline int SvPanelAt(int x, int y)
{
    for (const SvPanel::Hit& h : SvP().hits)
        if (x >= h.x && x < h.x + h.w && y >= h.y && y < h.y + h.h) return h.act;
    return -1;
}
// (A Pokemon's box icon from the player's own DS ROMs, or a plain ball where there is none.)
inline void SvMon(Canvas& c, int species, bool egg, int x, int y, int size)
{
    std::vector<uint32_t> ic;
    if (MonIcon(species, egg, ic)) DrawMonIcon(c, ic, x, y, size);
    else Glass::DrawIcon(c, Glass::I_POKEBALL, x + size * 0.5f, y + size * 0.5f, size * 0.3f, Menu::GlassHint);
}
inline void SvSwitch(Canvas& c, int x, int mid, float u, bool on)
{
    const int w = (int)(46 * u), h = (int)(26 * u), y = mid - h / 2, k = h - (int)(6 * u);
    Glass::Round(c, x, y, w, h, h * 0.5f, on ? 0xE04CC77Au : 0x26FFFFFFu, on ? 0 : 0x40FFFFFFu, 1.0f * u);
    Glass::Round(c, on ? x + w - k - (int)(3 * u) : x + (int)(3 * u), y + (int)(3 * u), k, k, k * 0.5f, on ? 0xFFFFFFFFu : 0xD9DDE3EAu);
}
inline void SvDrawPanel(Canvas& c, bool solid, float u, int id, int dx, int dy, int dw, int dh)
{
    GlassFocus& F = Focus();
    SvPanel& p = SvP();
    const SavesState& s = Saves();
    SvPanelLoad(id);
    p.hits.clear();
    const uint32_t text = Menu::GlassText, hint = Menu::GlassHint, green = 0xFF8FE3A2u, grey = 0xFFAEB7C4u;
    const bool focus = F.side < 0 && F.pact >= 0;
    Menu::FrostBox(c, solid, dx, dy, dw, dh, 18 * u);
    const int ip = (int)(20 * u), x0 = dx + ip, w0 = dw - 2 * ip;
    int y = dy + (int)(18 * u);
    const std::string title = id == SV_FLAGS ? "Event Flags" : id == SV_HOF ? "Hall Of Fame" : id == SV_ROAMER ? "Roaming Pok\xC3\xA9mon" : "Day Care";
    GT(c, x0, y + 12 * u, title, 20 * u, text, true);
    const int footH = p.msg.empty() ? (int)(8 * u) : (int)(40 * u), bottom = dy + dh - footH;
    auto chosen = [&](int x, int yy, int w, int h, float r, bool on) {
        if (on && focus) { Glass::Glow(c, x, yy, w, h, r, u); Glass::Round(c, x, yy, w, h, r, Menu::FrostChosen, Glass::ChosenEdge(), 1.5f * u); }
        else Glass::Round(c, x, yy, w, h, r, SettingsArt::Row, 0x3DFFFFFF, 1.0f * u);
    };
    auto scroll = [&](int n, int vis, int at) {
        if (at >= 0) { if (at < p.first) p.first = at; if (at >= p.first + vis) p.first = at - vis + 1; }
        p.first = std::max(0, std::min(p.first, std::max(0, n - vis)));
    };
    if (id == SV_FLAGS)
    {
        int on = 0;
        for (const auto& f : p.flags) on += f.on;
        const std::string count = "Named flags: " + std::to_string(p.flags.size()) + ", " + std::to_string(on) + " of them on.";
        GT(c, x0 + w0 - GW(count, 12 * u, false), y + 12 * u, count, 12 * u, hint, false);
        y += (int)(40 * u);
        // (The kinds as chips, on a second line when they do not fit; the search a round button at the end, its words
        // in it once something is searched for.)
        const std::string tabs = SvFlagTabs();
        const int ch = (int)(34 * u), cg = (int)(8 * u);
        const std::string find = "\xE2\x80\x9C" + p.query + "\xE2\x80\x9D";
        const int fw = p.query.empty() ? ch : std::min((int)(200 * u), GW(find, 13 * u, true) + (int)(48 * u));
        int cx = x0, cy = y;
        for (size_t k = 0; k < tabs.size(); k++)
        {
            const int w = std::min(w0 - fw - cg, GW(SvFlagKindName(tabs[k]), 13 * u, true) + (int)(28 * u));
            if (cx > x0 && cx + w > x0 + w0 - (cy == y ? fw + cg : 0)) { cx = x0; cy += ch + cg; }
            const bool cur = p.query.empty() && tabs[k] == p.tab, foc = focus && F.pact == (int)k;
            if (foc) Glass::Glow(c, cx, cy, w, ch, ch * 0.5f, u);
            Glass::Round(c, cx, cy, w, ch, ch * 0.5f, cur ? 0xF2F2F5F9u : foc ? Menu::FrostChosen : 0x1FFFFFFFu, foc ? Glass::ChosenEdge() : cur ? 0 : 0x33FFFFFFu, (foc ? 1.5f : 1.0f) * u);
            GTFit(c, cx + (int)(14 * u), cy + ch * 0.5f, SvFlagKindName(tabs[k]), 13 * u, w - (int)(28 * u), cur ? 0xFF101826u : text, true);
            p.hits.push_back({ cx, cy, w, ch, (int)k });
            cx += w + cg;
        }
        {
            const int fx = x0 + w0 - fw;
            const bool foc = focus && F.pact == (int)tabs.size(), has = !p.query.empty();
            if (foc) Glass::Glow(c, fx, y, fw, ch, ch * 0.5f, u);
            Glass::Round(c, fx, y, fw, ch, ch * 0.5f, has ? 0xF2F2F5F9u : foc ? Menu::FrostChosen : 0x1FFFFFFFu, foc ? Glass::ChosenEdge() : has ? 0 : 0x33FFFFFFu, (foc ? 1.5f : 1.0f) * u);
            Glass::DrawIcon(c, Glass::I_SEARCH, has ? fx + 20 * u : fx + ch * 0.5f, y + ch * 0.5f, 7 * u, has ? 0xFF101826u : text);
            if (has) GTFit(c, fx + (int)(36 * u), y + ch * 0.5f, find, 13 * u, fw - (int)(48 * u), 0xFF101826u, true);
            p.hits.push_back({ fx, y, fw, ch, (int)tabs.size() });
        }
        y = cy;
        y += ch + (int)(14 * u);
        const bool edit = HubEditing() && !s.hack;
        GTFit(c, x0, y + 8 * u, edit ? "A: turn it on or off. Changing one can confuse the story: your save is backed up first." : "To change one, turn on editing: Bank, a Pok\xC3\xA9mon, Edit.", 12 * u, w0, hint, false);
        y += (int)(26 * u);
        // (The flags: their names in full, a switch each.)
        const std::vector<int> v = SvFlagView();
        const int rh = (int)(44 * u), rg = (int)(6 * u), vis = std::max(1, (bottom - y + rg) / (rh + rg));
        scroll((int)v.size(), vis, F.pact >= 100 ? F.pact - 100 : -1);
        if (v.empty()) GT(c, x0, y + 16 * u, p.flags.empty() ? std::string("This game has no named flags.") : "Nothing matches " + p.query + ".", 14 * u, hint, false);
        for (int r = 0; r < vis && p.first + r < (int)v.size(); r++)
        {
            const PokemonHub::EventFlag& f = p.flags[v[p.first + r]];
            const int ry = y + r * (rh + rg), mid = ry + rh / 2;
            chosen(x0, ry, w0, rh, 12 * u, F.pact == 100 + p.first + r);
            const int sw = (int)(46 * u), sx = x0 + w0 - sw - (int)(14 * u);
            int nx = x0 + (int)(16 * u);
            if (!p.query.empty())
            {
                // (Found by the search: its kind as a small tag first.)
                const std::string kn = SvFlagKindName(f.kind);
                const int kw = std::min((int)(140 * u), GW(kn, 11 * u, true) + (int)(16 * u));
                Glass::Round(c, nx, mid - (int)(10 * u), kw, (int)(20 * u), 10 * u, 0x24FFFFFFu);
                GTFit(c, nx + (int)(8 * u), mid, kn, 11 * u, kw - (int)(16 * u), hint, true);
                nx += kw + (int)(10 * u);
            }
            GTFit(c, nx, mid, f.name, 15 * u, sx - nx - (int)(12 * u), text, false);
            SvSwitch(c, sx, mid, u, f.on);
            p.hits.push_back({ x0, ry, w0, rh, 100 + p.first + r });
        }
        if (p.first > 0) Glass::DrawIcon(c, Glass::I_CHEVRON_U, x0 + w0 - 8 * u, y - 8 * u, 6 * u, hint);
        if (p.first + vis < (int)v.size()) Glass::DrawIcon(c, Glass::I_CHEVRON_D, x0 + w0 - 8 * u, y + vis * (rh + rg) - rg + 8 * u, 6 * u, hint);
    }
    else if (id == SV_HOF)
    {
        const std::string count = "Teams: " + std::to_string(p.hof.size()) + ", the newest first.";
        GT(c, x0 + w0 - GW(count, 12 * u, false), y + 12 * u, count, 12 * u, hint, false);
        y += (int)(44 * u);
        if (p.hof.empty()) GT(c, x0, y + 16 * u, "No team has entered the Hall of Fame yet.", 14 * u, hint, false);
        const int rh = (int)(132 * u), rg = (int)(10 * u), vis = std::max(1, (bottom - y + rg) / (rh + rg));
        scroll((int)p.hof.size(), vis, focus ? F.pact : -1);
        for (int r = 0; r < vis && p.first + r < (int)p.hof.size(); r++)
        {
            const int t = p.first + r, ry = y + r * (rh + rg);
            chosen(x0, ry, w0, rh, 14 * u, F.pact == t);
            const std::string entry = "Entry " + std::to_string((int)p.hof.size() - t);
            GT(c, x0 + (int)(16 * u), ry + (int)(20 * u), entry, 14 * u, text, true);
            if (t < (int)p.hofDate.size() && !p.hofDate[t].empty()) GT(c, x0 + (int)(16 * u) + GW(entry, 14 * u, true) + (int)(12 * u), ry + (int)(20 * u), p.hofDate[t], 12 * u, hint, false);
            if (t == 0) { const std::string nw = "Newest"; const int nw2 = GW(nw, 11 * u, true) + (int)(18 * u); Glass::Round(c, x0 + w0 - nw2 - (int)(14 * u), ry + (int)(9 * u), nw2, (int)(22 * u), 11 * u, 0x24FFFFFFu); GT(c, x0 + w0 - nw2 - (int)(5 * u), ry + (int)(20 * u), nw, 11 * u, green, true); }
            const int slotW = (w0 - (int)(32 * u)) / 6, is = std::min((int)(64 * u), slotW - (int)(8 * u));
            for (size_t m = 0; m < p.hof[t].size() && m < 6; m++)
            {
                const int sx = x0 + (int)(16 * u) + (int)m * slotW, cxm = sx + slotW / 2;
                SvMon(c, p.hof[t][m].species, false, cxm - is / 2, ry + (int)(34 * u), is);
                const std::string nm = PokemonHub::SpeciesIn(p.hof[t][m].species, HubLangCode()), lv = "Lv " + std::to_string(p.hof[t][m].level);
                const int nw = std::min(GW(nm, 12 * u, true), slotW - (int)(6 * u));
                GTFit(c, cxm - nw / 2, ry + (int)(34 * u) + is + (int)(10 * u), nm, 12 * u, slotW - (int)(6 * u), text, true);
                GT(c, cxm - GW(lv, 11 * u, false) / 2, ry + (int)(34 * u) + is + (int)(26 * u), lv, 11 * u, hint, false);
            }
            p.hits.push_back({ x0, ry, w0, rh, t });
        }
        if (p.first > 0) Glass::DrawIcon(c, Glass::I_CHEVRON_U, x0 + w0 - 8 * u, y - 8 * u, 6 * u, hint);
        if (p.first + vis < (int)p.hof.size()) Glass::DrawIcon(c, Glass::I_CHEVRON_D, x0 + w0 - 8 * u, y + vis * (rh + rg) - rg + 8 * u, 6 * u, hint);
    }
    else if (id == SV_ROAMER)
    {
        y += (int)(44 * u);
        if (p.roamers.empty()) GT(c, x0, y + 16 * u, "No Pok\xC3\xA9mon roams in this game yet.", 14 * u, hint, false);
        const int cols = w0 > (int)(560 * u) ? 2 : 1, cg = (int)(12 * u), cw = (w0 - (cols - 1) * cg) / cols, rh = (int)(108 * u);
        for (size_t k = 0; k < p.roamers.size(); k++)
        {
            const int cx = x0 + (int)(k % cols) * (cw + cg), ry = y + (int)(k / cols) * (rh + cg);
            if (ry + rh > bottom) break;
            const PokemonHub::Roamer& ro = p.roamers[k];
            Glass::Round(c, cx, ry, cw, rh, 14 * u, SettingsArt::Row, 0x3DFFFFFF, 1.0f * u);
            const int is = (int)(76 * u);
            SvMon(c, ro.species, false, cx + (int)(14 * u), ry + (rh - is) / 2, is);
            const int tx = cx + is + (int)(28 * u);
            GTFit(c, tx, ry + (int)(30 * u), PokemonHub::SpeciesIn(ro.species, HubLangCode()), 18 * u, cw - (tx - cx) - (int)(12 * u), text, true);
            GT(c, tx, ry + (int)(54 * u), "Lv " + std::to_string(ro.level), 13 * u, hint, false);
            const std::string st = ro.active ? "Roaming" : "Caught Or Defeated";
            const int sw = std::min(GW(st, 12 * u, true) + (int)(20 * u), cw - (tx - cx) - (int)(12 * u));
            Glass::Round(c, tx, ry + (int)(70 * u), sw, (int)(24 * u), 12 * u, 0x24FFFFFFu);
            GTFit(c, tx + (int)(10 * u), ry + (int)(82 * u), st, 12 * u, sw - (int)(20 * u), ro.active ? green : grey, true);
        }
    }
    else
    {
        // DAY CARE: its two places side by side, then the egg. (Omega Ruby and Alpha Sapphire: which of its two Day
        // Cares, as chips first.)
        y += (int)(44 * u);
        if (p.places > 1)
        {
            const int ch = (int)(34 * u);
            int cx = x0;
            for (int k = 0; k < p.places; k++)
            {
                const std::string nm = k == 0 ? "Route 117" : "Battle Resort";
                const int w = GW(nm, 13 * u, true) + (int)(28 * u);
                const bool cur = k == p.place, foc = focus && F.pact == 20 + k;
                if (foc) Glass::Glow(c, cx, y, w, ch, ch * 0.5f, u);
                Glass::Round(c, cx, y, w, ch, ch * 0.5f, cur ? 0xF2F2F5F9u : foc ? Menu::FrostChosen : 0x1FFFFFFFu, foc ? Glass::ChosenEdge() : cur ? 0 : 0x33FFFFFFu, (foc ? 1.5f : 1.0f) * u);
                GT(c, cx + (int)(14 * u), y + ch * 0.5f, nm, 13 * u, cur ? 0xFF101826u : text, true);
                p.hits.push_back({ cx, y, w, ch, 20 + k });
                cx += w + (int)(8 * u);
            }
            y += ch + (int)(14 * u);
        }
        const int cg = (int)(12 * u), cw = (w0 - cg) / 2, rh = (int)((p.places > 1 ? 180 : 196) * u);
        for (int k = 0; k < 2; k++)
        {
            const int cx = x0 + k * (cw + cg);
            const bool has = k < (int)p.dc.mons.size();
            Glass::Round(c, cx, y, cw, rh, 16 * u, has ? SettingsArt::Row : 0x0DFFFFFFu, has ? 0x3DFFFFFFu : 0x1FFFFFFFu, 1.0f * u);
            if (!has) { const std::string e = "Empty"; GT(c, cx + (cw - GW(e, 14 * u, false)) / 2, y + rh * 0.5f, e, 14 * u, hint, false); continue; }
            const PokemonHub::DaycareMon& m = p.dc.mons[k];
            const int is = (int)(96 * u), cxm = cx + cw / 2;
            SvMon(c, m.species, false, cxm - is / 2, y + (int)(10 * u), is);
            const std::string nm = PokemonHub::SpeciesIn(m.species, HubLangCode());
            const int nw = std::min(GW(nm, 17 * u, true), cw - (int)(24 * u));
            GTFit(c, cxm - nw / 2, y + is + (int)(26 * u), nm, 17 * u, cw - (int)(24 * u), text, true);
            const std::string lv = "Lv " + std::to_string(m.levelNow) + (m.gender == 0 ? "   \xC2\xB7   Male" : m.gender == 1 ? "   \xC2\xB7   Female" : "");
            GT(c, cxm - GW(lv, 13 * u, false) / 2, y + is + (int)(50 * u), lv, 13 * u, hint, false);
            if (m.levelNow > m.level) { const std::string was = "Left at Lv " + std::to_string(m.level); GT(c, cxm - GW(was, 12 * u, false) / 2, y + is + (int)(70 * u), was, 12 * u, hint, false); }
        }
        y += rh + (int)(18 * u);
        const int bh = (int)(64 * u);
        Glass::Round(c, x0, y, w0, bh, 14 * u, 0x14FFFFFFu, 0x2EFFFFFFu, 1.0f * u);
        const std::string state = p.dc.eggWaiting ? "An egg is waiting at the Day Care." : p.dc.mons.size() < 2 ? (p.dc.mons.empty() ? "Nobody is in the Day Care." : "Leave a second Pok\xC3\xA9mon to have an egg.") : p.dc.canBreed ? "These two can have an egg." : "These two cannot have an egg together.";
        int tx = x0 + (int)(18 * u);
        if (p.dc.eggWaiting)
        {
            // (An egg: cream, a few green spots, as the games draw one.)
            const int ew = (int)(30 * u), eh = (int)(38 * u), ex = x0 + (int)(20 * u), ey = y + (bh - eh) / 2;
            Glass::Round(c, ex, ey, ew, eh, ew * 0.5f, 0xFFF4EDD6u, 0x59FFFFFFu, 1.0f * u);
            Glass::Round(c, ex + (int)(6 * u), ey + (int)(9 * u), (int)(9 * u), (int)(9 * u), 4.5f * u, 0xFF7CC47Fu);
            Glass::Round(c, ex + (int)(17 * u), ey + (int)(18 * u), (int)(7 * u), (int)(7 * u), 3.5f * u, 0xFF7CC47Fu);
            Glass::Round(c, ex + (int)(9 * u), ey + (int)(26 * u), (int)(6 * u), (int)(6 * u), 3.0f * u, 0xFF7CC47Fu);
            tx = ex + ew + (int)(16 * u);
        }
        const bool can = SvCanEgg();
        const int bw = can ? std::max((int)(170 * u), GW("Egg Ready Now", 14 * u, true) + (int)(40 * u)) : 0;
        GTFit(c, tx, y + bh * 0.5f, state, 15 * u, w0 - (tx - x0) - bw - (int)(24 * u), p.dc.eggWaiting ? green : text, false);
        if (can)
        {
            const int bx = x0 + w0 - bw - (int)(12 * u), by = y + (int)(12 * u), bhh = bh - (int)(24 * u);
            const bool foc = focus && F.pact == 0;
            if (foc) Glass::Glow(c, bx, by, bw, bhh, bhh * 0.5f, u);
            Glass::Round(c, bx, by, bw, bhh, bhh * 0.5f, foc ? Menu::FrostChosen : 0x2EFFFFFFu, foc ? Glass::ChosenEdge() : 0x4DFFFFFFu, (foc ? 1.5f : 1.0f) * u);
            GT(c, bx + (bw - GW("Egg Ready Now", 14 * u, true)) / 2, by + bhh * 0.5f, "Egg Ready Now", 14 * u, text, true);
            p.hits.push_back({ bx, by, bw, bhh, 0 });
        }
        y += bh + (int)(12 * u);
        if (!can && p.dc.canBreed && !p.dc.eggWaiting && !HubEditing()) GTFit(c, x0, y + 8 * u, "To make an egg ready, turn on editing: Bank, a Pok\xC3\xA9mon, Edit.", 12 * u, w0, hint, false);
    }
    if (!p.msg.empty()) GTFit(c, x0, dy + dh - (int)(24 * u), p.msg, 13 * u, w0, text, false);
}
#endif
// The files Import Save offers: the import folder's .sav and .dsv.
inline std::vector<std::string> SavesImports()
{
    std::vector<std::string> r;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(std::filesystem::u8path(SvDir(Saves().save) + "/import"), ec), end; !ec && it != end; it.increment(ec))
    {
        if (!it->is_regular_file(ec)) continue;
        std::string e = it->path().extension().u8string();
        for (char& ch : e) ch = (char)tolower((unsigned char)ch);
        if (e == ".sav" || e == ".dsv") r.push_back(it->path().u8string());
    }
    std::sort(r.begin(), r.end());
    return r;
}
inline std::string SvFile(const std::string& p) { const size_t k = p.find_last_of("/\\"); return k == std::string::npos ? p : p.substr(k + 1); }
// IMPORT FROM OTHER EMULATORS (asked for on Discord): the saves melonDS, mGBA, DraStic, DeSmuME and RetroArch keep for
// this game, found where they keep them: beside the ROMs their settings name (melonDS.toml, mGBA's config.ini, their
// own save folders), DraStic's backup folder, RetroArch's saves. Only a file whose name is this game's (Black is not
// Black 2) and whose size could be a DS or GBA save; Import Save's own check still reads it before anything is
// replaced. Nothing is changed in another emulator's folders. (SSR_EMU_HOME, for tests: the folder in place of
// AppData / .config / the phone's storage.)
struct SvEmuSave { std::string path, from; long long when = 0; };
inline std::string SvNorm(const std::string& s)
{
    std::string n;
    for (unsigned char ch : s) if (isalnum(ch)) n += (char)tolower(ch);
    for (const char* drop : { "pokemon", "version" })
        for (size_t k; (k = n.find(drop)) != std::string::npos;) n.erase(k, strlen(drop));
    return n;
}
inline bool SvNameMatch(const std::string& cand, const std::string& want)
{
    if (want.size() < 3) return false;
    for (size_t k = cand.find(want); k != std::string::npos; k = cand.find(want, k + 1))
        if (k + want.size() >= cand.size() || !isdigit((unsigned char)cand[k + want.size()])) return true; // (Black, not Black 2)
    return false;
}
// (A 3DS game's saves in Azahar, Citra and Lime3DS: their sdmc's Nintendo 3DS/<id>/<id>/title/00040000/<the title's low
// half>/data/00000001/main, only of the game's own save size.)
inline std::vector<SvEmuSave> SavesFrom3dsEmulators()
{
    namespace fs = std::filesystem;
    const SavesState& s = Saves();
    std::vector<SvEmuSave> out;
    // (The title: the folder above "main" in the game's own save, 000400000011C500; its low half, 0011c500.)
    const size_t sl = s.gameSave.find_last_of("/\\");
    if (sl == std::string::npos || sl < 8 || !s.want) return out;
    const size_t sl2 = s.gameSave.find_last_of("/\\", sl - 1);
    std::string title = s.gameSave.substr(sl2 == std::string::npos ? 0 : sl2 + 1, sl - (sl2 == std::string::npos ? 0 : sl2 + 1));
    if (title.size() != 16) return out;
    std::string low = title.substr(8);
    for (char& ch : low) ch = (char)tolower((unsigned char)ch);
    std::vector<std::pair<std::string, std::string>> roots; // (an emulator's user folder, its name)
    std::vector<std::string> bases;
    if (const char* t = getenv("SSR_EMU_HOME")) bases.push_back(t);
    else
    {
#ifdef _WIN32
        if (const char* a = getenv("APPDATA")) bases.push_back(a);
#elif defined(__ANDROID__)
        bases.push_back("/storage/emulated/0");
#else
        if (const char* h = getenv("HOME")) { bases.push_back(std::string(h) + "/.local/share"); bases.push_back(std::string(h) + "/.config"); }
#endif
    }
    for (const std::string& b : bases)
        for (const auto& e : { std::make_pair("Azahar", "Azahar"), std::make_pair("azahar-emu", "Azahar"), std::make_pair("Citra", "Citra"),
                               std::make_pair("citra-emu", "Citra"), std::make_pair("Lime3DS", "Lime3DS"), std::make_pair("lime3ds-emu", "Lime3DS") })
            roots.push_back({ b + "/" + e.first, e.second });
    std::vector<std::string> seen;
    for (const auto& r : roots)
    {
        std::error_code ec;
        const fs::path n3ds = fs::u8path(r.first) / "sdmc" / "Nintendo 3DS";
        if (!fs::is_directory(n3ds, ec)) continue;
        for (fs::directory_iterator a(n3ds, ec), end; !ec && a != end; a.increment(ec))
        {
            if (!a->is_directory(ec)) continue;
            std::error_code ec2;
            for (fs::directory_iterator b(a->path(), ec2), end2; !ec2 && b != end2; b.increment(ec2))
            {
                std::error_code ec3;
                const fs::path main = b->path() / "title" / "00040000" / low / "data" / "00000001" / "main";
                if (!fs::is_regular_file(main, ec3)) continue;
                const long long size = (long long)fs::file_size(main, ec3);
                if (ec3 || size != (long long)s.want) continue;
                std::string k = main.lexically_normal().generic_u8string();
#ifdef _WIN32
                for (char& ch : k) ch = (char)tolower((unsigned char)ch);
#endif
                if (std::find(seen.begin(), seen.end(), k) != seen.end()) continue;
                seen.push_back(k);
                SvEmuSave f;
                f.path = main.u8string(); f.from = r.second;
                const auto t = fs::last_write_time(main, ec3);
                if (!ec3) f.when = (long long)std::chrono::duration_cast<std::chrono::seconds>(t.time_since_epoch()).count();
                out.push_back(f);
            }
        }
    }
    std::sort(out.begin(), out.end(), [](const SvEmuSave& a, const SvEmuSave& b) { return a.when > b.when; });
    if (getenv("SSR_EMU_HOME")) for (const SvEmuSave& f : out) fprintf(stderr, "[saves] from %s: %s\n", f.from.c_str(), f.path.c_str());
    return out;
}
inline std::vector<SvEmuSave> SavesFromEmulators()
{
    namespace fs = std::filesystem;
    const SavesState& s = Saves();
    std::vector<SvEmuSave> out;
    if (!s.gameSave.empty()) return SavesFrom3dsEmulators(); // (3DS games: Azahar's and Citra's title folders)
    if (!s.ds && s.want) return out;
    std::vector<std::string> roots;
    if (const char* t = getenv("SSR_EMU_HOME")) roots.push_back(t);
    else
    {
#ifdef _WIN32
        if (const char* a = getenv("APPDATA")) roots.push_back(a);
        roots.push_back("C:/RetroArch-Win64");
#elif defined(__ANDROID__)
        roots.push_back("/storage/emulated/0");
#else
        if (const char* h = getenv("HOME")) { roots.push_back(std::string(h) + "/.config"); roots.push_back(std::string(h) + "/.local/share"); }
#endif
    }
    std::vector<std::pair<std::string, std::string>> dirs; // (folder, emulator)
    // (The same folder said two ways, RetroArch and retroarch on Windows, or with \\ and /: once.)
    auto key = [](const std::string& d) {
        std::string k = fs::u8path(d).lexically_normal().generic_u8string();
#ifdef _WIN32
        for (char& ch : k) ch = (char)tolower((unsigned char)ch);
#endif
        while (k.size() > 1 && k.back() == '/') k.pop_back();
        return k;
    };
    std::vector<std::string> dirKeys;
    auto addDir = [&](const std::string& d, const std::string& from) {
        if (d.empty()) return;
        const std::string k = key(d);
        if (std::find(dirKeys.begin(), dirKeys.end(), k) != dirKeys.end()) return;
        dirKeys.push_back(k);
        dirs.push_back({ d, from });
    };
    auto parentOf = [](std::string f) { for (size_t k; (k = f.find("\\\\")) != std::string::npos;) f.erase(k, 1); return fs::u8path(f).parent_path().u8string(); }; // (a TOML path's \\\\ said once)
    auto lower = [](std::string v) { for (char& ch : v) ch = (char)tolower((unsigned char)ch); return v; };
    auto ends = [&](const std::string& v, const char* e) { const std::string l = lower(v); const size_t n = strlen(e); return l.size() > n && l.compare(l.size() - n, n, e) == 0; };
    // (A settings file's paths: a ROM's folder, where the save is kept beside it, and a save folder by its name.)
    auto readConfig = [&](const std::string& file, const std::string& from) {
        FILE* f = fopen(file.c_str(), "rb");
        if (!f) return;
        char line[2048];
        while (fgets(line, sizeof line, f))
        {
            std::string l = line;
            const size_t eq = l.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = lower(l.substr(0, eq));
            std::string v = l.substr(eq + 1);
            while (!v.empty() && (v.back() == '\n' || v.back() == '\r' || v.back() == ' ' || v.back() == '"' || v.back() == '\'' || v.back() == ',' || v.back() == ']')) v.pop_back();
            while (!v.empty() && (v[0] == ' ' || v[0] == '"' || v[0] == '\'' || v[0] == '[')) v.erase(0, 1);
            if (v.empty()) continue;
            if (ends(v, ".nds") || ends(v, ".gba") || ends(v, ".zip") || ends(v, ".7z")) addDir(parentOf(v), from);
            else if (key.find("savegamepath") != std::string::npos || key.find("savefilepath") != std::string::npos || key.find("savepath") != std::string::npos) addDir(v, from);
        }
        fclose(f);
    };
    for (const std::string& r : roots)
    {
        for (const char* m : { "/melonDS/melonDS.toml", "/melonDS/melonDS.ini", "/melonds/melonDS.toml" }) readConfig(r + m, "melonDS");
        for (const char* m : { "/mGBA/config.ini", "/mgba/config.ini" }) readConfig(r + m, "mGBA");
        addDir(r + "/DraStic/backup", "DraStic");
        addDir(r + "/DeSmuME/Battery", "DeSmuME");
        for (const char* ra : { "/RetroArch/saves", "/retroarch/saves", "/saves" })
        {
            const std::string d = r + ra;
            if (strcmp(ra, "/saves") == 0 && r.find("RetroArch") == std::string::npos) continue;
            addDir(d, "RetroArch");
            std::error_code ec;
            for (fs::directory_iterator it(fs::u8path(d), ec), end; !ec && it != end; it.increment(ec)) // (a folder for each core)
                if (it->is_directory(ec)) addDir(it->path().u8string(), "RetroArch");
        }
    }
    const std::string want = SvNorm(s.name), romN = SvNorm(fs::u8path(s.rom).stem().u8string());
    const std::string own = key(SvDir(s.save));
    for (const auto& d : dirs)
    {
        std::error_code ec;
        if (key(d.first) == own) continue;
        for (fs::directory_iterator it(fs::u8path(d.first), ec), end; !ec && it != end; it.increment(ec))
        {
            if (!it->is_regular_file(ec)) continue;
            const std::string path = it->path().u8string(), e = lower(it->path().extension().u8string());
            if (e != ".sav" && e != ".dsv" && e != ".srm" && e != ".sa1") continue;
            const long long size = (long long)it->file_size(ec);
            if (ec || size < 32768 || size > (long long)(s.ds ? s.dsBytes + 200 : 131072 + 64)) continue;
            if (s.ds && size < 262144) continue;
            const std::string stem = SvNorm(it->path().stem().u8string());
            if (!SvNameMatch(stem, want) && stem != romN) continue;
            bool seen = false;
            for (const auto& o : out) if (key(o.path) == key(path)) seen = true;
            if (seen) continue;
            SvEmuSave f;
            f.path = path; f.from = d.second;
            const auto t = fs::last_write_time(it->path(), ec);
            if (!ec) f.when = (long long)std::chrono::duration_cast<std::chrono::seconds>(t.time_since_epoch()).count();
            out.push_back(f);
        }
    }
    std::sort(out.begin(), out.end(), [](const SvEmuSave& a, const SvEmuSave& b) { return a.when > b.when; });
    return out;
}
// MEMORY LINK: the Black and White saves the row can read (the games' own, any in the saves folder
// whose ROM is not listed, and any in the import folder), each said as who played it.
struct SvLinkFrom { std::string label, path; };
inline std::vector<SvLinkFrom> SavesLinkSources()
{
    std::vector<std::pair<std::string, std::string>> files; // (where it is from, its path)
    auto bw = [](const std::string& code) { return code.rfind("IRB", 0) == 0 || code.rfind("IRA", 0) == 0; };
    for (const HubGame& g : HubGames()) if (g.g->platform == DS && bw(g.g->code)) files.push_back({ g.name, g.path });
    for (const KnownGame& k : KnownGames())
        if (bw(k.code)) { std::string n = k.name; if (n.rfind("Pokemon ", 0) == 0) n = n.substr(8); files.push_back({ n, SvDir(Saves().save) + "/" + k.save }); }
    for (const std::string& f : SavesImports()) files.push_back({ SvFile(f), f });
    std::vector<SvLinkFrom> r;
    std::vector<std::string> seen;
    for (const auto& f : files)
    {
        const std::string key = std::filesystem::u8path(f.second).lexically_normal().u8string();
        if (r.size() >= 6 || std::find(seen.begin(), seen.end(), key) != seen.end() || !SvExists(f.second)) continue;
        seen.push_back(key);
        MemoryLink::Source src;
        std::string why;
        if (!MemoryLink::ReadBlackWhite(SaveBackups::Read(f.second), src, why)) continue;
        const std::string v = MemoryLink::VersionName(src.version);
        r.push_back({ src.name + "'s " + v + (f.first == v ? std::string() : "  \xC2\xB7  " + f.first), f.second });
    }
    return r;
}
// Who a save is linked with: "Hilbert's Black" ("" nobody).
inline std::string SavesLinkedWith(const std::vector<unsigned char>& save)
{
    std::string with;
    for (const MemoryLink::Player& p : MemoryLink::LinkedWith(save)) with += (with.empty() ? "" : " and ") + p.name + "'s " + MemoryLink::VersionName(p.version);
    return with;
}
inline const std::string& SavesLinkSub()
{
    SavesState& s = Saves();
    const long long at = SvTime(s.save) ^ SvSize(s.save);
    if (at != s.linkAt)
    {
        s.linkAt = at;
        const std::string with = SavesLinkedWith(SaveBackups::Read(s.save));
        s.linkSub = with.empty() ? "A Black or White save's memories, as the Unova Link brings them" : "Linked with " + with;
    }
    return s.linkSub;
}

// A on a row of the page.
// GAME INFO: what support asks first, in one place: the ROM's file, size, CRC32 and SHA-1 (read
// when asked: a DS ROM takes a moment), the save, its backups and save states, FullDex's version.
// Save As A Text File writes it to the exports folder, to send with a question.
inline std::string& SvInfoText() { static std::string t; return t; }
inline std::string SavesInfo()
{
    const SavesState& s = Saves();
    namespace fs = std::filesystem;
    auto tr = [](const char* w) { return LauncherText::Tr(w); };
    std::string out;
    auto line = [&](const char* label, const std::string& v) { out += (out.empty() ? "" : "\n") + tr(label) + ": " + v; };
    std::error_code ec;
    const long long size = (long long)fs::file_size(fs::u8path(s.rom), ec);
    line("ROM", SvFile(s.rom));
    line("Folder", SvDir(s.rom));
    if (ec) line("Size", tr("Not found"));
    else
    {
        char mb[32];
        snprintf(mb, sizeof mb, "%.1f MB (%lld bytes)", size / 1048576.0, size);
        line("Size", mb);
        uint32_t table[256];
        for (uint32_t i = 0; i < 256; i++) { uint32_t c = i; for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; table[i] = c; }
        uint32_t crc = 0xFFFFFFFFu;
        SHA1_CTX ctx;
        SHA1Init(&ctx);
        if (FILE* f = fopen(s.rom.c_str(), "rb"))
        {
            std::vector<unsigned char> buf(1 << 20);
            size_t got;
            while ((got = fread(buf.data(), 1, buf.size(), f)) > 0)
            {
                for (size_t i = 0; i < got; i++) crc = table[(crc ^ buf[i]) & 0xFF] ^ (crc >> 8);
                SHA1Update(&ctx, buf.data(), (uint32_t)got);
            }
            fclose(f);
            unsigned char d[20];
            SHA1Final(d, &ctx);
            char hex[41] = {};
            for (int i = 0; i < 20; i++) snprintf(hex + 2 * i, 3, "%02x", d[i]);
            char c8[16];
            snprintf(c8, sizeof c8, "%08x", crc ^ 0xFFFFFFFFu);
            line("CRC32", c8);
            line("SHA-1", hex);
        }
    }
    line("Save File", SvExists(s.save) ? SvFile(s.save) + ", " + SvKB(SvSize(s.save)) + ", " + StateSlots::Friendly(s.save) : tr("None yet"));
    line("Saves Location", SvDir(s.save));
    line("Backups", std::to_string(SaveBackups::List(s.save).size()));
    if (s.ds)
    {
        int slots = 0;
        for (int i = 0; i < 10; i++) slots += StateSlots::Exists(SavesSlot(i));
        line("Save States", std::to_string(slots) + (StateSlots::Exists(SavesStatePath()) ? " + " + tr("Quick Save") : std::string()));
    }
    line("FullDex", FULLDEX_VERSION);
    return out;
}
inline bool SavesEnter(int row)
{
    SavesState& s = Saves();
    const int id = SavesRowId(row);
#ifdef SSR_POKEMON_HUB
    if (id == SV_HOF || id == SV_ROAMER || id == SV_DAYCARE || id == SV_FLAGS)
    {
        // (Its panel is on the right already: A goes into it, if there is anything in it to choose.)
        Focus().prow = row;
        const int at = SvPanelFirst(id);
        if (at >= 0) Focus().pact = at;
        Hub().version++;
        return true;
    }
#endif
    const bool has = SvExists(s.save), cloud = SavesCloudOn();
    if (id == SV_SAVE)
    {
        const SaveHealth& h = SavesHealth();
        std::string cl;
        const int cs = SavesCloud(cl);
        std::string msg = !has ? "There is no save for " + s.name + " yet: the game makes one the first time you save in it."
                               : "Saved " + StateSlots::Friendly(s.save) + ", " + SvKB(SvSize(s.save)) + ". " + h.why;
        std::vector<std::string> items, paths;
        if (h.state == 2)
        {
            std::string when;
            const std::string best = SavesBestBackup(when);
            if (!best.empty()) { items.push_back("Restore " + when); paths.push_back("#restore:" + best); msg += " The backup from " + when + " looks right."; }
        }
        if (cs == 2)
        {
            msg += " The save here and the one in the cloud have both changed since they last synced: choose which to keep. The other is kept in the backups.";
            items.push_back("Keep This One"); paths.push_back("#keepthis");
            items.push_back("Keep The Cloud's"); paths.push_back("#keepcloud");
        }
        else if (cs == 1 || cs == 3) { msg += cs == 1 ? " It is synced with " + SavesProvider() + "." : " It has not synced with " + SavesProvider() + " yet."; items.push_back("Sync Now"); paths.push_back("#sync"); }
        else if (cs == 4) msg += " Syncing now.";
        items.push_back("Close"); paths.push_back("#close");
        SavesDialog(17, "Game Save", msg, items, paths, 0);
    }
    else if (id == SV_RESTORE)
    {
        const std::vector<SaveBackups::Entry> list = SaveBackups::List(s.save);
        if (list.empty()) { SavesSay("No backups yet: one is made every time the game starts."); return true; }
        std::vector<std::string> items, paths;
        for (size_t k = 0; k < list.size() && k < 6; k++)
        {
            const SaveHealth bh = SaveHealthOf(list[k].path, s.ds, SavesWant(s));
            items.push_back("Restore " + SvBackupWhen(list[k].label) + (bh.state == 2 ? "  (problem)" : ""));
            paths.push_back("#restore:" + list[k].path);
        }
        items.push_back("Close"); paths.push_back("#close");
        SavesDialog(17, "Restore A Backup", "Fulldex backs up this save every time the game starts, and before anything here changes it. Choose one to go back to it.", items, paths, 0);
    }
    else if (id == SV_SNAPSHOT)
    {
        const std::vector<SvSnapshot> list = SavesSnapshots(s.save);
        std::vector<std::string> items, paths;
        if (has) { items.push_back("Take A Snapshot"); paths.push_back("#snap"); }
        for (size_t k = 0; k < list.size() && k < 6; k++) { items.push_back("Go Back To " + SvBackupWhen(list[k].label)); paths.push_back("#snapback:" + list[k].path); }
        if (items.empty()) { SavesSay("There is no save to take a snapshot of yet."); return true; }
        items.push_back("Close"); paths.push_back("#close");
        SavesDialog(17, "Snapshots", "A snapshot is a copy of this save that stays until you delete it, while backups come and go. Take one before a big choice and go back to it at any time.", items, paths, 0);
    }
    else if (id == SV_EXPORT)
    {
        if (!has) { SavesSay("There is no save to export yet."); return true; }
        // (A save the game has never written to is all 0xFF (or zeros) from the start: exported, it was a
        // file of nothing, with no word why (Discord: money_man, playing on save states and Resume).)
        {
            bool blank = true;
            if (FILE* bf = fopen(s.save.c_str(), "rb"))
            {
                unsigned char buf[4096];
                size_t n;
                int first = -1;
                while (blank && (n = fread(buf, 1, sizeof buf, bf)) > 0)
                    for (size_t k = 0; k < n && blank; k++)
                    {
                        if (first < 0) first = buf[k];
                        blank = buf[k] == first && (first == 0xFF || first == 0x00);
                    }
                fclose(bf);
            }
            if (blank)
            {
                SavesSay("The save is still empty: the game has not saved to it yet. Save in the game (its own SAVE), then export. Save states and Resume are kept apart from it.");
                return true;
            }
        }
        namespace fs = std::filesystem;
        const std::string dir = SvDir(s.save) + "/exports";
        std::error_code ec;
        fs::create_directories(fs::u8path(dir), ec);
        const time_t t = time(nullptr);
        std::tm lt{};
        if (const std::tm* p = std::localtime(&t)) lt = *p;
        char when[32];
        strftime(when, sizeof when, "%Y-%m-%d %H%M", &lt);
        const std::string out = dir + "/" + fs::u8path(s.save).stem().u8string() + " " + when + ".sav";
        fs::copy_file(fs::u8path(s.save), fs::u8path(out), fs::copy_options::overwrite_existing, ec);
        if (ec) SavesSay("Could not export it: " + ec.message() + ".");
        else { SavesSay("Exported as " + SvFile(out) + ", in the exports folder beside your saves."); s.request = "#folder:" + dir; }
    }
    else if (id == SV_IMPORT)
    {
        const std::vector<std::string> files = SavesImports();
        const std::vector<SvEmuSave> emu = SavesFromEmulators();
        std::vector<std::string> items, paths;
        if (SavesCanPick()) { items.push_back("Choose A File..."); paths.push_back("#pick"); }
        for (size_t k = 0; k < emu.size() && k < 4; k++) { items.push_back((SvFile(emu[k].path) == "main" ? s.name : SvFile(emu[k].path)) + "   (" + emu[k].from + ")"); paths.push_back("#import:" + emu[k].path); }
        for (size_t k = 0; k < files.size() && items.size() < 8; k++) { items.push_back(SvFile(files[k])); paths.push_back("#import:" + files[k]); }
        items.push_back("Close"); paths.push_back("#close");
        fprintf(stderr, "[launcher] import: %zu in the import folder, %zu in other emulators\n", files.size(), emu.size());
        SavesDialog(17, "Import Save", std::string(files.empty() && emu.empty() ? "Put a .sav (or a DeSmuME .dsv) in the import folder beside your saves, then choose it here."
                                                                : "Choose the save to bring in.")
                                       + (emu.empty() ? std::string() : std::string(" Saves found in other emulators are listed first, the newest at the top."))
                                       + " Your save as it is now is backed up first" + (cloud ? ", and the new one goes up to the cloud." : "."), items, paths, 0);
    }
#ifdef SSR_POKEMON_HUB
    else if (id == SV_TRAINER)
    {
        const PokemonHub::TrainerCard t = PokemonHub::TrainerOf(s.save);
        if (!t.ok) { SavesSay("The Hub cannot read this save's trainer card."); return true; }
        char id[16], time[24];
        snprintf(id, sizeof id, "%05d", t.tid);
        snprintf(time, sizeof time, "%d:%02d", t.hours, t.minutes);
        const std::string text = t.name + "   \xC2\xB7   ID " + id + "   \xC2\xB7   Money " + std::to_string(t.money) + "   \xC2\xB7   Badges " + std::to_string(t.badges) +
                                 "   \xC2\xB7   Played " + time + "   \xC2\xB7   " + std::to_string(t.items) + " items of " + std::to_string(t.kinds) + " kinds" +
                                 (s.hack ? std::string("   \xC2\xB7   A ROM hack's save is only read here: its items and data can be its own.") : HubEditing() ? std::string() : "   \xC2\xB7   To change money or items, turn on editing: Bank, a Pok\xC3\xA9mon, Edit.");
        if (HubEditing() && !s.hack) SavesDialog(17, "Trainer Card", text, { "Max Money", "Refill Items", "Hatch Eggs Soon", "Close" }, { "#tool:money", "#tool:items", "#tool:eggs", "#close" }, 3);
        else SavesDialog(17, "Trainer Card", text, { "Close" }, { "#close" }, 0);
    }
    else if (id == SV_NUZLOCKE)
    {
        const PokemonHub::Report rep = PokemonHub::NuzlockeReport(s.save, HubLangCode());
        if (rep.lines.empty()) { SavesSay("The Hub cannot read this save's Pok\xC3\xA9mon, or it has none yet."); return true; }
        std::string text = std::to_string(rep.pokemon) + " Pok\xC3\xA9mon met in " + std::to_string(rep.places) + " places.";
        // (The dialog's text runs on: each place's first, the rest in the text file.)
        for (size_t i = 0; i < rep.lines.size() && i < 6; i++) text += "   \xC2\xB7   " + rep.lines[i].substr(0, rep.lines[i].find("   +"));
        if (rep.lines.size() > 6) text += "   \xC2\xB7   ...";
        SavesDialog(17, "Nuzlocke Report", text, { "Save As A Text File", "Close" }, { "#nuzlocke", "#close" }, 0);
    }
    else if (id == SV_GIFT)
    {
        if (!has) { SavesSay("There is no save for " + s.name + " yet: play it and save once, then add a gift."); return true; }
        const std::string dir = SvDir(s.save) + "/mystery-gift";
        { std::error_code ec; std::filesystem::create_directories(std::filesystem::u8path(dir), ec); }
        std::vector<std::string> items, paths;
        for (const PokemonHub::Gift& g : PokemonHub::GiftsIn(dir, s.save)) { items.push_back(g.title); paths.push_back("#gift:" + g.file); }
        std::string msg;
        if (items.empty())
        {
            msg = "There is no Wonder Card for this game in the mystery-gift folder beside your saves. Put Wonder Card files there (.pcd or .wc4 for Diamond, Pearl, Platinum, HeartGold and SoulSilver; .pgf for Black, White, Black 2 and White 2), then choose Mystery Gift again.";
            items.push_back("Open Mystery Gift Folder"); paths.push_back("#folder:" + dir);
        }
        else msg = "Choose a Wonder Card. " + s.name + " gets it as Mystery Gift gives it: the deliveryman hands it over. Your save is backed up first" + (cloud ? ", and goes up to the cloud." : ".");
        if (items.size() > 7) { items.resize(7); paths.resize(7); }
        items.push_back("Close"); paths.push_back("#close");
        SavesDialog(17, "Mystery Gift", msg, items, paths, 0);
    }
#endif
    else if (id == SV_LINK)
    {
        if (!has) { SavesSay("There is no save for " + s.name + " yet: play it and save once, then link it."); return true; }
        std::vector<std::string> items, paths;
        for (const SvLinkFrom& f : SavesLinkSources()) { items.push_back(f.label); paths.push_back("#link:" + f.path); }
        std::string msg;
        if (items.empty())
        {
            msg = "There is no Black or White save here to link. Play Black or White and save in it, or put a Black or White save (.sav) in the import folder beside your saves.";
            items.push_back("Open Import Folder"); paths.push_back("#folder:" + SvDir(s.save) + "/import");
        }
        else msg = "The Unova Link's Memory Link, without a second DS: choose your Black or White save, and " + s.name + " gets its memories as it does over the wireless. Your save is backed up first" +
                   (cloud ? ", and goes up to the cloud." : ".") + " The Black or White save is only read.";
        items.push_back("Close"); paths.push_back("#close");
        SavesDialog(17, "Memory Link", msg, items, paths, 0);
    }
    else if (id == SV_QUICK) s.request = "#play:" + SavesStatePath();
    else if (id == SV_UNDO)
    {
        std::error_code ec;
        const std::string p = s.deleted;
        if (SvExists(p)) { SavesSay("That slot has a new state in it: Undo Delete left it as it is."); s.deleted.clear(); return true; }
        std::filesystem::rename(std::filesystem::u8path(p + ".deleted"), std::filesystem::u8path(p), ec);
        if (!ec && SvExists(p + ".bmp.deleted")) std::filesystem::rename(std::filesystem::u8path(p + ".bmp.deleted"), std::filesystem::u8path(p + ".bmp"), ec);
        SavesSay(ec ? "Could not put it back: " + ec.message() + "." : "The slot is back.");
        s.deleted.clear();
    }
    else if (id == SV_FOLDER) s.request = "#folder:" + SvDir(s.save);
    else if (id == SV_INFO)
    {
        SvInfoText() = SavesInfo();
        std::string shown = SvInfoText();
        for (size_t at; (at = shown.find('\n')) != std::string::npos;) shown.replace(at, 1, ".   ");
        SavesDialog(17, LauncherText::Tr("Game Info") + ": " + s.name, shown, { "Save As A Text File", "Close" }, { "#info", "#close" }, 1);
    }
    else if (id == SV_DELETE)
    {
        if (!has) { SavesSay("There is no save to delete."); return true; }
        SavesDialog(18, "Delete " + s.name + "'s Save?",
                    "It is backed up first, so Restore A Backup can bring it back." +
                        std::string(cloud ? " It is deleted in " + SavesProvider() + " too (Google Drive keeps it in its bin). Your other devices keep their own copy." : "") +
                        " Save states are not deleted.",
                    { "Delete Save", "Cancel" }, { "#delete", "#close" }, 1);
    }
    Hub().version++;
    return true;
}
// A on a slot: Play From Slot, Delete Slot.
inline std::string SavesSlotDo(int slot)
{
#ifdef SSR_POKEMON_HUB
    if (const int pid = SvPanelId()) { SvPanelDo(pid, slot); return ""; }
#endif
    if (!Saves().ds || slot < 0 || slot >= 10) return "";
    const std::string p = SavesSlot(slot), n = std::to_string(slot + 1);
    if (!StateSlots::Exists(p)) return "SLOT " + n + " IS EMPTY: SAVE TO IT FROM THE GAME'S MENU";
    SavesDialog(17, "Slot " + n, "Saved " + StateSlots::Friendly(p) + ". Play starts " + Saves().name + " straight from this slot. Your game save is backed up first, as always.",
                { "Play From Slot " + n, "Delete Slot", "Cancel" }, { "#play:" + p, "#delslot:" + p, "#close" }, 0);
    return "";
}
// Before Play, from the list or here: a save with a problem says so first (true: the dialog is up,
// do not play yet). Play Anyway plays once without asking.
inline bool SavesPlayCheck(const Game& g, const std::string& save)
{
    SavesState& s = Saves();
    if (s.playAnyway == g.rom) { s.playAnyway.clear(); return false; }
    const SaveHealth h = SaveHealthOf(save, g.platform == DS, g.platform == DS ? DsSaveBytes(g) : SavesWant3ds(g));
    if (h.state != 2) return false;
    SavesFor(g, save);
    std::string when;
    const std::string best = SavesBestBackup(when);
    std::vector<std::string> items, paths;
    if (!best.empty()) { items.push_back("Restore " + when); paths.push_back("#restore:" + best); }
    items.push_back("Play Anyway"); paths.push_back("#playanyway");
    items.push_back("Cancel"); paths.push_back("#close");
    SavesDialog(18, "This Save Has A Problem", h.why + (best.empty() ? " There is no backup that looks right." : " The backup from " + when + " looks right.") +
                " Playing may make the game start over and save over it.", items, paths, best.empty() ? 1 : 0);
    return true;
}
// A row of one of the page's dialogs (17 and 18). The dialog closes or becomes the next one; what
// the platform must do is left in request.
inline void SavesPick(const std::string& pick)
{
    SavesState& s = Saves();
    GlassFocus& F = Focus();
    namespace fs = std::filesystem;
    auto close = [&]() { F.dialog = 0; Hub().version++; };
    auto after = [&](const std::string& said) { close(); SavesSay(said); if (SavesCloudOn()) SavesSync(-1); };
    std::error_code ec;
    if (pick.empty() || pick == "#close") { close(); return; }
    if (pick == "#info")
    {
        const std::string dir = SvDir(s.save) + "/exports";
        fs::create_directories(fs::u8path(dir), ec);
        const std::string out = dir + "/" + fs::u8path(s.save).stem().u8string() + " info.txt";
        bool ok = false;
        if (FILE* f = fopen(out.c_str(), "w")) { ok = fputs((SvInfoText() + "\n").c_str(), f) >= 0; ok = fclose(f) == 0 && ok; }
        close();
        if (ok) { SavesSay("Saved as " + SvFile(out) + ", in the exports folder beside your saves."); s.request = "#folder:" + dir; }
        else SavesSay("Could not save it in the exports folder.");
        return;
    }
    if (pick == "#sync" || pick == "#keepthis" || pick == "#keepcloud")
    {
        close();
        if (!SavesSync(pick == "#sync" ? -1 : pick == "#keepthis" ? 0 : 1)) SavesSay("The cloud is busy: try again in a moment.");
        return;
    }
    if (pick == "#playanyway") { close(); s.playAnyway = s.rom; s.request = "#replay"; return; }
    if (pick.rfind("#restore:", 0) == 0)
    {
        const std::string b = pick.substr(9);
        std::string when;
        for (const SaveBackups::Entry& e : SaveBackups::List(s.save)) if (e.path == b) when = SvBackupWhen(e.label);
        const SaveHealth bh = SaveHealthOf(b, s.ds, SavesWant(s));
        SavesDialog(18, "Go Back To " + when + "?", (bh.state == 2 ? "This backup has a problem too: " + bh.why + " " : std::string()) +
                    "Your save as it is now is kept as a .before-restore copy" + (SavesCloudOn() ? ", and the restored one goes up to the cloud." : "."),
                    { "Restore Backup", "Cancel" }, { "#dorestore:" + b, "#close" }, 1);
        return;
    }
    if (pick.rfind("#dorestore:", 0) == 0)
    {
        std::string b = pick.substr(11);
        // (The list's own spelling of it: Restore checks it is one of the backups by name.)
        for (const SaveBackups::Entry& e : SaveBackups::List(s.save)) { std::error_code eq; if (std::filesystem::equivalent(std::filesystem::u8path(e.path), std::filesystem::u8path(b), eq)) b = e.path; }
        const long long now = SvSize(s.save), was = SvSize(b);
        std::vector<unsigned char> restored;
        std::string error;
        const bool ok = SaveBackups::Restore(s.save, b, (size_t)(now > 0 ? now : was), restored, error);
        fprintf(stderr, "[launcher] restore %s from %s: %s\n", s.save.c_str(), b.c_str(), ok ? "done" : error.c_str());
        if (ok) after("Save restored. The one before is kept as a .before-restore copy.");
        else { close(); SavesSay("Not restored: " + error); }
        return;
    }
    if (pick == "#snap")
    {
        const std::string out = SavesTakeSnapshot(s.save);
        fprintf(stderr, "[launcher] snapshot of %s: %s\n", s.save.c_str(), out.empty() ? "not made" : out.c_str());
        close();
        SavesSay(out.empty() ? "Could not take a snapshot." : "Snapshot taken. It stays in the snapshots folder beside your saves until you delete it.");
        return;
    }
    if (pick.rfind("#snapback:", 0) == 0 || pick.rfind("#dosnapback:", 0) == 0)
    {
        const bool now = pick[1] == 'd';
        const std::string asked = pick.substr(now ? 12 : 10);
        std::string when, f;
        for (const SvSnapshot& e : SavesSnapshots(s.save))
            if (fs::u8path(e.path).filename() == fs::u8path(asked).filename()) { when = SvBackupWhen(e.label); f = e.path; }
        if (when.empty()) { close(); SavesSay("That snapshot is not there any more."); return; }
        const std::vector<unsigned char> d = SaveBackups::Read(f);
        const SaveHealth ih = SaveHealthOfData(d, s.ds, true, SavesWant(s));
        if (ih.state != 1) { close(); SavesSay("Not restored: " + (ih.why.empty() ? std::string("The snapshot cannot be read.") : ih.why)); return; }
        if (!now)
        {
            SavesDialog(18, "Go Back To " + when + "?", "Your save as it is now goes to the backups first, so Restore A Backup can bring it back.",
                        { "Go Back", "Cancel" }, { "#dosnapback:" + f, "#close" }, 1);
            return;
        }
        std::string error;
        if (SvExists(s.save) && SavesBackUp(s.save).empty()) { close(); SavesSay("Not restored: your save could not be backed up first."); return; }
        if (!SaveBackups::Replace(s.save, d, error)) { close(); SavesSay("Not restored: " + error); return; }
        fprintf(stderr, "[launcher] %s back to the snapshot %s\n", s.save.c_str(), f.c_str());
        after("Back to the snapshot from " + when + ". Your save before it is in the backups.");
        return;
    }
    if (pick.rfind("#import:", 0) == 0)
    {
        const std::string f = pick.substr(8);
        std::vector<unsigned char> d = SaveBackups::Read(f);
        const size_t want = s.ds ? s.dsBytes : 131072;
        if (s.ds && d.size() == want + 122) d.resize(want); // (DeSmuME's .dsv: the save, then its own footer)
        const SaveHealth ih = SaveHealthOfData(d, s.ds, true, SavesWant(s));
        if (ih.state != 1) { close(); SavesSay("Not imported: " + (SvFile(f) == "main" ? s.name : SvFile(f)) + ". " + (ih.why.empty() ? std::string("It cannot be read.") : ih.why)); return; }
        SavesDialog(18, "Import " + (SvFile(f) == "main" ? s.name : SvFile(f)) + "?", "It replaces " + s.name + "'s save. Yours is backed up first, so Restore A Backup can bring it back" +
                    std::string(SavesCloudOn() ? ", and the new one goes up to the cloud." : "."), { "Import Save", "Cancel" }, { "#doimport:" + f, "#close" }, 1);
        return;
    }
    if (pick.rfind("#doimport:", 0) == 0)
    {
        const std::string f = pick.substr(10);
        std::vector<unsigned char> d = SaveBackups::Read(f);
        const size_t want = s.ds ? s.dsBytes : 131072;
        if (s.ds && d.size() == want + 122) d.resize(want);
        std::string error;
        if (SvExists(s.save) && SavesBackUp(s.save).empty()) { close(); SavesSay("Not imported: your save could not be backed up first."); return; }
        if (!SaveBackups::Replace(s.save, d, error)) { close(); SavesSay("Not imported: " + error); return; }
        fprintf(stderr, "[launcher] imported %s as %s\n", f.c_str(), s.save.c_str());
        after("Imported " + (SvFile(f) == "main" ? s.name : SvFile(f)) + ". Your save before it is in the backups.");
        return;
    }
#ifdef SSR_POKEMON_HUB
    if (pick == "#tool:money" || pick == "#tool:items" || pick == "#tool:eggs")
    {
        int changed = 0;
        std::string error;
        const bool money = pick == "#tool:money", eggs = pick == "#tool:eggs";
        if (s.hack) { close(); SavesSay("A ROM hack's save is only read here: its items and data can be its own."); return; }
        if (!HubEditing() || !PokemonHub::UseSaveTool(s.save, money ? PokemonHub::SaveTool::MaxMoney : eggs ? PokemonHub::SaveTool::HatchEggs : PokemonHub::SaveTool::RefillItems, changed, error))
        { close(); SavesSay("Not changed: " + SettingSentence(error)); return; }
        if (eggs) { after(changed ? "Eggs ready to hatch: " + std::to_string(changed) + ". Your save before it is in the backups." : std::string("There are no eggs in your boxes to hatch.")); return; }
        after(money ? std::string("Money set to the most. Your save before it is in the backups.")
                    : changed ? std::to_string(changed) + " items refilled to 99. Your save before it is in the backups." : std::string("Every item is at 99 already."));
        return;
    }
    if (pick == "#nuzlocke")
    {
        const PokemonHub::Report rep = PokemonHub::NuzlockeReport(s.save, HubLangCode());
        const std::string dir = SvDir(s.save) + "/reports";
        { std::error_code ec; std::filesystem::create_directories(std::filesystem::u8path(dir), ec); }
        const std::string file = dir + "/" + s.name + " - Nuzlocke Report.txt";
        bool ok = false;
        if (FILE* f = fopen(file.c_str(), "wb"))
        {
            std::string all = s.name + "\n" + std::to_string(rep.pokemon) + " Pokemon met in " + std::to_string(rep.places) + " places\n\n";
            for (const std::string& line : rep.lines) all += line + "\n";
            ok = fwrite(all.data(), 1, all.size(), f) == all.size();
            fclose(f);
        }
        close();
        SavesSay(ok ? "Saved as " + file : std::string("Could not save the report."));
        return;
    }
    if (pick.rfind("#gift:", 0) == 0)
    {
        const std::string f = pick.substr(6);
        std::string error, title;
        if (s.hack) { close(); SavesSay("A ROM hack's save is only read here: its items and data can be its own."); return; }
        if (!PokemonHub::GiveGiftFile(s.save, f, title, error)) { close(); SavesSay("No gift added: " + error); return; }
        fprintf(stderr, "[launcher] mystery gift: %s into %s\n", f.c_str(), s.save.c_str());
        after(title + " is waiting for you: the deliveryman hands it over. Your save before it is in the backups.");
        return;
    }
#endif
    if (pick.rfind("#link:", 0) == 0 || pick.rfind("#linkanyway:", 0) == 0)
    {
        const bool anyway = pick[5] != ':';
        const std::string f = pick.substr(anyway ? 12 : 6);
        MemoryLink::Source src;
        std::string why;
        if (!MemoryLink::ReadBlackWhite(SaveBackups::Read(f), src, why)) { close(); SavesSay("Not linked: " + SvFile(f) + ". " + why); return; }
        const std::string who = src.name + "'s " + MemoryLink::VersionName(src.version);
        std::vector<unsigned char> d = SaveBackups::Read(s.save);
        const MemoryLink::Result r = MemoryLink::Link(d, src, anyway, MemoryLink::NewSeed());
        if (r.outcome == MemoryLink::Failed) { close(); SavesSay("Not linked: " + r.why); return; }
        if (r.outcome == MemoryLink::AsksFirst)
        {
            // (As the game asks: another player's save would take the place of the one linked.)
            SavesDialog(18, "Link " + who + "?", s.name + " is linked with " + SavesLinkedWith(d) + ". " + who + " is another player's save: its memories replace theirs where the two differ. Your save is backed up first.",
                        { "Link " + who, "Cancel" }, { "#linkanyway:" + f, "#close" }, 1);
            return;
        }
        if (r.outcome == MemoryLink::Unchanged) { close(); SavesSay(s.name + " already has everything from " + who + ": nothing changed."); return; }
        if (SavesBackUp(s.save).empty()) { close(); SavesSay("Not linked: your save could not be backed up first."); return; }
        std::string error;
        if (!SaveBackups::Replace(s.save, d, error)) { close(); SavesSay("Not linked: " + error); return; }
        fprintf(stderr, "[launcher] memory link: %s into %s\n", f.c_str(), s.save.c_str());
        after("Linked with " + who + (r.newMemories ? ": new memories are open." : ".") + " Your save before it is in the backups.");
        return;
    }
    if (pick.rfind("#folder:", 0) == 0) { close(); s.request = pick; return; }
    if (pick == "#delete")
    {
        {
            HubState& h = Hub();
            std::lock_guard<std::mutex> l(h.m);
            if (h.busy) { F.dialog = 0; s.msg = "The cloud is busy: try again in a moment."; h.version++; return; }
        }
        if (SavesBackUp(s.save).empty()) { close(); SavesSay("Not deleted: it could not be backed up first."); return; }
        fs::remove(fs::u8path(s.save), ec);
        if (ec) { close(); SavesSay("Not deleted: " + ec.message() + "."); return; }
        // (A 3DS game keeps its own copy, which the next start would have brought back as the newer one (Discord, a new
        // game in Omega Ruby and Y): set aside beside it too, as main.deleted.)
        if (!s.gameSave.empty() && fs::exists(fs::u8path(s.gameSave), ec))
        {
            fs::rename(fs::u8path(s.gameSave), fs::u8path(s.gameSave + ".deleted"), ec);
            fprintf(stderr, "[launcher] the game's own save set aside: %s.deleted%s\n", s.gameSave.c_str(), ec ? (" (" + ec.message() + ")").c_str() : "");
        }
        fprintf(stderr, "[launcher] deleted %s (backed up first)\n", s.save.c_str());
        close();
        SavesSay("Save deleted. It is in the backups if you want it back.");
        if (SavesCloudOn())
        {
            HubState& h = Hub();
            std::lock_guard<std::mutex> l(h.m);
            h.busy = 2; h.msg = "Deleting it in the cloud..."; h.version++;
            const std::string key = s.cloudKey;
            HubStart([key] { SavesForgetJob(key); });
        }
        return;
    }
    if (pick.rfind("#delslot:", 0) == 0)
    {
        const std::string p = pick.substr(9);
        fs::remove(fs::u8path(p + ".deleted"), ec);
        fs::remove(fs::u8path(p + ".bmp.deleted"), ec);
        ec.clear();
        fs::rename(fs::u8path(p), fs::u8path(p + ".deleted"), ec);
        if (!ec && SvExists(p + ".bmp")) fs::rename(fs::u8path(p + ".bmp"), fs::u8path(p + ".bmp.deleted"), ec);
        close();
        if (ec) SavesSay("Could not delete it: " + ec.message() + ".");
        else { s.deleted = p; SavesSay("Slot deleted. Undo Delete brings it back."); Focus().pact = -1; }
        return;
    }
    if (pick.rfind("#play:", 0) == 0) { close(); s.request = pick; return; }
    close();
}
// B on the page: off a slot first, then back to the games.
inline bool SavesBack()
{
    GlassFocus& F = Focus();
    if (F.pact >= 0) { F.pact = -1; Hub().version++; return true; }
    HubMode() = 0; F.page = -1; F.side = -1; F.pact = -1; F.prow = 0;
    Hub().version++;
    return true;
}
// The arrows on the slots: a grid (left from the first column, or up from the first row when
// upright, back to the list).
inline bool SavesMove(int dir)
{
    GlassFocus& F = Focus();
    const SavesState& s = Saves();
    if (dir < 1 || dir > 4) return F.pact >= 0; // (asked every frame: no arrow, nothing moves and nothing is drawn again)
#ifdef SSR_POKEMON_HUB
    if (const int pid = SvPanelId()) return SvPanelMove(pid, dir);
#endif
    const int cols = std::max(1, s.cols);
    if (F.pact < 0)
    {
        if (s.ds && ((dir == 2 && !s.stacked) || (dir == 4 && s.stacked && F.prow >= SavesRows() - 1))) { F.pact = 0; Hub().version++; return true; }
        return false;
    }
    if (dir == 3) { if (F.pact >= cols) F.pact -= cols; else if (s.stacked) F.pact = -1; }
    else if (dir == 4) { if (F.pact + cols < 10) F.pact += cols; }
    else if (dir == 1) { if (F.pact % cols == 0) F.pact = -1; else F.pact--; }
    else if (dir == 2) { if (F.pact % cols < cols - 1 && F.pact + 1 < 10) F.pact++; }
    Hub().version++;
    return true;
}
inline int SavesSlotAt(int x, int y)
{
#ifdef SSR_POKEMON_HUB
    if (SvPanelId()) return SvPanelAt(x, y);
#endif
    const SavesState& s = Saves();
    if (!s.ds || s.cw <= 0 || x < s.gx || y < s.gy) return -1;
    const int col = (x - s.gx) / (s.cw + s.cg), r = (y - s.gy) / (s.ch + s.cg);
    if (col >= s.cols || (x - s.gx) % (s.cw + s.cg) >= s.cw || (y - s.gy) % (s.ch + s.cg) >= s.ch || r >= s.visRows) return -1;
    const int k = (r + s.firstRow) * s.cols + col;
    return k < 10 ? k : -1;
}
// A slot's picture: the BMP the game writes beside it (24 or 32 bits, as SDL_SaveBMP makes them).
inline bool SavesLoadBmp(const std::string& path, Glass::Picture& p)
{
    std::vector<unsigned char> d;
    if (!ReadFile(path, d) || d.size() < 54 || d[0] != 'B' || d[1] != 'M') return false;
    auto u32 = [&](size_t o) { return (uint32_t)d[o] | (uint32_t)d[o + 1] << 8 | (uint32_t)d[o + 2] << 16 | (uint32_t)d[o + 3] << 24; };
    const uint32_t off = u32(10), hdr = u32(14), comp = u32(30);
    const int w = (int)u32(18), h0 = (int)u32(22), bpp = d[28] | d[29] << 8;
    const int h = h0 < 0 ? -h0 : h0;
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096 || (bpp != 24 && bpp != 32) || (comp != 0 && comp != 3)) return false;
    uint32_t rm = 0x00FF0000u, gm = 0x0000FF00u, bm = 0x000000FFu;
    if (bpp == 32 && comp == 3 && d.size() >= 14 + hdr + 12 && hdr >= 40) { const size_t mo = hdr >= 52 ? 14 + 40 : 14 + hdr; rm = u32(mo); gm = u32(mo + 4); bm = u32(mo + 8); }
    auto shift = [](uint32_t m) { int s = 0; while (m && !(m & 1)) { m >>= 1; s++; } return s; };
    const int rs = shift(rm), gs = shift(gm), bs = shift(bm);
    const size_t stride = ((size_t)w * (bpp / 8) + 3) & ~(size_t)3;
    if (off + stride * h > d.size()) return false;
    p.w = w; p.h = h; p.px.assign((size_t)w * h, 0);
    for (int y = 0; y < h; y++)
    {
        const unsigned char* row = &d[off + stride * (size_t)(h0 > 0 ? h - 1 - y : y)];
        for (int x = 0; x < w; x++)
        {
            uint32_t r, g, b;
            if (bpp == 24) { b = row[x * 3]; g = row[x * 3 + 1]; r = row[x * 3 + 2]; }
            else { const uint32_t v = (uint32_t)row[x * 4] | (uint32_t)row[x * 4 + 1] << 8 | (uint32_t)row[x * 4 + 2] << 16 | (uint32_t)row[x * 4 + 3] << 24; r = (v & rm) >> rs; g = (v & gm) >> gs; b = (v & bm) >> bs; }
            p.px[(size_t)y * w + x] = 0xFF000000u | r << 16 | g << 8 | b;
        }
    }
    return true;
}

// SAVES FOLDER (the settings, desktops): everything in the saves folder copied into the one chosen, nothing
// there replaced. The number of files copied, or -1 (said: why).
inline int CopySavesTo(const std::string& from, const std::string& to, std::string& said)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    if (to.empty() || from.empty()) { said = "NO FOLDER CHOSEN"; return -1; }
    const fs::path a = fs::weakly_canonical(fs::u8path(from), ec);
    if (ec || !fs::is_directory(a, ec) || ec) { said = "CANNOT READ THE CURRENT SAVES FOLDER"; return -1; }
    const fs::path b = fs::weakly_canonical(fs::u8path(to), ec);
    if (ec) { said = "CANNOT RESOLVE THAT FOLDER"; return -1; }
    // Compare actual ancestors, rather than filename prefixes (saves-backup is a sibling).
    // equivalent also handles case-insensitive Windows paths and existing aliases.
    for (fs::path parent = b; !parent.empty();)
    {
        const bool same = fs::equivalent(a, parent, ec);
        ec.clear(); // A not-yet-created destination/ancestor is allowed.
        if (same)
        {
            said = parent == b ? "THAT IS THE SAVES FOLDER ALREADY" : "CHOOSE A FOLDER OUTSIDE THE SAVES FOLDER";
            return -1;
        }
        const fs::path next = parent.parent_path();
        if (next == parent) break;
        parent = next;
    }
    fs::create_directories(b, ec);
    if (ec) { said = "CANNOT MAKE THAT FOLDER"; return -1; }
    int n = 0;
    for (fs::recursive_directory_iterator it(a, ec), end; !ec && it != end; it.increment(ec))
    {
        // Keep each entry's name: relative() resolves links and can produce ../ paths.
        const fs::path rel = it->path().lexically_relative(a);
        const bool linked = it->is_symlink(ec);
        if (ec) { said = "CANNOT READ " + rel.u8string(); return -1; }
        if (linked) { said = "CANNOT COPY LINKED PATH " + rel.u8string(); return -1; }
        const fs::path dst = b / rel;
        const auto destination = fs::symlink_status(dst, ec);
        if (ec && ec != std::errc::no_such_file_or_directory) { said = "CANNOT CHECK " + rel.u8string(); return -1; }
        ec.clear();
        if (fs::is_symlink(destination)) { said = "CANNOT COPY INTO LINKED PATH " + rel.u8string(); return -1; }
        const bool directory = it->is_directory(ec);
        if (ec) { said = "CANNOT READ " + rel.u8string(); return -1; }
        if (directory)
        {
            fs::create_directories(dst, ec);
            if (ec) { said = "CANNOT MAKE " + rel.u8string(); return -1; }
            continue;
        }
        const bool regular = it->is_regular_file(ec);
        if (ec) { said = "CANNOT READ " + rel.u8string(); return -1; }
        if (!regular) continue;
        const bool exists = fs::exists(dst, ec);
        if (ec) { said = "CANNOT CHECK " + rel.u8string(); return -1; }
        if (exists)
        {
            if (!fs::is_regular_file(destination)) { said = "A FILE IS BLOCKED BY " + rel.u8string(); return -1; }
            continue;
        }
        FolderSet::CopyPlain(it->path(), dst, ec);
        if (ec) { said = "COULD NOT COPY " + rel.u8string(); return -1; }
        n++;
    }
    if (ec) { said = "CANNOT READ THE CURRENT SAVES FOLDER"; return -1; }
    return n;
}
inline std::vector<std::string> WrapLines(const std::string& msg0, float px, int w, bool bold); // (below)
// The page, in DrawPage's place for the Hub's page 3.
inline void DrawSavesPage(Canvas& c, bool solid, float u, int L, int R, int top, int bottom)
{
    GlassFocus& F = Focus();
    SavesState& s = Saves();
    const uint32_t text = Menu::GlassText, hint = Menu::GlassHint, green = 0xFF8FE3A2u, red = 0xFFF2A08Au, amber = 0xFFF2C46Bu, blue = 0xFF8CC8FFu, grey = 0xFFAEB7C4u;
    const bool stk = PhoneLook() && c.h > c.w;
    s.stacked = stk;
    const std::vector<int> ids = SavesRowIds();
    const int n = (int)ids.size();
    F.prow = std::max(0, std::min(F.prow, n - 1));
    if (!s.ds) F.pact = -1;
    const int gap = (int)(18 * u), pad = (int)(14 * u), rg = (int)((stk ? 6 : 8) * u);
    // (Nine rows, Black 2's Memory Link with a quick save and Undo Delete, close up to fit the panel.)
    const int rowH = stk ? (int)(46 * u) : std::max((int)(46 * u), std::min((int)(60 * u), (bottom - top - 2 * pad + rg) / std::max(1, n) - rg));
    const int lw = stk ? R - L : std::max((int)(330 * u), (int)((R - L - gap) * 0.42f));
    const int lh = stk ? std::min(bottom - top, 2 * pad + n * (rowH + rg) - rg) : bottom - top;
    const SaveHealth& hl = SavesHealth();
    std::string cl;
    const int cs = SavesCloud(cl);
    const bool cloud = cs != 0;
    std::string hubMsg;
    { HubState& h = Hub(); std::lock_guard<std::mutex> l(h.m); hubMsg = h.msg; }
    const std::vector<SaveBackups::Entry> backups = SaveBackups::List(s.save);
    Menu::FrostBox(c, solid, L, top, lw, lh, 18 * u);
    // (More rows than fit, Black 2 with the Hall of Fame, Day Care and Event Flags on a Switch: the list scrolls,
    // the chosen row always shown.)
    int first = 0, vis = n;
    if (!stk)
    {
        vis = std::max(1, std::min(n, (lh - 2 * pad + rg) / (rowH + rg)));
        s.listFirst = std::max(0, std::min(s.listFirst, n - vis));
        if (F.prow < s.listFirst) s.listFirst = F.prow;
        if (F.prow >= s.listFirst + vis) s.listFirst = F.prow - vis + 1;
        first = s.listFirst;
    }
    F.pX = L + pad; F.pY = top + pad; F.pW = lw - 2 * pad; F.pRow = rowH + rg; F.rVis = vis; F.rScroll = first; F.aW = 0;
    auto chip = [&](int right, int mid, const std::string& t, uint32_t col) {
        const int w = GW(t, 12 * u, true) + (int)(20 * u), x = right - w;
        Glass::Round(c, x, mid - (int)(11 * u), w, (int)(22 * u), 11 * u, 0x24FFFFFFu);
        GT(c, x + (int)(10 * u), mid, t, 12 * u, col, true);
        return x;
    };
    for (int i = first; i < first + vis && i < n; i++)
    {
        const int id = ids[i];
        const int rx = L + pad, ry = top + pad + (i - first) * (rowH + rg), rww = lw - 2 * pad, mid = ry + rowH / 2;
        if (i == F.prow && F.pact < 0)
        {
            if (F.side < 0) Glass::Glow(c, rx, ry, rww, rowH, 14 * u, u);
            Glass::Round(c, rx, ry, rww, rowH, 14 * u, Menu::FrostChosen, Glass::ChosenEdge(), 1.5f * u);
        }
        else Glass::Round(c, rx, ry, rww, rowH, 14 * u, SettingsArt::Row, 0x3DFFFFFF, 1.0f * u);
        std::string name, sub;
        int icon = Glass::I_SAVE;
        uint32_t ink = text;
        switch (id)
        {
        case SV_SAVE: name = "Game Save"; sub = SvExists(s.save) ? "Saved " + StateSlots::Friendly(s.save) + "   \xC2\xB7   " + SvKB(SvSize(s.save)) : "None yet: the game makes it"; break;
        case SV_RESTORE: name = "Restore A Backup"; icon = Glass::I_REWIND; sub = backups.empty() ? "None yet: one is made each time the game starts" : std::to_string(backups.size()) + (backups.size() == 1 ? " backup" : " backups") + "   \xC2\xB7   newest " + SvBackupWhen(backups[0].label); break;
        case SV_SNAPSHOT:
        {
            const size_t k = SavesSnapshots(s.save).size();
            name = "Snapshots"; icon = Glass::I_LAYERS;
            sub = k == 0 ? "None yet: copies you keep until you delete them" : k == 1 ? std::string("1 kept") : std::to_string(k) + " kept";
            break;
        }
        case SV_EXPORT: name = "Export Save"; icon = Glass::I_CHEVRON_U; sub = "A copy in the exports folder"; break;
        case SV_IMPORT: name = "Import Save"; icon = Glass::I_CHEVRON_D; sub = SavesCanPick() ? "A file you choose, the import folder, or another emulator's save" : "From the import folder, or another emulator's save"; break;
        case SV_LINK: name = "Memory Link"; icon = Glass::I_SPARKLE; sub = SavesLinkSub(); break;
        case SV_TRAINER: name = "Trainer Card"; icon = Glass::I_PEOPLE; sub = "Name, ID, money, badges and time played; money and items with editing on"; break;
        case SV_ROAMER: name = "Roaming Pok\xC3\xA9mon"; icon = Glass::I_SPARKLE; sub = "The legendary Pok\xC3\xA9mon that roams the region"; break;
        case SV_HOF: name = "Hall Of Fame"; icon = Glass::I_TROPHY; sub = "The teams that became Champion"; break;
        case SV_DAYCARE: name = "Day Care"; icon = Glass::I_POKEBALL; sub = "Who is in the Day Care, and its egg; an egg made ready with editing on"; break;
        case SV_FLAGS: name = "Event Flags"; icon = Glass::I_GRID; sub = "Story, gifts and legendary Pok\xC3\xA9mon, as PKHeX names them; changed with editing on"; break;
        case SV_NUZLOCKE: name = "Nuzlocke Report"; icon = Glass::I_INFO; sub = "Where each Pok\xC3\xA9mon was met: the first in each place, and the rest"; break;
        case SV_GIFT: name = "Mystery Gift"; icon = Glass::I_SPARKLE; sub = "Wonder Cards from the mystery-gift folder beside your saves"; break;
        case SV_QUICK: name = "Play From Quick Save"; icon = Glass::I_PLAY; sub = "Saved " + StateSlots::Friendly(SavesStatePath()); break;
        case SV_UNDO: name = "Undo Delete"; icon = Glass::I_REWIND; sub = "The slot deleted last comes back"; break;
        case SV_INFO: name = "Game Info"; icon = Glass::I_INFO; sub = "File, size, CRC32 and SHA-1, for a question or a bug report"; break;
        case SV_FOLDER: name = "Open Saves Folder"; icon = Glass::I_LAYERS; sub = SvDir(s.save); break;
        default: name = "Delete Save"; icon = Glass::I_BACK; ink = red; sub = cloud ? "Here and in " + SavesProvider() + ". A backup is kept" : "Asks first. A backup is kept"; break;
        }
        Glass::DrawIcon(c, icon, rx + 28 * u, mid, (stk ? 10 : 12) * u, ink);
        int right = rx + rww - (int)(14 * u);
        if (id == SV_SAVE)
        {
            right = chip(right, mid, hl.label, hl.state == 1 ? green : hl.state == 2 ? red : grey) - (int)(6 * u);
            if (cloud) right = chip(right, mid, cl, cs == 1 ? green : cs == 2 ? amber : cs == 4 ? blue : grey) - (int)(6 * u);
        }
        else if (id == SV_RESTORE && !backups.empty()) right = chip(right - (int)(16 * u), mid, std::to_string(backups.size()), grey) - (int)(6 * u);
        if (id != SV_SAVE) GT(c, rx + rww - (int)(24 * u), mid, ">", 15 * u, hint, true);
        if (stk) GTFit(c, rx + (int)(54 * u), mid, name, 16 * u, right - (rx + (int)(54 * u)) - (int)(8 * u), ink, true);
        else
        {
            GTFit(c, rx + (int)(56 * u), mid - 10 * u, name, 17 * u, right - (rx + (int)(56 * u)) - (int)(8 * u), ink, true);
            GTFit(c, rx + (int)(56 * u), mid + 13 * u, sub, 12 * u, right - (rx + (int)(56 * u)) - (int)(8 * u), hint, false);
        }
    }
    if (!stk)
    {
        // (Under the rows: what the page promises, when they all fit.)
        if (first > 0) Glass::DrawIcon(c, Glass::I_CHEVRON_U, L + lw / 2, top + pad * 0.5f, 6 * u, hint);
        if (first + vis < n) Glass::DrawIcon(c, Glass::I_CHEVRON_D, L + lw / 2, top + lh - pad * 0.5f, 6 * u, hint);
        int y = top + pad + vis * (rowH + rg) + (int)(10 * u);
        if (vis < n) y = top + lh; // (the list scrolls: no room for it)
        for (const std::string& line : WrapLines("Fulldex backs up this save every time the game starts and before anything here changes it. Your ROM is never changed.", 12 * u, lw - 2 * pad - (int)(12 * u), false))
        {
            if (y + 16 * u > top + lh - pad) break;
            GT(c, L + pad + (int)(6 * u), y + 8 * u, line, 12 * u, hint, false);
            y += (int)(18 * u);
        }
    }

    // The save states: the ten slots as cards.
    const int dx = stk ? L : L + lw + gap, dy = stk ? top + lh + gap : top, dw = stk ? R - L : R - dx, dh = bottom - dy;
    if (dh < (int)(80 * u)) { s.cw = 0; return; }
#ifdef SSR_POKEMON_HUB
    if (const int pid = SvPanelId()) { s.cw = 0; SvDrawPanel(c, solid, u, pid, dx, dy, dw, dh); return; } // (Hall of Fame, Roaming, Day Care, Event Flags)
#endif
    Menu::FrostBox(c, solid, dx, dy, dw, dh, 18 * u);
    const int ip = (int)(20 * u);
    int y = dy + (int)(18 * u);
    GT(c, dx + ip, y + 12 * u, "Save States", (stk ? 18 : 20) * u, text, true);
    if (cloud) { const std::string t = "They stay on this device"; GT(c, dx + dw - ip - GW(t, 12 * u, false), y + 12 * u, t, 12 * u, hint, false); }
    y += (int)(40 * u);
    const std::string msg = !s.msg.empty() ? s.msg : hubMsg;
    const int footH = stk ? (msg.empty() ? 0 : (int)(40 * u)) : (int)(96 * u);
    if (!s.ds)
    {
        s.cw = 0;
        for (const std::string& line : WrapLines(s.want ? "3DS games have no save states: they save from the game's own menu. Save state slots are for the DS games."
                                                        : "The GBA games keep one save state each, made and loaded from the game's menu. Save state slots are for the DS games.", 13 * u, dw - 2 * ip, false))
        { GT(c, dx + ip, y + 8 * u, line, 13 * u, hint, false); y += (int)(20 * u); }
    }
    else
    {
        const int cols = stk ? 3 : 5, cg = (int)((stk ? 8 : 12) * u);
        const int cw = (dw - 2 * ip - (cols - 1) * cg) / cols, ph = cw * 3 / 4, ch = ph + (int)(44 * u);
        const int rowsAll = (10 + cols - 1) / cols;
        const int vis = std::max(1, std::min(rowsAll, (dy + dh - footH - (int)(14 * u) - y + cg) / (ch + cg)));
        if (F.pact >= 0)
        {
            const int r = F.pact / cols;
            if (r < s.firstRow) s.firstRow = r;
            if (r >= s.firstRow + vis) s.firstRow = r - vis + 1;
        }
        s.firstRow = std::max(0, std::min(s.firstRow, rowsAll - vis));
        s.cols = cols; s.gx = dx + ip; s.gy = y; s.cw = cw; s.ch = ch; s.cg = cg; s.visRows = vis;
        for (int r = 0; r < vis; r++)
            for (int col = 0; col < cols; col++)
            {
                const int k = (s.firstRow + r) * cols + col;
                if (k >= 10) break;
                const int x = s.gx + col * (cw + cg), yy = y + r * (ch + cg);
                const std::string p = SavesSlot(k);
                const bool full = StateSlots::Exists(p);
                if (k == F.pact)
                {
                    if (F.side < 0) Glass::Glow(c, x, yy, cw, ch, 12 * u, u);
                    Glass::Round(c, x, yy, cw, ch, 12 * u, Menu::FrostChosen, Glass::ChosenEdge(), 1.5f * u);
                }
                else Glass::Round(c, x, yy, cw, ch, 12 * u, full ? SettingsArt::Row : 0x0DFFFFFFu, full ? 0x3DFFFFFFu : 0x1FFFFFFFu, 1.0f * u);
                const int px = x + (int)(6 * u), py = yy + (int)(6 * u), pw = cw - (int)(12 * u), phh = ph - (int)(6 * u);
                const long long at = full && StateSlots::PreviewCurrent(p) ? SvTime(p + ".bmp") : 0;
                if (at != s.thumbAt[k]) { s.thumbAt[k] = at; s.thumb[k] = Glass::Picture(); if (at) SavesLoadBmp(p + ".bmp", s.thumb[k]); }
                if (full && !s.thumb[k].px.empty()) Glass::PictureIn(c, s.thumb[k], px, py, pw, phh, 8 * u, 255);
                else
                {
                    Glass::Round(c, px, py, pw, phh, 8 * u, full ? 0x30000000u : 0x08FFFFFFu, full ? 0x26FFFFFFu : 0x1AFFFFFFu, 1.0f * u);
                    if (full) GT(c, px + (pw - GW("No Picture", 11 * u, false)) / 2, py + phh * 0.5f, "No Picture", 11 * u, hint, false);
                }
                GT(c, x + (int)(10 * u), yy + ph + (int)(14 * u), "Slot " + std::to_string(k + 1), 14 * u, full ? text : hint, true);
                GTFit(c, x + (int)(10 * u), yy + ph + (int)(32 * u), full ? StateSlots::Friendly(p) : std::string("Empty"), 11 * u, cw - (int)(20 * u), hint, false);
            }
        if (s.firstRow > 0) Glass::DrawIcon(c, Glass::I_CHEVRON_U, dx + dw - ip - 8 * u, y - 10 * u, 6 * u, hint);
        if (s.firstRow + vis < rowsAll) Glass::DrawIcon(c, Glass::I_CHEVRON_D, dx + dw - ip - 8 * u, y + vis * (ch + cg) - cg + 8 * u, 6 * u, hint);
        y += vis * (ch + cg) - cg + (int)(18 * u);
    }
    // Under the slots: the chosen one, or what was done.
    if (!stk && s.ds)
    {
        Glass::Round(c, dx + ip, y - (int)(8 * u), dw - 2 * ip, 1, 0, 0x2EFFFFFFu);
        if (F.pact >= 0 && F.pact < 10)
        {
            const std::string p = SavesSlot(F.pact);
            const bool full = StateSlots::Exists(p);
            GT(c, dx + ip, y + 14 * u, "Slot " + std::to_string(F.pact + 1) + (full ? "   \xC2\xB7   " + StateSlots::Friendly(p) : std::string("   \xC2\xB7   Empty")), 17 * u, text, true);
            GT(c, dx + ip, y + 40 * u, full ? "A: play from it or delete it" : "Save to it from the game's menu", 13 * u, hint, false);
            y += (int)(58 * u);
        }
        else
        {
            GT(c, dx + ip, y + 12 * u, "Choose a slot to play from it, or delete it. Save to the slots from the game's menu.", 13 * u, hint, false);
            y += (int)(32 * u);
        }
    }
    if (!msg.empty())
    {
        const int my = stk ? dy + dh - (int)(30 * u) : std::min(y + (int)(4 * u), dy + dh - (int)(30 * u));
        GTFit(c, dx + ip, my + 10 * u, msg, 13 * u, dw - 2 * ip, cs == 4 ? blue : text, false);
    }
}
