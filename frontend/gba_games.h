#pragma once
#include "game_folders.h"
#include <sys/stat.h>
// The GBA games in the all-games list (launcher.h), from Pokemon GBA Widescreen built in
// (embed.h, SSR_GBA): each as a Launcher::Game of the GBA section, with its box art.
#ifdef SSR_GBA
#include <cstring>
#include <dirent.h>
#include <map>
#include <string>
#include <sys/stat.h>
#include <vector>

#include "embed.h"
#include "launcher.h"

namespace GbaGames
{

// The game code the list goes by (Launcher::Order, a desktop shortcut's --game): the cartridge's
// own, except Ultra Violet's (a FireRed hack: BPRE too). Ruby's and Sapphire's codes start AXV
// and AXP, which IsHack() reads; without them the list called both games ROM hacks (#238).
inline std::string CodeOf(const std::string& key)
{
    if (key == "emerald") return "BPEE";
    if (key == "ultraviolet") return "UV22";
    if (key == "firered") return "BPRE";
    if (key == "leafgreen") return "BPGE";
    if (key == "ruby") return "AXVE";
    if (key == "rubyde") return "AXVD";
    if (key == "rubyfr") return "AXVF";
    if (key == "rubyes") return "AXVS";
    if (key == "rubyit") return "AXVI";
    if (key == "rubyjp") return "AXVJ";
    if (key == "sapphire") return "AXPE";
    if (key == "sapphirede") return "AXPD";
    if (key == "sapphirefr") return "AXPF";
    if (key == "sapphirees") return "AXPS";
    if (key == "sapphireit") return "AXPI";
    if (key == "sapphirejp") return "AXPJ";
    // (Emerald's, FireRed's and LeafGreen's other languages, #161, by their own codes too: without
    // them the list called Spanish Emerald and FireRed, and the rest, ROM hacks (#327).)
    if (key == "emeraldfr") return "BPEF";
    if (key == "emeraldde") return "BPED";
    if (key == "emeraldes") return "BPES";
    if (key == "emeraldit") return "BPEI";
    if (key == "emeraldjp") return "BPEJ";
    if (key == "fireredfr") return "BPRF";
    if (key == "fireredde") return "BPRD";
    if (key == "fireredes") return "BPRS";
    if (key == "fireredit") return "BPRI";
    if (key == "leafgreenfr") return "BPGF";
    if (key == "leafgreende") return "BPGD";
    if (key == "leafgreenes") return "BPGS";
    if (key == "leafgreenit") return "BPGI";
    // (Game Boy: Red, Blue, Yellow, Green, Gold, Silver, Crystal in their languages)
    for (const char* gb : { "red", "blue", "yellow", "green", "gold", "silver", "crystal" })
        if (key.rfind(gb, 0) == 0 && key.size() <= strlen(gb) + 2) return "GB-" + key;
    return "GBA-" + key;
}

// Adds the GBA games in roms (saves in saves) to games; their pictures read once (artCache, by
// the ROM's path).
inline void Add(const std::string& roms, const std::string& saves, std::vector<Launcher::Game>& games,
                std::map<std::string, std::vector<uint32_t>>& artCache)
{
    for (const GbaWide::ListGame& l : GbaWide::Find(roms, saves))
    {
        Launcher::Game g;
        g.platform = Launcher::GBA;
        g.rom = l.file;
        g.folder = saves;
        g.code = CodeOf(l.key);
        // (A Game Boy hack, Crystal Legacy: shown as Game Boy, not GBA; GBH- is still a hack, Launcher::IsHack.)
        {
            std::string low = l.file;
            for (char& ch : low) ch = (char)tolower((unsigned char)ch);
            const bool gbFile = low.size() > 3 && (low.compare(low.size() - 3, 3, ".gb") == 0 ||
                                                   (low.size() > 4 && low.compare(low.size() - 4, 4, ".gbc") == 0));
            if (gbFile && g.code.rfind("GBA-", 0) == 0) g.code = "GBH-" + l.key;
        }
        g.name = l.name;
        g.saveName = l.key + ".sav";
        g.known = true; // (any GBA game plays: with widescreen when it is one of these)
        g.hasSave = l.hasSave;
        // (ONE FOLDER PER GAME: saves/<game>/save.sav, its save from before moved there; game_folders.h.)
        if (!getenv("SSR_NO_GAME_FOLDERS"))
        {
            const std::string folder = GameFolders::GbaFolderFor(saves, l.key, l.name, l.file); // (or the one chosen: SAVE FOLDER)
            struct stat st;
            if (stat((saves + "/" + g.saveName).c_str(), &st) == 0) GameFolders::Use(saves, g.saveName, folder);
            g.saveName = folder + "/" + GameFolders::kSave;
            g.hasSave = stat((saves + "/" + g.saveName).c_str(), &st) == 0;
        }
        auto it = artCache.find(g.rom);
        if (it == artCache.end())
        {
            const unsigned char* jpeg = nullptr;
            size_t size = 0;
            if (!l.art.empty() && GbaWide::Art(l.art, jpeg, size)) Launcher::LoadArt(jpeg, size, g.art);
            it = artCache.emplace(g.rom, g.art).first;
        }
        g.art = it->second;
        games.push_back(std::move(g));
    }
}

// The GBA games in a roms folder (saves in saves), and in a GBA folder inside it (any case), as
// Pokemon GBA Widescreen keeps its own on a phone: those with their saves in its saves folder, so
// that they carry on. One that is in both is marked with where it is.
inline void AddWithGbaFolder(const std::string& roms, const std::string& saves, std::vector<Launcher::Game>& games,
                             std::map<std::string, std::vector<uint32_t>>& artCache)
{
    const size_t before = games.size();
    Add(roms, saves, games, artCache);
    const size_t mine = games.size();
    std::vector<std::string> subs, gbSubs;
    if (DIR* d = opendir(roms.c_str()))
    {
        while (dirent* e = readdir(d))
        {
            std::string n = e->d_name;
            for (char& ch : n) ch = (char)tolower((unsigned char)ch);
            struct stat st;
            if (stat((roms + "/" + e->d_name).c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) continue;
            if (n == "gba") subs.push_back(roms + "/" + e->d_name);
            else if (n == "gb" || n == "gbc") gbSubs.push_back(roms + "/" + e->d_name);
        }
        closedir(d);
    }
    for (const std::string& sub : subs)
    {
        const size_t from = games.size();
        Add(sub, sub + "/saves", games, artCache);
        for (size_t i = from; i < games.size(); i++)
            for (size_t j = before; j < mine; j++)
                if (games[j].code == games[i].code) games[i].where = "IN GBA FOLDER";
    }
    for (const std::string& sub : gbSubs)
        Add(sub, saves, games, artCache);
}

}
#endif
