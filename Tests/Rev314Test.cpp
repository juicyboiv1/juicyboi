// Rev3.14 validation: Full component-level Peavey EVH 5150 Circuit voicing
// (drawing 81501510 solved 12AX7 cascade + local-NFB V5A tone-stack driver).
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "dsp/Od808Stage.h"
#include "dsp/OversampledNonlinear.h"
#include "dsp/Circuit5150Cascade.h"

#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <vector>
#include <algorithm>
#include <chrono>
#include <functional>

extern juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

namespace
{
using namespace jb::dsp;

int gFail = 0;

void check (bool ok, const char* what, double val = 0.0)
{
    std::printf ("rev314: %-66s %s (%.4f)\n", what, ok ? "ok" : "FAIL", val);
    if (! ok) ++gFail;
}

void setP (juce::AudioProcessor& p, const char* id, float plain)
{
    auto& jp = dynamic_cast<JuicyboiAudioProcessor&> (p);
    if (auto* prm = jp.apvts.getParameter (id))
        prm->setValueNotifyingHost (prm->convertTo0to1 (plain));
}

struct AllHooksOff
{
    bool legRed, r372, r39, r310, r3105, r3115, legOd, r310Od, legOs;
    AllHooksOff()
    {
        legRed = JuicyboiAudioProcessor::legacyRedVoice.exchange (false);
        r372   = JuicyboiAudioProcessor::rev372RedVoicing.exchange (false);
        r39    = JuicyboiAudioProcessor::rev39RedVoicing.exchange (false);
        r310   = JuicyboiAudioProcessor::rev310RedVoicing.exchange (false);
        r3105  = JuicyboiAudioProcessor::rev3105150Voicing.exchange (false);
        r3115  = JuicyboiAudioProcessor::rev3115150Voicing.exchange (false);
        legOd  = Od808Stage::legacyMakeup.exchange (false);
        r310Od = Od808Stage::rev310Calibration.exchange (false);
        legOs  = OversampledNonlinear::legacyRateFactor.exchange (false);
    }
    ~AllHooksOff()
    {
        JuicyboiAudioProcessor::legacyRedVoice.store (legRed);
        JuicyboiAudioProcessor::rev372RedVoicing.store (r372);
        JuicyboiAudioProcessor::rev39RedVoicing.store (r39);
        JuicyboiAudioProcessor::rev310RedVoicing.store (r310);
        JuicyboiAudioProcessor::rev3105150Voicing.store (r3105);
        JuicyboiAudioProcessor::rev3115150Voicing.store (r3115);
        Od808Stage::legacyMakeup.store (legOd);
        Od808Stage::rev310Calibration.store (r310Od);
        OversampledNonlinear::legacyRateFactor.store (legOs);
    }
};

double riffSample (long i, double sr)
{
    const double t = (double) i / sr;
    const double seg = std::fmod (t, 0.35);
    const double env = (seg < 0.22) ? (1.0 - std::exp (-seg / 0.003)) * std::exp (-seg / 0.14) : 0.0;
    const double f0 = (std::fmod (t, 1.4) < 0.7) ? 82.41 : 98.00;
    return 0.32 * env * (0.65 * std::sin (6.283185307179586 * f0 * t)
                       + 0.35 * std::sin (6.283185307179586 * 1.4983 * f0 * t)
                       + 0.22 * std::sin (6.283185307179586 * 2.0 * f0 * t)
                       + 0.10 * std::sin (6.283185307179586 * 3.0 * f0 * t));
}

bool readWavFile (const char* path, std::vector<float>& out, double& sr)
{
    FILE* f = std::fopen (path, "rb");
    if (! f) return false;
    char riff[12];
    if (std::fread (riff, 1, 12, f) != 12) { std::fclose (f); return false; }
    uint16_t fmt = 0, nch = 0, bits = 0; uint32_t srate = 0;
    while (! std::feof (f))
    {
        char id[4]; uint32_t sz = 0;
        if (std::fread (id, 1, 4, f) != 4 || std::fread (&sz, 4, 1, f) != 1) break;
        if (std::memcmp (id, "fmt ", 4) == 0)
        {
            std::vector<uint8_t> buf (sz); std::fread (buf.data(), 1, sz, f);
            std::memcpy (&fmt, buf.data(), 2); std::memcpy (&nch, buf.data() + 2, 2);
            std::memcpy (&srate, buf.data() + 4, 4); std::memcpy (&bits, buf.data() + 14, 2);
            if (fmt == 0xFFFE && sz >= 26) std::memcpy (&fmt, buf.data() + 24, 2);
        }
        else if (std::memcmp (id, "data", 4) == 0)
        {
            sr = (double) srate;
            const size_t bps = bits / 8, nF = sz / (bps * nch);
            out.resize (nF);
            std::vector<uint8_t> raw (sz); std::fread (raw.data(), 1, sz, f);
            for (size_t i = 0; i < nF; ++i)
            {
                const uint8_t* p = raw.data() + i * bps * nch;
                float v = 0.0f;
                if (fmt == 3 && bits == 32) std::memcpy (&v, p, 4);
                else if (fmt == 1 && bits == 16) { int16_t s; std::memcpy (&s, p, 2); v = s / 32768.0f; }
                else if (fmt == 1 && bits == 24) { int32_t s = p[0] | (p[1] << 8) | (p[2] << 16); if (s & 0x800000) s |= ~0xFFFFFF; v = s / 8388608.0f; }
                else if (fmt == 1 && bits == 32) { int32_t s; std::memcpy (&s, p, 4); v = s / 2147483648.0f; }
                out[i] = v;
            }
            std::fclose (f);
            return true;
        }
        else std::fseek (f, (long) (sz + (sz & 1u)), SEEK_CUR);
    }
    std::fclose (f);
    return false;
}

struct SimpleBq
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void hp (double fc, double fs, double Q = 0.7071)
    {
        const double w = 2.0 * 3.14159265358979323846 * fc / fs, cw = std::cos (w), sw = std::sin (w), al = sw / (2.0 * Q), a0 = 1.0 + al;
        b0 = (1.0 + cw) / (2.0 * a0); b1 = -(1.0 + cw) / a0; b2 = (1.0 + cw) / (2.0 * a0);
        a1 = -2.0 * cw / a0; a2 = (1.0 - al) / a0; z1 = z2 = 0;
    }
    void lp (double fc, double fs, double Q = 0.7071)
    {
        const double w = 2.0 * 3.14159265358979323846 * fc / fs, cw = std::cos (w), sw = std::sin (w), al = sw / (2.0 * Q), a0 = 1.0 + al;
        b0 = (1.0 - cw) / (2.0 * a0); b1 = (1.0 - cw) / a0; b2 = (1.0 - cw) / (2.0 * a0);
        a1 = -2.0 * cw / a0; a2 = (1.0 - al) / a0; z1 = z2 = 0;
    }
    double process (double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

std::vector<float> renderMono (double sr, const std::vector<float>& in, const std::function<void (juce::AudioProcessor&)>& setup, int bs = 256)
{
    std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
    p->setPlayConfigDetails (1, 2, sr, bs);
    setup (*p);
    p->prepareToPlay (sr, bs);
    std::vector<float> out (in.size(), 0.0f);
    juce::AudioBuffer<float> buf (2, bs);
    juce::MidiBuffer midi;
    for (size_t pos = 0; pos < in.size(); pos += (size_t) bs)
    {
        const int n = (int) std::min<size_t> ((size_t) bs, in.size() - pos);
        buf.setSize (2, n, false, false, true);
        buf.clear();
        for (int i = 0; i < n; ++i) buf.setSample (0, i, in[pos + (size_t) i]);
        p->processBlock (buf, midi);
        for (int i = 0; i < n; ++i) out[pos + (size_t) i] = buf.getSample (0, i);
    }
    return out;
}

struct Metrics
{
    bool finite = true;
    double rmsDb = -120.0, crestDb = 0.0, spreadDb = 0.0, dcPct = 0.0;
    double sub45ReDb = 0.0, b60_150ReDb = 0.0, b1500_4000ReDb = 0.0, b6k_10kReDb = 0.0;
};

Metrics analyze (const std::vector<float>& y, double sr)
{
    Metrics m;
    const size_t start = std::min (y.size(), (size_t) (0.10 * sr));
    const size_t N = y.size() - start;
    if (N == 0) return m;
    double sum = 0, sumSq = 0, pk = 0, eSub = 0, e60 = 0, e1500 = 0, e6k = 0;
    SimpleBq lp45, hp60, lp150, hp1500, lp4000, hp6k, lp10k;
    lp45.lp (45.0, sr); hp60.hp (60.0, sr); lp150.lp (150.0, sr);
    hp1500.hp (1500.0, sr); lp4000.lp (4000.0, sr);
    hp6k.hp (6000.0, sr); lp10k.lp (10000.0, sr);
    for (size_t i = 0; i < N; ++i)
    {
        const double x = (double) y[start + i];
        if (! std::isfinite (x)) m.finite = false;
        sum += x; sumSq += x * x; pk = std::max (pk, std::abs (x));
        const double s45 = lp45.process (x); eSub += s45 * s45;
        const double s60 = lp150.process (hp60.process (x)); e60 += s60 * s60;
        const double s15 = lp4000.process (hp1500.process (x)); e1500 += s15 * s15;
        const double s6k = lp10k.process (hp6k.process (x)); e6k += s6k * s6k;
    }
    const double rms = std::sqrt (sumSq / (double) N);
    m.rmsDb = 20.0 * std::log10 (rms + 1e-12);
    m.crestDb = 20.0 * std::log10 (pk + 1e-12) - m.rmsDb;
    m.dcPct = 100.0 * (sum / (double) N) / (rms + 1e-12);
    m.sub45ReDb = 10.0 * std::log10 (eSub / (double) N + 1e-24) - m.rmsDb;
    m.b60_150ReDb = 10.0 * std::log10 (e60 / (double) N + 1e-24) - m.rmsDb;
    m.b1500_4000ReDb = 10.0 * std::log10 (e1500 / (double) N + 1e-24) - m.rmsDb;
    m.b6k_10kReDb = 10.0 * std::log10 (e6k / (double) N + 1e-24) - m.rmsDb;
    return m;
}

void measurePalm (double sr, const std::function<void (juce::AudioProcessor&)>& setup, double& decayMs, double& gapLfDb)
{
    const int period = (int) (0.42857 * sr);
    const int hold = (int) (0.150 * sr);
    const int fade = (int) (0.005 * sr);
    std::vector<float> in ((size_t) (period * 4), 0.0f);
    for (int i = 0; i < period * 4; ++i)
    {
        const int p = i % period;
        const double env = p < hold ? 1.0 : (p < hold + fade ? 1.0 - (double) (p - hold) / (double) fade : 0.0);
        const double t = (double) i / sr;
        in[(size_t) i] = (float) (0.25 * env * (std::sin (6.283185307179586 * 82.41 * t)
                                              + 0.5 * std::sin (6.283185307179586 * 164.81 * t)
                                              + 0.3 * std::sin (6.283185307179586 * 247.22 * t)));
    }
    const auto y = renderMono (sr, in, setup, 256);
    SimpleBq hp60, lp150; hp60.hp (60.0, sr); lp150.lp (150.0, sr);
    std::vector<double> lf (y.size());
    for (size_t i = 0; i < y.size(); ++i) lf[i] = lp150.process (hp60.process ((double) y[i]));
    const int i0 = 2 * period;
    double hitSq = 0;
    for (int j = 0; j < hold; ++j) hitSq += lf[(size_t) (i0 + j)] * lf[(size_t) (i0 + j)];
    const double hitRms = std::sqrt (hitSq / (double) hold);
    double gapSq = 0;
    const int gStart = hold + (int) (0.04 * sr), gEnd = period - (int) (0.01 * sr);
    for (int j = gStart; j < gEnd; ++j) gapSq += lf[(size_t) (i0 + j)] * lf[(size_t) (i0 + j)];
    const double gapRms = std::sqrt (gapSq / (double) (gEnd - gStart));
    gapLfDb = 20.0 * std::log10 ((gapRms + 1e-12) / (hitRms + 1e-12));
    const int w5 = (int) (0.005 * sr);
    decayMs = 200.0;
    for (int d = 0; d < period - hold - w5; d += std::max (1, (int) (0.0005 * sr)))
    {
        double sq = 0;
        for (int j = 0; j < w5; ++j) sq += lf[(size_t) (i0 + hold + d + j)] * lf[(size_t) (i0 + hold + d + j)];
        if (std::sqrt (sq / (double) w5) <= hitRms * 0.1) { decayMs = 1000.0 * (double) d / sr; break; }
    }
}

void sineThdAndIhr (const std::vector<float>& y, double sr, double f0, double& thdDb, double& ihr20kDb)
{
    const size_t N = 16384;
    const size_t start = y.size() > N ? y.size() - N : 0;
    std::vector<double> re (N, 0.0), im (N, 0.0);
    for (size_t i = 0; i < N && start + i < y.size(); ++i)
    {
        const double ph = 6.283185307179586 * (double) i / (double) N;
        const double w = 0.35875 - 0.48829 * std::cos (ph) + 0.14128 * std::cos (2.0 * ph) - 0.01168 * std::cos (3.0 * ph);
        re[i] = (double) y[start + i] * w;
    }
    for (size_t i = 1, j = 0; i < N; ++i)
    {
        size_t bit = N >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
    }
    for (size_t len = 2; len <= N; len <<= 1)
    {
        const double ang = -6.283185307179586 / (double) len;
        const double wRe = std::cos (ang), wIm = std::sin (ang);
        for (size_t i = 0; i < N; i += len)
        {
            double uRe = 1.0, uIm = 0.0;
            for (size_t j = 0; j < len / 2; ++j)
            {
                const double tRe = uRe * re[i + j + len / 2] - uIm * im[i + j + len / 2];
                const double tIm = uRe * im[i + j + len / 2] + uIm * re[i + j + len / 2];
                re[i + j + len / 2] = re[i + j] - tRe;
                im[i + j + len / 2] = im[i + j] - tIm;
                re[i + j] += tRe;
                im[i + j] += tIm;
                const double nRe = uRe * wRe - uIm * wIm;
                uIm = uRe * wIm + uIm * wRe;
                uRe = nRe;
            }
        }
    }
    double e1 = 0, eHarm = 0, eInharm20k = 0, eTot = 0;
    const double df = sr / (double) N;
    for (size_t k = 1; k < N / 2; ++k)
    {
        const double f = (double) k * df;
        if (f < 30.0) continue;
        const double p = re[k] * re[k] + im[k] * im[k];
        eTot += p;
        bool isF1 = std::abs (f - f0) <= 25.0;
        bool isH = false;
        for (int h = 1; h * f0 < sr * 0.5; ++h)
            if (std::abs (f - h * f0) <= 25.0) { isH = true; break; }
        if (isF1) e1 += p;
        else if (isH) eHarm += p;
        else if (f <= 20000.0) eInharm20k += p;
    }
    thdDb = 10.0 * std::log10 ((eHarm + 1e-30) / (e1 + 1e-30));
    ihr20kDb = 10.0 * std::log10 ((eInharm20k + 1e-30) / (eTot + 1e-30));
}
} // namespace

int rev314Test()
{
    gFail = 0;
    AllHooksOff guard;
    std::printf ("\n--- Rev3.14 Peavey EVH 5150 Circuit voicing ---\n");

    // 1. Parameter default, round-trip, and legacy session compatibility
    {
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        auto& jp = dynamic_cast<JuicyboiAudioProcessor&> (*p);
        auto* prm = jp.apvts.getParameter ("m5150_voicing");
        check (prm != nullptr && jp.apvts.getRawParameterValue ("m5150_voicing")->load() < 0.5f,
               "m5150_voicing parameter exists and defaults to Standard (0)", prm != nullptr ? jp.apvts.getRawParameterValue ("m5150_voicing")->load() : -1.0f);

        setP (*p, "m5150_voicing", 1.0f);
        juce::MemoryBlock state;
        p->getStateInformation (state);
        std::unique_ptr<juce::AudioProcessor> p2 (createPluginFilter());
        p2->setStateInformation (state.getData(), (int) state.getSize());
        auto& jp2 = dynamic_cast<JuicyboiAudioProcessor&> (*p2);
        check (jp2.apvts.getRawParameterValue ("m5150_voicing")->load() > 0.5f,
               "State save/load round-trip preserves 5150 Circuit (1)", jp2.apvts.getRawParameterValue ("m5150_voicing")->load());

        if (auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize()))
        {
            for (auto* child : xml->getChildIterator())
                if (child->getStringAttribute ("id") == "m5150_voicing") { xml->removeChildElement (child, true); break; }
            juce::MemoryBlock leg;
            juce::AudioProcessor::copyXmlToBinary (*xml, leg);
            jp2.setStateInformation (leg.getData(), (int) leg.getSize());
            check (jp2.apvts.getRawParameterValue ("m5150_voicing")->load() < 0.5f,
                   "Legacy state without m5150_voicing loads as Standard (0)", jp2.apvts.getRawParameterValue ("m5150_voicing")->load());
        }
    }

