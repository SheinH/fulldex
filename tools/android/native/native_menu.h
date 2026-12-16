#pragma once
#define FD_NATIVE_PLAYBACK 1

// Included in libsim's sim_gui.cpp. FullDex draws the same tiles and settings
// as the emulator. ImGui only presents the finished canvas over the game.
#include "native_playback.h"
#include "../../../frontend/ds_playback_menu.h"
#include <simulator/sim_opengl.h>

extern "C" void FD_ReleaseInputs(bool focusLost);
extern "C" void FD_FastTouch(bool down);

namespace NativeMenu
{
enum Action {
    Home, Resume, Fast, Settings, Quit, ConfirmQuit, Back,
    Display, Playback, Sound, Layout, Swap, Overlay, Resolution,
    Button, Speed, Smart, Volume, FastSound
};

static Menu menu;
static Canvas canvas;
static Action page = Home;
static std::vector<Action> actions;
static std::string title;
static bool dirty;
static bool layoutDirty;
static GLuint texture;
static int texW, texH;

static void Build(Action next, Action focus)
{
    using DsPlaybackMenu::Choice;
    using DsPlaybackMenu::Toggle;
    auto& cfg = NativePlayback::Current();
    page = next;
    dirty = true;
    layoutDirty = true;
    menu.items.clear();
    actions.clear();
    menu.style = page == Home ? 0 : page == Quit ? 2 : 1;
    menu.columns = page == Home ? 4 : 0;
    menu.touchRows = 1.5f;
    menu.pickWanted = -1;
    menu.headerNote = cfg.saveFailed ? "Settings could not be saved" : "";
    auto add = [](Action id, MenuItem it) {
        actions.push_back(id);
        menu.items.push_back(std::move(it));
    };
    auto link = [&](Action id, const char* label, int icon, const char* desc, std::string value = "") {
        MenuItem it{label, value};
        it.icon = icon;
        it.kind = Menu::K_LINK;
        it.desc = desc;
        add(id, std::move(it));
    };
    if (menu.style == 1) {
        add(Back, {"BACK"});
        menu.items.back().kind = Menu::K_BACK;
    }
    switch (page) {
    case Home:
        title.clear();
        link(Resume, "RESUME", Glass::I_PLAY, "");
        link(Fast, "FAST FORWARD", Glass::I_FAST, "", cfg.fastLock ? "ON" : "OFF");
        link(Settings, "SETTINGS", Glass::I_GEAR, "");
        link(Quit, "QUIT GAME", Glass::I_POWER, "");
        break;
    case Settings:
        title = "SETTINGS";
        menu.pageIcon = Glass::I_GEAR;
        link(Display, "DISPLAY", Glass::I_MONITOR, "Screen layout and 3D resolution.");
        link(Playback, "PLAYBACK", Glass::I_FAST, "Fast forward speed and button behavior.",
             cfg.nativeFastMax ? "MAX" : std::to_string(cfg.fastSpeed) + "X");
        link(Sound, "SOUND", Glass::I_SPEAKER, "Volume and fast forward sound.", std::to_string(cfg.volume) + "%");
        break;
    case Playback:
        title = "PLAYBACK";
        menu.pageIcon = Glass::I_FAST;
        add(Fast, DsPlaybackMenu::Lock(cfg.fastLock));
        add(Button, DsPlaybackMenu::Button(cfg.fastButtonToggle));
        add(Speed, DsPlaybackMenu::Speed(cfg, true));
        add(Smart, DsPlaybackMenu::Smart(cfg.smartFast));
        break;
    case Sound: {
        title = "SOUND";
        menu.pageIcon = Glass::I_SPEAKER;
        add(Volume, DsPlaybackMenu::Volume(cfg.volume));
        add(FastSound, DsPlaybackMenu::Sound(!cfg.ffMute));
        break;
    }
    case Display:
        title = "DISPLAY";
        menu.pageIcon = Glass::I_MONITOR;
        add(Layout, Choice("SCREEN LAYOUT", Glass::I_LAYOUT, {"VERTICAL", "HORIZONTAL", "LARGE", "SINGLE (WIDE)"},
                           std::clamp(int(s_SIM_config.screenLayout), 0, 3), "Choose how to show the two DS screens."));
        if (s_SIM_config.screenLayout != SIM_CONFIG_SCREEN_LAYOUT_SINGLE)
            add(Swap, Toggle("SWAP SCREENS", Glass::I_SCREENS, s_SIM_config.swapScreens, "Exchange the two DS screens."));
        if (s_SIM_config.screenLayout == SIM_CONFIG_SCREEN_LAYOUT_SINGLE)
            add(Overlay, Toggle("OTHER SCREEN LARGE", Glass::I_EXPAND, FD_BottomOverlayOn(), "Show the other screen over the game."));
        add(Resolution, Choice("3D RESOLUTION", Glass::I_GRID, {"1X", "2X", "3X"},
                               std::clamp(int(s_SIM_config.internalResolutionScale), 1, 3) - 1, "Higher resolutions need a faster device."));
        break;
    case Quit:
        title = "QUIT GAME";
        menu.dialogIcon = Glass::I_POWER;
        add(ConfirmQuit, {"QUIT GAME"});
        add(Back, {"CANCEL"});
        break;
    default: return;
    }
    auto it = std::find(actions.begin(), actions.end(), focus);
    menu.selected = it == actions.end() ? menu.FirstRow() : int(it - actions.begin());
}

static void Open(bool open)
{
    if (open == menu.open) return;
    menu.open = open;
    NativePlayback::Current().Pause(open);
    SIM::GUI::SetGameLogicPaused(open);
    if (open) {
        FD_ReleaseInputs(false);
        if (const char* lang = getenv("FULLDEX_LANG")) UiLang::Set(lang);
        Build(Home, Resume);
    } else {
        if (texture) glDeleteTextures(1, &texture);
        texture = 0;
        texW = texH = 0;
        dirty = false;
        layoutDirty = false;
        canvas = Canvas{};
        menu = Menu{};
    }
}

static void Input(MenuInput input, int x = -1, int y = -1)
{
    if (!menu.open) return;
    if (x >= 0 && layoutDirty) return;
    int sliderTap = -1, dir = 0;
    if (x >= 0) menu.Tap(x, y, input, sliderTap);
    dirty = true;
    const int hit = menu.pickWanted >= 0 ? menu.selected : menu.Update(input, dir);
    if (hit < 0 && !input.back) return;
    const Action action = input.back ? Back : actions[hit];
    auto& cfg = NativePlayback::Current();
    auto choice = [&] {
        const auto& it = menu.items[hit];
        const int n = int(it.choices.size());
        return menu.pickWanted >= 0 ? menu.pickWanted : (it.choice + (dir < 0 ? n - 1 : 1)) % n;
    };
    switch (action) {
    case Resume: Open(false); return;
    case Back:
        if (page == Home) Open(false);
        else if (page == Quit || page == Settings) Build(Home, page);
        else Build(Settings, page);
        return;
    case Quit: Build(Quit, Back); return;
    case ConfirmQuit: cfg.Flush(); exit(0);
    case Settings: case Playback: case Sound: case Display: Build(action, action == Playback ? Speed : Resume); return;
    case Fast: cfg.fastLock = !cfg.fastLock; break;
    case Button: cfg.fastButtonToggle = !cfg.fastButtonToggle; cfg.button.Block(); break;
    case Smart: cfg.smartFast = !cfg.smartFast; break;
    case Speed:
        cfg.SetSpeed(choice());
        break;
    case Volume: cfg.StepVolume(dir, sliderTap); break;
    case FastSound: cfg.ffMute = !cfg.ffMute; break;
    case Layout: s_SIM_config.screenLayout = SIM_config_screen_layout_type(choice()); break;
    case Swap: s_SIM_config.swapScreens = !s_SIM_config.swapScreens; break;
    case Overlay: FD_ToggleBottomOverlay(); break;
    case Resolution:
        s_SIM_config.internalResolutionScale = choice() + 1;
        SIM_SetInternalResolutionAfterRender(s_SIM_config.internalResolutionScale);
        break;
    default: return;
    }
    if (page == Display) SIM_Config_SaveConfigFile(&s_SIM_config);
    else cfg.Persist();
    Build(page, action);
}

static bool Event(const SDL_Event& e)
{
    auto& cfg = NativePlayback::Current();
    if (e.type == SDL_WINDOWEVENT && (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST || e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED)) {
        cfg.focused = e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED;
        cfg.Input(cfg.held);
        if (!cfg.focused) { cfg.Flush(); FD_ReleaseInputs(true); }
        return false;
    }
    const int key = e.type == SDL_KEYDOWN ? e.key.keysym.sym : -1;
    const int pad = e.type == SDL_CONTROLLERBUTTONDOWN && e.cbutton.button <= SDL_CONTROLLER_BUTTON_DPAD_RIGHT
        ? cfg.PadAction(e.cbutton.button) : -1;
    if (key == SDLK_ESCAPE || key == SDLK_AC_BACK) {
        if (key >= 0 && e.key.repeat) return true;
        if (!menu.open) Open(true);
        else { MenuInput in; in.back = true; Input(in); }
        return true;
    }
    if (!menu.open) return false;
    if (e.type == SDL_FINGERDOWN) {
        Input({}, int(e.tfinger.x * canvas.w), int(e.tfinger.y * canvas.h));
        return true;
    }
    if (pad == Controls::MENU) { Open(false); return true; }
    if (pad == Controls::FAST || (key >= 0 && (e.key.keysym.scancode == cfg.controls.Key(Controls::FAST) ||
                                       key == s_SIM_config.padSettings.frameCapKey))) return false;
    if (e.type == SDL_CONTROLLERAXISMOTION && e.caxis.axis >= SDL_CONTROLLER_AXIS_TRIGGERLEFT) return false;
    if (pad >= 0 || key >= 0) {
        MenuInput in;
        in.up = key == SDLK_UP || pad == Controls::UP;
        in.down = key == SDLK_DOWN || pad == Controls::DOWN;
        in.left = key == SDLK_LEFT || pad == Controls::LEFT;
        in.right = key == SDLK_RIGHT || pad == Controls::RIGHT;
        in.accept = key == SDLK_z || key == SDLK_RETURN || pad == Controls::A;
        in.back = key == SDLK_x || pad == Controls::B;
        if (key < 0 || !e.key.repeat || (!in.accept && !in.back)) Input(in);
        return true;
    }
    // Releases must reach libsim even if the corresponding press opened the menu.
    return e.type == SDL_FINGERMOTION || e.type == SDL_FINGERUP || e.type == SDL_CONTROLLERAXISMOTION;
}

static void Draw()
{
    if (!menu.open) return;
    const auto& io = ImGui::GetIO();
    const int w = int(io.DisplaySize.x * io.DisplayFramebufferScale.x + .5f);
    const int h = int(io.DisplaySize.y * io.DisplayFramebufferScale.y + .5f);
    if (w <= 0 || h <= 0) return;
    if (canvas.w != w || canvas.h != h) {
        canvas.Resize(w, h);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, canvas.px.data());
        canvas.sharp.resize(canvas.px.size());
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                auto c = canvas.px[(h - y - 1) * w + x];
                canvas.sharp[y * w + x] = 0xFF000000 | (c & 0xFF00) | (c & 255) << 16 | (c >> 16 & 255);
            }
        Glass::MakeBackdrop(canvas.backdrop, canvas.sharp.data(), w, h);
        dirty = true;
    }
    if (dirty) {
        canvas.Clear();
        menu.Draw(canvas, title, "", "Unsaved progress will be lost. Quit the game?");
        GLint old;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &old);
        const bool alloc = !texture || texW != w || texH != h;
        if (!texture) glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        if (alloc) {
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_R, GL_BLUE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_B, GL_RED);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, canvas.px.data());
            texW = w;
            texH = h;
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, canvas.px.data());
        }
        glBindTexture(GL_TEXTURE_2D, old);
        dirty = false;
        layoutDirty = false;
    }
    ImGui::GetForegroundDrawList()->AddImage(ImTextureID(texture), ImVec2(0, 0), io.DisplaySize);
}
}
