#pragma once
#include <algorithm>
#include <cstdlib>
#include <string>
#include <ostream>
#include <iterator>

// Shared by the DS emulator and the source-built Android games. Max is a native
// override. Keep the last numeric speed for the emulator.
struct DsPlayback
{
    bool fastButtonToggle = false, fastLock = false, smartFast = false;
    bool nativeFastMax = false, ffMute = false;
    int fastSpeed = 4, volume = 100;

    bool ApplyPlayback(const std::string& k, const std::string& v)
    {
        if (k == "fast_button") fastButtonToggle = v == "toggle";
        else if (k == "fast_lock") fastLock = v == "1";
        else if (k == "smart_fast") smartFast = v == "1";
        else if (k == "native_fast_max") nativeFastMax = v == "1";
        else if (k == "ff_mute") ffMute = v == "1";
        else if (k == "fast_speed") {
            if (v.size() == 1 && v[0] >= '2' && v[0] <= '8') fastSpeed = v[0] - '0';
        } else if (k == "volume") volume = std::clamp(atoi(v.c_str()) / 10 * 10, 0, 100);
        else return false;
        return true;
    }
    void WritePlayback(std::ostream& out) const
    {
        out << "fast_button=" << (fastButtonToggle ? "toggle" : "hold") << '\n'
            << "fast_lock=" << int(fastLock) << '\n'
            << "smart_fast=" << int(smartFast) << '\n'
            << "fast_speed=" << fastSpeed << '\n'
            << "native_fast_max=" << int(nativeFastMax) << '\n'
            << "ff_mute=" << int(ffMute) << '\n'
            << "volume=" << volume << '\n';
    }
    static constexpr int speeds[] = {2, 3, 4, 8};
    void StepVolume(int dir, int sliderTap)
    {
        volume = sliderTap >= 0 ? sliderTap * 10 : (volume + (dir < 0 ? 100 : 10)) % 110;
    }
    int SpeedIndex(bool native) const
    {
        if (native && nativeFastMax) return std::size(speeds);
        return std::lower_bound(std::begin(speeds), std::end(speeds), fastSpeed) - speeds;
    }
    void SetSpeed(int index)
    {
        nativeFastMax = index == std::size(speeds);
        if (!nativeFastMax) fastSpeed = speeds[index];
    }
    void StepSpeed(int dir, bool native)
    {
        const int n = std::size(speeds) + int(native);
        SetSpeed((SpeedIndex(native) + (dir < 0 ? n - 1 : 1)) % n);
    }
};