    // 2. Rectifier Red v2, Rev F Circuit, and Orange bit-identical regardless of m5150_voicing
    {
        const double sr = 48000.0;
        std::vector<float> in ((size_t) (0.4 * sr));
        for (size_t i = 0; i < in.size(); ++i) in[i] = (float) riffSample ((long) i, sr);
        auto checkRectBitId = [&] (const char* name, int ch, int rv) {
            auto mk = [=] (int m5v) {
                return [=] (juce::AudioProcessor& p) {
                    setP (p, "preamp_model", 0); setP (p, "channel", (float) ch); setP (p, "rect_voicing", (float) rv);
                    setP (p, "m5150_voicing", (float) m5v);
                    setP (p, "pre_gain", 7.5f); setP (p, "od_enable", 1); setP (p, "od_level", 10.0f);
                };
            };
            const auto a = renderMono (sr, in, mk (0));
            const auto b = renderMono (sr, in, mk (1));
            double md = 0.0;
            for (size_t i = 0; i < a.size(); ++i) md = std::max (md, (double) std::abs (a[i] - b[i]));
            check (md == 0.0, name, md);
        };
        checkRectBitId ("Rectifier Red v2 bit-identical regardless of m5150_voicing", 0, 0);
        checkRectBitId ("Rectifier Rev F Circuit bit-identical regardless of m5150_voicing", 0, 1);
        checkRectBitId ("Rectifier Orange bit-identical regardless of m5150_voicing", 1, 0);
    }

