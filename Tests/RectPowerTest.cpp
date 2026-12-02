// Rev3.5 Rectifier power section (Source/dsp/RectPower.h, docs/rectifier-power.md):
// parameters appended last with ON / 6L6 / Silicon Diode defaults; Rev3.4.1 sessions
// load with it OFF and render bit-identical to the Rev3.4.1 build (fixture
// rect-rev3.4.1-poweroff.f32, captured ONCE from 877eca5 -- never regenerate it from
// feature code); Preamp Out auto-bypasses it; the Tube rectifier sags more and
// recovers more slowly than the Silicon Diode; output stays under the ceiling and
// the switches are click-free.
#include "PluginProcessor.h"
#include "PowerOffRender.h"
#include <cmath>
#include <cstdio>
#include <vector>
#include <algorithm>

namespace
{
using P = JuicyboiAudioProcessor;
int failures = 0;
void check (const juce::String& what, bool ok)
{
    std::printf ("rect-power: %-72s %s\n", what.toRawUTF8(), ok ? "ok" : "FAIL");
    if (! ok) ++failures;
}
void set (P& p, const char* id, float v)
{
    if (auto* a = p.apvts.getParameter (id)) a->setValueNotifyingHost (a->convertTo0to1 (v));
}
float get (P& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); }

struct Run { std::vector<float> y; double minA = 1e9, idleA = 0.0, aAfter = 0.0; };

/** Render the chug riff (PowerOffRender input) through `p`, tracking supply node A. */
Run render (P& p, int bs = 256, int samples = jbtest::poSamples, std::function<void (P&, int)> perBlock = {})
{
    p.setPlayConfigDetails (1, 2, 48000.0, bs);
    p.prepareToPlay (48000.0, bs);
    auto x = jbtest::poInput();
    x.resize ((size_t) samples, 0.0f);
    Run r; r.y.resize ((size_t) samples);
    r.idleA = p.getRectPower().getSupply().nodes (0).a;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> buf (2, bs);
    for (int s = 0, b = 0; s < samples; s += bs, ++b)
    {
        if (perBlock) perBlock (p, b);
        const int n = std::min (bs, samples - s);
        buf.setSize (2, n, false, false, true); buf.clear();
        for (int i = 0; i < n; ++i) buf.setSample (0, i, x[(size_t) (s + i)]);
        p.processBlock (buf, midi);
        for (int i = 0; i < n; ++i) r.y[(size_t) (s + i)] = buf.getSample (0, i);
        r.minA = std::min (r.minA, p.getRectPower().getSupply().nodes (0).a);
    }
    return r;
}
double peak (const std::vector<float>& y) { double m = 0; for (auto v : y) m = std::max (m, (double) std::abs (v)); return m; }
bool finite (const std::vector<float>& y) { for (auto v : y) if (! std::isfinite (v)) return false; return true; }
double maxStep2 (const std::vector<float>& y, size_t a, size_t b)
{
    double m = 0;
    for (size_t i = std::max<size_t> (a, 2); i < b && i < y.size(); ++i)
        m = std::max (m, (double) std::abs (y[i] - 2.0f * y[i - 1] + y[i - 2]));
    return m;
}
} // namespace

