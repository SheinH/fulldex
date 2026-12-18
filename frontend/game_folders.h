#pragma once
// ONE FOLDER PER GAME (FullDex 2.0, James 9 Dec 2026): each game's files together in saves/<game>/, under
// names that don't change: save.sav, save.sav.settings.cfg, states/, cheats/. A hack's folder is its name
// without its version number, so a new version of the hack (a new ROM file) finds the save of the old one.
//
// The folder's name also gives the game's KEY: the name its save had before (black2.sav, heartgold-fr.sav,
// rubyit.sav for the official games), used where a name must be unique across the games: cloud saves and
// anything else that keeps the saves of many games in one place. So a save synced before 2.0 is the same
// save after it.
//
// Used by the launcher (where each game's save is) and by the games (where its states and cheats are).
// Standalone: no other FullDex header.

#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>
#include <algorithm>

namespace GameFolders
{
namespace fs = std::filesystem;

constexpr const char* kSave = "save.sav";

// The official games: the name their save had (without .sav, and without the language), and their folder's.
struct Official { const char* key; const char* name; bool gba; };
inline const std::vector<Official>& Officials()
{
    static const std::vector<Official> o = {
        { "black", "Black", false }, { "white", "White", false }, { "black2", "Black 2", false }, { "white2", "White 2", false },
        { "heartgold", "HeartGold", false }, { "soulsilver", "SoulSilver", false }, { "platinum", "Platinum", false },
        { "diamond", "Diamond", false }, { "pearl", "Pearl", false },
        { "ruby", "Ruby", true }, { "sapphire", "Sapphire", true }, { "emerald", "Emerald", true },
        { "firered", "FireRed", true }, { "leafgreen", "LeafGreen", true },
    };
    return o;
}
inline const std::vector<std::string>& Languages() { static const std::vector<std::string> l = { "en", "es", "fr", "de", "it", "jp", "ja", "ko", "us", "eu" }; return l; }

inline std::string Lower(std::string s) { for (char& c : s) c = (char)tolower((unsigned char)c); return s; }
inline std::string Upper(std::string s) { for (char& c : s) c = (char)toupper((unsigned char)c); return s; }
inline std::string Trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (isspace((unsigned char)s[a]) || s[a] == '-' || s[a] == '_' || s[a] == '.')) a++;
    while (b > a && (isspace((unsigned char)s[b - 1]) || s[b - 1] == '-' || s[b - 1] == '_' || s[b - 1] == '.')) b--;
    return s.substr(a, b - a);
}
// hack-<this>.sav: letters and digits, the rest one '-'.
inline std::string Slug(const std::string& s)
{
    std::string k;
    for (char c : Lower(s)) k += isalnum((unsigned char)c) ? c : '-';
    while (k.find("--") != std::string::npos) k.erase(k.find("--"), 1);
    return Trim(k);
}
// A name a folder can have on every system: no / \ : * ? " < > |, no trailing dot or space, not too long.
inline std::string Clean(const std::string& s0)
{
    std::string s;
    for (char c : s0)
    {
        if ((unsigned char)c < 32 || std::string("/\\:*?\"<>|").find(c) != std::string::npos) c = ' ';
        if (!(c == ' ' && (s.empty() || s.back() == ' '))) s += c;
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '.')) s.pop_back();
    while (!s.empty() && s.front() == ' ') s.erase(0, 1);
    if (s.size() > 64) s = Trim(s.substr(0, 64));
    return s;
}

