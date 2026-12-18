#include "tools/android/native/native_playback.h"
#include <cassert>
#include <sstream>

using namespace NativePlayback;
int main(int argc, char** argv)
{
    assert(argc == 2);
    std::string base = std::string(argv[1]) + "/settings.cfg", game = base + ".game";
    std::ofstream(base) << "fast_button=toggle\nfast_speed=3\nvolume=70\nff_mute=1\n";
    std::ofstream(game) << "# keep\nother=abc=1\nfast_speed=8\nsmart_fast=1\n";
    Playback p;
    assert(p.Load(base, game));
    assert(p.fastSpeed == 8 && p.fastButtonToggle && p.smartFast && p.volume == 70 && p.ffMute);
    assert(p.PadAction(Controls::IN_RT) == Controls::FAST);
    assert(p.PadAction(Controls::IN_START) == Controls::MENU);
    p.controls.SetPad(Controls::FAST, Controls::IN_A, true);
    assert(p.PadAction(Controls::IN_A) == Controls::FAST);
    assert(p.PadAction(Controls::IN_RT) == Controls::A);
    p.Input(true);
    assert(p.fastLock && p.Speed(false) == 1 && p.Speed(true) == 8);
    p.Pause(true);
    assert(p.Speed(true) == 1);
    p.Pause(false);
    p.Input(true);
    assert(p.fastLock);
    p.Input(false);
    p.Input(true);
    assert(!p.fastLock);
    p.Input(false);
    p.fastButtonToggle = false;
    p.Input(true);
    assert(p.Speed(true) == 8);
    p.Pause(true);
    p.Pause(false);
    assert(p.Speed(true) == 1);
    p.Input(false);
    p.Input(true);
    p.nativeFastMax = true;
    assert(p.Speed(true) == 0);
    p.fastSpeed = 2;
    assert(p.Save());
    assert(p.Load(base, game) && p.nativeFastMax && p.fastSpeed == 2);
    std::ifstream in(game);
    std::ostringstream out;
    out << in.rdbuf();
    assert(out.str().find("# keep\nother=abc=1\n") == 0);
    assert(out.str().find("volume=") == std::string::npos);
    std::ostringstream diff;
    ConfigLines::WriteOverrides(diff, "ra=1\nra_user=u\nra_token=t\nvolume=70\nfast_speed=2\n", "volume=70\n");
    assert(diff.str() == "fast_speed=2\n");
    assert(p.Load(base, "") && !p.nativeFastMax && p.fastSpeed == 3);
    std::ofstream(base) << "fast_speed=bad\nvolume=999\n";
    assert(p.Load(base, "") && p.fastSpeed == 4 && p.volume == 100);
    std::ofstream(base).write("broken\0file", 11);
    assert(!p.Save());
    assert(std::filesystem::file_size(base) == 11);
    DsPlayback settings;
    settings.StepVolume(1, -1);
    assert(settings.volume == 0);
    settings.StepVolume(-1, -1);
    assert(settings.volume == 100);
    settings.StepVolume(0, 3);
    assert(settings.volume == 30);
    settings.SetSpeed(4);
    assert(settings.nativeFastMax && settings.fastSpeed == 4);
    settings.StepSpeed(1, true);
    assert(!settings.nativeFastMax && settings.fastSpeed == 2);
    settings.StepSpeed(-1, false);
    assert(settings.fastSpeed == 8);
    // An expensive Eidos picture can take 50 ms. Let skipped frames catch up
    // to the selected speed, but never carry debt across a long interruption.
    Schedule eidos;
    const uint64_t start = 1000000000, resync = 100000000;
    eidos.Deadline(start, 3, resync);
    for (int i = 1; i <= 9; ++i)
        assert(eidos.Deadline(start + 50000000, 3, resync) == start + 50000000);
    assert(eidos.Deadline(start + 50000000, 3, resync) == start + 10 * (16600000 / 3));
    assert(eidos.Deadline(start + 500000000, 3, resync) == start + 500000000);
    SmartFast smart;
    assert(!smart.Update(0) && smart.Update(1) && smart.Update(0) && !smart.Update(0));
    assert(!smart.Update(3) && smart.Update(1) && !smart.Update(2));
    for (int speed : {1, 2, 3, 4, 8, 0}) {
        Schedule clock;
        uint64_t now = 1000000000;
        for (int i = 0; i < 600; ++i) now = clock.Deadline(now, speed);
        assert(now == 1000000000 + (speed ? 599ULL * (16600000 / speed) : 0));
        assert(clock.Deadline(now + 1000000000, 1) == now + 1000000000);
    }

    // FDX_CONFIG env var honored, falling back to ../../../settings.cfg when unset/empty.
    unsetenv("FDX_CONFIG");
    assert(GlobalConfigPath() == "../../../settings.cfg");
    setenv("FDX_CONFIG", "", 1);
    assert(GlobalConfigPath() == "../../../settings.cfg");
    const std::string fresh = std::string(argv[1]) + "/fresh_install/sub/settings.cfg";
    setenv("FDX_CONFIG", fresh.c_str(), 1);
    assert(GlobalConfigPath() == fresh);

    // Fresh install: settings.cfg and its parent dir do not exist yet; Load() and Save() succeed.
    Playback freshP;
    assert(freshP.Load(fresh, ""));
    freshP.fastButtonToggle = true;
    freshP.fastSpeed = 3;
    freshP.Input(true);
    assert(freshP.fastLock);
    // Toggling fast-forward defers disk write off the frame thread until Flush()/Pause().
    assert(freshP.saveDirty);
    assert(!std::filesystem::exists(fresh));
    freshP.Pause(true);
    assert(!freshP.saveDirty && !freshP.saveFailed);
    assert(std::filesystem::exists(fresh));
    Playback reloaded;
    assert(reloaded.Load(fresh, "") && reloaded.fastLock && reloaded.fastButtonToggle && reloaded.fastSpeed == 3);
    unsetenv("FDX_CONFIG");
}
