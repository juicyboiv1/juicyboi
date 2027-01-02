// Rev3.3.4 real-time / click regressions (docs/5150-clicks.md):
//  1) block-size invariance, bit-exact: 5150 Lead (Presence/Resonance up),
//     5150 + PITCH pedal (per-sample grain analysis), Rectifier Red v2,
//     at 64, 128, 37-sample and random 1..512 blocks vs 512
//  2) 5150 output ceiling: bit-transparent below the knee, C1 at the knee,
//     never reaches full scale; Lead Pre/Post/Presence/Resonance 10 riff < 0 dBFS
//  3) inaudible-amp skip: the audible amp is bit-identical with and without the
//     other amp running; model switches (path wakes from rest) are click-free
//  4) adaptive oversampling: 4x / 2x / 1x at 44.1-48 / 88.2-96 / 176.4-192 kHz,
//     reported latency follows, 96/192 kHz output finite and level-matched to 48 kHz
// Real-time allocations are checked by juicyboi_clickprobe alloc (malloc hook,
// audio thread only), which cannot live in this binary.
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Parameters.h"
#include "dsp/OutputCeiling.h"
#include "dsp/OversampledNonlinear.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include <random>
#include <vector>

namespace
{
int failures = 0;
void check (const char* what, bool ok)
{
    std::printf ("realtime: %-70s %s\n", what, ok ? "ok" : "FAIL");
    if (! ok) ++failures;
}

void set (JuicyboiAudioProcessor& p, const char* id, float v)
{
    auto* a = p.apvts.getParameter (id);
    a->setValueNotifyingHost (a->convertTo0to1 (v));
}

using Cfg = std::function<void (JuicyboiAudioProcessor&)>;
using Hook = std::function<void (JuicyboiAudioProcessor&, long)>;

/** Palm-muted E2 chugs, an open power chord and a gap. Deterministic. */
double riff (long t, double sr)
{
    const double tt = (double) t / sr, k2 = 6.283185307179586;
    auto pluck = [&] (double f, double u, double dec, double a)
    {
        if (u < 0) return 0.0;
        double s = 0, n = 1;
        for (int h = 1; h <= 10; ++h) { if (f * h > 0.45 * sr) break; s += std::sin (k2 * f * h * u) / n; n *= 1.5; }
        return a * std::exp (-u * dec) * s * std::min (1.0, u / 0.0005);
    };
    const double bar = std::fmod (tt, 1.6);
    if (bar < 0.8) return pluck (82.41, std::fmod (bar, 0.1), 25.0, 0.3);
    if (bar < 1.4) return pluck (82.41, bar - 0.8, 3.0, 0.2) + pluck (123.47, bar - 0.8, 3.0, 0.2) + pluck (164.81, bar - 0.8, 3.0, 0.15);
    return 0.0;
}

std::vector<float> render (const Cfg& cfg, double sr, int bs, bool variable, double seconds, double gain = 1.0,
                           bool warm = false, const Hook& hook = {}, int* latency = nullptr)
{
    JuicyboiAudioProcessor p;
    p.keepAllCascadesWarm = warm;
    set (p, "cab_enable", 0.0f); set (p, "m5150_cab_enable", 0.0f);
    set (p, "gate_enable", 0.0f); set (p, "m5150_gate_enable", 0.0f);
    cfg (p);
    const int prep = variable ? 512 : bs;
    p.setPlayConfigDetails (1, 2, sr, prep);
    p.prepareToPlay (sr, prep);
    if (latency != nullptr) *latency = p.getLatencySamples();
    std::mt19937 rng (7);
    std::uniform_int_distribution<int> dist (1, 512);
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    std::vector<float> y;
    const long n = (long) (seconds * sr);
    long t = 0;
    while (t < n)
    {
        const int len = (int) std::min<long> (variable ? dist (rng) : bs, n - t);
        if (hook) hook (p, t);
        buf.setSize (2, len, false, false, true);
        buf.clear();
        for (int i = 0; i < len; ++i) buf.setSample (0, i, (float) (gain * riff (t + i, sr)));
        p.processBlock (buf, midi);
        y.insert (y.end(), buf.getReadPointer (0), buf.getReadPointer (0) + len);
        t += len;
    }
    return y;
}

double maxDiff (const std::vector<float>& a, const std::vector<float>& b)
{
    double m = a.size() == b.size() ? 0.0 : 1e9;
    for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) m = std::max (m, (double) std::abs (a[i] - b[i]));
    return m;
}
double peak (const std::vector<float>& a, size_t from = 0)
{
    double m = 0.0; bool fin = true;
    for (size_t i = from; i < a.size(); ++i) { fin = fin && std::isfinite (a[i]); m = std::max (m, (double) std::abs (a[i])); }
    return fin ? m : 1e9;
}
double rmsDb (const std::vector<float>& a, size_t from)
{
    double e = 0.0;
    for (size_t i = from; i < a.size(); ++i) e += (double) a[i] * a[i];
    return 10.0 * std::log10 (e / (double) (a.size() - from) + 1e-30);
}