// A hack's name without its version: "Blaze Black 3.1 (full)" -> "Blaze Black", "Following White 2 0.9.99"
// -> "Following White 2", "Emerald Rogue 2.2.1-EX" -> "Emerald Rogue EX", "Unbound v2.1.1.1" -> "Unbound".
// A plain number stays ("Black 2"): only numbers with a dot, or with a v before them, are versions.
inline bool IsVersion(const std::string& w0)
{
    std::string w = Lower(w0);
    if (w.empty()) return false;
    if (w[0] == 'v' && w.size() > 1 && isdigit((unsigned char)w[1])) return true; // v2, v1.3
    if (w.rfind("ver", 0) == 0 && w.size() > 3 && isdigit((unsigned char)w[3])) return true; // ver1.2
    if (!isdigit((unsigned char)w[0])) return false;
    bool dot = false;
    for (size_t i = 0; i < w.size(); i++)
    {
        const char c = w[i];
        if (c == '.') dot = true;
        else if (!isdigit((unsigned char)c) && !(isalpha((unsigned char)c) && i + 1 == w.size())) return false; // 1.2a
    }
    return dot;
}
inline bool IsNoise(const std::string& w0)
{
    const std::string w = Lower(w0);
    for (const char* n : { "full", "beta", "alpha", "patched", "final", "fixed", "update", "updated", "release", "ver", "version", "rev",
                           "nds", "gba", "usa", "europe", "eur", "en", "eng", "english", "nosgba", "trimmed", "clean", "!", "b", "a" })
        if (w == n) return true;
    return false;
}
inline std::string StripVersion(const std::string& name)
{
    // (Bracketed parts that are only versions or noise go: "(full)", "[v1.2]", "(Beta 3)"; others stay: "(Japanese)".)
    std::string s;
    for (size_t i = 0; i < name.size(); i++)
    {
        const char open = name[i];
        if (open == '(' || open == '[')
        {
            const size_t end = name.find(open == '(' ? ')' : ']', i);
            if (end != std::string::npos)
            {
                const std::string inner = name.substr(i + 1, end - i - 1);
                std::string word, kept;
                bool allGone = true;
                for (size_t k = 0; k <= inner.size(); k++)
                {
                    const char c = k < inner.size() ? inner[k] : ' ';
                    if (c == ' ' || c == ',' || c == '_') { if (!word.empty() && !IsVersion(word) && !IsNoise(word) && !(isdigit((unsigned char)word[0]))) allGone = false; word.clear(); }
                    else word += c;
                }
                if (allGone) { i = end; s += ' '; continue; }
            }
        }
        s += name[i] == '_' ? ' ' : name[i];
    }
    // (Then word by word: "2.2.1-EX" keeps its EX.)
    std::string out, word;
    auto flush = [&]() {
        if (word.empty()) return;
        std::string w = word;
        word.clear();
        const size_t dash = w.find('-');
        if (dash != std::string::npos && IsVersion(w.substr(0, dash))) w = w.substr(dash + 1);
        else if (IsVersion(w) || (IsNoise(w) && !out.empty() && Lower(w) != "a" && Lower(w) != "b")) return;
        if (w.empty()) return;
        out += (out.empty() ? "" : " ") + w;
    };
    for (char c : s)
    {
        if (c == ' ') flush();
        else word += c;
    }
    flush();
    return Clean(out);
}

