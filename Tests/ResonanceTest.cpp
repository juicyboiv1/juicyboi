#include "PluginProcessor.h"
#include "LeadFixture.h"
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace
{
using Complex = std::complex<double>;
// Independent nodal reference: solve the loaded feedback divider directly
// (VR8||C12 in series with R56, presence branch at the PI-tail node) rather
// than reusing production polynomial/TPT code. Declared nominal reduction,
// NOT amplifier measurements. Returns T(Rp,Rr)/T(10k,0).
Complex loop (double rp, double rr, Complex s)
{
    const auto rf = 39000.0 + (rr > 0.0 ? 1.0 / (1.0 / rr + s * 0.0068e-6) : Complex (0.0));
    const auto z = 1.0 / (1.0 / 4700.0 + 1.0 / (rp + 1.0 / (s * 0.133e-6)));
    const auto beta = z / (rf + z);
    return 20.0 / (1.0 + 20.0 * beta);
}
double vr8 (double knob) { return 1.0e6 * (std::pow (10.0, 2.0 * knob / 10.0) - 1.0) / 99.0; }
double vr9 (double knob) { return 10000.0 * (std::pow (10.0, 2.0 * (1.0 - knob / 10.0)) - 1.0) / 99.0; }
Complex reference (double presenceKnob, double resonanceKnob, double hz)
{
    const Complex s (0.0, 2.0 * jb::dsp::kPi * std::max (hz, 1.0e-9));
    return loop (vr9 (presenceKnob), vr8 (resonanceKnob), s) / loop (10000.0, 0.0, s);
}
Complex referenceResonanceOnly (double presenceKnob, double resonanceKnob, double hz)
{
    const Complex s (0.0, 2.0 * jb::dsp::kPi * std::max (hz, 1.0e-9));
    return loop (vr9 (presenceKnob), vr8 (resonanceKnob), s) / loop (vr9 (presenceKnob), 0.0, s);
}
void set (JuicyboiAudioProcessor& p, const char* id, float v)
{
    auto* param = p.apvts.getParameter (id); param->setValueNotifyingHost (param->convertTo0to1 (v));
}
float get (JuicyboiAudioProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); }
void configure (JuicyboiAudioProcessor& p, float model, float resonance, bool eq)
{
    set (p, "rect_power", 0.0f); // Rev3.5: pre-power-section references
    set (p, "preamp_model", model); set (p, "lead_resonance", resonance); set (p, "lead_presence", 4.0f);
    set (p, "od_enable", 1.0f); set (p, "od_type", 0.0f); set (p, "pre_gain", 9.0f);
    set (p, "eq_enable", eq ? 1.0f : 0.0f); set (p, "eq_100", 5.0f); set (p, "eq_3k2", -4.0f);
    p.setPlayConfigDetails (1, 2, 48000.0, 64); p.prepareToPlay (48000.0, 64);
}
// Measure the production Presence -> Resonance chain at a settled setting.
Complex measure (double fs, float presence, float resonance, double hz)
{
    jb::dsp::LeadPresence pres; pres.setPosition (presence); pres.prepare (fs);
    jb::dsp::LeadResonance res; res.setPosition (resonance); res.prepare (fs, pres.resistance());
    double real = 0.0, imag = 0.0; int count = 0;
    const int n = (int) (2.0 * fs);
    for (int i = 0; i < n; ++i)
    {
        const auto phase = 2.0 * jb::dsp::kPi * hz * (double) i / fs;
        const auto x = (float) (0.01 * std::sin (phase));
        pres.beginFrame(); res.beginFrame (pres.resistance());
        const auto y = res.process (pres.process (x, 0), 0);
        if (i >= n / 2) { real += y * std::sin (phase); imag += y * std::cos (phase); ++count; }
    }
    return { 2.0 * real / (0.01 * count), 2.0 * imag / (0.01 * count) };
}
}