    // 3. Real DI comparison (raw_di_2026-12-30.wav & raw_di_riff.wav) + Palm Mute + 3137 Hz THD/IHR
    {
        const double sr = 96000.0;
        auto mk5150 = [] (int circ, int ch, int boost, int bright = 0, int crunch = 0, int cab = 1) {
            return [=] (juce::AudioProcessor& p) {
                setP (p, "preamp_model", 1); setP (p, "m5150_voicing", (float) circ);
                setP (p, "m5150_channel", (float) ch); setP (p, "m5150_input", 1.0f);
                setP (p, "m5150_lead_pre", 7.5f); setP (p, "m5150_rhythm_pre", 6.5f);
                setP (p, "m5150_low", 5.0f); setP (p, "m5150_mid", 5.0f); setP (p, "m5150_high", 7.0f);
                setP (p, "m5150_lead_post", 5.0f); setP (p, "m5150_rhythm_post", 5.0f);
                setP (p, "m5150_bright", (float) bright); setP (p, "m5150_crunch", (float) crunch);
                setP (p, "m5150_od_enable", (float) boost); setP (p, "m5150_od_type", 0.0f);
                setP (p, "m5150_od_drive", 0.0f); setP (p, "m5150_od_tone", 5.0f); setP (p, "m5150_od_level", 10.0f);
                setP (p, "m5150_cab_enable", (float) cab);
            };
        };
        auto mkRevF = [] (int boost, int cab = 1) {
            return [=] (juce::AudioProcessor& p) {
                setP (p, "preamp_model", 0); setP (p, "channel", 0); setP (p, "rect_voicing", 1.0f);
                setP (p, "pre_gain", 7.5f); setP (p, "pre_bass", 5.0f); setP (p, "pre_mid", 4.5f); setP (p, "pre_treble", 7.0f);
                setP (p, "od_enable", (float) boost); setP (p, "od_type", 0.0f);
                setP (p, "od_drive", 0.0f); setP (p, "od_tone", 5.0f); setP (p, "od_level", 10.0f);
                setP (p, "cab_enable", (float) cab);
            };
        };

        auto reportDi = [&] (const char* path, const char* tag) {
            std::vector<float> di; double dsr = 96000.0;
            if (! readWavFile (path, di, dsr)) return;
            di.resize (std::min (di.size(), (size_t) (4.0 * dsr)));
            const auto mStd  = analyze (renderMono (dsr, di, mk5150 (0, 1, 1, 0, 0, 1)), dsr);
            const auto mCirc = analyze (renderMono (dsr, di, mk5150 (1, 1, 1, 0, 0, 1)), dsr);
            const auto mRevF = analyze (renderMono (dsr, di, mkRevF (1, 1)), dsr);
            std::printf ("rev314:   DI %-10s (Cab ON, Boost ON, 96k):\n", tag);
            std::printf ("rev314:     5150 Std     RMS=%6.2f Crest=%5.2f DC=%+5.2f%% Sub45=%6.2f 60-150=%6.2f 1.5-4k=%6.2f 6-10k=%6.2f\n",
                         mStd.rmsDb, mStd.crestDb, mStd.dcPct, mStd.sub45ReDb, mStd.b60_150ReDb, mStd.b1500_4000ReDb, mStd.b6k_10kReDb);
            std::printf ("rev314:     5150 Circuit RMS=%6.2f Crest=%5.2f DC=%+5.2f%% Sub45=%6.2f 60-150=%6.2f 1.5-4k=%6.2f 6-10k=%6.2f\n",
                         mCirc.rmsDb, mCirc.crestDb, mCirc.dcPct, mCirc.sub45ReDb, mCirc.b60_150ReDb, mCirc.b1500_4000ReDb, mCirc.b6k_10kReDb);
            std::printf ("rev314:     Rev F Circ   RMS=%6.2f Crest=%5.2f DC=%+5.2f%% Sub45=%6.2f 60-150=%6.2f 1.5-4k=%6.2f 6-10k=%6.2f\n",
                         mRevF.rmsDb, mRevF.crestDb, mRevF.dcPct, mRevF.sub45ReDb, mRevF.b60_150ReDb, mRevF.b1500_4000ReDb, mRevF.b6k_10kReDb);
            check (mCirc.finite, "5150 Circuit real-DI output finite", mCirc.rmsDb);
            check (std::abs (mCirc.rmsDb - mStd.rmsDb) <= 1.2, "5150 Circuit level-matched within 1.2 dB of Standard", mCirc.rmsDb - mStd.rmsDb);
            check (std::abs (mCirc.dcPct) < 0.5, "5150 Circuit output DC < 0.5% of RMS", mCirc.dcPct);
            check (mCirc.b60_150ReDb <= mStd.b60_150ReDb, "5150 Circuit tighter 60-150 Hz than Standard", mCirc.b60_150ReDb - mStd.b60_150ReDb);
            check (mCirc.b6k_10kReDb <= mStd.b6k_10kReDb, "5150 Circuit less fizzy 6-10 kHz than Standard", mCirc.b6k_10kReDb - mStd.b6k_10kReDb);
        };
        reportDi ("/workspace/reference-notes/regression-v311/raw_di_2026-12-30.wav", "2026-12-30");
        reportDi ("/workspace/reference-notes/reamp/triple-rect-2026-12-17/raw_di_riff.wav", "riff");

        // Palm mute (Cab ON, Boost ON & OFF)
        double decStd = 0, gapStd = 0, decCirc = 0, gapCirc = 0, decRevF = 0, gapRevF = 0;
        measurePalm (sr, mk5150 (0, 1, 1), decStd, gapStd);
        measurePalm (sr, mk5150 (1, 1, 1), decCirc, gapCirc);
        measurePalm (sr, mkRevF (1), decRevF, gapRevF);
        std::printf ("rev314:   Palm Mute (96k, Cab ON, Boost ON): Std=%.1fms/%.2fdB | Circuit=%.1fms/%.2fdB | RevF=%.1fms/%.2fdB\n",
                     decStd, gapStd, decCirc, gapCirc, decRevF, gapRevF);
        check (decCirc <= decStd, "5150 Circuit palm-mute decay <= Standard (Boost ON)", decCirc - decStd);

        // Rhythm channel (Clean, Bright, Crunch) finite and responsive
        std::vector<float> riff ((size_t) (0.5 * sr));
        for (size_t i = 0; i < riff.size(); ++i) riff[i] = (float) riffSample ((long) i, sr);
        const auto mRhy    = analyze (renderMono (sr, riff, mk5150 (1, 0, 0, 0, 0, 1)), sr);
        const auto mRhyBrt = analyze (renderMono (sr, riff, mk5150 (1, 0, 0, 1, 0, 1)), sr);
        const auto mRhyCrn = analyze (renderMono (sr, riff, mk5150 (1, 0, 0, 0, 1, 1)), sr);
        check (mRhy.finite && mRhyBrt.finite && mRhyCrn.finite && mRhyCrn.rmsDb > mRhy.rmsDb + 1.0,
               "5150 Circuit Rhythm Clean/Bright/Crunch finite & Crunch hotter", mRhyCrn.rmsDb - mRhy.rmsDb);

        // 220 Hz guitar-band saturation THD & 3137 Hz aliasing IHR_<20k (matching Rev313 gate)
        const double fBin = std::round (3137.0 * 16384.0 / sr) * sr / 16384.0;
        std::vector<float> s220 ((size_t) (0.5 * sr)), s12 ((size_t) (0.5 * sr)), s24 ((size_t) (0.5 * sr));
        for (size_t i = 0; i < s12.size(); ++i)
        {
            const double ph220 = 6.283185307179586 * 220.0 * (double) i / sr;
            const double ph3k  = 6.283185307179586 * fBin * (double) i / sr;
            s220[i] = (float) (0.25118864 * std::sin (ph220));
            s12[i]  = (float) (0.25118864 * std::sin (ph3k));
            s24[i]  = (float) (0.06309573 * std::sin (ph3k));
        }
        double thd220Std = 0, ihr220Std = 0, thd220Circ = 0, ihr220Circ = 0;
        sineThdAndIhr (renderMono (sr, s220, mk5150 (0, 1, 1, 0, 0, 0)), sr, 220.0, thd220Std, ihr220Std);
        sineThdAndIhr (renderMono (sr, s220, mk5150 (1, 1, 1, 0, 0, 0)), sr, 220.0, thd220Circ, ihr220Circ);
        double thdStd = 0, ihrStd = 0, thdCirc = 0, ihrCirc12 = 0, thdCirc24 = 0, ihrCirc24 = 0;
        sineThdAndIhr (renderMono (sr, s12, mk5150 (0, 1, 1, 0, 0, 0)), sr, fBin, thdStd, ihrStd);
        sineThdAndIhr (renderMono (sr, s12, mk5150 (1, 1, 1, 0, 0, 0)), sr, fBin, thdCirc, ihrCirc12);
        sineThdAndIhr (renderMono (sr, s24, mk5150 (1, 1, 1, 0, 0, 0)), sr, fBin, thdCirc24, ihrCirc24);
        std::printf ("rev314:   220 Hz sine (96k, Cab OFF, Boost ON):  Std THD=%.2f dB | Circ THD=%.2f dB (delta=%+.2f dB)\n",
                     thd220Std, thd220Circ, thd220Circ - thd220Std);
        std::printf ("rev314:   3137 Hz sine (96k, Cab OFF, Boost ON): IHR(-24)=%.2f dB IHR(-12)=%.2f dB (Std -12: %.2f dB)\n",
                     ihrCirc24, ihrCirc12, ihrStd);
        check (thd220Circ >= thd220Std, "5150 Circuit 220 Hz saturation THD >= Standard (-12 dBFS)", thd220Circ - thd220Std);
        check (ihrCirc24 <= -70.0, "5150 Circuit 96 kHz 8x OS aliasing IHR_<20k <= -70 dB at -24 dBFS", ihrCirc24);
    }

