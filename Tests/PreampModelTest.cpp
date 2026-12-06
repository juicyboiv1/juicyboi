// Rev3.1: rect-rev3.1.f32 was captured ONCE from the Rev3.1 build (component-level
// Boost tone/level) and every configuration must null against it. Boost-off
// configurations must ALSO null against rect-rev3.f32 (the amp path is unchanged),
// and boosted ones stay within 1 dB of Rev3.
// Rectifier regression fixture rect-rev3.f32: captured ONCE from the Rev3 build
// (solved triode stages; same render as the original 348fc68 capture). Rev3
// deliberately changes the audio, so the Rev2.x fixtures are level references:
// rect-rev2.3.f32 is what Rev2.3/Rev2.4 rendered (the Rectifier was
// bit-identical in Rev2.4) and every voice/boost must stay within 1.5 dB of it.
// rect-rev2.2-clippers.f32 / rect-rev2-tonestack.f32 / legacy-348fc68.f32 are
// kept for history and ToneStackTest. Do not regenerate a fixture from feature
// code to bless a failure.
#include "PluginProcessor.h"
#include <cstdio>
#include <vector>
#include <cmath>
#include <cstdlib>

static void parameter (JuicyboiAudioProcessor& p, const char* id, float v)
{
    auto* a = p.apvts.getParameter (id);
    a->setValueNotifyingHost (a->convertTo0to1 (v));
}

std::vector<float> renderRectRegression()
{
    std::vector<float> result;
    for (int voice = 0; voice < 3; ++voice)
        for (int boost = 0; boost < 3; ++boost)
        {
            JuicyboiAudioProcessor p;
            parameter (p, "rect_power", 0.0f); // Rev3.6 default (power section off)
            parameter (p, "channel", voice == 2 ? 1.0f : 0.0f);
            parameter (p, "red_voice", voice == 1 ? 1.0f : 0.0f);
            parameter (p, "od_enable", boost == 0 ? 0.0f : 1.0f);
            parameter (p, "od_type", boost == 2 ? 1.0f : 0.0f);
            p.setPlayConfigDetails (1, 2, 48000.0, 256);
            p.prepareToPlay (48000.0, 256);
            juce::MidiBuffer midi;
            for (int b = 0; b < 32; ++b)
            {
                juce::AudioBuffer<float> buffer (2, 256);
                buffer.clear();
                for (int i = 0; i < 256; ++i)
                {
                    const auto t = (double) (b * 256 + i) / 48000.0;
                    buffer.setSample (0, i, (float) (0.18 * std::sin (2.0 * jb::dsp::kPi * 82.4 * t)
                                                        + 0.04 * std::sin (2.0 * jb::dsp::kPi * 733.0 * t)));
                }
                p.processBlock (buffer, midi);
                result.insert (result.end(), buffer.getReadPointer (0), buffer.getReadPointer (0) + 256);
            }
        }
    return result;
}

int legacyRegression()
{
    // Rev3.6 (docs/rev3.6-back-to-rev2.md): the Rectifier is the Rev2.4 amp again.
    // rect-rev2.3.f32 is the Rev2.4 Rectifier (Rev2.4 left it bit-identical to Rev2.3).
    // Boost off must null against it; boosted configs keep the Rev3.1 component-level
    // Boost tone/level stage, so they are held to a level window instead.
    // Rev3.7 (docs/rect-tight.md): Red v2 is tighter by default; the Rev2.4 nulls below
    // check the Rev3.6 Red v2 voicing (rev36RedVoicing hook), and rev37Regression()
    // checks the Rev3.7 default against rect-rev3.7.f32.
    struct Rev36Red { bool was = JuicyboiAudioProcessor::rev36RedVoicing.exchange (true); ~Rev36Red() { JuicyboiAudioProcessor::rev36RedVoicing = was; } } rev36Red;
    const auto result = renderRectRegression();
    const char* names[] = { "Red v1", "Red v2", "Orange" };
    const char* boosts[] = { "Boost off", "OD-808", "SD-1" };
    const size_t per = 32 * 256;
    juce::File f24 (juce::String (JUICYBOI_TEST_DIR) + "/rect-rev2.3.f32");   // Rev2.4 Rectifier
    juce::File f31 (juce::String (JUICYBOI_TEST_DIR) + "/rect-rev3.1.f32");   // Rev3.1-3.5.1 (solved triodes), info only
    auto in = f24.createInputStream();
    auto in31 = f31.createInputStream();
    bool finite = in != nullptr && in31 != nullptr && in->getTotalLength() == (juce::int64) (result.size() * sizeof (float));
    float errorOff = 0.0f;
    bool levelOk = finite;
    for (size_t c = 0; finite && c < 9; ++c)
    {
        double a = 0, b = 0, r3 = 0;
        for (size_t i = 0; i < per; ++i)
        {
            const auto y = result[c * per + i];
            const auto r = in->readFloat(), q = in31->readFloat();
            finite = finite && std::isfinite (y);
            if (c % 3 == 0) errorOff = std::max (errorOff, std::abs (y - r));
            if (i >= per / 2) { a += (double) y * y; b += (double) r * r; r3 += (double) q * q; }
        }
        const auto d = 10.0 * std::log10 (a / b);
        std::printf ("Rev3.6 vs Rev2.4 level: %-6s %-9s %+.2f dB   (vs Rev3.1-3.5.1 solved triodes %+.2f dB)\n",
                     names[c / 3], boosts[c % 3], d, 10.0 * std::log10 (a / r3));
        levelOk = levelOk && std::abs (d) < (c % 3 == 0 ? 0.01 : 1.0);
    }
    const bool nullOk = finite && errorOff < 1.0e-5f;
    std::printf ("Rectifier Boost-off nulls vs Rev2.4 (rect-rev2.3.f32): max error %.3g %s\n", (double) errorOff, nullOk ? "ok" : "FAIL");
    std::printf ("Rectifier boosted configs within 1 dB of Rev2.4 (Rev3.1 Boost tone stage kept): %s\n", levelOk ? "ok" : "FAIL");
    return nullOk && levelOk ? 0 : 1;
}