// The folder of an official game, from the name its save had: "black2-es.sav" -> "Black 2 (ES)",
// "rubyit.sav" -> "Ruby (IT)". Empty: not an official game's.
inline std::string FolderOfKey(const std::string& key0)
{
    std::string key = Lower(key0);
    if (key.size() > 4 && key.compare(key.size() - 4, 4, ".sav") == 0) key.resize(key.size() - 4);
    for (const Official& o : Officials())
    {
        const std::string k = o.key;
        if (key == k) return o.name;
        if (key.rfind(k, 0) != 0) continue;
        std::string lang = key.substr(k.size());
        if (!o.gba) { if (lang.size() != 3 || lang[0] != '-') continue; lang = lang.substr(1); }
        else if (lang.size() != 2) continue;
        for (const std::string& l : Languages())
            if (lang == l) return std::string(o.name) + " (" + Upper(lang) + ")";
    }
    return "";
}
// The key of a game folder: an official game's save name as it was, or hack-<slug>.sav.
inline std::string KeyOfFolder(const std::string& folder)
{
    for (const Official& o : Officials())
    {
        const std::string n = o.name;
        if (folder == n) return std::string(o.key) + ".sav";
        if (folder.size() == n.size() + 5 && folder.rfind(n + " (", 0) == 0 && folder.back() == ')')
        {
            const std::string lang = Lower(folder.substr(n.size() + 2, 2));
            return std::string(o.key) + (o.gba ? "" : "-") + lang + ".sav";
        }
    }
    return "hack-" + (Slug(folder).empty() ? std::string("game") : Slug(folder)) + ".sav";
}
inline std::string BaseName(const std::string& p) { const size_t s = p.find_last_of("/\\"); return s == std::string::npos ? p : p.substr(s + 1); }
inline std::string DirName(const std::string& p) { const size_t s = p.find_last_of("/\\"); return s == std::string::npos ? std::string(".") : p.substr(0, s); }
// Whether a save is a game folder's (…/<game>/save.sav).
inline bool InFolder(const std::string& save) { return BaseName(save) == kSave; }
// A save's key: its own name, or its folder's for a game folder's save.sav.
// The cloud name a folder keeps from its old save (a hack's old name had its version in it), in cloud-name.txt.
inline std::string CloudNameFile(const std::string& folderPath) { return folderPath + "/cloud-name.txt"; }
inline std::string KeptName(const std::string& folderPath)
{
    FILE* f = fopen(CloudNameFile(folderPath).c_str(), "r");
    if (!f) return "";
    char buf[512] = {};
    const bool ok = fgets(buf, sizeof buf, f) != nullptr;
    fclose(f);
    std::string n = ok ? buf : "";
    while (!n.empty() && (n.back() == '\n' || n.back() == '\r' || n.back() == ' ')) n.pop_back();
    if (n.size() < 5 || n.find_first_of("/\\") != std::string::npos || n.compare(n.size() - 4, 4, ".sav") != 0) return "";
    return n;
}
inline std::string FileKey(const std::string& save)
{
    if (!InFolder(save)) return BaseName(save);
    const std::string kept = KeptName(DirName(save));
    return kept.empty() ? KeyOfFolder(BaseName(DirName(save))) : kept;
}
inline std::string StatesOf(const std::string& save) { return DirName(save) + "/states"; }
inline std::string CheatsOf(const std::string& save) { return DirName(save) + "/cheats"; }

// --- Moving a game's files from the old places into its folder (the launcher, once for each game). ---

