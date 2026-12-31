// Rev3.10 (docs/rev3.10-rect-real-clip.md): calibrated against a real Multi-Watt
// Triple Rectifier preamp out (CH 3 Modern, Boost OFF & ON with real Maxon OD808).
// Checks: Preamp Out DC offset near 0, pos/neg asymmetry within +/-1.5 dB (Preamp
// Out and Full Amp), 20 ms dynamic spread opened vs Rev3.9, Orange & 5150 bit-
// identical to Rev3.9 with Boost OFF, OD-808 Level 10 calibrated (makeup = 1.0),
// Full Amp <-> Preamp Out & POWER toggles click-free and finite.
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "dsp/Od808Stage.h"
#include "LevelTaper.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <vector>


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
    const double t = (double) n / sr, step = 60.0 / 140.0 / 2.0;
    const int k = (int) (t / step);
    const double u = t - k * step;
    // Alternate louder chugs and softer decays, and alternate beat polarity so the
    // input envelope itself is polarity-symmetric (measuring amp asymmetry, not phase bias).
    const double amp = ((k % 2 == 0) ? 0.30 : 0.12) * ((k & 2) ? -1.0 : 1.0);
    double s = 0.0;
    for (int h = 1; h <= 10; ++h)
        s += std::pow ((double) h, -1.1) * std::exp (-u * (8.0 + 3.0 * h))
             * std::sin (6.283185307 * 82.41 * h * u + 1.13 * h * h);
    return amp * s * std::min (1.0, u / 0.001);
}

std::vector<float> render (bool useRev39, const std::function<void (juce::AudioProcessor&)>& set, double seconds = 2.0,
                           const std::function<void (juce::AudioProcessor&, long)>& atBlock = {})
{
    const bool prev372 = JuicyboiAudioProcessor::rev372RedVoicing.load();
    const bool prev39  = JuicyboiAudioProcessor::rev39RedVoicing.load();
    const bool prev310 = JuicyboiAudioProcessor::rev310RedVoicing.load();
    const bool prevOd  = jb::dsp::Od808Stage::legacyMakeup.load();
    const bool prevOd3 = jb::dsp::Od808Stage::rev310Calibration.load();
    JuicyboiAudioProcessor::rev372RedVoicing = false;
    JuicyboiAudioProcessor::rev39RedVoicing  = useRev39;
    JuicyboiAudioProcessor::rev310RedVoicing = ! useRev39;
    jb::dsp::Od808Stage::legacyMakeup        = useRev39;
    jb::dsp::Od808Stage::rev310Calibration   = ! useRev39;

    std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
    p->setPlayConfigDetails (1, 2, sr, bs);
    setP (*p, "cab_enable", 0.0f);
    setP (*p, "m5150_cab_enable", 0.0f);
    set (*p);
    p->prepareToPlay (sr, bs);
    p->reset();

    juce::AudioBuffer<float> buf (2, bs);
    juce::MidiBuffer midi;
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

    JuicyboiAudioProcessor::rev372RedVoicing = prev372;
    JuicyboiAudioProcessor::rev39RedVoicing  = prev39;
    JuicyboiAudioProcessor::rev310RedVoicing = prev310;
    jb::dsp::Od808Stage::legacyMakeup        = prevOd;
    jb::dsp::Od808Stage::rev310Calibration   = prevOd3;
    return out;
}

double maxDiff (const std::vector<float>& a, const std::vector<float>& b)
{
    double m = 0.0;
    for (size_t i = 0; i < a.size(); ++i) m = std::max (m, (double) std::abs (a[i] - b[i]));
    return m;
}

struct Stats { double rms = 0, pkPos = 0, pkNeg = 0, asymDb = 0, dcRatio = 0, spreadDb = 0; bool finite = true; };

