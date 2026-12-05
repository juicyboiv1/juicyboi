// Tone A/B renderer (docs/tone-tight.md). Builds against Rev2.4..Rev3.4 (missing
// parameter IDs are ignored). usage: juicyboi_tonerender <outdir>
// Writes <outdir>/<cfg>-<sig>.f32 (48 kHz mono, cab/gate/EQ/boost off).
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

extern juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

namespace
{
constexpr double sr = 48000.0, twoPi = 6.283185307179586;

void setParam (juce::AudioProcessor& p, const char* id, float v)
{
    auto& proc = dynamic_cast<JuicyboiAudioProcessor&> (p);
    if (auto* param = proc.apvts.getParameter (id))
        param->setValueNotifyingHost (param->convertTo0to1 (v));
}

// Plucked string: harmonic series with per-harmonic decay (higher = faster),
// pick transient, palm-mute = fast decay of everything.
double string (double f, double u, double dec, double amp)
{
    if (u < 0) return 0.0;
    double s = 0;
    for (int k = 1; k <= 30; ++k)
    {
        const double fk = f * k * (1.0 + 0.0004 * k * k); // slight inharmonicity
        if (fk > 15000.0) break;
        const double a = (k == 1 ? 1.0 : 1.2 / std::pow ((double) k, 1.1)) * std::exp (-u * dec * (1.0 + 0.15 * k));
        s += a * std::sin (twoPi * fk * u + 0.7 * k);
    }
    return amp * s * std::min (1.0, u / 0.0008);
}

struct Sig { const char* name; double seconds; std::function<double (double)> f; };

std::vector<Sig> signals()
{
    return {
        // 16th-note palm-muted chugs on low E at 160 bpm, accent every 4th, 2 bars
        { "chugE", 3.0, [] (double t) { const double step = 60.0 / 160.0 / 4.0; const int k = (int) (t / step); const double u = t - k * step;
              return k >= 16 ? 0.0 : string (82.41, u, 28.0, (k % 4 == 0 ? 0.35 : 0.25)); } },
        // drop-D gallop: 8th + two 16ths, then a held power chord and stop
        { "gallopD", 3.0, [] (double t) { const double q = 60.0 / 150.0; const double pat[] { 0.0, 0.5, 0.75 }; double x = 0;
              for (int b = 0; b < 4; ++b) for (double o : pat) { const double s0 = b * q + o * q; x += string (73.42, t - s0, 30.0, 0.3) * (t - s0 < 0.6 * q ? 1.0 : 0.0); }
              const double c0 = 4 * q; if (t >= c0 && t < c0 + 1.0) x += string (73.42, t - c0, 2.5, 0.25) + string (110.0, t - c0, 2.5, 0.2) + string (146.83, t - c0, 2.5, 0.18);
              return x; } },
        // open low E let ring (bass weight / sag)
        { "openE", 2.0, [] (double t) { return string (82.41, t, 1.5, 0.35); } },
    };
}

struct Cfg { const char* name; std::function<void (juce::AudioProcessor&)> set; };
std::vector<Cfg> configs()
{
    return {
        { "lead7", [] (auto& p) { setParam (p, "preamp_model", 1); setParam (p, "m5150_channel", 1); setParam (p, "m5150_lead_pre", 7); } },
        { "lead9", [] (auto& p) { setParam (p, "preamp_model", 1); setParam (p, "m5150_channel", 1); setParam (p, "m5150_lead_pre", 9); } },
        { "crunch8", [] (auto& p) { setParam (p, "preamp_model", 1); setParam (p, "m5150_channel", 0); setParam (p, "m5150_crunch", 1); setParam (p, "m5150_rhythm_pre", 8); } },
        { "redv2g7", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 0); setParam (p, "red_voice", 1); setParam (p, "pre_gain", 7); } },
        { "redv2g9", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 0); setParam (p, "red_voice", 1); setParam (p, "pre_gain", 9); } },
    };
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const std::string dir = argc > 1 ? argv[1] : "/tmp";
    for (const auto& c : configs())
        for (const auto& s : signals())
        {
            std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
            p->setPlayConfigDetails (1, 2, sr, 256);
            for (auto* id : { "cab_enable", "m5150_cab_enable", "gate_enable", "m5150_gate_enable", "eq_enable", "m5150_eq_enable", "od_enable", "m5150_od_enable" })
                setParam (*p, id, 0.0f);
            c.set (*p);
            p->prepareToPlay (sr, 256);
            juce::AudioBuffer<float> buf (2, 256);
            juce::MidiBuffer midi;
            // 0.5 s of silence to settle, then the signal
            const long pre = (long) (0.5 * sr), n = pre + (long) (s.seconds * sr);
            std::vector<float> out;
            for (long t = 0; t < n; t += 256)
            {
                buf.clear();
                for (int i = 0; i < 256; ++i) { const long k = t + i - pre; buf.setSample (0, i, k < 0 ? 0.0f : (float) s.f ((double) k / sr)); }
                p->processBlock (buf, midi);
                for (int i = 0; i < 256; ++i) if (t + i >= pre) out.push_back (buf.getSample (0, i));
            }
            const auto path = dir + "/" + c.name + "-" + s.name + ".f32";
            if (auto* f = std::fopen (path.c_str(), "wb")) { std::fwrite (out.data(), 4, out.size(), f); std::fclose (f); }
        }
    // also the dry signals
    for (const auto& s : signals())
    {
        std::vector<float> x; for (long k = 0; k < (long) (s.seconds * sr); ++k) x.push_back ((float) s.f ((double) k / sr));
        const auto path = dir + "/dry-" + s.name + ".f32";
        if (auto* f = std::fopen (path.c_str(), "wb")) { std::fwrite (x.data(), 4, x.size(), f); std::fclose (f); }
    }
    std::printf ("rendered to %s\n", dir.c_str());
    return 0;
}
