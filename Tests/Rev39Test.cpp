// Rev3.9 (docs/rev3.9-revf-real.md): Red v2 V3B cathode follower, 562105 OT iron (POWER off),
// +1 dB V2A/V2B, Bass pot law. Checks: 5150 / Orange bit-identical to the Rev3.7.2 voicing
// (POWER off and on), Red v2 changed / finite / under the ceiling, V3B small-signal unity and
// click-free, POWER toggle click check on the Rev3.9 default, Bass throw at Treble 7.5 >= Rev3.7.2.
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "dsp/RevFStages.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>

extern juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
namespace
{
constexpr double sr = 48000.0;
constexpr int bs = 256;
void setP (juce::AudioProcessor& p, const char* id, float v)
{
    auto& proc = dynamic_cast<JuicyboiAudioProcessor&> (p);
    if (auto* param = proc.apvts.getParameter (id)) param->setValueNotifyingHost (param->convertTo0to1 (v));
}
double riff (long n)
{
    const double t = (double) n / sr, step = 60.0 / 160.0 / 4.0;
    const int k = (int) (t / step); const double u = t - k * step;
    double s = 0.0;
    for (int h = 1; h <= 12; ++h) s += std::pow ((double) h, -1.1) * std::exp (-u * (10.0 + 4.0 * h)) * std::sin (6.283185307 * 82.41 * h * u);
    return 0.3 * s * std::min (1.0, u / 0.001);
}
std::vector<float> render (bool rev372, const std::function<void (juce::AudioProcessor&)>& set, double seconds = 1.5,
                           const std::function<void (juce::AudioProcessor&, long)>& atBlock = {})
{
    JuicyboiAudioProcessor::rev372RedVoicing = rev372;
    JuicyboiAudioProcessor::rev39RedVoicing  = ! rev372;
    std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
    p->setPlayConfigDetails (1, 2, sr, bs);
    setP (*p, "cab_enable", 0.0f); setP (*p, "m5150_cab_enable", 0.0f);
    set (*p);
    p->prepareToPlay (sr, bs);
    p->reset();
    juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer midi;
    std::vector<float> out;
    const long n = (long) (seconds * sr);
    for (long t = 0; t < n; t += bs)
    {
        if (atBlock) atBlock (*p, t);
        buf.clear();
        for (int i = 0; i < bs; ++i) buf.setSample (0, i, (float) riff (t + i));
        p->processBlock (buf, midi);
        for (int i = 0; i < bs; ++i) out.push_back (buf.getSample (0, i));
    }
    JuicyboiAudioProcessor::rev372RedVoicing = true;
    JuicyboiAudioProcessor::rev39RedVoicing  = false;
    return out;
}
double maxDiff (const std::vector<float>& a, const std::vector<float>& b)
{
    double m = 0.0;
    for (size_t i = 0; i < a.size(); ++i) m = std::max (m, (double) std::abs (a[i] - b[i]));
    return m;
}
double lowRmsDb (const std::vector<float>& x)
{
    // 2x one-pole low-pass at 150 Hz, RMS after 0.3 s
    const double a = std::exp (-6.283185307 * 150.0 / sr);
    double y1 = 0, y2 = 0, s = 0; long c = 0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        y1 = (1 - a) * x[i] + a * y1; y2 = (1 - a) * y1 + a * y2;
        if (i > (size_t) (0.3 * sr)) { s += y2 * y2; ++c; }
    }
    return 10.0 * std::log10 (s / (double) c + 1e-30);
}
}

