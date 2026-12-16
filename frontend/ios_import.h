#pragma once
// FullDex for iPhone and iPad (frontend/ios_import.mm): iOS's own pickers where the PC has file pickers.
enum
{
    IOS_PICK_ROMS = 0,     // Add ROMs: any number of files, each back as an SDL_DROPFILE (imported as a ROM opened with FullDex is)
    IOS_PICK_THEME = 1,    // Import A Theme: a .zip
    IOS_PICK_LOOK = 2,     // the launcher's Your Picture: from Photos
    IOS_PICK_GAME_ART = 3, // a game's Change Picture > Import A Picture: from Photos
    IOS_PICK_STATES_FOLDER = 4, IOS_PICK_CHEATS_FOLDER = 5, IOS_PICK_SETTINGS_FOLDER = 6, IOS_PICK_SAVES_FOLDER = 7, // Settings > Game List: a folder of one's own
    IOS_PICK_SAVE_FILE = 8, // Manage Saves > Import Save > Choose A File...
};
// Shows the picker; false when it can't be shown. What is chosen comes back later, in the event loop.
bool IosPick(int kind);
bool IosPickRoms();
// The SDL event type IOS_PICK_THEME, _LOOK and _GAME_ART's results come as: user.code the kind, user.data1 the
// file's path (SDL_free it).
unsigned int IosPickEvent();
#include <string>
#include <utility>
#include <vector>
// A folder of the player's own (Settings > Game List: saves, save states, cheats, settings), chosen in the Files picker: kept with
// a bookmark in FullDex's folder, as an app may use a folder outside its own only while iOS says so. Back as an
// IosPickEvent() event (user.code the kind, user.data1 the folder). At start: each kept folder made usable again, as
// kind ("states", "cheats", "settings") and where it is now. Forget: back to FullDex's own.
void IosRestoreFolders(std::vector<std::pair<std::string, std::string>>& out);
void IosForgetFolder(const char* kind);