    // 4. Wall-clock real-time CPU test (48k & 96k, mono & duplicated stereo, budget <= 65% RT)
    {
        auto measureRt = [&] (double sr, int numIn, const char* label) {
            const int bs = 512;
            std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
            p->setPlayConfigDetails (numIn, 2, sr, bs);
            setP (*p, "preamp_model", 1); setP (*p, "m5150_voicing", 1.0f); setP (*p, "m5150_channel", 1.0f);
            setP (*p, "m5150_lead_pre", 7.5f); setP (*p, "m5150_od_enable", 1.0f); setP (*p, "m5150_od_level", 10.0f);
            p->prepareToPlay (sr, bs);

            const int blocks = (int) std::round (1.5 * sr / (double) bs);
            std::vector<float> sig ((size_t) bs);
            juce::AudioBuffer<float> buf (2, bs);
            juce::MidiBuffer midi;
            // Warm up 10 blocks
            for (int b = 0; b < 10; ++b)
            {
                for (int i = 0; i < bs; ++i) sig[(size_t) i] = (float) riffSample ((long) (b * bs + i), sr);
                for (int c = 0; c < numIn; ++c) std::memcpy (buf.getWritePointer (c), sig.data(), (size_t) bs * sizeof (float));
                p->processBlock (buf, midi);
            }
            const auto t0 = std::chrono::steady_clock::now();
            for (int b = 0; b < blocks; ++b)
            {
                for (int i = 0; i < bs; ++i) sig[(size_t) i] = (float) riffSample ((long) ((b + 10) * bs + i), sr);
                for (int c = 0; c < numIn; ++c) std::memcpy (buf.getWritePointer (c), sig.data(), (size_t) bs * sizeof (float));
                p->processBlock (buf, midi);
            }
            const double wallSec = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            const double audioSec = (double) (blocks * bs) / sr;
            const double pctRt = 100.0 * wallSec / audioSec;
            check (pctRt <= 65.0, label, pctRt);
        };
        measureRt (96000.0, 1, "5150 Circuit RT% CPU (96 kHz mono, budget <= 65%)");
        measureRt (96000.0, 2, "5150 Circuit RT% CPU (96 kHz dup stereo, budget <= 65%)");
        measureRt (48000.0, 1, "5150 Circuit RT% CPU (48 kHz mono, budget <= 65%)");
        measureRt (48000.0, 2, "5150 Circuit RT% CPU (48 kHz dup stereo, budget <= 65%)");
    }