int resonanceValidation()
{
    int failures = 0;
    auto check = [&] (const char* label, bool ok)
    { std::printf ("resonance %-52s %s\n", label, ok ? "ok" : "FAIL"); if (! ok) ++failures; };

    // 1) 54 points (3 rates x 3 knobs x 6 freqs) at Presence 0, plus 36
    //    Presence-interaction points (Presence 5/10 x Resonance 5/10 x 3 rates x 3 freqs).
    double worstComplex = 0.0, worstUnwarpedDb = 0.0; bool finite = true;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        for (float knob : { 0.0f, 5.0f, 10.0f })
            for (double hz : { 20.0, 100.0, 300.0, 1000.0, 3000.0, 10000.0 })
            {
                const auto m = measure (fs, 0.0f, knob, hz);
                const auto warped = fs / jb::dsp::kPi * std::tan (jb::dsp::kPi * hz / fs);
                const auto e = reference (0.0, knob, warped);
                finite = finite && std::isfinite (m.real()) && std::isfinite (m.imag());
                worstComplex = std::max (worstComplex, std::abs (m - e));
                worstUnwarpedDb = std::max (worstUnwarpedDb, std::abs (20.0 * std::log10 (std::abs (m))
                                                                       - 20.0 * std::log10 (std::abs (reference (0.0, knob, hz)))));
                if (std::abs (fs - 48000.0) < 0.1 && (hz < 150.0 || std::abs (hz - 1000.0) < 0.1))
                    std::printf ("Resonance @48k r=%2.0f f=%5.0f: measured=%7.3f dB, nodal BLT=%7.3f dB\n",
                                 (double) knob, hz, 20.0 * std::log10 (std::abs (m)), 20.0 * std::log10 (std::abs (e)));
            }
        for (float presence : { 5.0f, 10.0f })
            for (float knob : { 5.0f, 10.0f })
                for (double hz : { 40.0, 250.0, 4000.0 })
                {
                    const auto m = measure (fs, presence, knob, hz);
                    const auto warped = fs / jb::dsp::kPi * std::tan (jb::dsp::kPi * hz / fs);
                    worstComplex = std::max (worstComplex, std::abs (m - reference (presence, knob, warped)));
                }
    }
    std::printf ("Resonance worst complex error %.9g; unwarped analog magnitude discrepancy %.6f dB\n", worstComplex, worstUnwarpedDb);
    check ("90 measured points vs loaded nodal model (incl. Presence)", finite && worstComplex < 1e-5 && worstUnwarpedDb < 0.1);

    // Reference sanity: monotone LF lift, HF -> unity, no LF lift at 0.
    check ("LF lift rises with knob, HF converges to reference",
           std::abs (reference (0.0, 0.0, 50.0) - Complex (1.0)) < 1e-12
           && std::abs (reference (0.0, 10.0, 50.0)) > std::abs (reference (0.0, 5.0, 50.0))
           && std::abs (reference (0.0, 5.0, 50.0)) > 1.5
           && std::abs (std::abs (reference (0.0, 10.0, 20000.0)) - 1.0) < 0.01);

    // Low-end table for docs: dB relative to 1 kHz, Presence 0.
    std::printf ("Resonance table (dB re 1 kHz, Presence 0):    40     60     80    100    150    250 | 1k abs\n");
    for (float knob : { 0.0f, 5.0f, 10.0f })
    {
        const auto ref1k = 20.0 * std::log10 (std::abs (referenceResonanceOnly (0.0, knob, 1000.0)));
        std::printf ("  Resonance %4.1f (VR8 %8.0f ohm)             ", (double) knob, vr8 (knob));
        for (double hz : { 40.0, 60.0, 80.0, 100.0, 150.0, 250.0 })
            std::printf ("%6.2f ", 20.0 * std::log10 (std::abs (referenceResonanceOnly (0.0, knob, hz))) - ref1k);
        std::printf ("| %+.2f dB\n", ref1k);
    }

    // 2) Exact reference at 0, each rate, including with Presence engaged.
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        bool exact = true;
        for (float presence : { 0.0f, 7.0f })
        {
            jb::dsp::LeadResonance filter; filter.prepare (fs, vr9 (presence));
            for (int i = 0; i < (int) fs; ++i)
            {
                const float x = (float) (0.2 * std::sin (2.0 * jb::dsp::kPi * 61.0 * i / fs) + 0.001 * (i % 7));
                filter.beginFrame (vr9 (presence));
                const auto y = filter.process (x, 0); filter.process (x, 1);
                exact = exact && std::memcmp (&x, &y, sizeof (float)) == 0;
            }
            // Return to 0 after motion: bit-identical again once the slew lands.
            filter.setPosition (10.0f);
            for (int i = 0; i < 4000; ++i) { filter.beginFrame (vr9 (presence)); filter.process (0.1f, 0); }
            filter.setPosition (0.0f);
            for (int i = 0; i < (int) fs; ++i)
            {
                const float x = (float) (0.2 * std::sin (2.0 * jb::dsp::kPi * 61.0 * i / fs));
                filter.beginFrame (vr9 (presence)); const auto y = filter.process (x, 0);
                if (i > (int) (0.031 * fs)) exact = exact && std::memcmp (&x, &y, sizeof (float)) == 0;
            }
        }
        check ("position zero is bit-identical (each rate, Presence 0/7)", exact);

        // 3) Rapid sweeps of both Resonance and Presence.
        jb::dsp::LeadPresence pres; pres.prepare (fs);
        jb::dsp::LeadResonance res; res.prepare (fs, pres.resistance());
        bool ok = true, stereo = true; float peak = 0.0f, maxStep = 0.0f, previous = 0.0f;
        for (int i = 0; i < (int) (2.0 * fs); ++i)
        {
            if (i % 97 == 0) res.setPosition ((float) ((i / 97) % 11));
            if (i % 389 == 0) pres.setPosition ((float) ((i / 389) % 11));
            pres.beginFrame(); res.beginFrame (pres.resistance());
            const float x = (float) (0.01 * std::sin (2.0 * jb::dsp::kPi * 110.0 * i / fs));
            const auto y = res.process (pres.process (x, 0), 0), right = res.process (pres.process (x, 1), 1);
            ok = ok && std::isfinite (y); stereo = stereo && std::abs (y - right) < 1e-7f;
            peak = std::max (peak, std::abs (y)); maxStep = std::max (maxStep, std::abs (y - previous)); previous = y;
        }
        check ("rapid sweeps stay finite/bounded/stereo/smooth", ok && stereo && peak < 0.05f && maxStep < 0.01f);

        // 4) Silence and DC.
        res.setPosition (10.0f); pres.setPosition (0.0f);
        float tail = 0.0f;
        for (int i = 0; i < (int) fs; ++i)
        {
            pres.beginFrame(); res.beginFrame (pres.resistance());
            const auto y = res.process (0.0f, 0); res.process (0.0f, 1);
            if (i > (int) fs / 2) tail = std::max (tail, std::abs (y));
        }
        check ("silence tail decays without residual DC", tail < 1e-8f);
        jb::dsp::LeadResonance fresh; fresh.setPosition (10.0f); fresh.prepare (fs); bool quiet = true;
        float dc = 0.0f;
        for (int i = 0; i < 1000; ++i) { fresh.beginFrame (10000.0); quiet = quiet && std::abs (fresh.process (0.0f, 0)) < 1e-12f; }
        for (int i = 0; i < (int) fs; ++i) { fresh.beginFrame (10000.0); dc = fresh.process (0.1f, 0); }
        check ("fresh silence zero; settled DC gain matches nodal DC", quiet
               && std::abs (dc / 0.1f - (float) std::abs (reference (0.0, 10.0, 1.0e-6))) < 1e-4f);
    }

    // 5) State: sessions without lead_resonance restore 0; new value recalls.
    {
        JuicyboiAudioProcessor p; set (p, "preamp_model", 1.0f); set (p, "lead_resonance", 8.0f); set (p, "lead_presence", 3.0f);
        auto state = p.apvts.copyState(); state.removeChild (state.getChildWithProperty ("id", "lead_resonance"), nullptr);
        juce::MemoryBlock binary; juce::AudioProcessor::copyXmlToBinary (*state.createXml(), binary);
        p.setStateInformation (binary.getData(), (int) binary.getSize());
        check ("62a1239 state migrates to Resonance 0, keeps Presence/model", get (p, "lead_resonance") < 0.01f
               && std::abs (get (p, "lead_presence") - 3.0f) < 0.02f && get (p, "preamp_model") > 0.5f);
        set (p, "lead_resonance", 6.4f); p.getStateInformation (binary);
        JuicyboiAudioProcessor restored; restored.setStateInformation (binary.getData(), (int) binary.getSize());
        check ("Resonance value recalls independently", std::abs (get (restored, "lead_resonance") - 6.4f) < 0.02f
               && std::abs (get (restored, "lead_presence") - 3.0f) < 0.02f);
        JuicyboiAudioProcessor fresh;
        check ("default lead_resonance is 0 (reference)", get (fresh, "lead_resonance") < 1.0e-9f);
    }

    // 6) Model crossfade endpoints + zero Rectifier leakage, EQ on/off.
    for (bool eq : { false, true })
    {
        JuicyboiAudioProcessor mixed, rect, lead, rectZero;
        configure (mixed, 0.0f, 10.0f, eq); configure (rect, 0.0f, 10.0f, eq);
        configure (lead, 1.0f, 10.0f, eq); configure (rectZero, 0.0f, 0.0f, eq);
        mixed.keepAllCascadesWarm = true; // Rev3: blend logic vs warm endpoints
        juce::SmoothedValue<float> blend; blend.reset (48000.0, 0.030); blend.setCurrentAndTargetValue (0.0f);
        juce::MidiBuffer midi; float error = 0.0f, leak = 0.0f, max = 0.0f; bool ok = true;
        for (int b = 0; b < 220; ++b)
        {
            if (b == 40 || b == 53 || b == 100 || b == 170)
            {
                const auto value = b == 40 || b == 100 ? 1.0f : 0.0f;
                set (mixed, "preamp_model", value); blend.setTargetValue (value);
            }
            juce::AudioBuffer<float> x (2, 64); x.clear();
            for (int i = 0; i < 64; ++i) x.setSample (0, i, (float) (0.18 * std::sin (2.0 * jb::dsp::kPi * 82.4 * (b * 64 + i) / 48000.0)));
            auto a = x, c = x, d = x;
            mixed.processBlock (x, midi); rect.processBlock (a, midi); lead.processBlock (c, midi); rectZero.processBlock (d, midi);
            for (int i = 0; i < 64; ++i)
            {
                const auto amount = blend.getNextValue();
                const auto expected = a.getSample (0, i) + amount * (c.getSample (0, i) - a.getSample (0, i));
                ok = ok && std::isfinite (x.getSample (0, i));
                error = std::max (error, std::abs (expected - x.getSample (0, i)));
                leak = std::max (leak, std::abs (a.getSample (0, i) - d.getSample (0, i)));
                max = std::max (max, std::abs (x.getSample (0, i)));
            }
        }
        std::printf ("Resonance switch EQ=%d error %.9g, Rect leakage %.9g peak %.4f\n", eq, (double) error, (double) leak, (double) max);
        check ("model transitions blend correct Resonance endpoints", ok && max < 2.0f && error < 3e-6f);
        check ("Lead Resonance has zero effect on Rectifier", leak < 1e-9f);
    }

    // 7) Whole-processor nulls. Rev3.1: lead-rev3.1.f32 was captured ONCE from the
    //    Rev3.1 build (component-level Boost tone/level) and every configuration must
    //    null against it; the Boost-off configurations (0, 3) must also null exactly
    //    against lead-rev3.f32, and the boosted ones (1, 2, 4) stay within 1 dB of Rev3.
    //    lead-rev3.f32 was captured ONCE from the Rev3 build
    //    (solved triode stages) with the same 5 configurations as the original
    //    62a1239 capture; every configuration must null against it. Rev3 changes
    //    the audio of every configuration on purpose, so lead-rev2.4.f32 (5150,
    //    configs 0-2) and lead-rev2.3.f32 (Rectifier, 3-4; bit-identical in Rev2.4)
    //    are the level references: each configuration within 1.5 dB of Rev2.4.
    {
        const auto perConfig = (size_t) (leadfixture::blocks * leadfixture::blockSize);
        // Rev3.7 (docs/rect-tight.md): Red v2 (config 3) is tighter by default. Every
        // fixture check below runs on the Rev3.6 Red v2 voicing (rev36RedVoicing hook);
        // the Rev3.7 default is checked after them (5150 / Orange bit-identical).
        std::vector<float> all, all37;
        {
            struct G { bool was = JuicyboiAudioProcessor::rev36RedVoicing.exchange (true); ~G() { JuicyboiAudioProcessor::rev36RedVoicing = was; } } g;
            for (int c = 0; c < leadfixture::numConfigs; ++c) { const auto r = leadfixture::render (c); all.insert (all.end(), r.begin(), r.end()); }
        }
        for (int c = 0; c < leadfixture::numConfigs; ++c) { const auto r = leadfixture::render (c); all37.insert (all37.end(), r.begin(), r.end()); }
        const juce::File fx (juce::String (JUICYBOI_TEST_DIR) + "/lead-rev3.f32");
        auto open = [] (const char* name) { return juce::File (juce::String (JUICYBOI_TEST_DIR) + "/" + name).createInputStream(); };
        const juce::File fx31 (juce::String (JUICYBOI_TEST_DIR) + "/lead-rev3.1.f32");
        if (std::getenv ("JB_CAPTURE_REV31") != nullptr && ! fx31.existsAsFile())
        {
            juce::FileOutputStream os (fx31);
            for (auto v : all) os.writeFloat (v);
        }
        // Rev3.2: the GEQ-7 circuit replaces the RBJ graphic EQ on purpose, so the
        // configurations with the EQ on (1, 4) null against lead-rev3.2.f32 (captured
        // ONCE from the Rev3.2 build) and stay within 2 dB of Rev3.1; EQ-off ones must
        // still null against Rev3.1.
        const juce::File fx32 (juce::String (JUICYBOI_TEST_DIR) + "/lead-rev3.2.f32");
        if (std::getenv ("JB_CAPTURE_REV32") != nullptr && ! fx32.existsAsFile())
        {
            juce::FileOutputStream os (fx32);
            for (auto v : all) os.writeFloat (v);
        }
        // Rev3.4: the 5150 voicing changes on purpose (docs/tone-tight.md: V1A cathode
        // give-back 0.2, push-pull power bias -0.20, zOpen 86 ohm), so the 5150
        // configurations (0-2) null against lead-rev3.4.f32 (captured ONCE from the
        // Rev3.4 build) and stay within 1.5 dB of Rev3.2 and of Rev2.4; the Rectifier
        // configurations (3, 4) keep every earlier null.
        const juce::File fx34 (juce::String (JUICYBOI_TEST_DIR) + "/lead-rev3.4.f32");
        if (std::getenv ("JB_CAPTURE_REV34") != nullptr && ! fx34.existsAsFile())
        {
            juce::FileOutputStream os (fx34);
            for (auto v : all) os.writeFloat (v);
        }
        // Rev3.4.1: zOpen 86 -> 47 ohm (docs/tone-fuzz.md), so the 5150 configurations
        // null against lead-rev3.4.1.f32 (captured ONCE from the Rev3.4.1 build) and stay
        // within 1.5 dB of Rev3.4 and Rev3.2; the Rectifier ones keep every earlier null.
        const juce::File fx341 (juce::String (JUICYBOI_TEST_DIR) + "/lead-rev3.4.1.f32");
        if (std::getenv ("JB_CAPTURE_REV341") != nullptr && ! fx341.existsAsFile())
        {
            juce::FileOutputStream os (fx341);
            for (auto v : all) os.writeFloat (v);
        }
        // Rev3.6 (docs/rev3.6-back-to-rev2.md): the amps are the Rev2.4 tone again.
        // Configurations without Boost/EQ (0: 5150 defaults, 3: Red v2) must null
        // against Rev2.4 (lead-rev2.4.f32; Red v2 = lead-rev2.3.f32, bit-identical in
        // Rev2.4). Boosted / EQ configurations keep the Rev3.1 component-level Boost
        // and the Rev3.2 GEQ-7 circuit on purpose: within 1.5 dB of Rev2.4.
        // Rev3.4.1 (last solved-triode 5150) is printed for reference only.
        auto r341 = open ("lead-rev3.4.1.f32"), r23 = open ("lead-rev2.3.f32"), r24 = open ("lead-rev2.4.f32");
        const auto bytes = (juce::int64) (all.size() * sizeof (float));
        bool okFiles = r341 != nullptr && r23 != nullptr && r24 != nullptr && r341->getTotalLength() == bytes
                       && r23->getTotalLength() == bytes && r24->getTotalLength() == bytes;
        bool nullOk = okFiles, levelOk = okFiles;
        for (int c = 0; okFiles && c < leadfixture::numConfigs; ++c)
        {
            float e = 0.0f; bool fin = true; double a = 0, b = 0, b341 = 0;
            for (size_t i = 0; i < perConfig; ++i)
            {
                const auto f = all[(size_t) c * perConfig + i];
                const auto x23 = r23->readFloat(), x24 = r24->readFloat(), x341 = r341->readFloat();
                const auto ref = c < 3 ? x24 : x23;
                fin = fin && std::isfinite (f);
                e = std::max (e, std::abs (f - ref));
                if (i >= perConfig / 2) { a += (double) f * f; b += (double) ref * ref; b341 += (double) x341 * x341; }
            }
            const auto d = 10.0 * std::log10 (a / b);
            const bool plain = c == 0 || c == 3;
            std::printf ("fixture config %d (%s%s): vs Rev2.4 max error %.3g, level %+.2f dB; vs Rev3.4.1 %+.2f dB\n", c,
                         c < 3 ? "5150" : (c == 3 ? "Red v2" : "Orange"), plain ? "" : ", boost/EQ", (double) e, d, 10.0 * std::log10 (a / b341));
            if (plain) nullOk = nullOk && fin && e < 1.0e-5f;
            levelOk = levelOk && fin && std::abs (d) < 1.5;
        }
        check ("Rev3.6: 5150 defaults and Red v2 null vs Rev2.4", nullOk);
        check ("every configuration within 1.5 dB of Rev2.4", levelOk);
        {
            float same = 0.0f, redDiff = 0.0f; double a = 0, b = 0;
            for (int c = 0; c < leadfixture::numConfigs; ++c)
                for (size_t i = 0; i < perConfig; ++i)
                {
                    const auto k = (size_t) c * perConfig + i;
                    const auto d = std::abs (all37[k] - all[k]);
                    if (c == 3) { redDiff = std::max (redDiff, d); if (i >= perConfig / 2) { a += (double) all37[k] * all37[k]; b += (double) all[k] * all[k]; } }
                    else same = std::max (same, d);
                }
            std::printf ("Rev3.7: 5150 + Orange configs vs Rev3.6 max diff %.3g; Red v2 max diff %.3g, level %+.2f dB\n",
                         (double) same, (double) redDiff, 10.0 * std::log10 (a / b));
            check ("Rev3.7: 5150 and Orange fixture configs bit-identical to Rev3.6", same == 0.0f);
            check ("Rev3.7: Red v2 changed, within 1.5 dB of Rev3.6/Rev2.4", redDiff > 1.0e-3f && std::abs (10.0 * std::log10 (a / b)) < 1.5);
        }
    }

    // 8) (Rev2) The old Rectifier Bass-shelf-centre check is superseded by the solved
    //    passive TMB: knob behaviour is validated in ToneStackTest.cpp.
    return failures;
}
