// Rev3.5 Rectifier power-section probe (docs/rectifier-power.md).
// usage: juicyboi_rectpowerprobe <outdir> <modern-drive> <makeup> [gain=7] [voice=1] [channel=0] [cab=0]
//   Renders chugE / gallopD / openE / lick (same signals as juicyboi_fullrender) for
//   POWER off, Diode/6L6, Tube/6L6, Diode/EL34 and Tube/EL34 with the given voicing,
//   writes <outdir>/<cfg>-<sig>.f32 and prints the supply excursion per config.
//   juicyboi_rectpowerprobe cpu  -> per-config CPU (48 kHz, 128-sample blocks)
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

extern juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
namespace {
constexpr double twoPi = 6.283185307179586;
void setParam (JuicyboiAudioProcessor& p, const char* id, float v)
{
    if (auto* param = p.apvts.getParameter (id)) param->setValueNotifyingHost (param->convertTo0to1 (v));
}
double string (double f, double u, double dec, double amp)
{
    if (u < 0) return 0.0;
    double s = 0;
    for (int k = 1; k <= 30; ++k)
    {
        const double fk = f * k * (1.0 + 0.0004 * k * k);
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
        { "chugE", 3.0, [] (double t) { const double step = 60.0 / 160.0 / 4.0; const int k = (int) (t / step); const double u = t - k * step;
              return k >= 16 ? 0.0 : string (82.41, u, 28.0, (k % 4 == 0 ? 0.35 : 0.25)); } },
        { "gallopD", 3.0, [] (double t) { const double q = 60.0 / 150.0; const double pat[] { 0.0, 0.5, 0.75 }; double x = 0;
              for (int b = 0; b < 4; ++b) for (double o : pat) { const double s0 = b * q + o * q; x += string (73.42, t - s0, 30.0, 0.3) * (t - s0 < 0.6 * q ? 1.0 : 0.0); }
              const double c0 = 4 * q; if (t >= c0 && t < c0 + 1.0) x += string (73.42, t - c0, 2.5, 0.25) + string (110.0, t - c0, 2.5, 0.2) + string (146.83, t - c0, 2.5, 0.18);
              return x; } },
        { "openE", 2.0, [] (double t) { return string (82.41, t, 1.5, 0.35); } },
        { "lick", 2.0, [] (double t) { const double notes[] { 329.6, 392.0, 440.0, 493.9, 587.3, 659.3, 587.3, 493.9 }; const int k = (int) (t / 0.25); const double u = t - k * 0.25;
              return k >= 8 ? 0.0 : string (notes[k], u, 3.0, 0.2); } },
    };
}
// mode: 0 = Modern (no NFB), 1 = Vintage (NFB); the rectifier is always the Silicon Diode
struct Cfg { const char* name; int power, tubes, mode; };
const Cfg cfgs[] { { "off", 0, 0, 0 }, { "mod", 1, 0, 0 }, { "vint", 1, 0, 1 }, { "el34mod", 1, 1, 0 }, { "el34vint", 1, 1, 1 } };
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc >= 2 && std::string (argv[1]) == "cpu")
    {
        const double sr = 48000.0; const int bs = 128;
        for (const auto& c : cfgs)
        {
            std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
            auto& p = dynamic_cast<JuicyboiAudioProcessor&> (*base);
            p.setPlayConfigDetails (1, 2, sr, bs);
            setParam (p, "preamp_model", 0); setParam (p, "pre_gain", 7);
            setParam (p, "rect_power", (float) c.power); setParam (p, "rect_power_tubes", (float) c.tubes); setParam (p, "rect_mode", (float) c.mode);
            p.prepareToPlay (sr, bs);
            juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer midi;
            const auto sig = signals()[1];
            const long n = (long) (20.0 * sr);
            double secs = 0.0;
            for (long t = 0; t < n; t += bs)
            {
                for (int i = 0; i < bs; ++i) buf.setSample (0, i, (float) sig.f (std::fmod ((double) (t + i) / sr, 3.0)));
                const auto t0 = std::chrono::steady_clock::now();
                p.processBlock (buf, midi);
                secs += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            }
            std::printf ("cpu %-9s %.2f %% of real time (Rectifier Red v2, Gain 7, 48 kHz, 128)\n", c.name, 100.0 * secs / (n / sr));
        }
        return 0;
    }
    if (argc < 4) { std::printf ("usage: juicyboi_rectpowerprobe <outdir> <modern-drive> <makeup> [gain] [voice] [channel] [cab]\n"); return 1; }
    const std::string dir = argv[1];
    const float drive = (float) std::atof (argv[2]), makeup = (float) std::atof (argv[3]);
    const float gain = argc > 4 ? (float) std::atof (argv[4]) : 7.0f;
    const float voice = argc > 5 ? (float) std::atof (argv[5]) : 1.0f;
    const float chan = argc > 6 ? (float) std::atof (argv[6]) : 0.0f;
    const float cab = argc > 7 ? (float) std::atof (argv[7]) : 0.0f;
    const double sr = 48000.0; const int bs = 256;
    for (const auto& c : cfgs)
    {
        std::unique_ptr<juce::AudioProcessor> base (createPluginFilter());
        auto& p = dynamic_cast<JuicyboiAudioProcessor&> (*base);
        p.rectPowerVoicing.driveModern = drive; // Vintage keeps its 7
        p.rectPowerVoicing.makeup = makeup;
        p.setPlayConfigDetails (1, 2, sr, bs);
        setParam (p, "cab_enable", cab); setParam (p, "preamp_model", 0); setParam (p, "channel", chan); setParam (p, "red_voice", voice); setParam (p, "pre_gain", gain);
        setParam (p, "rect_power", (float) c.power); setParam (p, "rect_power_tubes", (float) c.tubes); setParam (p, "rect_mode", (float) c.mode);
        double minA = 1e9, minB = 1e9, minC = 1e9, pk = 0.0;
        for (const auto& s : signals())
        {
            p.prepareToPlay (sr, bs);
            p.reset();
            juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer midi;
            const long pre = (long) (0.5 * sr), n = pre + (long) (s.seconds * sr);
            std::vector<float> out;
            for (long t = 0; t < n; t += bs)
            {
                buf.clear();
                for (int i = 0; i < bs; ++i) { const long k = t + i - pre; buf.setSample (0, i, k < 0 ? 0.0f : (float) s.f ((double) k / sr)); }
                p.processBlock (buf, midi);
                for (int i = 0; i < bs; ++i) if (t + i >= pre && t + i < n) { out.push_back (buf.getSample (0, i)); pk = std::max (pk, (double) std::abs (buf.getSample (0, i))); }
                if (c.power) { const auto& nd = p.getRectPower().getSupply().nodes (0); minA = std::min (minA, nd.a); minB = std::min (minB, nd.b); minC = std::min (minC, nd.c); }
            }
            if (auto* f = std::fopen ((dir + "/" + c.name + "-" + s.name + ".f32").c_str(), "wb")) { std::fwrite (out.data(), 4, out.size(), f); std::fclose (f); }
        }
        if (c.power)
        {
            const auto idle = p.getRectPower().idleNodes (c.tubes, 0);
            std::printf ("%-9s idle A/B/C %.0f/%.0f/%.0f V  min %.0f/%.0f/%.0f V (sag %.0f/%.0f/%.0f V)  peak %.3f  Zo %.2f ohm\n", c.name,
                         idle.a, idle.b, idle.c, minA, minB, minC, idle.a - minA, idle.b - minB, idle.c - minC, pk, p.getRectPower().outputImpedance());
        }
        else std::printf ("%-9s peak %.3f\n", c.name, pk);
    }
    return 0;
}