inline bool IsFile(const std::string& p) { std::error_code e; return fs::is_regular_file(fs::u8path(p), e); }
inline bool SameBytes(const fs::path& a, const fs::path& b)
{
    std::error_code e;
    if (fs::file_size(a, e) != fs::file_size(b, e) || e) return false;
    FILE* x = fopen(a.u8string().c_str(), "rb");
    FILE* y = fopen(b.u8string().c_str(), "rb");
    bool same = x && y;
    char p[65536], q[65536];
    while (same)
    {
        const size_t n = fread(p, 1, sizeof p, x), m = fread(q, 1, sizeof q, y);
        if (n != m || memcmp(p, q, n)) same = false;
        if (n < sizeof p) break;
    }
    if (x) fclose(x);
    if (y) fclose(y);
    return same;
}
// One file moved: copied, checked, then the old one removed (a rename where it can be). Never over a file.
inline bool MoveFile(const fs::path& from, const fs::path& to, std::string& log)
{
    std::error_code e;
    if (fs::exists(to, e)) { log += "kept (already there): " + to.u8string() + "\n"; return false; }
    fs::create_directories(to.parent_path(), e);
    fs::rename(from, to, e);
    if (!e) { log += from.u8string() + "\t" + to.u8string() + "\n"; return true; }
    e.clear();
    fs::copy_file(from, to, e);
    if (e || !SameBytes(from, to)) { fs::remove(to, e); log += "NOT MOVED: " + from.u8string() + "\n"; return false; }
    fs::remove(from, e);
    log += from.u8string() + "\t" + to.u8string() + "\n";
    return true;
}
// A game's files from before: <saves>/<old> and <old>.* (settings, the backup made before playing), its
// states (<states>/<old>.state* or beside the save) and its cheats (<cheats>/<code>*.txt, copied: other
// games may share the code). Renamed to save.sav..., so the game finds them. Returns what was done.
inline std::string Adopt(const std::string& savesDir, const std::string& oldName, const std::string& folder,
                         const std::string& statesDir, const std::string& cheatsDir, const std::string& code)
{
    std::string log;
    const fs::path dir = fs::u8path(savesDir), to = dir / fs::u8path(folder);
    std::error_code e;
    if (oldName.empty() || oldName == std::string(folder) + "/" + kSave) return log;
    auto renamed = [&](const std::string& name) { return std::string(kSave) + name.substr(oldName.size()); };
    // (The save and the files named after it beside it.)
    for (const fs::directory_entry& f : fs::directory_iterator(dir, e))
    {
        const std::string n = f.path().filename().u8string();
        if (!f.is_regular_file(e) || n.compare(0, oldName.size(), oldName) != 0 || (n.size() > oldName.size() && n[oldName.size()] != '.')) continue;
        const bool state = n.find(".state", oldName.size()) != std::string::npos;
        MoveFile(f.path(), state ? to / "states" / fs::u8path(renamed(n)) : to / fs::u8path(renamed(n)), log);
    }
    // (Its states in the states folder.)
    if (!statesDir.empty())
        for (const fs::directory_entry& f : fs::directory_iterator(fs::u8path(statesDir), e))
        {
            const std::string n = f.path().filename().u8string();
            if (!f.is_regular_file(e) || n.compare(0, oldName.size() + 1, oldName + ".") != 0) continue;
            MoveFile(f.path(), to / "states" / fs::u8path(renamed(n)), log);
        }
    // (Its cheats: copied, as another game may use the same code.)
    if (!cheatsDir.empty() && code.size() >= 4)
        for (const fs::directory_entry& f : fs::directory_iterator(fs::u8path(cheatsDir), e))
        {
            const std::string n = f.path().filename().u8string();
            if (!f.is_regular_file(e) || n.compare(0, 4, code.substr(0, 4)) != 0) continue;
            const fs::path t = to / "cheats" / f.path().filename();
            if (fs::exists(t, e)) continue;
            fs::create_directories(t.parent_path(), e);
            fs::copy_file(f.path(), t, e);
            log += (e ? "NOT COPIED: " : "copied ") + f.path().u8string() + "\n";
        }
    // (The old name kept for the cloud, so a save already in the cloud is still found.)
    if (IsFile((to / kSave).u8string()) && oldName.size() > 4 && oldName.compare(oldName.size() - 4, 4, ".sav") == 0 &&
        oldName != KeyOfFolder(folder) && !IsFile(CloudNameFile(to.u8string())))
        if (FILE* f = fopen(CloudNameFile(to.u8string()).c_str(), "w")) { fputs((oldName + "\n").c_str(), f); fclose(f); log += "cloud name kept: " + oldName + "\n"; }
    return log;
}
// SAVE FOLDER (the ROMs page): a ROM pointed at another game's folder, when the name guessed is wrong. Kept in
// <saves>/fulldex-game-folders.txt, a line a ROM: its file name, a tab, the folder. Read by the launcher (DS and
// GBA) and the GBA player.
inline std::string ChosenFile(const std::string& savesDir) { return savesDir + "/fulldex-game-folders.txt"; }
inline std::string Chosen(const std::string& savesDir, const std::string& romFile)
{
    FILE* f = fopen(ChosenFile(savesDir).c_str(), "r");
    if (!f) return "";
    char buf[1024];
    std::string out;
    while (fgets(buf, sizeof buf, f))
    {
        std::string l = buf;
        while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
        const size_t tab = l.find('\t');
        if (tab != std::string::npos && l.substr(0, tab) == romFile) out = Clean(l.substr(tab + 1));
    }
    fclose(f);
    return out;
}
inline bool Choose(const std::string& savesDir, const std::string& romFile, const std::string& folder)
{
    std::vector<std::string> lines;
    if (FILE* f = fopen(ChosenFile(savesDir).c_str(), "r"))
    {
        char buf[1024];
        while (fgets(buf, sizeof buf, f))
        {
            std::string l = buf;
            while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
            if (!l.empty() && l.compare(0, romFile.size() + 1, romFile + "\t") != 0) lines.push_back(l);
        }
        fclose(f);
    }
    if (!folder.empty()) lines.push_back(romFile + "\t" + folder);
    FILE* f = fopen(ChosenFile(savesDir).c_str(), "w");
    if (!f) return false;
    for (const std::string& l : lines) fprintf(f, "%s\n", l.c_str());
    fclose(f);
    return true;
}
// The game folders there are (each with its save.sav), by name.
inline std::vector<std::string> Existing(const std::string& savesDir)
{
    std::vector<std::string> out;
    std::error_code e;
    for (const fs::directory_entry& d : fs::directory_iterator(fs::u8path(savesDir), e))
        if (d.is_directory(e) && fs::is_regular_file(d.path() / kSave, e)) out.push_back(d.path().filename().u8string());
    std::sort(out.begin(), out.end());
    return out;
}

