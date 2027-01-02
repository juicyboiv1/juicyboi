// Rev3.5 Rectifier power section (Source/dsp/RectPower.h, docs/rectifier-power.md):
// parameters appended last with OFF (Rev3.6; ON in Rev3.5.x) / 6L6 / Modern defaults (Rev3.5.1: Modern = no power-amp
// NFB, Vintage = NFB; the rectifier is locked to the Silicon Diode and the Rev3.5.0
// rect_rectifier parameter is ignored); Rev3.4.1 sessions load with it OFF and render
// bit-identical to the Rev3.4.1 build (fixture rect-rev3.4.1-poweroff.f32, captured ONCE
// from 877eca5 -- never regenerate it from feature code); Rev3.5.0 sessions load as
// Vintage; Rev3.6: every pre-3.6 session loads with POWER off and, with it off, the
// Rectifier nulls against the Rev2.4 build (rect-rev2.4-poweroff.f32, captured ONCE from
// b49d7e0 with tools/rectpower/capture_poweroff.cpp); Preamp Out auto-bypasses it; Modern differs from Vintage (bigger 4x12 bump,
// open-loop clipping); output stays under the ceiling and the switches are click-free.
#include "PluginProcessor.h"
#include "PowerOffRender.h"
#include <cmath>
#include <string>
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
    struct LegacyOff { bool was = JuicyboiAudioProcessor::legacyRedVoice.exchange (false); ~LegacyOff() { JuicyboiAudioProcessor::legacyRedVoice = was; } } legacyOff;

    // 1) parameters appended last, defaults OFF (Rev3.6) / 6L6 / Modern
    {
        P p;
        const auto& ps = p.getParameters();
        auto idAt = [&] (int i) { auto* w = dynamic_cast<juce::AudioProcessorParameterWithID*> (ps[i]); return w != nullptr ? w->paramID : juce::String(); };
        const int n = ps.size();
        check ("rect_power, rect_power_tubes, rect_rectifier (legacy), rect_mode appended after PITCH (followed by Rev3.11 m5150_input, Rev3.13 rect_voicing, Rev3.14 m5150_voicing)",
               n > 7 && idAt (n - 7) == "rect_power" && idAt (n - 6) == "rect_power_tubes" && idAt (n - 5) == "rect_rectifier" && idAt (n - 4) == "rect_mode"
                   && idAt (n - 3) == "m5150_input" && idAt (n - 2) == "rect_voicing" && idAt (n - 1) == "m5150_voicing"
                   && idAt (n - 8) == jb::params::ampPitchId (1, (jb::params::PitchSlot) (jb::params::numPitchSlots - 1)));
        auto* tubes = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter ("rect_power_tubes"));
        auto* mode  = dynamic_cast<juce::AudioParameterChoice*> (p.apvts.getParameter ("rect_mode"));
        check ("fresh instance: POWER off (Rev3.6), 6L6, Modern (no NFB)",
               get (p, "rect_power") < 0.5f && tubes != nullptr && tubes->getIndex() == 0 && tubes->choices[0] == "6L6" && tubes->choices[1] == "EL34"
                   && mode != nullptr && mode->getIndex() == 0 && mode->choices[0] == "Modern" && mode->choices[1] == "Vintage");
        check ("legacy rect_rectifier is not automatable and no control is needed",
               p.apvts.getParameter ("rect_rectifier") != nullptr && ! p.apvts.getParameter ("rect_rectifier")->isAutomatable());
    }

    // 2) Rev3.6 power-off: the Rectifier is the Rev2.4 amp again. rect-rev2.4-poweroff.f32
    //    holds the same seven scenarios rendered ONCE by the Rev2.4 build (b49d7e0). The
    //    scenarios that only use Rev2.4 features (0 Red v2 defaults, 2 Red v1 with the
    //    legacy hook, 5 Red v2 Gain 10 / Presence 8, 6 a Rev3.4.1 session) must null.
    //    1 and 3 use the Boost (Rev3.1 tone stage) and 3 the GEQ-7 circuit (Rev3.2), kept
    //    on purpose: within 1 dB (Boost) / 2 dB (Boost + GEQ-7). 4 is Preamp Out (not in Rev2.4): not compared here
    //    (PreampOutTest). rect-rev3.4.1-poweroff.f32 (solved triodes) is printed for reference.
    //    Rev3.7 (docs/rect-tight.md): these nulls run on the Rev3.6 Red v2 voicing
    //    (rev36RedVoicing hook); section 2b checks the Rev3.7 default.
    {
        struct Rev36Red { bool was = JuicyboiAudioProcessor::rev36RedVoicing.exchange (true); ~Rev36Red() { JuicyboiAudioProcessor::rev36RedVoicing = was; } } rev36Red;
        juce::MemoryBlock ref, ref341;
        const auto bytes = (size_t) jbtest::poConfigs * (size_t) jbtest::poSamples * sizeof (float);
        const bool have = juce::File (juce::String (JUICYBOI_TEST_DIR) + "/rect-rev2.4-poweroff.f32").loadFileAsData (ref) && ref.getSize() == bytes
                          && juce::File (juce::String (JUICYBOI_TEST_DIR) + "/rect-rev3.4.1-poweroff.f32").loadFileAsData (ref341) && ref341.getSize() == bytes;
        auto refOf = [&] (const juce::MemoryBlock& m, int c) { return static_cast<const float*> (m.getData()) + (size_t) c * (size_t) jbtest::poSamples; };
        auto maxErr = [&] (const std::vector<float>& y, const float* r)
        {
            float w = (int) y.size() == jbtest::poSamples ? 0.0f : 1e9f;
            for (size_t i = 0; w < 1e9f && i < y.size(); ++i) w = std::max (w, std::abs (y[i] - r[i]));
            return w;
        };
        auto levelDb = [&] (const std::vector<float>& y, const float* r)
        {
            double a = 0, b = 0;
            for (size_t i = 0; i < y.size(); ++i) { a += (double) y[i] * y[i]; b += (double) r[i] * r[i]; }
            return 10.0 * std::log10 ((a + 1e-30) / (b + 1e-30));
        };
        bool nullOk = have, levelOk = have;
        for (int c = 0; have && c < jbtest::poConfigs; ++c)
        {
            if (c == 4) continue;
            JuicyboiAudioProcessor::legacyRedVoice = c == 2; // Rev2.4 rendered Red v1 there
            const auto y = jbtest::poRender (c, JUICYBOI_TEST_DIR);
            JuicyboiAudioProcessor::legacyRedVoice = false;
            const auto e = maxErr (y, refOf (ref, c));
            const auto d = levelDb (y, refOf (ref, c));
            std::printf ("rect-power: POWER off scenario %d vs Rev2.4: max err %.3g, level %+.2f dB (vs Rev3.4.1 solved triodes %+.2f dB)\n",
                         c, (double) e, d, levelDb (y, refOf (ref341, c)));
            // 1: Boost tone stage (Rev3.1) within 1 dB; 3 adds the GEQ-7 circuit (Rev3.2: broad
            // bands, ~0.5 dB flat loss, so a -4 dB 800 Hz cut reads ~-1.4 dB): within 2 dB
            if (c == 1 || c == 3) levelOk = levelOk && std::abs (d) < (c == 3 ? 2.0 : 1.0);
            else nullOk = nullOk && e < 1.0e-5f;
        }
        check ("POWER off: Red v2 / Red v1 (hook) / Gain 10 / Rev3.4.1 session null vs Rev2.4", nullOk);
        check ("POWER off: Boost within 1 dB, Boost+GEQ-7 within 2 dB of Rev2.4", levelOk);
        const auto v1 = jbtest::poRender (2, JUICYBOI_TEST_DIR), v2 = jbtest::poRender (2, JUICYBOI_TEST_DIR, true);
        check ("Red v1 sessions (red_voice = v1) render as Red v2", have && v1 == v2 && maxErr (v1, refOf (ref, 2)) > 1e-3f);

        P old;
        juce::MemoryBlock mb;
        juce::File (juce::String (JUICYBOI_TEST_DIR) + "/rev3.4.1-state-redv2g7.bin").loadFileAsData (mb);
        old.setStateInformation (mb.getData(), (int) mb.getSize());
        check ("Rev3.4.1 session loads with POWER off, 6L6, Modern (Gain 7 kept)",
               mb.getSize() > 0 && get (old, "rect_power") < 0.5f && get (old, "rect_power_tubes") < 0.5f
                   && get (old, "rect_mode") < 0.5f && std::abs (get (old, "pre_gain") - 7.0f) < 1e-4f);

        // a Rev3.6 session keeps its switches
        P a; set (a, "rect_power", 1.0f); set (a, "rect_power_tubes", 1.0f); set (a, "rect_mode", 1.0f);
        juce::MemoryBlock st; a.getStateInformation (st);
        P b; set (b, "rect_power", 0.0f); set (b, "rect_mode", 0.0f); b.setStateInformation (st.getData(), (int) st.getSize());
        P c; juce::MemoryBlock st2; set (c, "rect_power", 0.0f); set (c, "rect_mode", 1.0f); c.getStateInformation (st2);
        P d; d.setStateInformation (st2.getData(), (int) st2.getSize());
        check ("Rev3.6 sessions restore POWER on/EL34/Vintage and POWER off/Vintage as saved",
               get (b, "rect_power") > 0.5f && get (b, "rect_power_tubes") > 0.5f && get (b, "rect_mode") > 0.5f
                   && get (d, "rect_power") < 0.5f && get (d, "rect_mode") > 0.5f);

        // Rev3.5.x sessions (no jb_tone_revision): POWER on was the default there. Rev3.6
        // loads them with POWER off (the restored Rev2.4 tone); tubes / mode stay as saved.
        auto xml = juce::AudioProcessor::getXmlFromBinary (st.getData(), (int) st.getSize());
        if (xml != nullptr) xml->removeAttribute (JuicyboiAudioProcessor::toneRevisionKey);
        juce::MemoryBlock st351;
        if (xml != nullptr) juce::AudioProcessor::copyXmlToBinary (*xml, st351);
        P f; f.setStateInformation (st351.getData(), (int) st351.getSize());
        check ("Rev3.5.1 session (POWER on, EL34, Vintage) loads POWER off, EL34, Vintage",
               xml != nullptr && get (f, "rect_power") < 0.5f && get (f, "rect_power_tubes") > 0.5f && get (f, "rect_mode") > 0.5f);
        // a Rev3.5.0 session: power section on, Tube rectifier, no rect_mode in the state
        bool removed = false;
        if (xml != nullptr)
            for (auto* e : xml->getChildIterator())
                if (e->getStringAttribute ("id") == "rect_mode") { xml->removeChildElement (e, true); removed = true; break; }
        juce::MemoryBlock st350;
        if (xml != nullptr) juce::AudioProcessor::copyXmlToBinary (*xml, st350);
        P e; set (e, "rect_mode", 0.0f); e.setStateInformation (st350.getData(), (int) st350.getSize());
        check ("Rev3.5.0 session (power on, no rect_mode) loads as Vintage with POWER off (Rev3.6)",
               removed && get (e, "rect_power") < 0.5f && get (e, "rect_mode") > 0.5f);
        // a saved Rev3.6 state carries the tone revision (no second reset on reload)
        P g; set (g, "rect_power", 1.0f); juce::MemoryBlock st36; g.getStateInformation (st36);
        P h; h.setStateInformation (st36.getData(), (int) st36.getSize());
        juce::MemoryBlock st36b; h.getStateInformation (st36b);
        auto x36 = juce::AudioProcessor::getXmlFromBinary (st36b.getData(), (int) st36b.getSize());
        check ("Rev3.6 state keeps POWER on through save/load and stores jb_tone_revision 36",
               get (h, "rect_power") > 0.5f && x36 != nullptr && x36->getIntAttribute (JuicyboiAudioProcessor::toneRevisionKey) == JuicyboiAudioProcessor::toneRevision);
    }

    // 2b) Rev3.7 default (docs/rect-tight.md): POWER-off Red v2 scenarios (0 defaults, 5 Gain 10 /
    //     Presence 8, 6 Rev3.4.1 session) change on purpose and stay within 1.5 dB of Rev2.4
    //     (level-matched on riffs; these fixtures are low-E sines, and the Rev3.7 cathode/V1A shelves
    //     take 0.8-1.4 dB of them, so the window is 1.5 dB); Red v1 (2, legacy hook) is untouched.
    {
        juce::MemoryBlock ref;
        const auto bytes = (size_t) jbtest::poConfigs * (size_t) jbtest::poSamples * sizeof (float);
        const bool have = juce::File (juce::String (JUICYBOI_TEST_DIR) + "/rect-rev2.4-poweroff.f32").loadFileAsData (ref) && ref.getSize() == bytes;
        bool ok = have;
        for (int c : { 0, 2, 5, 6 })
        {
            if (! have) break;
            const auto* r = static_cast<const float*> (ref.getData()) + (size_t) c * (size_t) jbtest::poSamples;
            JuicyboiAudioProcessor::legacyRedVoice = c == 2;
            const auto y = jbtest::poRender (c, JUICYBOI_TEST_DIR);
            JuicyboiAudioProcessor::legacyRedVoice = false;
            double a = 0, b = 0; float e = 0.0f; bool fin = (int) y.size() == jbtest::poSamples;
            for (size_t i = 0; fin && i < y.size(); ++i) { fin = std::isfinite (y[i]); a += (double) y[i] * y[i]; b += (double) r[i] * r[i]; e = std::max (e, std::abs (y[i] - r[i])); }
            const auto d = 10.0 * std::log10 ((a + 1e-30) / (b + 1e-30));
            std::printf ("rect-power: Rev3.7 POWER off scenario %d vs Rev2.4: max err %.3g, level %+.2f dB\n", c, (double) e, d);
            ok = ok && fin && (c == 2 ? e < 1.0e-5f : (e > 1.0e-3f && std::abs (d) < 1.5));
        }
        check ("Rev3.7 POWER off: Red v2 changed within 1.5 dB of Rev2.4, Red v1 (hook) still nulls", ok);
    }

    // 3) Preamp Out auto-bypasses the power section (bit-identical to POWER off)
    {
        for (int voice = 0; voice < 2; ++voice)
        {
            P on, off;
            for (auto* p : { &on, &off })
            {
                set (*p, "channel", voice == 1 ? 1.0f : 0.0f);
                set (*p, "preamp_out", 1.0f); set (*p, "pre_gain", 8.0f);
            }
            set (on, "rect_power", 1.0f); set (off, "rect_power", 0.0f);
            const auto a = render (on).y, b = render (off).y;
            static const char* vn[] { "Red", "Orange" };
            check (juce::String ("Preamp Out: POWER on == POWER off (") + vn[voice] + ")", a == b);
        }
    }

    // 4) POWER on: audible, finite, under the output ceiling; Modern vs Vintage; Diode locked
    {
        std::vector<float> ys[2];
        double zo[2] {}, sag[2] {}, idleA = 0.0;
        for (int m = 0; m < 2; ++m)
        {
            P p; set (p, "red_voice", 1.0f); set (p, "pre_gain", 9.0f); set (p, "cab_enable", 0.0f);
            set (p, "rect_power", 1.0f); set (p, "rect_mode", (float) m);
            auto r = render (p);
            ys[m] = r.y; zo[m] = p.getRectPower().outputImpedance(); sag[m] = r.idleA - r.minA;
            idleA = p.getRectPower().idleNodes (0, 0).a;
        }
        P off; set (off, "red_voice", 1.0f); set (off, "pre_gain", 9.0f); set (off, "cab_enable", 0.0f); set (off, "rect_power", 0.0f);
        const auto yo = render (off).y;
        double dOff = 0, dMode = 0;
        for (size_t i = 0; i < yo.size(); ++i) { dOff = std::max (dOff, (double) std::abs (yo[i] - ys[0][i])); dMode = std::max (dMode, (double) std::abs (ys[1][i] - ys[0][i])); }
        std::printf ("rect-power: Zo Modern %.1f / Vintage %.1f ohm; node A idle %.1f V, riff sag Modern %.1f / Vintage %.1f V\n", zo[0], zo[1], idleA, sag[0], sag[1]);
        check ("POWER on changes the Rectifier output; finite", dOff > 1e-3 && finite (ys[0]) && finite (ys[1]));
        check ("Modern (no NFB) and Vintage (NFB) render differently", dMode > 1e-3);
        check ("Modern output impedance is >2x Vintage's (no NFB damping; bigger 4x12 bump)", zo[0] > 2.0 * zo[1] && zo[1] > 10.0);
        check ("Silicon Diode idles 460 V (sheet node A) and sags on the riff", std::abs (idleA - 460.0) < 1.0 && sag[0] > 2.0 && sag[1] > 2.0);

        // the Rev3.5.0 Tube rectifier choice is ignored (locked to the Silicon Diode): bit-identical
        P t; set (t, "red_voice", 1.0f); set (t, "pre_gain", 9.0f); set (t, "cab_enable", 0.0f); set (t, "rect_power", 1.0f); set (t, "rect_rectifier", 1.0f);
        check ("rect_rectifier = Tube is ignored (identical to Silicon Diode)", render (t).y == ys[0]);

        // hot input, max gain, Master full, both tubes and modes: stays under the ceiling
        bool under = true; double pk = 0;
        for (int tube = 0; tube < 2; ++tube)
            for (int voice = 0; voice < 2; ++voice)
              for (int mode = 0; mode < 2; ++mode)
            {
                P p; set (p, "channel", voice == 1 ? 1.0f : 0.0f);
                set (p, "pre_gain", 10.0f); set (p, "pre_bass", 10.0f); set (p, "pre_presence", 10.0f);
                set (p, "master", 10.0f); set (p, "input_trim", 12.0f); set (p, "cab_enable", 0.0f);
                set (p, "rect_power", 1.0f); set (p, "rect_power_tubes", (float) tube); set (p, "rect_mode", (float) mode);
                const auto y = render (p).y; pk = std::max (pk, peak (y));
                under = under && finite (y) && peak (y) <= 0.9661;
            }
        check (juce::String ("POWER on, Gain/Bass/Presence/Master max, hot input: peak ") + juce::String (pk, 3) + " <= ceiling 0.966", under);
    }

    // 5) switching POWER / tubes / Modern-Vintage mid-riff is click-free (25 ms fades)
    //    Rev3.7 (docs/rect-tight.md): the reference for the 2nd difference is now the larger of the
    //    two STEADY states (parameter at 0 and at 1) over the same window, 1.5x. The Rev3.7 Red
    //    v2 has more crest, so EL34 vs 6L6 differ more on the same pick attack (a steady EL34 or
    //    6L6 run shows the same value); the fade itself is unchanged. It also still has to stay
    //    within 1.5x the whole-riff maximum for the states that matched before (POWER, mode).
    {
        auto runToggle = [] (const char* id, bool toggle, int initial)
        {
            P p; set (p, "red_voice", 1.0f); set (p, "pre_gain", 7.0f); set (p, "cab_enable", 0.0f); set (p, "gate_enable", 0.0f);
            set (p, "rect_power", 1.0f); // Rev3.6 default is off; toggles start from POWER on
            set (p, id, (float) initial);
            return render (p, 256, jbtest::poSamples, [id, toggle] (P& q, int b)
            {
                if (toggle && b == 40) { auto* a = q.apvts.getParameter (id); a->setValueNotifyingHost (a->getValue() > 0.5f ? 0.0f : 1.0f); }
            }).y;
        };
        const auto base = runToggle ("rect_power", false, 1);
        const auto ref2 = maxStep2 (base, 0, base.size());
        for (auto* id : { "rect_power", "rect_power_tubes", "rect_mode" })
            for (int initial = 1; initial >= (std::string (id) == "rect_power" ? 1 : 0); --initial)
            {
                const auto y = runToggle (id, true, initial);
                const auto s2 = maxStep2 (y, 40 * 256, 40 * 256 + 4800);
                const auto w2 = std::max (maxStep2 (runToggle (id, false, 0), 40 * 256, 40 * 256 + 4800),
                                          maxStep2 (runToggle (id, false, 1), 40 * 256, 40 * 256 + 4800));
                check (juce::String ("toggle ") + id + (initial ? " 1->0" : " 0->1") + " mid-riff: max 2nd difference " + juce::String (s2, 4) + " <= 1.5x max of riff " + juce::String (ref2, 4) + " / steady states " + juce::String (w2, 4),
                       finite (y) && s2 <= 1.5 * std::max (ref2, w2));
            }
    }

    // 6) block size / host chunking invariance with POWER on
    {
        P a, b;
        for (auto* p : { &a, &b }) { set (*p, "red_voice", 1.0f); set (*p, "pre_gain", 8.0f); set (*p, "rect_power", 1.0f); }
        const auto ya = render (a, 256).y, yb = render (b, 64).y;
        double e = 0; for (size_t i = 0; i < ya.size(); ++i) e = std::max (e, (double) std::abs (ya[i] - yb[i]));
        check (juce::String ("POWER on: block 256 vs 64 identical (err ") + juce::String (e) + ")", e < 1e-6);
    }

    std::printf ("rect-power: %s\n", failures == 0 ? "ALL OK" : "FAILURES");
    return failures;
}