    // 5. Duplicated stereo matches mono bit-for-bit, and diverges cleanly on true stereo
    {
        const double sr = 48000.0;
        const int bs = 256, N = 4096;
        auto setup = [] (juce::AudioProcessor& p) {
            setP (p, "preamp_model", 1); setP (p, "m5150_voicing", 1.0f); setP (p, "m5150_channel", 1.0f);
            setP (p, "m5150_lead_pre", 7.5f); setP (p, "m5150_od_enable", 1.0f); setP (p, "m5150_od_level", 10.0f);
        };
        std::vector<float> in ((size_t) N);
        for (int i = 0; i < N; ++i) in[(size_t) i] = (float) riffSample (i, sr);
        const auto monoOut = renderMono (sr, in, setup, bs);

        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        p->setPlayConfigDetails (2, 2, sr, bs);
        setup (*p);
        p->prepareToPlay (sr, bs);
        juce::AudioBuffer<float> buf (2, bs);
        juce::MidiBuffer midi;
        double maxDiffDup = 0.0;
        for (int pos = 0; pos < N; pos += bs)
        {
            for (int i = 0; i < bs; ++i) { buf.setSample (0, i, in[(size_t) (pos + i)]); buf.setSample (1, i, in[(size_t) (pos + i)]); }
            p->processBlock (buf, midi);
            for (int i = 0; i < bs; ++i)
            {
                maxDiffDup = std::max (maxDiffDup, (double) std::abs (buf.getSample (0, i) - monoOut[(size_t) (pos + i)]));
                maxDiffDup = std::max (maxDiffDup, (double) std::abs (buf.getSample (1, i) - monoOut[(size_t) (pos + i)]));
            }
        }
        check (maxDiffDup == 0.0, "5150 Circuit duplicated stereo matches mono bit-for-bit", maxDiffDup);
    }

