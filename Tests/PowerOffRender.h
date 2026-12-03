#pragma once
// Rev3.5 power-off fixture. rect-rev3.4.1-poweroff.f32 was captured ONCE from the
// Rev3.4.1 build (commit 877eca5) with exactly these renders (tools/rectpower/
// capture_poweroff.cpp compiled against that tree). Every scenario is a Rectifier
// voice through the whole default chain. Rev3.5+ must reproduce them bit-for-bit
// with the power section OFF: scenarios 0-5 switch it off explicitly, scenario 6
// restores a Rev3.4.1 session (Tests/rev3.4.1-state-redv2g7.bin, no rect_power in
// it), which must load with the power section OFF (RectPowerTest.cpp).
// Header-only and null-safe so the identical code compiles against old trees.
#include "PluginProcessor.h"
#include <cmath>
#include <cstdint>
#include <vector>

namespace jbtest
{
inline constexpr double poSr = 48000.0;
inline constexpr int poBlock = 256;
inline constexpr int poSamples = 36000; // 0.75 s per scenario, channel 0
inline constexpr int poConfigs = 7;

/** Palm-muted E2 chugs (8 x 1/16 at 160 bpm) then an E5 power chord, plus a little
    LCG noise. Deterministic. */
inline std::vector<float> poInput()
{
    std::vector<float> x ((size_t) poSamples);
    std::uint32_t lcg = 777u;
    const double step = 60.0 / 160.0 / 4.0, chord = 8 * step;
    for (int i = 0; i < poSamples; ++i)
    {
        const double t = i / poSr;
        double s = 0.0;
        if (t < chord)
        {
            const double u = t - std::floor (t / step) * step;
            for (int h = 1; h <= 8; ++h)
                s += std::sin (2.0 * 3.14159265358979323846 * 82.41 * h * u) * std::exp (-u * (28.0 + 6.0 * h)) / h;
            s *= std::min (1.0, u * 1200.0);
        }
        else
        {
            const double u = t - chord;
            for (double f : { 82.41, 123.47, 164.81 })
                for (int h = 1; h <= 6; ++h)
                    s += std::sin (2.0 * 3.14159265358979323846 * f * h * u) * std::exp (-u * (2.0 + h)) / (h * 1.5);
            s *= std::min (1.0, u * 1200.0);
        }
        lcg = lcg * 1664525u + 1013904223u;
        x[(size_t) i] = (float) (0.15 * s + ((double) (lcg >> 8) / 16777216.0 - 0.5) * 2.0e-3);
    }
    return x;
}

inline void poSet (JuicyboiAudioProcessor& p, const char* id, float plain)
{
    if (auto* prm = p.apvts.getParameter (id)) prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
}

/** Scenario c. Returns false if it needs a state file that could not be read. */
inline bool poConfigure (JuicyboiAudioProcessor& p, int c, const char* testDir)
{
    if (c < 6) poSet (p, "rect_power", 0.0f); // absent on Rev3.4.1 (no-op there)
    switch (c)
    {
        case 0: break;                                                     // Red v2 defaults (cab, gate)
        case 1: poSet (p, "pre_gain", 9.0f); poSet (p, "od_enable", 1.0f); break; // Red v2 Gain 9 + OD-808
        case 2: poSet (p, "red_voice", 0.0f); poSet (p, "pre_gain", 7.0f); break; // Red v1 Gain 7
        case 3: poSet (p, "channel", 1.0f); poSet (p, "pre_gain", 6.0f);           // Orange + SD-1 + GEQ
                poSet (p, "od_enable", 1.0f); poSet (p, "od_type", 1.0f);
                poSet (p, "eq_enable", 1.0f); poSet (p, "eq_800", -4.0f); break;
        case 4: poSet (p, "preamp_out", 1.0f); poSet (p, "pre_gain", 8.0f); break; // Red v2 Preamp Out
        case 5: poSet (p, "red_voice", 1.0f); poSet (p, "pre_gain", 10.0f);        // Red v2 Gain 10, Presence 8, cab off
                poSet (p, "pre_presence", 8.0f); poSet (p, "cab_enable", 0.0f); break;
        default:
        {
            juce::MemoryBlock mb;
            if (! juce::File (juce::String (testDir) + "/rev3.4.1-state-redv2g7.bin").loadFileAsData (mb)) return false;
            p.setStateInformation (mb.getData(), (int) mb.getSize());
            break;
        }
    }
    return true;
}

inline std::vector<float> poRender (int c, const char* testDir, bool forceRedV2 = false)
{
    JuicyboiAudioProcessor p;
    p.setPlayConfigDetails (1, 2, poSr, poBlock);
    if (! poConfigure (p, c, testDir)) return {};
    if (forceRedV2) poSet (p, "red_voice", 1.0f); // Rev3.5.1 comparison: scenario with its Red v1 switched to v2
    p.prepareToPlay (poSr, poBlock);
    const auto x = poInput();
    std::vector<float> y ((size_t) poSamples);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buf (2, poBlock);
    for (int s = 0; s < poSamples; s += poBlock)
    {
        const int n = std::min (poBlock, poSamples - s);
        buf.setSize (2, n, false, false, true);
        buf.clear();
        for (int i = 0; i < n; ++i) buf.setSample (0, i, x[(size_t) (s + i)]);
        p.processBlock (buf, midi);
        for (int i = 0; i < n; ++i) y[(size_t) (s + i)] = buf.getSample (0, i);
    }
    p.releaseResources();
    return y;
}
} // namespace jbtest