int rev39Test()
{
    int fails = 0;
    auto check = [&fails] (bool ok, const char* what, double v)
    {
        std::printf ("rev39: %-72s %10.4g %s\n", what, v, ok ? "ok" : "FAIL");
        if (! ok) ++fails;
    };
    auto rect = [] (int ch, int pw, int mode) { return [=] (juce::AudioProcessor& p)
        { setP (p, "preamp_model", 0); setP (p, "channel", (float) ch); setP (p, "pre_gain", 7); setP (p, "od_enable", 1);
          setP (p, "pre_treble", 7.5f); setP (p, "rect_power", (float) pw); setP (p, "rect_mode", (float) mode); }; };
    auto amp5 = [] (int lead) { return [=] (juce::AudioProcessor& p)
        { setP (p, "preamp_model", 1); setP (p, "m5150_channel", (float) lead); setP (p, "m5150_lead_pre", 7); setP (p, "m5150_rhythm_pre", 7); }; };

    // 1. bit-identity: Orange (POWER off / Vintage / Modern), 5150 Lead / Rhythm
    check (maxDiff (render (true, rect (1, 0, 0)), render (false, rect (1, 0, 0))) == 0.0, "Orange POWER off bit-identical to Rev3.7.2", 0);
    check (maxDiff (render (true, rect (1, 1, 1)), render (false, rect (1, 1, 1))) == 0.0, "Orange POWER on (Vintage) bit-identical to Rev3.7.2", 0);
    check (maxDiff (render (true, rect (1, 1, 0)), render (false, rect (1, 1, 0))) == 0.0, "Orange POWER on (Modern) bit-identical to Rev3.7.2", 0);
    check (maxDiff (render (true, amp5 (1)), render (false, amp5 (1))) == 0.0, "5150 Lead bit-identical to Rev3.7.2", 0);
    check (maxDiff (render (true, amp5 (0)), render (false, amp5 (0))) == 0.0, "5150 Rhythm bit-identical to Rev3.7.2", 0);

    // 2. Red v2 changes, stays finite and under the ceiling
    const auto r372 = render (true, rect (0, 0, 0)), r39 = render (false, rect (0, 0, 0));
    double pk = 0.0; bool finite = true;
    for (auto v : r39) { pk = std::max (pk, (double) std::abs (v)); finite = finite && std::isfinite (v); }
    check (maxDiff (r372, r39) > 1.0e-3, "Red v2 Rev3.9 differs from Rev3.7.2", maxDiff (r372, r39));
    check (finite && pk <= 0.9661, "Red v2 Rev3.9 finite, peak <= 0.966 ceiling", pk);

    // 3. V3B: small-signal unity, continuous on a hard sine sweep
    {
        jb::dsp::CathodeFollowerV3B cf; cf.prepare (192000.0, 150.0);
        double err = 0.0, jump = 0.0, prev = 0.0;
        for (int i = 0; i < 192000; ++i) { const auto x = 1.0e-4f * (float) std::sin (6.283185307 * 1000.0 * i / 192000.0); err = std::max (err, (double) std::abs (cf.process (x, 0) - x)); }
        cf.reset();
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0, dx = 0;
        for (int i = 0; i < 192000; ++i)
        {
            const double f = 50.0 + 8000.0 * i / 192000.0;
            const auto x = 0.6f * (float) std::sin (6.283185307 * f * i / 192000.0); // 90 V peak
            const double y = cf.process (x, 0);
            if (i > 1) { dx = std::max (dx, std::abs (x - 2 * x1 + x2)); jump = std::max (jump, std::abs (y - 2 * y1 + y2)); }
            x2 = x1; x1 = x; y2 = y1; y1 = y;
        }
        jump = jump / dx; (void) prev;
        check (err < 2.0e-6, "V3B small-signal unity (1e-4 at 1 kHz), max error", err);
        check (jump <= 1.5, "V3B 90 V 50 Hz-8 kHz sweep: 2nd difference re input (click-free)", jump);
    }

    // 4. POWER toggle on the Rev3.9 Red v2 default: click check (2nd difference vs steady state)
    for (int mode = 0; mode < 2; ++mode)
    {
        const long tog = (long) (0.8 * sr);
        const auto steady = render (false, rect (0, 1, mode));
        const auto sw = render (false, rect (0, 0, mode), 1.5, [tog] (juce::AudioProcessor& p, long t) { if (t == (tog / bs) * bs) setP (p, "rect_power", 1); });
        auto d2 = [] (const std::vector<float>& x, size_t a, size_t b) { double m = 0; for (size_t i = a + 2; i < b; ++i) m = std::max (m, (double) std::abs (x[i] - 2 * x[i - 1] + x[i - 2])); return m; };
        const auto ref = std::max (d2 (steady, (size_t) (0.3 * sr), steady.size()), d2 (sw, (size_t) (0.3 * sr), (size_t) tog));
        const auto at = d2 (sw, (size_t) tog - 64, (size_t) tog + (size_t) (0.05 * sr));
        bool fin = true; for (auto v : steady) fin = fin && std::isfinite (v);
        check (fin && at <= 1.05 * ref, mode ? "POWER on toggle (Vintage) click-free on Rev3.9 Red v2 (2nd diff re steady)" : "POWER on toggle (Modern) click-free on Rev3.9 Red v2 (2nd diff re steady)", at / ref);
    }

    // 5. Bass throw at Treble 7.5 (Boost on): Bass 2 -> 8 low-band delta >= Rev3.7.2
    {
        auto withBass = [&] (float b) { return [=] (juce::AudioProcessor& p) { rect (0, 0, 0) (p); setP (p, "pre_bass", b); }; };
        const auto d372 = lowRmsDb (render (true, withBass (8))) - lowRmsDb (render (true, withBass (2)));
        const auto d39  = lowRmsDb (render (false, withBass (8))) - lowRmsDb (render (false, withBass (2)));
        std::printf ("rev39: Bass 2->8 <150 Hz delta: Rev3.7.2 %.2f dB, Rev3.9 %.2f dB\n", d372, d39);
        check (d39 >= d372, "Bass 2->8 throw at Treble 7.5 >= Rev3.7.2 (dB)", d39);
    }
    return fails;
}
