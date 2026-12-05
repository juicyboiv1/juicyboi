// 5150 voicing explorer (plain C++, no JUCE): runs the exact 5150 DSP chain of
// PluginProcessor (Lead/Rhythm cascade -> TMB -> Post -> Power5150 at 4x, then
// Presence/Resonance/4x12 load at the base rate) on the tone-A/B signals with
// Voicing5150 overrides, so tuning runs in seconds instead of a plugin build.
// The 4x resampler is a 192-tap windowed sinc (not JUCE's half-band chain),
// so absolute numbers differ slightly from the plugin; use it for A/B only.
// build: g++ -O2 -std=c++17 -I Source tools/tone/explore5150.cpp Source/dsp/ToneStack.cpp -o /tmp/explore5150
// usage: explore5150 <outdir> [key=value ...]   (keys: see apply())
#include "dsp/Amp5150.h"
#include "dsp/Lead5150.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

using namespace jb::dsp;
static constexpr double sr = 48000.0, twoPi = 6.283185307179586;

static double pluck (double f, double u, double dec, double amp)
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
static std::vector<Sig> signals()
{
    return {
        { "chugE", 3.0, [] (double t) { const double step = 60.0 / 160.0 / 4.0; const int k = (int) (t / step); const double u = t - k * step;
              return k >= 16 ? 0.0 : pluck (82.41, u, 28.0, (k % 4 == 0 ? 0.35 : 0.25)); } },
        { "gallopD", 3.0, [] (double t) { const double q = 60.0 / 150.0; const double pat[] { 0.0, 0.5, 0.75 }; double x = 0;
              for (int b = 0; b < 4; ++b) for (double o : pat) { const double s0 = b * q + o * q; x += pluck (73.42, t - s0, 30.0, 0.3) * (t - s0 < 0.6 * q ? 1.0 : 0.0); }
              const double c0 = 4 * q; if (t >= c0 && t < c0 + 1.0) x += pluck (73.42, t - c0, 2.5, 0.25) + pluck (110.0, t - c0, 2.5, 0.2) + pluck (146.83, t - c0, 2.5, 0.18);
              return x; } },
        { "openE", 2.0, [] (double t) { return pluck (82.41, t, 1.5, 0.35); } },
        // steady mix used by Tests/LeadFixture.h (whole-processor regression fixtures)
        { "fixture", 1.0, [] (double t) { return 0.18 * std::sin (twoPi * 82.4 * t) + 0.05 * std::sin (twoPi * 41.2 * t) + 0.04 * std::sin (twoPi * 733.0 * t); } },
    };
}

struct Fir4
{
    std::vector<double> h; std::vector<double> z; size_t pos = 0;
    Fir4 (double gain) { const int N = 192; h.resize (N); z.assign (N, 0.0);
        for (int i = 0; i < N; ++i) { const double m = i - (N - 1) / 2.0, x = m / 4.0 * 0.9; // cutoff 0.9*fs/2 of base
            const double sinc = std::abs (x) < 1e-12 ? 1.0 : std::sin (M_PI * x) / (M_PI * x);
            const double w = 0.42 - 0.5 * std::cos (twoPi * i / (N - 1)) + 0.08 * std::cos (2 * twoPi * i / (N - 1));
            h[(size_t) i] = 0.9 / 4.0 * sinc * w * gain; } }
    double push (double x) { z[pos] = x; double acc = 0; size_t j = pos;
        for (size_t i = 0; i < h.size(); ++i) { acc += h[i] * z[j]; j = j == 0 ? z.size() - 1 : j - 1; }
        pos = (pos + 1) % z.size(); return acc; }
};

