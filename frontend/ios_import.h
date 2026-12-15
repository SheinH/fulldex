#pragma once
// FullDex for iPhone and iPad (frontend/ios_import.mm): iOS's own pickers where the PC has file pickers.
enum
{
    IOS_PICK_ROMS = 0,     // Add ROMs: any number of files, each back as an SDL_DROPFILE (imported as a ROM opened with FullDex is)
    IOS_PICK_THEME = 1,    // Import A Theme: a .zip
    IOS_PICK_LOOK = 2,     // the launcher's Your Picture: from Photos
    IOS_PICK_GAME_ART = 3, // a game's Change Picture > Import A Picture: from Photos
};
// Shows the picker; false when it can't be shown. What is chosen comes back later, in the event loop.
bool IosPick(int kind);
bool IosPickRoms();
// The SDL event type IOS_PICK_THEME, _LOOK and _GAME_ART's results come as: user.code the kind, user.data1 the
// file's path (SDL_free it).
unsigned int IosPickEvent();
