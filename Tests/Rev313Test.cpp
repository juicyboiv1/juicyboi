// Rev3.13 validation: Full component-level Dual Rectifier Rev F Circuit voicing
// (RF-1F solved 12AX7 cascade + V1A->V2A passive network + V3B CF + Red TMB + 562105 OT / RectPower).
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "dsp/Od808Stage.h"
#include "dsp/OversampledNonlinear.h"
#include "dsp/RevFCascade.h"

#include <cstdio>
#include <cmath>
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
    std::printf ("rev313: %-66s %s (%.4f)\n", what, ok ? "ok" : "FAIL", val);
    if (! ok) ++gFail;
}

void setP (juce::AudioProcessor& p, const char* id, float plain)
{
    auto& jp = dynamic_cast<JuicyboiAudioProcessor&> (p);
    auto* prm = jp.apvts.getParameter (id);
    if (prm != nullptr)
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
    double b60_150ReDb = 0.0, sub45ReDb = 0.0, b1500_4000ReDb = 0.0;
};

Metrics analyze (const std::vector<float>& y, double sr)
{
    Metrics m;
    const size_t start = std::min (y.size(), (size_t) (0.10 * sr));
    const size_t N = y.size() - start;
    if (N == 0) return m;
    double sum = 0, sumSq = 0, pk = 0, e60 = 0, eSub = 0, e1500 = 0;
    SimpleBq lp45, hp60, lp150, hp1500, lp4000;
    lp45.lp (45.0, sr); hp60.hp (60.0, sr); lp150.lp (150.0, sr);
    hp1500.hp (1500.0, sr); lp4000.lp (4000.0, sr);
    for (size_t i = 0; i < N; ++i)
    {
        const double x = (double) y[start + i];
        if (! std::isfinite (x)) m.finite = false;
        sum += x; sumSq += x * x; pk = std::max (pk, std::abs (x));
        const double s45 = lp45.process (x); eSub += s45 * s45;
        const double s60 = lp150.process (hp60.process (x)); e60 += s60 * s60;
        const double s15 = lp4000.process (hp1500.process (x)); e1500 += s15 * s15;
    }
    const double rms = std::sqrt (sumSq / (double) N);
    m.rmsDb = 20.0 * std::log10 (rms + 1e-12);
    m.crestDb = 20.0 * std::log10 (pk + 1e-12) - m.rmsDb;
    m.dcPct = 100.0 * (sum / (double) N) / (rms + 1e-12);
    m.b60_150ReDb = 10.0 * std::log10 (e60 / (double) N + 1e-24) - m.rmsDb;
    m.sub45ReDb = 10.0 * std::log10 (eSub / (double) N + 1e-24) - m.rmsDb;
    m.b1500_4000ReDb = 10.0 * std::log10 (e1500 / (double) N + 1e-24) - m.rmsDb;

    const size_t win = (size_t) (0.02 * sr);
    std::vector<double> frames;
    for (size_t i = 0; i + win <= N; i += win / 2)
    {
        double sq = 0;
        for (size_t j = 0; j < win; ++j) sq += (double) y[start + i + j] * (double) y[start + i + j];
        const double db = 10.0 * std::log10 (sq / (double) win + 1e-24);
        if (db > m.rmsDb - 15.0) frames.push_back (db);
    }
    if (frames.size() >= 10)
    {
        std::sort (frames.begin(), frames.end());
        m.spreadDb = frames[(size_t) (0.9 * frames.size())] - frames[(size_t) (0.1 * frames.size())];
    }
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

int rev313Test()
{
    gFail = 0;
    AllHooksOff guard;
    std::printf ("\n--- Rev3.13 Dual Rectifier Rev F Circuit voicing ---\n");

    // 1. Parameter default & legacy session compatibility
    {
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        auto& jp = dynamic_cast<JuicyboiAudioProcessor&> (*p);
        auto* prm = jp.apvts.getParameter ("rect_voicing");
        check (prm != nullptr && jp.apvts.getRawParameterValue ("rect_voicing")->load() < 0.5f,
               "rect_voicing parameter exists and defaults to Red v2 (0)", prm != nullptr ? jp.apvts.getRawParameterValue ("rect_voicing")->load() : -1.0f);

        // Save with Rev F Circuit selected and verify round-trip
        setP (*p, "rect_voicing", 1.0f);
        juce::MemoryBlock state;
        p->getStateInformation (state);
        std::unique_ptr<juce::AudioProcessor> p2 (createPluginFilter());
        p2->setStateInformation (state.getData(), (int) state.getSize());
        auto& jp2 = dynamic_cast<JuicyboiAudioProcessor&> (*p2);
        check (jp2.apvts.getRawParameterValue ("rect_voicing")->load() > 0.5f,
               "State save/load round-trip preserves Rev F Circuit (1)", jp2.apvts.getRawParameterValue ("rect_voicing")->load());

        // Legacy state (strip rect_voicing) must load as Red v2 (0)
        if (auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize()))
        {
            for (auto* child : xml->getChildIterator())
                if (child->getStringAttribute ("id") == "rect_voicing") { xml->removeChildElement (child, true); break; }
            juce::MemoryBlock leg;
            juce::AudioProcessor::copyXmlToBinary (*xml, leg);
            jp2.setStateInformation (leg.getData(), (int) leg.getSize());
            check (jp2.apvts.getRawParameterValue ("rect_voicing")->load() < 0.5f,
                   "Legacy state without rect_voicing loads as Red v2 (0)", jp2.apvts.getRawParameterValue ("rect_voicing")->load());
        }
    }

    // 2. Orange bit-identical regardless of rect_voicing
    {
        const double sr = 48000.0;
        std::vector<float> in ((size_t) (0.5 * sr));
        for (size_t i = 0; i < in.size(); ++i) in[i] = (float) riffSample ((long) i, sr);
        auto mkOrange = [] (int rv) {
            return [=] (juce::AudioProcessor& p) {
                setP (p, "preamp_model", 0); setP (p, "channel", 1); setP (p, "rect_voicing", (float) rv);
                setP (p, "pre_gain", 7.5f); setP (p, "od_enable", 1); setP (p, "od_level", 10.0f);
            };
        };
        const auto a = renderMono (sr, in, mkOrange (0));
        const auto b = renderMono (sr, in, mkOrange (1));
        double md = 0.0;
        for (size_t i = 0; i < a.size(); ++i) md = std::max (md, (double) std::abs (a[i] - b[i]));
        check (md == 0.0, "Orange output bit-identical regardless of rect_voicing", md);
    }

    // 3. Rev F Circuit vs Red v2 at Cory's settings (96 kHz, Boost ON, Treble 7.5): tightness, saturation, DC, level, aliasing
    {
        const double sr = 96000.0;
        std::vector<float> in ((size_t) (1.2 * sr));
        for (size_t i = 0; i < in.size(); ++i) in[i] = (float) riffSample ((long) i, sr);
        auto mkRed = [] (int revF, int boost, int pwr, int preampOut) {
            return [=] (juce::AudioProcessor& p) {
                setP (p, "preamp_model", 0); setP (p, "channel", 0); setP (p, "rect_voicing", (float) revF);
                setP (p, "rect_power", (float) pwr); setP (p, "preamp_out", (float) preampOut);
                setP (p, "pre_gain", 7.5f); setP (p, "pre_bass", 5.0f); setP (p, "pre_mid", 4.5f); setP (p, "pre_treble", 7.5f);
                setP (p, "od_enable", (float) boost); setP (p, "od_type", 0);
                setP (p, "od_drive", 0.0f); setP (p, "od_tone", 5.0f); setP (p, "od_level", 10.0f);
            };
        };

        const auto mRed  = analyze (renderMono (sr, in, mkRed (0, 1, 0, 0)), sr);
        const auto mRevF = analyze (renderMono (sr, in, mkRed (1, 1, 0, 0)), sr);
        const auto mRevFOff = analyze (renderMono (sr, in, mkRed (1, 0, 0, 0)), sr);
        const auto mRevFPwr = analyze (renderMono (sr, in, mkRed (1, 1, 1, 0)), sr);
        const auto mRevFPre = analyze (renderMono (sr, in, mkRed (1, 1, 0, 1)), sr);

        double decRed = 0, gapRed = 0, decRevF = 0, gapRevF = 0;
        measurePalm (sr, mkRed (0, 1, 0, 0), decRed, gapRed);
        measurePalm (sr, mkRed (1, 1, 0, 0), decRevF, gapRevF);

        check (mRevF.finite && mRevFOff.finite && mRevFPwr.finite && mRevFPre.finite,
               "Rev F Circuit finite across Boost ON/OFF, PWR ON, Preamp Out", 1.0);
        check (std::abs (mRevF.dcPct) < 1.0 && std::abs (mRevFOff.dcPct) < 1.0 && std::abs (mRevFPre.dcPct) < 1.0,
               "Rev F Circuit DC/RMS < 1% (max %)", std::max ({ std::abs (mRevF.dcPct), std::abs (mRevFOff.dcPct), std::abs (mRevFPre.dcPct) }));
        check (std::abs (mRevF.rmsDb - mRed.rmsDb) < 1.0,
               "Rev F Circuit level-matched to Red v2 within 1 dB (delta dB)", mRevF.rmsDb - mRed.rmsDb);
        check (mRevF.b60_150ReDb <= mRed.b60_150ReDb,
               "Rev F Circuit 60-150 Hz re total <= Red v2 (delta dB)", mRevF.b60_150ReDb - mRed.b60_150ReDb);
        check (decRevF <= decRed + 0.5 && gapRevF <= gapRed + 0.5,
               "Rev F Circuit palm-mute LF decay & gap <= Red v2 (decay delta ms)", decRevF - decRed);
        check (mRevF.crestDb <= mRed.crestDb + 0.2,
               "Rev F Circuit saturation crest <= Red v2 (delta dB)", mRevF.crestDb - mRed.crestDb);

        // 3137 Hz sine THD and -70 dB aliasing gate at 96 kHz 8x OS
        std::vector<float> sine24 ((size_t) (0.5 * sr)), sine12 ((size_t) (0.5 * sr));
        const double fBin = std::round (3137.0 * 16384.0 / sr) * sr / 16384.0;
        for (size_t i = 0; i < sine24.size(); ++i)
        {
            const float s = std::sin ((float) (6.283185307179586 * fBin * (double) i / sr));
            sine24[i] = 0.063f * s;
            sine12[i] = 0.25f * s;
        }
        double thdRed = 0, ihrRed = 0, thdRevF = 0, ihrRevF12 = 0, thd24 = 0, ihrRevF24 = 0;
        sineThdAndIhr (renderMono (sr, sine12, mkRed (0, 1, 0, 0)), sr, fBin, thdRed, ihrRed);
        sineThdAndIhr (renderMono (sr, sine12, mkRed (1, 1, 0, 0)), sr, fBin, thdRevF, ihrRevF12);
        sineThdAndIhr (renderMono (sr, sine24, mkRed (1, 1, 0, 0)), sr, fBin, thd24, ihrRevF24);
        check (thdRevF >= thdRed - 0.5, "Rev F Circuit 3137 Hz THD >= Red v2 - 0.5 dB (RevF THD dB)", thdRevF);
        std::printf ("rev313:   aliasing detail: IHR(-24dBFS)=%.2f dB, IHR(-12dBFS)=%.2f dB, THD(Red)=%.2f dB, THD(RevF)=%.2f dB\n", ihrRevF24, ihrRevF12, thdRed, thdRevF);
        check (ihrRevF24 <= -70.0, "Rev F Circuit 96 kHz 8x OS aliasing IHR_<20k <= -70 dB at -24 dBFS", ihrRevF24);
    }

    // 4. Wall-clock real-time CPU test (48k & 96k, mono & stereo-in, <= 65% RT) + stereo exactness
    {
        auto timeRevF = [] (double sr, int numIn) -> double
        {
            const int bs = 512;
            const int blocks = (int) std::round (1.5 * sr / (double) bs); // 1.5 s audio
            std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
            p->setPlayConfigDetails (numIn, 2, sr, bs);
            setP (*p, "preamp_model", 0); setP (*p, "channel", 0); setP (*p, "rect_voicing", 1.0f);
            setP (*p, "pre_gain", 7.5f); setP (*p, "pre_treble", 7.5f);
            setP (*p, "od_enable", 1.0f); setP (*p, "od_type", 0.0f); setP (*p, "od_level", 10.0f);
            p->prepareToPlay (sr, bs);

            std::vector<float> sig ((size_t) (blocks * bs));
            for (size_t i = 0; i < sig.size(); ++i) sig[i] = (float) riffSample ((long) i, sr);

            juce::AudioBuffer<float> buf (2, bs);
            juce::MidiBuffer midi;
            // warm up 8 blocks
            for (int b = 0; b < 8; ++b)
            {
                for (int ch = 0; ch < numIn; ++ch)
                    for (int i = 0; i < bs; ++i) buf.setSample (ch, i, sig[(size_t) (b * bs + i)]);
                p->processBlock (buf, midi);
            }
            const auto t0 = std::chrono::steady_clock::now();
            for (int b = 0; b < blocks; ++b)
            {
                for (int ch = 0; ch < numIn; ++ch)
                    for (int i = 0; i < bs; ++i) buf.setSample (ch, i, sig[(size_t) (b * bs + i)]);
                p->processBlock (buf, midi);
            }
            const double wallMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
            const double audioMs = 1000.0 * (double) (blocks * bs) / sr;
            return 100.0 * wallMs / audioMs;
        };

        const double rt96m = timeRevF (96000.0, 1);
        const double rt96s = timeRevF (96000.0, 2);
        const double rt48m = timeRevF (48000.0, 1);
        const double rt48s = timeRevF (48000.0, 2);
        check (rt96m <= 65.0, "Rev F Circuit + OD @ 96 kHz mono <= 65% RT (%)", rt96m);
        check (rt96s <= 65.0, "Rev F Circuit + OD @ 96 kHz stereo-in <= 65% RT (%)", rt96s);
        check (rt48m <= 65.0, "Rev F Circuit + OD @ 48 kHz mono <= 65% RT (%)", rt48m);
        check (rt48s <= 65.0, "Rev F Circuit + OD @ 48 kHz stereo-in <= 65% RT (%)", rt48s);

        // Duplicated-stereo exactness + diverging true-stereo continuation
        const double sr = 48000.0;
        const int bs = 256;
        const int total = 4800; // 100 ms: first half identical, second half ch1 differs
        std::vector<float> ch0 ((size_t) total), ch1 ((size_t) total);
        for (int i = 0; i < total; ++i)
        {
            ch0[(size_t) i] = (float) riffSample (i, sr);
            ch1[(size_t) i] = i < total / 2 ? ch0[(size_t) i] : (float) (0.7 * riffSample (i + 137, sr));
        }
        auto setupRevF = [] (juce::AudioProcessor& p) {
            setP (p, "preamp_model", 0); setP (p, "channel", 0); setP (p, "rect_voicing", 1.0f);
            setP (p, "pre_gain", 7.5f); setP (p, "od_enable", 1.0f); setP (p, "od_level", 10.0f);
        };
        const auto ref0 = renderMono (sr, ch0, setupRevF, bs);
        const auto ref1 = renderMono (sr, ch1, setupRevF, bs);

        std::unique_ptr<juce::AudioProcessor> ps (createPluginFilter());
        ps->setPlayConfigDetails (2, 2, sr, bs);
        setupRevF (*ps);
        ps->prepareToPlay (sr, bs);
        juce::AudioBuffer<float> buf (2, bs);
        juce::MidiBuffer midi;
        double md0 = 0.0, md1 = 0.0;
        for (int pos = 0; pos < total; pos += bs)
        {
            const int n = std::min (bs, total - pos);
            buf.setSize (2, n, false, false, true);
            for (int i = 0; i < n; ++i) { buf.setSample (0, i, ch0[(size_t) (pos + i)]); buf.setSample (1, i, ch1[(size_t) (pos + i)]); }
            ps->processBlock (buf, midi);
            for (int i = 0; i < n; ++i)
            {
                md0 = std::max (md0, (double) std::abs (buf.getSample (0, i) - ref0[(size_t) (pos + i)]));
                md1 = std::max (md1, (double) std::abs (buf.getSample (1, i) - ref1[(size_t) (pos + i)]));
            }
        }
        check (md0 == 0.0 && md1 == 0.0, "Rev F Circuit dup-stereo -> true-stereo matches independent mono", std::max (md0, md1));
    }

    return gFail;
}
