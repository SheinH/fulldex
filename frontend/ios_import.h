#pragma once
// FullDex for iPhone and iPad (frontend/ios_import.mm): Add ROMs opens iOS's own file picker; each file chosen comes
// back to the list as an SDL_DROPFILE event (imported as a ROM opened with FullDex is). false when it can't be shown.
bool IosPickRoms();