Stats measure (const std::vector<float>& x, double skipSec = 0.3)
{
    Stats st;
    const size_t start = (size_t) (skipSec * sr);
    double sum = 0.0, sum2 = 0.0;
    for (size_t i = start; i < x.size(); ++i)
    {
        const double v = x[i];
        st.finite = st.finite && std::isfinite (v);
        sum += v; sum2 += v * v;
        if (v > st.pkPos) st.pkPos = v;
        if (-v > st.pkNeg) st.pkNeg = -v;
    }
    const double n = (double) (x.size() - start);
    st.rms = std::sqrt (sum2 / n);
    st.dcRatio = std::abs (sum / n) / (st.rms + 1e-12);
    st.asymDb = 20.0 * std::log10 ((st.pkPos + 1e-12) / (st.pkNeg + 1e-12));

    const size_t win = (size_t) (0.020 * sr);
    std::vector<double> fr;
    for (size_t i = start; i + win <= x.size(); i += win)
    {
        double e = 0.0;
        for (size_t j = 0; j < win; ++j) e += (double) x[i + j] * (double) x[i + j];
        fr.push_back (10.0 * std::log10 (e / (double) win + 1e-20));
    }
    std::sort (fr.begin(), fr.end());
    const auto p5  = fr[(size_t) (0.05 * (double) (fr.size() - 1))];
    const auto p95 = fr[(size_t) (0.95 * (double) (fr.size() - 1))];
    st.spreadDb = p95 - p5;
    return st;
}
} // namespace