/** Rev3.7 (docs/rect-tight.md): the Rev3.7 Red v2 default (V3A cathode shelf + PI coupling)
    nulls against rect-rev3.7.f32, captured ONCE from the Rev3.7 build (6b497cf voicing) with
    JB_CAPTURE_REV37=1 after the Rev3.6/Rev2.4 nulls, the 5150/Orange bit-identity and the
    tightness gate passed. Orange (Boost off and boosted) must stay bit-identical to the
    Rev3.6 path, and the Red v2 configs must actually differ from it. (Configs 0-2 are
    Red v1 under the smoketest's legacy red_voice hook, which Rev3.7 does not touch.) */
// Branch feature/rev3.7-rect-tight-v1a: the fixture is rect-rev3.7-v1a.f32 (the same
// scenarios rendered ONCE from this branch's Red v2 = redV2SolvedV1A(); Rectifier only,
// reason: the listening variant adds the solved V1A on purpose).
int rev37Regression()
{
    const auto r37 = renderRectRegression();
    std::vector<float> r36;
    { struct G { bool was = JuicyboiAudioProcessor::rev36RedVoicing.exchange (true); ~G() { JuicyboiAudioProcessor::rev36RedVoicing = was; } } g; r36 = renderRectRegression(); }
    const juce::File f (juce::String (JUICYBOI_TEST_DIR) + "/rect-rev3.7-v1a.f32");
    if (std::getenv ("JB_CAPTURE_REV37") != nullptr)
    {
        f.deleteFile();
        if (auto out = f.createOutputStream()) for (auto v : r37) out->writeFloat (v);
        std::printf ("Rev3.7: captured %s\n", f.getFullPathName().toRawUTF8());
    }
    const size_t per = 32 * 256;
    auto in = f.createInputStream();
    bool ok = in != nullptr && in->getTotalLength() == (juce::int64) (r37.size() * sizeof (float));
    float err = 0.0f, orangeDiff = 0.0f, redMinDiff = 1.0e9f;
    for (size_t c = 0; ok && c < 9; ++c)
    {
        float d36 = 0.0f;
        for (size_t i = 0; i < per; ++i)
        {
            const auto y = r37[c * per + i];
            err = std::max (err, std::abs (y - in->readFloat()));
            d36 = std::max (d36, std::abs (y - r36[c * per + i]));
        }
        if (c >= 6) orangeDiff = std::max (orangeDiff, d36); else if (c >= 3) redMinDiff = std::min (redMinDiff, d36);
    }
    const bool nullOk = ok && err < 1.0e-5f, orangeOk = ok && orangeDiff == 0.0f, redOk = ok && redMinDiff > 1.0e-3f;
    std::printf ("Rev3.7+V1A Red v2 default nulls vs rect-rev3.7-v1a.f32: max error %.3g %s\n", (double) err, nullOk ? "ok" : "FAIL");
    std::printf ("Rev3.7 Orange bit-identical to Rev3.6 (diff %.3g): %s\n", (double) orangeDiff, orangeOk ? "ok" : "FAIL");
    std::printf ("Rev3.7 Red v2 configs differ from Rev3.6 (min max-diff %.3g): %s\n", (double) redMinDiff, redOk ? "ok" : "FAIL");
    return nullOk && orangeOk && redOk ? 0 : 1;
}