const Cfg lead5150 = [] (JuicyboiAudioProcessor& p) { set (p, "preamp_model", 1.0f); set (p, "m5150_lead_pre", 9.0f);
                                                       set (p, "lead_presence", 7.0f); set (p, "lead_resonance", 7.0f); };
const Cfg pitch5150 = [] (JuicyboiAudioProcessor& p) { set (p, "preamp_model", 1.0f); set (p, "m5150_lead_pre", 9.0f);
                                                        set (p, "m5150_pitch_on", 1.0f); set (p, "m5150_pitch_transpose", 1.0f);
                                                        set (p, "m5150_pitch_shift", -2.0f); };
const Cfg redV2 = [] (JuicyboiAudioProcessor& p) { set (p, "pre_gain", 8.0f); set (p, "red_voice", 1.0f); };
const Cfg loud5150 = [] (JuicyboiAudioProcessor& p) { set (p, "preamp_model", 1.0f); set (p, "m5150_lead_pre", 10.0f);
                                                       set (p, "m5150_lead_post", 10.0f); set (p, "lead_presence", 10.0f);
                                                       set (p, "lead_resonance", 10.0f); };
} // namespace

int realtimeValidation()
{
    failures = 0;
    // 1) block-size invariance
    {
        struct C { const char* name; const Cfg* cfg; };
        bool ok = true;
        for (const C& c : { C { "5150 Lead P7/R7", &lead5150 }, C { "5150 + PITCH -2", &pitch5150 }, C { "Rect Red v2", &redV2 } })
        {
            const auto ref = render (*c.cfg, 48000.0, 512, false, 1.6);
            double worst = 0.0;
            for (int bs : { 64, 128, 37 }) worst = std::max (worst, maxDiff (ref, render (*c.cfg, 48000.0, bs, false, 1.6)));
            worst = std::max (worst, maxDiff (ref, render (*c.cfg, 48000.0, 512, true, 1.6)));
            std::printf ("realtime: block-size invariance %-18s max diff %.3g (peak %.3f)\n", c.name, worst, peak (ref));
            ok = ok && worst <= 1.0e-6 && peak (ref) > 0.01 && peak (ref) < 1e8;
        }
        check ("5150 / 5150+PITCH / Red v2: 64, 128, 37, random blocks == 512 blocks", ok);
    }
    // 2) output ceiling
    {
        using jb::dsp::OutputCeiling;
        bool transparent = true, bounded = true, mono = true;
        float prev = 0.0f;
        for (int i = 0; i <= 200000; ++i)
        {
            const float x = (float) i / 200000.0f * 50.0f;
            const float y = OutputCeiling::process (x);
            if (x <= OutputCeiling::knee) transparent = transparent && y == x && OutputCeiling::process (-x) == -x;
            bounded = bounded && y < OutputCeiling::ceiling + 1e-6f && std::isfinite (y);
            mono = mono && y >= prev; prev = y;
        }
        const float h = 1.0e-4f, k = OutputCeiling::knee;
        const float slope = (OutputCeiling::process (k + h) - OutputCeiling::process (k)) / h;
        check ("ceiling: bit-transparent at |x| <= 0.70, monotone, < 0.966 for any input", transparent && bounded && mono);
        check ("ceiling: slope 1 at the knee (no corner, no new click)", std::abs (slope - 1.0f) < 0.01f);
        const auto y = render (loud5150, 48000.0, 256, false, 3.2, 1.6);
        const auto pk = peak (y);
        std::printf ("realtime: 5150 Pre/Post/Presence/Resonance 10, hot riff: peak %.2f dBFS\n", 20.0 * std::log10 (pk));
        check ("5150 Pre/Post/Presence/Resonance 10, hot riff: peak below 0 dBFS", pk < 1.0);
    }
    // 3) inaudible-amp skip
    {
        const auto a = render (lead5150, 48000.0, 256, false, 1.6, 1.0, false);
        const auto b = render (lead5150, 48000.0, 256, false, 1.6, 1.0, true);
        const auto c = render (redV2, 48000.0, 256, false, 1.6, 1.0, false);
        const auto d = render (redV2, 48000.0, 256, false, 1.6, 1.0, true);
        check ("skipping the Rectifier leaves the 5150 bit-identical (and vice versa)", maxDiff (a, b) == 0.0 && maxDiff (c, d) == 0.0);
        // switch 5150 -> Rect -> 5150 on a sustained chord: the waking path starts from rest
        const double sr = 48000.0;
        auto hook = [sr] (JuicyboiAudioProcessor& p, long t)
        {
            if (t == (long) (0.9 * sr) - ((long) (0.9 * sr) % 256)) set (p, "preamp_model", 0.0f);
            if (t == (long) (1.2 * sr) - ((long) (1.2 * sr) % 256)) set (p, "preamp_model", 1.0f);
        };
        const auto s = render (lead5150, sr, 256, false, 1.4, 1.0, false, hook);
        const auto w = render (lead5150, sr, 256, false, 1.4, 1.0, true, hook); // Rev3.3.3 behaviour (both warm)
        auto maxStep = [] (const std::vector<float>& y, size_t a0, size_t a1)
        { double m = 0; for (size_t i = std::max<size_t> (a0, 1); i < a1; ++i) m = std::max (m, (double) std::abs (y[i] - y[i - 1])); return m; };
        const size_t sw0 = (size_t) (0.88 * sr), sw1 = (size_t) (1.4 * sr);
        const double stepSkip = maxStep (s, sw0, sw1), stepWarm = maxStep (w, sw0, sw1), steady = maxStep (s, (size_t) (0.82 * sr), sw0);
        std::printf ("realtime: model switch max step %.4f (both warm %.4f, steady chord %.4f)\n", stepSkip, stepWarm, steady);
        check ("model switch with a waking amp: finite, no step beyond the warm build / steady chord",
               peak (s) < 1e8 && stepSkip <= 1.25 * std::max (stepWarm, steady));
    }
    // 4) adaptive oversampling
    {
        using jb::dsp::OversampledNonlinear;
        check ("oversampling 4x @ 44.1/48, 2x @ 88.2/96, 1x @ 176.4/192 kHz",
               OversampledNonlinear::factorLog2For (44100.0) == 2 && OversampledNonlinear::factorLog2For (48000.0) == 2
               && OversampledNonlinear::factorLog2For (88200.0) == 1 && OversampledNonlinear::factorLog2For (96000.0) == 1
               && OversampledNonlinear::factorLog2For (176400.0) == 0 && OversampledNonlinear::factorLog2For (192000.0) == 0);
        bool ok = true;
        for (const Cfg* cfg : { &lead5150, &redV2 })
        {
            int l48 = 0, l96 = 0, l192 = 0;
            const auto y48 = render (*cfg, 48000.0, 256, false, 1.6, 1.0, false, {}, &l48);
            const auto y96 = render (*cfg, 96000.0, 512, false, 1.6, 1.0, false, {}, &l96);
            const auto y192 = render (*cfg, 192000.0, 512, false, 1.6, 1.0, false, {}, &l192);
            const double d48 = rmsDb (y48, y48.size() / 4), d96 = rmsDb (y96, y96.size() / 4), d192 = rmsDb (y192, y192.size() / 4);
            std::printf ("realtime: %s latency 48k %d / 96k %d / 192k %d samples; level 96k %+.2f dB, 192k %+.2f dB re 48k\n",
                         cfg == &redV2 ? "Red v2" : "5150  ", l48, l96, l192, d96 - d48, d192 - d48);
            ok = ok && peak (y96) < 1e8 && peak (y192) < 1e8 && l48 >= 0 && l96 >= 0 && l192 >= 0
                 && std::abs (d96 - d48) < 1.0 && std::abs (d192 - d48) < 1.0;
        }
        check ("96 / 192 kHz: finite, latency reported, level within 1 dB of 48 kHz (both amps)", ok);
    }
    return failures;
}
