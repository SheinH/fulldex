// FullDex 3DS Emulator: FullDex's glass pause menu, the DS games' own Menu (ui.h), through the plain-words
// interface the GBA player uses (gba_glass.h), so the 3DS emulator's menu is drawn by FullDex's code, in
// FullDex's words and languages. Built from FullDex's frontend folder (emu3ds/build.sh).
#include <SDL.h>
#include "ui.h"
#include "gba_glass_impl.h"

namespace Emu3dsLang
{
void Set(const std::string& code) { UiLang::Set(code); }
}
