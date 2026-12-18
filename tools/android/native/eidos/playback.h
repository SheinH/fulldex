#pragma once
#include "../native_playback.h"
#include <chrono>
#include <thread>

// Included by the hosted view. Only the game thread updates the latch. The
// renderer and audio callback need the effective speed after Smart Fast.
static std::atomic<int> androidSpeed{1};
static FastForwardTrigger androidTrigger;
static NativePlayback::Schedule androidClock;

// Eidos normally draws every Nth frame at Nx. A slow draw can prevent even
// normal speed. Let Eidos skip pictures by time as it does at Max, and pace
// the game here. A 100 ms window covers a slow software-rendered picture.
extern "C" void fd_android_pace(uint64_t now)
{
    const int speed = androidSpeed.load();
    if (speed <= 1) return;
    const auto due = androidClock.Deadline(now, speed, 100000000);
    if (due > now) std::this_thread::sleep_for(std::chrono::nanoseconds(due - now));
}

extern "C" int fd_android_fast(void) { return androidSpeed.load() != 1; }
extern "C" int fd_android_fast_key(void) { return FdxSet().controls.Key(Controls::FAST); }
extern "C" int fd_android_fast_pad(void)
{
    auto& bindings = FdxSet().controls;
    return bindings.Pad(Controls::FAST, bindings.byLabel);
}
extern "C" void fd_android_focus(int active)
{
    auto& p = FdxSet();
    p.focused = active;
    if (!active) {
        p.Input(false);
        p.Flush();
        androidSpeed = 1;
        androidClock = {};
    }
}
extern "C" int fd_android_speed(int key, int pad, int touch)
{
    auto& p = FdxSet();
    const bool trigger = androidTrigger.Update(pad / 32767.0f);
    p.Input(key || trigger || touch);
    const int speed = p.Speed(g_fastScene.load());
    if (androidSpeed.exchange(speed) != speed) {
        androidClock = {};
        fprintf(stderr, "[playback] target %d, volume %d, mute on fast %d\n", speed, p.volume, p.ffMute);
    }
    return speed;
}