// A GBA game's folder: an official one's by its key (emerald, rubyit), another's from its name without the version.
inline std::string GbaFolder(const std::string& key, const std::string& name)
{
    std::string f = FolderOfKey(key + ".sav");
    if (!f.empty()) return f;
    f = Clean(StripVersion(name.empty() ? key : name));
    for (const char* p : { "Pokemon ", "POKEMON ", "pokemon " })
        if (f.rfind(p, 0) == 0 && f.size() > strlen(p)) f = f.substr(strlen(p));
    // (The list's names are in capitals: ULTRA VIOLET -> Ultra Violet; a word of one or two letters stays, EX.)
    bool lower = false;
    for (char c : f) lower |= islower((unsigned char)c) != 0;
    if (!lower)
    {
        size_t start = 0;
        for (size_t i = 0; i <= f.size(); i++)
            if (i == f.size() || f[i] == ' ')
            {
                if (i - start > 2)
                    for (size_t k = start + 1; k < i; k++) f[k] = (char)tolower((unsigned char)f[k]);
                start = i + 1;
            }
    }
    if (f.empty()) f = Clean(key);
    if (f.empty()) f = "Game";
    if (!FolderOfKey(KeyOfFolder(f)).empty()) f += " (Hack)";
    return f;
}
// A game's save in its folder, its files from before (<oldName> and <oldName>.* beside it) moved there first.
inline std::string Use(const std::string& savesDir, const std::string& oldName, const std::string& folder)
{
    const std::string log = Adopt(savesDir, oldName, folder, "", "", "");
    if (!log.empty())
        if (FILE* f = fopen((savesDir + "/game-folders.txt").c_str(), "a")) { fputs(log.c_str(), f); fclose(f); }
    std::error_code e;
    fs::create_directories(fs::u8path(savesDir + "/" + folder), e);
    return savesDir + "/" + folder + "/" + kSave;
}
// A GBA game's folder as chosen on the ROMs page, else its own (GbaFolder).
inline std::string GbaFolderFor(const std::string& savesDir, const std::string& key, const std::string& name, const std::string& romFile)
{
    const std::string c = Chosen(savesDir, BaseName(romFile));
    return c.empty() ? GbaFolder(key, name) : c;
}
} // namespace GameFolders