int rev310Test()
{
    int fails = 0;
    auto check = [&fails] (bool ok, const char* what, double v)
    {
        std::printf ("rev310: %-72s %10.4g %s\n", what, v, ok ? "ok" : "FAIL");
        if (! ok) ++fails;
    };

    auto rectPre = [] (int boostOn) { return [=] (juce::AudioProcessor& p) {
        setP (p, "preamp_model", 0); setP (p, "channel", 0); setP (p, "red_voice", 1);
        setP (p, "pre_gain", 8.0f); setP (p, "pre_bass", 6.5f); setP (p, "pre_mid", 4.5f); setP (p, "pre_treble", 5.75f);
        setP (p, "preamp_out", 1.0f); setP (p, "rect_power", 0.0f);
        setP (p, "od_enable", (float) boostOn); setP (p, "od_type", 0.0f);
        setP (p, "od_drive", 0.0f); setP (p, "od_tone", 5.0f); setP (p, "od_level", 10.0f);
    }; };
    auto rectFull = [] (int boostOn) { return [=] (juce::AudioProcessor& p) {
        setP (p, "preamp_model", 0); setP (p, "channel", 0); setP (p, "red_voice", 1);
        setP (p, "pre_gain", 8.0f); setP (p, "pre_bass", 6.5f); setP (p, "pre_mid", 4.5f); setP (p, "pre_treble", 5.75f);
        setP (p, "preamp_out", 0.0f); setP (p, "rect_power", 0.0f);
        setP (p, "od_enable", (float) boostOn); setP (p, "od_type", 0.0f);
        setP (p, "od_drive", 0.0f); setP (p, "od_tone", 5.0f); setP (p, "od_level", 10.0f);
    }; };

    // 1. Preamp Out (Boost OFF & ON): DC offset near 0, symmetry within +/-1.5 dB, dynamic spread opened vs Rev3.9
    const auto r39Off  = render (true,  rectPre (0));
    const auto r310Off = render (false, rectPre (0));
    const auto r310On  = render (false, rectPre (1));
    const auto s39Off  = measure (r39Off);
    const auto s310Off = measure (r310Off);
    const auto s310On  = measure (r310On);

    check (s310Off.finite && s310Off.dcRatio < 0.01, "Red v2 Preamp Out (Boost OFF) |DC/RMS| < 0.01", s310Off.dcRatio);
    check (s310On.finite  && s310On.dcRatio  < 0.01, "Red v2 Preamp Out (Boost ON)  |DC/RMS| < 0.01", s310On.dcRatio);
    check (std::abs (s310Off.asymDb) <= 1.5, "Red v2 Preamp Out (Boost OFF) |asymmetry| <= 1.5 dB", s310Off.asymDb);
    check (std::abs (s310On.asymDb)  <= 1.5, "Red v2 Preamp Out (Boost ON)  |asymmetry| <= 1.5 dB", s310On.asymDb);
    check (s310Off.spreadDb > s39Off.spreadDb + 1.0, "Red v2 Preamp Out 20 ms spread opened vs Rev3.9 (dB)", s310Off.spreadDb);

    // 2. Full Amp (Boost OFF): asymmetry softened within +/-1.0 dB, finite, under ceiling
    const auto r310Full = render (false, rectFull (0));
    const auto s310Full = measure (r310Full);
    const double pkFull = std::max (s310Full.pkPos, s310Full.pkNeg);
    check (s310Full.finite && std::abs (s310Full.asymDb) <= 1.0, "Red v2 Full Amp (Boost OFF) |asymmetry| <= 1.0 dB", s310Full.asymDb);
    check (pkFull <= 0.9661, "Red v2 Full Amp finite, peak <= 0.966 ceiling", pkFull);

    // 3. Orange & 5150 bit-identical to Rev3.9 with Boost OFF
    auto orangeOff = [] (int pw, int mode) { return [=] (juce::AudioProcessor& p) {
        setP (p, "preamp_model", 0); setP (p, "channel", 1); setP (p, "pre_gain", 7); setP (p, "od_enable", 0);
        setP (p, "rect_power", (float) pw); setP (p, "rect_mode", (float) mode);
    }; };
    auto amp5Off = [] (int lead) { return [=] (juce::AudioProcessor& p) {
        setP (p, "preamp_model", 1); setP (p, "m5150_channel", (float) lead); setP (p, "m5150_od_enable", 0);
        setP (p, "m5150_lead_pre", 7); setP (p, "m5150_rhythm_pre", 7);
    }; };
    check (maxDiff (render (true, orangeOff (0, 0)), render (false, orangeOff (0, 0))) == 0.0, "Orange POWER off (Boost OFF) bit-identical to Rev3.9", 0);
    check (maxDiff (render (true, orangeOff (1, 1)), render (false, orangeOff (1, 1))) == 0.0, "Orange POWER on (Boost OFF) bit-identical to Rev3.9", 0);
    check (maxDiff (render (true, amp5Off (1)), render (false, amp5Off (1))) == 0.0, "5150 Lead (Boost OFF) bit-identical to Rev3.9", 0);
    check (maxDiff (render (true, amp5Off (0)), render (false, amp5Off (0))) == 0.0, "5150 Rhythm (Boost OFF) bit-identical to Rev3.9", 0);

    // 4. OD-808 Level 10 calibrated to real physical Maxon OD808 (makeup == 1.0, finite)
    {
        const bool prevOd = jb::dsp::Od808Stage::legacyMakeup.exchange (false);
        const bool prev310 = jb::dsp::Od808Stage::rev310Calibration.exchange (true);
        jb::dsp::Od808Stage od;
        od.prepare (192000.0);
        od.setParameters (0.0f, 0.5f, jb::taper::boostLevelKnobToGain (10.0f));
        od.snap();
        double pk = 0.0; bool fin = true;
        for (int i = 0; i < 48000; ++i)
        {
            od.beginFrame();
            const float y = od.process (0.25f * (float) std::sin (6.283185307 * 1000.0 * i / 192000.0), 0);
            fin = fin && std::isfinite (y);
            pk = std::max (pk, (double) std::abs (y));
        }
        jb::dsp::Od808Stage::rev310Calibration = prev310;
        jb::dsp::Od808Stage::legacyMakeup = prevOd;
        check (std::abs (jb::dsp::Od808Stage::rev310Makeup - 1.0) < 1e-6 && fin && pk > 0.35 && pk < 0.85,
               "OD-808 Drive 0 / Tone 5 / Level 10 physical diode ceiling (V peak)", pk);
    }

    // 5. Full Amp -> Preamp Out switch click-free on Rev3.10 Red v2
    {
        const long tog = (long) (0.8 * sr);
        const auto sw = render (false, rectFull (0), 1.5, [tog] (juce::AudioProcessor& p, long t) {
            if (t == (tog / bs) * bs) setP (p, "preamp_out", 1.0f);
        });
        auto d2 = [] (const std::vector<float>& x, size_t a, size_t b) {
            double m = 0;
            for (size_t i = a + 2; i < b; ++i) m = std::max (m, (double) std::abs (x[i] - 2.0f * x[i - 1] + x[i - 2]));
            return m;
        };
        const double ref = std::max (d2 (sw, (size_t) (0.3 * sr), (size_t) tog), d2 (sw, (size_t) (1.1 * sr), sw.size()));
        const double at  = d2 (sw, (size_t) tog - 64, (size_t) tog + (size_t) (0.05 * sr));
        check (at <= 1.25 * ref + 1e-4, "Full Amp -> Preamp Out switch click-free on Rev3.10 Red v2 (ratio)", at / (ref + 1e-12));
    }

    return fails;
}