int rectPowerValidation()
{
    failures = 0;

    // 1) parameters appended last, defaults ON / 6L6 / Silicon Diode
    {
        P p;
        const auto& ps = p.getParameters();
        auto idAt = [&] (int i) { auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (ps[i]); return w != nullptr ? w->paramID : juce::String(); };
        const int n = ps.size();
        check ("rect_power, rect_power_tubes, rect_rectifier appended last (after PITCH)",
               n > 3 && idAt (n - 3) == "rect_power" && idAt (n - 2) == "rect_power_tubes" && idAt (n - 1) == "rect_rectifier"
                   && idAt (n - 4) == jb::params::ampPitchId (1, (jb::params::PitchSlot) (jb::params::numPitchSlots - 1)));
        auto* tubes = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter ("rect_power_tubes"));
        auto* rect  = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter ("rect_rectifier"));
        check ("fresh instance: POWER on, 6L6, Silicon Diode",
               get (p, "rect_power") > 0.5f && tubes != nullptr && tubes->getIndex() == 0 && tubes->choices[0] == "6L6" && tubes->choices[1] == "EL34"
                   && rect != nullptr && rect->getIndex() == 0 && rect->choices[0] == "Silicon Diode" && rect->choices[1] == "Tube");
    }

    // 2) power-off fixture: bit-identical to the Rev3.4.1 build; old session -> OFF
    {
        juce::MemoryBlock ref;
        const auto bytes = (size_t) jbtest::poConfigs * (size_t) jbtest::poSamples * sizeof (float);
        const bool have = juce::File (juce::String (JUICYBOI_TEST_DIR) + "/rect-rev3.4.1-poweroff.f32").loadFileAsData (ref) && ref.getSize() == bytes;
        bool ident = have;
        float worst = 0.0f;
        for (int c = 0; have && c < jbtest::poConfigs; ++c)
        {
            const auto y = jbtest::poRender (c, JUICYBOI_TEST_DIR);
            const auto* r = static_cast<const float*> (ref.getData()) + (size_t) c * (size_t) jbtest::poSamples;
            ident = ident && (int) y.size() == jbtest::poSamples;
            for (size_t i = 0; ident && i < y.size(); ++i) worst = std::max (worst, std::abs (y[i] - r[i]));
            ident = ident && worst == 0.0f;
        }
        check (juce::String ("POWER off (Red v1/v2, Orange, boosts, GEQ, Preamp Out, old session) == Rev3.4.1 (max err ") + juce::String (worst) + ")", ident);

        P old;
        juce::MemoryBlock mb;
        juce::File (juce::String (JUICYBOI_TEST_DIR) + "/rev3.4.1-state-redv2g7.bin").loadFileAsData (mb);
        old.setStateInformation (mb.getData(), (int) mb.getSize());
        check ("Rev3.4.1 session loads with POWER off, 6L6, Diode (Gain 7 kept)",
               mb.getSize() > 0 && get (old, "rect_power") < 0.5f && get (old, "rect_power_tubes") < 0.5f
                   && get (old, "rect_rectifier") < 0.5f && std::abs (get (old, "pre_gain") - 7.0f) < 1e-4f);

        // a Rev3.5 session keeps its switches
        P a; set (a, "rect_power", 1.0f); set (a, "rect_power_tubes", 1.0f); set (a, "rect_rectifier", 1.0f);
        juce::MemoryBlock st; a.getStateInformation (st);
        P b; set (b, "rect_power", 0.0f); b.setStateInformation (st.getData(), (int) st.getSize());
        P c; juce::MemoryBlock st2; set (c, "rect_power", 0.0f); c.getStateInformation (st2);
        P d; d.setStateInformation (st2.getData(), (int) st2.getSize());
        check ("Rev3.5 sessions restore POWER on/EL34/Tube and POWER off as saved",
               get (b, "rect_power") > 0.5f && get (b, "rect_power_tubes") > 0.5f && get (b, "rect_rectifier") > 0.5f && get (d, "rect_power") < 0.5f);
    }

    // 3) Preamp Out auto-bypasses the power section (bit-identical to POWER off)
    {
        for (int voice = 0; voice < 3; ++voice)
        {
            P on, off;
            for (auto* p : { &on, &off })
            {
                set (*p, "channel", voice == 2 ? 1.0f : 0.0f); set (*p, "red_voice", voice == 1 ? 1.0f : 0.0f);
                set (*p, "preamp_out", 1.0f); set (*p, "pre_gain", 8.0f);
            }
            set (off, "rect_power", 0.0f);
            const auto a = render (on).y, b = render (off).y;
            static const char* vn[] { "Red v1", "Red v2", "Orange" };
            check (juce::String ("Preamp Out: POWER on == POWER off (") + vn[voice] + ")", a == b);
        }
    }

    // 4) POWER on: audible, finite, under the output ceiling; Tube sags more than Diode
    {
        double minA[2] {}, idleA[2] {};
        std::vector<float> ys[2];
        for (int tr = 0; tr < 2; ++tr)
        {
            P p; set (p, "red_voice", 1.0f); set (p, "pre_gain", 9.0f); set (p, "cab_enable", 0.0f);
            set (p, "rect_rectifier", (float) tr);
            auto r = render (p);
            minA[tr] = r.minA; idleA[tr] = p.getRectPower().idleNodes (0, tr).a; ys[tr] = r.y;
        }
        P off; set (off, "red_voice", 1.0f); set (off, "pre_gain", 9.0f); set (off, "cab_enable", 0.0f); set (off, "rect_power", 0.0f);
        const auto yo = render (off).y;
        double diff = 0; for (size_t i = 0; i < yo.size(); ++i) diff = std::max (diff, (double) std::abs (yo[i] - ys[0][i]));
        std::printf ("rect-power: node A idle/min  Diode %.1f/%.1f V  Tube %.1f/%.1f V\n", idleA[0], minA[0], idleA[1], minA[1]);
        check ("POWER on changes the Rectifier output; finite", diff > 1e-3 && finite (ys[0]) && finite (ys[1]));
        check ("Silicon Diode idles 460 V (sheet node A); Tube idles lower (5U4 drop)", std::abs (idleA[0] - 460.0) < 1.0 && idleA[1] < idleA[0] - 10.0);
        check ("Tube rectifier sags more than Silicon Diode on the riff", (idleA[1] - minA[1]) > 1.2 * (idleA[0] - minA[0]) && idleA[0] - minA[0] > 2.0);

        // hot input, max gain, Master full, EL34 + Tube: stays under the ceiling
        bool under = true; double pk = 0;
        for (int tube = 0; tube < 2; ++tube)
            for (int voice = 0; voice < 3; ++voice)
            {
                P p; set (p, "channel", voice == 2 ? 1.0f : 0.0f); set (p, "red_voice", voice == 1 ? 1.0f : 0.0f);
                set (p, "pre_gain", 10.0f); set (p, "pre_bass", 10.0f); set (p, "pre_presence", 10.0f);
                set (p, "master", 10.0f); set (p, "input_trim", 12.0f); set (p, "cab_enable", 0.0f);
                set (p, "rect_power_tubes", (float) tube); set (p, "rect_rectifier", (float) tube);
                const auto y = render (p).y; pk = std::max (pk, peak (y));
                under = under && finite (y) && peak (y) <= 0.9661;
            }
        check (juce::String ("POWER on, Gain/Bass/Presence/Master max, hot input: peak ") + juce::String (pk, 3) + " <= ceiling 0.966", under);
    }

    // 5) switching POWER / tubes / rectifier mid-riff is click-free (25 ms fades)
    {
        auto runToggle = [] (const char* id, bool toggle)
        {
            P p; set (p, "red_voice", 1.0f); set (p, "pre_gain", 7.0f); set (p, "cab_enable", 0.0f); set (p, "gate_enable", 0.0f);
            return render (p, 256, jbtest::poSamples, [id, toggle] (P& q, int b)
            {
                if (toggle && b == 40) { auto* a = q.apvts.getParameter (id); a->setValueNotifyingHost (a->getValue() > 0.5f ? 0.0f : 1.0f); }
            }).y;
        };
        const auto base = runToggle ("rect_power", false);
        const auto ref2 = maxStep2 (base, 0, base.size());
        for (auto* id : { "rect_power", "rect_power_tubes", "rect_rectifier" })
        {
            const auto y = runToggle (id, true);
            const auto s2 = maxStep2 (y, 40 * 256, 40 * 256 + 4800);
            check (juce::String ("toggle ") + id + " mid-riff: max 2nd difference " + juce::String (s2, 4) + " <= 1.5x riff's own " + juce::String (ref2, 4),
                   finite (y) && s2 <= 1.5 * ref2);
        }
    }

    // 6) block size / host chunking invariance with POWER on
    {
        P a, b;
        for (auto* p : { &a, &b }) { set (*p, "red_voice", 1.0f); set (*p, "pre_gain", 8.0f); }
        const auto ya = render (a, 256).y, yb = render (b, 64).y;
        double e = 0; for (size_t i = 0; i < ya.size(); ++i) e = std::max (e, (double) std::abs (ya[i] - yb[i]));
        check (juce::String ("POWER on: block 256 vs 64 identical (err ") + juce::String (e) + ")", e < 1e-6);
    }

    std::printf ("rect-power: %s\n", failures == 0 ? "ALL OK" : "FAILURES");
    return failures;
}