int main (int argc, char** argv)
{
    const std::string dir = argc > 1 ? argv[1] : "/tmp";
    Voicing5150 v = defaultVoicing5150();
    double pre = 7, post = 5, low = 5, mid = 4, high = 5.5, res = 0, pres = 0; bool rhythm = false, crunch = true;
    for (int a = 2; a < argc; ++a)
    {
        std::string kv = argv[a]; const auto eq = kv.find ('='); const auto k = kv.substr (0, eq); const double x = std::atof (kv.c_str() + eq + 1);
        if (k == "comp") v.shelfCompensation = x;
        else if (k.rfind ("sc", 0) == 0) v.stageShelfCompensation[(size_t) std::atoi (k.c_str() + 2)] = x;
        else if (k.rfind ("hp", 0) == 0) v.stages[(size_t) std::atoi (k.c_str() + 2)].hp = x;
        else if (k.rfind ("lp", 0) == 0) v.stages[(size_t) std::atoi (k.c_str() + 2)].lp = x;
        else if (k.rfind ("drv", 0) == 0) v.triodeDrive[(size_t) std::atoi (k.c_str() + 3)] = (float) x;
        else if (k.rfind ("rdrv", 0) == 0) v.rhythmTriodeDrive[(size_t) std::atoi (k.c_str() + 4)] = (float) x;
        else if (k == "trim") v.preGainTrim = (float) x;
        else if (k == "level") v.triodeLevelLead = (float) x;
        else if (k == "outlp") v.outLpHz = x;
        else if (k == "pdrive") v.powerDrive = (float) x;
        else if (k == "pbias") v.powerBias = (float) x;
        else if (k == "phz") v.powerHpHz = x;
        else if (k == "pscale") v.postScale = (float) x;
        else if (k == "pout") v.powerOut = (float) x;
        else if (k == "spkres") v.spkRes = x;
        else if (k == "spkq") v.spkQ = x;
        else if (k == "zopen") v.zOpen = x;
        else if (k == "pre") pre = x; else if (k == "post") post = x;
        else if (k == "low") low = x; else if (k == "mid") mid = x; else if (k == "high") high = x;
        else if (k == "res") res = x; else if (k == "pres") pres = x;
        else if (k == "rhythm") rhythm = x > 0.5; else if (k == "crunch") crunch = x > 0.5;
        else { std::fprintf (stderr, "unknown key %s\n", k.c_str()); return 1; }
    }
    for (const auto& s : signals())
    {
        const double os = 4 * sr;
        Cascade5150 casc; casc.configure (v, rhythm); casc.setPreGain ((float) pre); if (rhythm) casc.setSwitches (false, crunch);
        casc.prepare (os); casc.snap();
        Lead5150Tone tone; tone.setKnobs ((float) low, (float) mid, (float) high); tone.prepare (os); tone.snap();
        Power5150 pw; pw.prepare (os, v);
        LeadPresence lp; lp.setPosition ((float) pres); lp.prepare (sr);
        LeadResonance lr; lr.setPosition ((float) res); lr.prepare (sr, lp.resistance());
        SpeakerLoad5150 spk; spk.prepare (sr, v); spk.setLoop (lr.resistance(), lp.resistance()); spk.prepare (sr, v);
        const float g = Power5150::postGain ((float) post);
        Fir4 up (4.0), down (1.0);
        const long pre0 = (long) (0.5 * sr), n = pre0 + (long) (s.seconds * sr);
        std::vector<float> out;
        for (long t = 0; t < n; ++t)
        {
            const double x = t < pre0 ? 0.0 : s.f ((double) (t - pre0) / sr);
            double y = 0;
            for (int p = 0; p < 4; ++p)
            {
                const double u = up.push (p == 0 ? x : 0.0);
                casc.beginFrame(); tone.beginFrame();
                const double w = pw.process (tone.process (casc.process ((float) u, 0) * g, 0), 0);
                const double d = down.push (w);
                if (p == 3) y = d;
            }
            lp.beginFrame(); lr.beginFrame (lp.resistance()); spk.beginFrame();
            y = spk.process (lr.process (lp.process ((float) y, 0), 0), 0);
            if (t >= pre0) out.push_back ((float) y);
        }
        const auto path = dir + "/" + s.name + ".f32";
        if (auto* f = std::fopen (path.c_str(), "wb")) { std::fwrite (out.data(), 4, out.size(), f); std::fclose (f); }
    }
    return 0;
}