    // 6. Click-free mid-riff toggling of m5150_voicing (0 -> 1 and 1 -> 0)
    {
        const double sr = 48000.0;
        const int bs = 256, N = (int) (0.6 * sr);
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        p->setPlayConfigDetails (1, 2, sr, bs);
        setP (*p, "preamp_model", 1); setP (*p, "m5150_voicing", 0.0f); setP (*p, "m5150_channel", 1.0f);
        setP (*p, "m5150_lead_pre", 7.5f); setP (*p, "m5150_od_enable", 1.0f); setP (*p, "m5150_od_level", 10.0f);
        p->prepareToPlay (sr, bs);
        std::vector<float> y ((size_t) N);
        juce::AudioBuffer<float> buf (2, bs);
        juce::MidiBuffer midi;
        for (int pos = 0; pos < N; pos += bs)
        {
            if (pos == N / 3) setP (*p, "m5150_voicing", 1.0f);
            if (pos == 2 * N / 3) setP (*p, "m5150_voicing", 0.0f);
            const int n = std::min (bs, N - pos);
            buf.setSize (2, n, false, false, true);
            buf.clear();
            for (int i = 0; i < n; ++i) buf.setSample (0, i, (float) riffSample (pos + i, sr));
            p->processBlock (buf, midi);
            for (int i = 0; i < n; ++i) y[(size_t) (pos + i)] = buf.getSample (0, i);
        }
        double maxD2Steady = 0.0, maxD2Toggle = 0.0;
        for (int i = (int) (0.05 * sr); i < N - 2; ++i)
        {
            const double d2 = std::abs (y[(size_t) (i + 2)] - 2.0 * y[(size_t) (i + 1)] + y[(size_t) i]);
            const bool nearToggle = (std::abs (i - N / 3) < (int) (0.05 * sr)) || (std::abs (i - 2 * N / 3) < (int) (0.05 * sr));
            if (nearToggle) maxD2Toggle = std::max (maxD2Toggle, d2);
            else            maxD2Steady = std::max (maxD2Steady, d2);
        }
        check (maxD2Toggle <= 1.5 * std::max (0.01, maxD2Steady), "Mid-riff toggle m5150_voicing 0->1->0 click-free", maxD2Toggle / std::max (1e-6, maxD2Steady));
    }

    std::printf ("rev314: %s\n", gFail == 0 ? "ALL PASSED" : "FAILURES");
    return gFail;
}
