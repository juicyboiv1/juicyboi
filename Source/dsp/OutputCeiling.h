#pragma once
#include <cmath>

namespace jb::dsp
{
/** Rev3.3.4 5150 output ceiling (docs/5150-clicks.md).
    The 5150 has no Master: Presence and Resonance are linear closed-loop
    responses applied AFTER the power-section stand-in, so Resonance 10 adds
    up to +9.2 dB of low end (and Presence lifts the highs) with nothing after
    it. Riffs then peak above 0 dBFS and the audio interface hard-clips them:
    crackles and pops on every chug. On the real amp the same boost happens
    inside the NFB loop, where the power tubes run out of swing.
    This is exactly transparent (bit-identical) below `knee` and bends
    smoothly (C1-continuous, slope 1 at the knee) toward `ceiling`, so the
    output can never reach full scale. */
struct OutputCeiling
{
    static constexpr float knee = 0.70f;      // -3.1 dBFS: untouched below
    static constexpr float ceiling = 0.966f;  // -0.3 dBFS asymptote

    static inline float process (float x) noexcept
    {
        const auto a = std::abs (x);
        if (a <= knee) return x;
        const auto r = ceiling - knee;
        const auto y = knee + r * std::tanh ((a - knee) / r);
        return x < 0.0f ? -y : y;
    }
};
} // namespace jb::dsp
