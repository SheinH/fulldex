#pragma once
#include "ds_playback.h"
#include "ui.h"

namespace DsPlaybackMenu
{
#ifdef FD_NATIVE_PLAYBACK
inline constexpr bool native = true;
#else
inline constexpr bool native = false;
#endif
inline MenuItem Choice(const char* label, int icon, std::vector<std::string> choices, int choice,
                       const char* desc, const char* tip = "", int kind = Menu::K_PICKER)
{
    MenuItem it{label, choices.at(choice)};
    it.kind = kind;
    it.icon = icon;
    it.preview = Menu::P_NONE;
    it.choices = std::move(choices);
    it.choice = choice;
    it.desc = desc;
    it.tip = tip;
    return it;
}
inline MenuItem Toggle(const char* label, int icon, bool on, const char* desc, const char* tip = "")
{
    return Choice(label, icon, {"OFF", "ON"}, on, desc, tip, Menu::K_TOGGLE);
}
inline MenuItem Lock(bool on)
{
    return Toggle("FAST FORWARD", Glass::I_FAST, on,
                  "Keep the game fast forwarding until you turn it off.", "The fast forward button follows the Hold / Toggle setting below.");
}
inline MenuItem Button(bool toggle)
{
    return Choice("FAST FORWARD BUTTON", Glass::I_PAD, {"HOLD", "TOGGLE"}, toggle,
                  "Hold: release to stop. Toggle: press once to start and again to stop.",
                  "Applies to the keyboard, controller and on-screen fast forward button.");
}
inline MenuItem Speed(const DsPlayback& cfg, bool native)
{
    std::vector<std::string> choices;
    for (int speed : cfg.speeds) choices.push_back(std::to_string(speed) + "X");
    if (native) choices.push_back("MAX");
    return Choice("FAST SPEED", Glass::I_GAUGE, std::move(choices), cfg.SpeedIndex(native),
                  "How much faster fast forward runs.", native ? "Max runs as fast as the device allows." : "Higher speeds need a faster device.");
}
inline MenuItem Smart(bool on)
{
    return Toggle("SMART FAST", Glass::I_SPARKLE, on,
                  "Fast forward only while walking around and through battle animations, not while text is shown or you choose.",
                  "So text and menus never fly past.");
}
inline MenuItem Sound(bool on)
{
    return Toggle("FAST FORWARD SOUND", Glass::I_FAST, on, "Keep the sound on while fast forwarding.", "Off keeps fast forward silent.");
}
inline MenuItem Volume(int volume)
{
    MenuItem it{"VOLUME", volume ? std::to_string(volume) + "%" : "OFF"};
    it.kind = Menu::K_PICKER;
    it.icon = Glass::I_SPEAKER;
    it.slider = volume / 10;
    it.desc = "How loud the game is overall.";
    it.tip = "Left and right change it in steps of 10%.";
    return it;
}
}
