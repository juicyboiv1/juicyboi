// Rev3.4.1 fuzz investigation: full-chain A/B renderer.
// usage: juicyboi_fullrender <outdir> <sr> <block> <cab 0|1> [stateDirIn|-] [inCh] [varBlock]   (env JB_FR_ONLY=cfg,cfg)
// For each config renders chugE/gallopD/openE/leadLick through the FULL default chain
// (only the amp/gain params set; cab per arg; everything else at the build's defaults),
// writes <outdir>/<cfg>-<sig>.f32 and <outdir>/<cfg>.state (getStateInformation).
// If stateDirIn is given, each config's state is restored from <stateDirIn>/<cfg>.state instead.
// Rev3.7 (docs/rect-tight.md): env JB_FR_PALM=1 adds the "palmE" signal (E2 8ths at 140 bpm,
// 150 ms hold then a 5 ms palm mute, BassProbe's chug); env JB_FR_VOICE="r.key=v;o.key=v"
// overrides Rectifier voicing fields before prepareToPlay (r = Red v2, o = Orange; keys in
// applyVoice()). Without either env var the output is the Rev3.4.1-3.6 FullRender output.
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>
#include <fstream>
#include <iterator>
#include <cstdlib>

extern juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
namespace {
constexpr double twoPi = 6.283185307179586;
void setParam (juce::AudioProcessor& p, const char* id, float v)
{
    auto& proc = dynamic_cast<JuicyboiAudioProcessor&> (p);
    if (auto* param = proc.apvts.getParameter (id)) param->setValueNotifyingHost (param->convertTo0to1 (v));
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
        { "palmE", 18 * 60.0 / 140.0 / 2.0, [] (double t) { const double period = 60.0 / 140.0 / 2.0, hold = 0.15; const int hit = (int) (t / period); const double u = t - hit * period;
              if (hit < 2) return 0.0; double s = 0;
              for (int k = 1; k <= 24; ++k) s += std::pow ((double) k, -1.1) * std::exp (-u * (8.0 + 6.0 * k)) * std::sin (twoPi * 82.41 * k * u + 0.3 * k);
              const double att = std::min (1.0, u / 0.002), mute = u < hold ? 1.0 : std::max (0.0, 1.0 - (u - hold) / 0.005);
              return 0.30 * s * att * mute / 1.6; } },
        // Rev3.8 (JB_FR_PICK=1): pick dynamics, E2. Four soft picks (0.05) at 0/0.3/0.6/0.9 s, four
        // hard picks (0.40) at 1.2/1.5/1.8/2.1 s, each muted after 250 ms; then a hard pick at 2.4 s
        // muted at 2.6 s and soft picks at 2.62/2.70/2.85/3.10 s (recovery).
        { "pickE", 3.4, [] (double t) { double x = 0;
              auto hit = [&] (double s0, double amp, double len) { const double u = t - s0; if (u >= 0 && u < len) x += string (82.41, u, 4.0, amp) * std::min (1.0, (len - u) / 0.005); };
              for (double s0 : { 0.0, 0.3, 0.6, 0.9 }) hit (s0, 0.05, 0.25);
              for (double s0 : { 1.2, 1.5, 1.8, 2.1 }) hit (s0, 0.40, 0.25);
              hit (2.4, 0.40, 0.2);
              for (double s0 : { 2.62, 2.70, 2.85, 3.10 }) hit (s0, 0.05, s0 < 2.8 ? 0.07 : 0.2);
              return x; } },
        { "lick", 2.0, [] (double t) { const double notes[] { 329.6, 392.0, 440.0, 493.9, 587.3, 659.3, 587.3, 493.9 }; const int k = (int) (t / 0.25); const double u = t - k * 0.25;
              return k >= 8 ? 0.0 : string (notes[k], u, 3.0, 0.2); } },
    };
}
void applyVoice (JuicyboiAudioProcessor& proc, const juce::String& spec)
{
    for (auto item : juce::StringArray::fromTokens (spec, ";", ""))
    {
        item = item.trim(); if (item.isEmpty()) continue;
        auto& v = proc.rectVoicingForTest (item.startsWith ("o.") ? 1 : 0);
        const auto key = item.fromFirstOccurrenceOf (".", false, false).upToFirstOccurrenceOf ("=", false, false);
        const auto val = item.fromFirstOccurrenceOf ("=", false, false).getDoubleValue();
        const int i = key.getLastCharacter() - '0';
        if (key == "inputTight") v.inputTightHpHz = val;
        else if (key.startsWith ("hp")) v.stages[(size_t) i].couplingHpHz = val;
        else if (key.startsWith ("lp")) v.stages[(size_t) i].plateLpHz = val;
        else if (key.startsWith ("gain")) v.stages[(size_t) i].gain = (float) val;
        else if (key.startsWith ("bias")) v.stages[(size_t) i].bias = (float) val;
        else if (key == "postLp") v.postLpHz = val;
        else if (key == "makeup") v.makeup = (float) val;
        else if (key == "mask") v.solvedStageMask = (unsigned) val;
        else if (key.startsWith ("shelf")) v.stageShelfCompensation[(size_t) i] = val;
        else if (key.startsWith ("drive")) v.solvedMaskDrive[(size_t) i] = (float) val;
        else if (key == "maskLevel") v.solvedMaskLevel = (float) val;
        else if (key == "spkRes") v.speakerLoad.res = val;
        else if (key == "spkZo") v.speakerLoad.zout = val;
        else if (key == "spkF0") v.speakerLoad.f0 = val;
        else if (key == "spkQ") v.speakerLoad.q = val;
        else if (key == "recDrive") v.recoveryDrive = (float) val;
        else if (key == "postHp") v.postRecoveryHpHz = val;
        else if (key == "postGain") v.postRecoveryGain = (float) val;
        else if (key == "rev36") v = jb::dsp::voicings::redV2Rev36();
        else if (key == "v1a") v = jb::dsp::voicings::redV2SolvedV1A();
        else if (key == "rev371") v = jb::dsp::voicings::redV2Rev371();
        else if (key == "kshelf") v.cathodeShelfMask = (unsigned) val;
        else if (key == "hyb") v.hybridV1A = jb::dsp::voicings::rectoV1AHybrid ((float) val);
        else if (key == "hybKc") v.hybridV1A.kCath = (float) val;
        else if (key == "hybKg") v.hybridV1A.kGrid = (float) val;
        else if (key == "tmbBass") v.tmb.cb = val;
        else if (key == "tmbMid") v.tmb.cm = val;
        else { std::printf ("unknown voice key %s\n", key.toRawUTF8()); std::exit (2); }
    }
}
struct Cfg { const char* name; std::function<void (juce::AudioProcessor&)> set; };
std::vector<Cfg> configs()
{
    return {
        { "default", [] (auto&) {} },
        { "redv2g7", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 0); setParam (p, "red_voice", 1); setParam (p, "pre_gain", 7); } },
        { "redv2g9", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 0); setParam (p, "red_voice", 1); setParam (p, "pre_gain", 9); } },
        // Rev3.5 / Rev3.5.1 Rectifier power section (rect_power / rect_power_tubes / rect_mode 0 Modern 1 Vintage; ignored by older trees)
        { "rp7off", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 0); setParam (p, "red_voice", 1); setParam (p, "pre_gain", 7); setParam (p, "rect_power", 0); } },
        { "rp7mod", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 0); setParam (p, "red_voice", 1); setParam (p, "pre_gain", 7); setParam (p, "rect_power", 1); setParam (p, "rect_power_tubes", 0); setParam (p, "rect_mode", 0); } },
        { "rp7vint", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 0); setParam (p, "red_voice", 1); setParam (p, "pre_gain", 7); setParam (p, "rect_power", 1); setParam (p, "rect_power_tubes", 0); setParam (p, "rect_mode", 1); } },
        { "rp7el34mod", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 0); setParam (p, "red_voice", 1); setParam (p, "pre_gain", 7); setParam (p, "rect_power", 1); setParam (p, "rect_power_tubes", 1); setParam (p, "rect_mode", 0); } },
        { "rp7el34vint", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 0); setParam (p, "red_voice", 1); setParam (p, "pre_gain", 7); setParam (p, "rect_power", 1); setParam (p, "rect_power_tubes", 1); setParam (p, "rect_mode", 1); } },
        { "rp9off", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 0); setParam (p, "red_voice", 1); setParam (p, "pre_gain", 9); setParam (p, "rect_power", 0); } },
        { "rp9mod", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 0); setParam (p, "red_voice", 1); setParam (p, "pre_gain", 9); setParam (p, "rect_power", 1); setParam (p, "rect_power_tubes", 0); setParam (p, "rect_mode", 0); } },
        { "rp9vint", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 0); setParam (p, "red_voice", 1); setParam (p, "pre_gain", 9); setParam (p, "rect_power", 1); setParam (p, "rect_power_tubes", 0); setParam (p, "rect_mode", 1); } },
        { "rv1off", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 0); setParam (p, "red_voice", 0); setParam (p, "pre_gain", 7); setParam (p, "rect_power", 0); } },
        { "rv1mod", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 0); setParam (p, "red_voice", 0); setParam (p, "pre_gain", 7); setParam (p, "rect_power", 1); setParam (p, "rect_power_tubes", 0); setParam (p, "rect_mode", 0); } },
        { "rv1vint", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 0); setParam (p, "red_voice", 0); setParam (p, "pre_gain", 7); setParam (p, "rect_power", 1); setParam (p, "rect_power_tubes", 0); setParam (p, "rect_mode", 1); } },
        { "orgoff", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 1); setParam (p, "pre_gain", 7); setParam (p, "rect_power", 0); } },
        { "orgmod", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 1); setParam (p, "pre_gain", 7); setParam (p, "rect_power", 1); setParam (p, "rect_power_tubes", 0); setParam (p, "rect_mode", 0); } },
        { "orgvint", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 1); setParam (p, "pre_gain", 7); setParam (p, "rect_power", 1); setParam (p, "rect_power_tubes", 0); setParam (p, "rect_mode", 1); } },
        // Rev3.6 (back to Rev2.4): Orange and 5150 Rhythm references (power section off where it exists)
        { "org7", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 1); setParam (p, "pre_gain", 7); setParam (p, "rect_power", 0); } },
        { "org9", [] (auto& p) { setParam (p, "preamp_model", 0); setParam (p, "channel", 1); setParam (p, "pre_gain", 9); setParam (p, "rect_power", 0); } },
        { "rhy7", [] (auto& p) { setParam (p, "preamp_model", 1); setParam (p, "m5150_channel", 0); setParam (p, "m5150_rhythm_pre", 7); } },
        { "lead7", [] (auto& p) { setParam (p, "preamp_model", 1); setParam (p, "m5150_channel", 1); setParam (p, "m5150_lead_pre", 7); } },
        { "lead9", [] (auto& p) { setParam (p, "preamp_model", 1); setParam (p, "m5150_channel", 1); setParam (p, "m5150_lead_pre", 9); } },
    };
}
}
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 5) { std::printf ("usage\n"); return 1; }
    const std::string dir = argv[1]; const double sr = std::atof (argv[2]); const int bs = std::atoi (argv[3]); const bool cab = std::atoi (argv[4]) != 0;
    std::string stIn = argc > 5 ? argv[5] : ""; if (stIn == "-") stIn.clear();
    const int inCh = argc > 6 ? std::atoi (argv[6]) : 1; const bool varBlock = argc > 7 && std::atoi (argv[7]) != 0;
    juce::Random rng (1234);
    // optional: JB_FR_ONLY=cfgA,cfgB renders only those configs
    const juce::String only (std::getenv ("JB_FR_ONLY") != nullptr ? std::getenv ("JB_FR_ONLY") : "");
    for (const auto& c : configs())
    {
        if (only.isNotEmpty() && ! juce::StringArray::fromTokens (only, ",", "").contains (c.name)) continue;
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        if (const char* vs = std::getenv ("JB_FR_VOICE")) applyVoice (dynamic_cast<JuicyboiAudioProcessor&> (*p), vs);
        p->setPlayConfigDetails (inCh, 2, sr, bs);
        if (stIn.empty())
        {
            for (auto* id : { "cab_enable", "m5150_cab_enable" }) setParam (*p, id, cab ? 1.0f : 0.0f);
            c.set (*p);
        }
        else
        {
            std::ifstream f (stIn + "/" + c.name + ".state", std::ios::binary);
            std::vector<char> d ((std::istreambuf_iterator<char> (f)), {});
            p->setStateInformation (d.data(), (int) d.size());
        }
        { juce::MemoryBlock mb; p->getStateInformation (mb);
          if (auto* f = std::fopen ((dir + "/" + c.name + ".state").c_str(), "wb")) { std::fwrite (mb.getData(), 1, mb.getSize(), f); std::fclose (f); }
          if (auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize())) xml->writeTo (juce::File (dir + "/" + c.name + ".xml")); }
        const bool palm = std::getenv ("JB_FR_PALM") != nullptr;
        for (const auto& s : signals())
        {
            if (! palm && std::string (s.name) == "palmE") continue;
            if (std::getenv ("JB_FR_PICK") == nullptr && std::string (s.name) == "pickE") continue;
            p->prepareToPlay (sr, bs);
            p->reset();
            juce::AudioBuffer<float> buf (2, bs); juce::MidiBuffer midi;
            const long pre = (long) (0.5 * sr), n = pre + (long) (s.seconds * sr);
            std::vector<float> out;
            for (long t = 0; t < n;)
            {
                const int len = varBlock ? 1 + rng.nextInt (bs) : bs;
                buf.setSize (2, len, false, false, true);
                buf.clear();
                for (int i = 0; i < len; ++i) { const long k = t + i - pre; const float v = k < 0 ? 0.0f : (float) s.f ((double) k / sr); buf.setSample (0, i, v); if (inCh > 1) buf.setSample (1, i, 0.0f); }
                p->processBlock (buf, midi);
                for (int i = 0; i < len; ++i) if (t + i >= pre) out.push_back (buf.getSample (0, i));
                t += len;
            }
            if (auto* f = std::fopen ((dir + "/" + c.name + "-" + s.name + ".f32").c_str(), "wb")) { std::fwrite (out.data(), 4, out.size(), f); std::fclose (f); }
        }
    }
    std::printf ("rendered %s sr=%g bs=%d cab=%d\n", dir.c_str(), sr, bs, (int) cab);
    return 0;
}
