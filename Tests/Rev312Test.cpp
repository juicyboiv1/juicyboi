// Rev3.12 gain restoration & full-quality modeling checks (docs/rev3.12-gain-restore.md).
#include "PluginProcessor.h"
#include "LevelTaper.h"
#include "dsp/Od808Stage.h"
#include "dsp/Sd1Stage.h"
#include "dsp/ChannelVoice.h"
#include "dsp/Amp5150.h"
#include "dsp/OversampledNonlinear.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <cmath>
#include <cstdio>
#include <vector>
#include <algorithm>
#include <functional>
#include <chrono>

extern juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

namespace
{
using namespace jb::dsp;

int gFail = 0;
void check (bool ok, const char* msg, double val = 0.0)
{
    std::printf ("  %-66s %s (%.4g)\n", msg, ok ? "ok" : "FAIL", val);
    if (! ok) ++gFail;
}

void setP (juce::AudioProcessor& p, const char* id, float v)
{
    auto& jp = dynamic_cast<JuicyboiAudioProcessor&> (p);
    if (auto* param = jp.apvts.getParameter (id))
        param->setValueNotifyingHost (param->convertTo0to1 (v));
}

// Synthetic palm-mute riff (E2 power chord bursts + sustained ring)
double riffSample (long i, double sr)
{
    const double t = (double) i / sr;
    const double beat = std::fmod (t, 0.25);
    const double env = (beat < 0.01 ? beat / 0.01 : std::exp (-(beat - 0.01) / 0.065));
    double s = 0.0;
    for (int h = 1; h <= 7; ++h)
        s += (1.0 / h) * std::sin (6.283185307 * 82.41 * h * t + 0.7 * h * h);
    return 0.45 * env * s;
}

struct AllHooksOff
{
    bool pLegRed, p36, p372, p39, p310R, p3105, p3115, pOdLeg, pOd310, pOsLeg;
    AllHooksOff()
        : pLegRed (JuicyboiAudioProcessor::legacyRedVoice.exchange (false)),
          p36     (JuicyboiAudioProcessor::rev36RedVoicing.exchange (false)),
          p372    (JuicyboiAudioProcessor::rev372RedVoicing.exchange (false)),
          p39     (JuicyboiAudioProcessor::rev39RedVoicing.exchange (false)),
          p310R   (JuicyboiAudioProcessor::rev310RedVoicing.exchange (false)),
          p3105   (JuicyboiAudioProcessor::rev3105150Voicing.exchange (false)),
          p3115   (JuicyboiAudioProcessor::rev3115150Voicing.exchange (false)),
          pOdLeg  (Od808Stage::legacyMakeup.exchange (false)),
          pOd310  (Od808Stage::rev310Calibration.exchange (false)),
          pOsLeg  (OversampledNonlinear::legacyRateFactor.exchange (false)) {}
    ~AllHooksOff()
    {
        JuicyboiAudioProcessor::legacyRedVoice   = pLegRed;
        JuicyboiAudioProcessor::rev36RedVoicing  = p36;
        JuicyboiAudioProcessor::rev372RedVoicing = p372;
        JuicyboiAudioProcessor::rev39RedVoicing  = p39;
        JuicyboiAudioProcessor::rev310RedVoicing = p310R;
        JuicyboiAudioProcessor::rev3105150Voicing = p3105;
        JuicyboiAudioProcessor::rev3115150Voicing = p3115;
        Od808Stage::legacyMakeup                 = pOdLeg;
        Od808Stage::rev310Calibration            = pOd310;
        OversampledNonlinear::legacyRateFactor   = pOsLeg;
    }
};

std::vector<float> renderSignal (double sr, const std::vector<float>& in,
                                 const std::function<void (juce::AudioProcessor&)>& setup)
{
    const int bs = 256;
    std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
    p->setPlayConfigDetails (1, 2, sr, bs);
    setP (*p, "cab_enable", 0.0f);
    setP (*p, "m5150_cab_enable", 0.0f);
    setup (*p);
    p->prepareToPlay (sr, bs);
    p->reset();

    juce::AudioBuffer<float> buf (2, bs);
    juce::MidiBuffer midi;
    std::vector<float> out;
    out.reserve (in.size());
    for (size_t t = 0; t < in.size(); t += (size_t) bs)
    {
        const int len = (int) std::min ((size_t) bs, in.size() - t);
        buf.setSize (2, len, false, true, true);
        buf.clear();
        for (int i = 0; i < len; ++i) buf.setSample (0, i, in[t + (size_t) i]);
        p->processBlock (buf, midi);
        for (int i = 0; i < len; ++i) out.push_back (buf.getSample (0, i));
    }
    return out;
}

struct Metrics { double rms = 0, dcPct = 0, asymDb = 0, spreadDb = 0; bool finite = true; };

Metrics analyze (const std::vector<float>& y, double sr)
{
    Metrics m;
    const size_t start = (size_t) (0.25 * sr);
    double sumSq = 0, sumDC = 0, pkPos = 0, pkNeg = 0;
    size_t n = 0;
    for (size_t i = start; i < y.size(); ++i)
    {
        if (! std::isfinite (y[i])) { m.finite = false; return m; }
        sumSq += (double) y[i] * y[i];
        sumDC += y[i];
        if (y[i] > pkPos) pkPos = y[i];
        if (-y[i] > pkNeg) pkNeg = -y[i];
        ++n;
    }
    m.rms = std::sqrt (sumSq / std::max<size_t> (1, n));
    m.dcPct = 100.0 * (sumDC / std::max<size_t> (1, n)) / std::max (1e-12, m.rms);
    m.asymDb = 20.0 * std::log10 ((pkPos + 1e-12) / (pkNeg + 1e-12));

    const size_t w20 = (size_t) (0.02 * sr);
    std::vector<double> envDb;
    for (size_t i = start; i + w20 <= y.size(); i += w20)
    {
        double e = 0;
        for (size_t j = 0; j < w20; ++j) e += (double) y[i + j] * y[i + j];
        const double r = std::sqrt (e / (double) w20);
        if (r > 1e-4) envDb.push_back (20.0 * std::log10 (r));
    }
    if (envDb.size() >= 10)
    {
        std::sort (envDb.begin(), envDb.end());
        m.spreadDb = envDb[(size_t) (0.9 * (double) (envDb.size() - 1))]
                   - envDb[(size_t) (0.1 * (double) (envDb.size() - 1))];
    }
    return m;
}

void sineThdAndIhr (const std::vector<float>& y, double sr, double f0, double& thdDb, double& ihr20kDb)
{
    const size_t N = 16384;
    const size_t start = y.size() > N ? y.size() - N : 0;
    const size_t M = y.size() - start;
    // DFT at fundamental, harmonics, and sample of inharmonic frequencies <20 kHz
    // Using exact Goertzel / FFT via simple radix-2 Cooley-Tukey on M=16384
    std::vector<double> re (N, 0.0), im (N, 0.0);
    for (size_t i = 0; i < M && i < N; ++i)
    {
        const double ph = 6.283185307179586 * (double) i / (double) N;
        const double w = 0.35875 - 0.48829 * std::cos (ph) + 0.14128 * std::cos (2.0 * ph) - 0.01168 * std::cos (3.0 * ph);
        re[i] = (double) y[start + i] * w;
    }
    // Bit-reversal + iterative FFT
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
        const double p = re[k] * re[k] + im[k] * im[k];
        if (f < 30.0) continue;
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

int rev312Test()
{
    gFail = 0;
    AllHooksOff guard;
    std::printf ("\n--- Rev3.12 Gain restoration, solved 5150 triodes & 8x/16x oversampling ---\n");

    // 1. Oversampling rate table (8x @ 96 kHz, 16x @ 44.1/48 kHz) & latency reported
    {
        check (OversampledNonlinear::factorLog2For (44100.0) == 4, "44.1 kHz oversampling = 16x (log2=4)", (double) OversampledNonlinear::factorLog2For (44100.0));
        check (OversampledNonlinear::factorLog2For (48000.0) == 4, "48 kHz oversampling = 16x (log2=4)", (double) OversampledNonlinear::factorLog2For (48000.0));
        check (OversampledNonlinear::factorLog2For (96000.0) == 3, "96 kHz oversampling = 8x (log2=3)", (double) OversampledNonlinear::factorLog2For (96000.0));
        check (OversampledNonlinear::factorLog2For (192000.0) == 2, "192 kHz oversampling = 4x (log2=2)", (double) OversampledNonlinear::factorLog2For (192000.0));
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        p->setPlayConfigDetails (1, 2, 96000.0, 256);
        p->prepareToPlay (96000.0, 256);
        check (p->getLatencySamples() > 0, "96 kHz host latency > 0 and reported", (double) p->getLatencySamples());
    }

    // 2. OD-808 Level 10 push restored vs v3.7.2 & v3.11; SD-1 untouched
    {
        const double osRate = 384000.0;
        auto measureOdRmsDb = [&] (bool leg, bool r310) {
            Od808Stage::legacyMakeup = leg;
            Od808Stage::rev310Calibration = r310;
            Od808Stage od;
            od.prepare (osRate);
            od.setParameters (0.0f, 0.5f, jb::taper::boostLevelKnobToGain (10.0f));
            od.snap();
            double sumSq = 0.0;
            const long n = 96000;
            for (long i = 0; i < n; ++i)
            {
                od.beginFrame();
                const float y = od.process ((float) riffSample (i, osRate), 0);
                sumSq += (double) y * y;
            }
            Od808Stage::legacyMakeup = false;
            Od808Stage::rev310Calibration = false;
            return 20.0 * std::log10 (std::sqrt (sumSq / (double) n) + 1e-12);
        };
        const double r372 = measureOdRmsDb (true, false);
        const double r311 = measureOdRmsDb (false, true);
        const double r312 = measureOdRmsDb (false, false);
        check (r312 >= r372 - 0.5 && (r312 - r311) > 12.0,
               "OD-808 Level 10 push >= v3.7.2 and >+12 dB over v3.11 (dB vs v3.7.2)", r312 - r372);
        check (std::abs (Sd1Stage::makeup - 3.8637) < 1e-6, "SD-1 makeup untouched (3.8637)", Sd1Stage::makeup);
    }

    // 3. Rectifier Red v2: V1A & low-end HPs untouched; V2A/V2B restored; DC ~0; Preamp Out clean
    {
        const auto v372 = voicings::redV2Rev372();
        const auto v312 = voicings::redV2Rev312();
        const bool v1aSame = v312.stages[0].gain == v372.stages[0].gain
                          && v312.stages[0].bias == v372.stages[0].bias
                          && v312.stages[0].posHardness == v372.stages[0].posHardness
                          && v312.stages[0].negHardness == v372.stages[0].negHardness
                          && v312.stages[0].couplingHpHz == v372.stages[0].couplingHpHz
                          && v312.inputTightHpHz == v372.inputTightHpHz
                          && v312.stages[1].couplingHpHz == v372.stages[1].couplingHpHz
                          && v312.stages[2].couplingHpHz == v372.stages[2].couplingHpHz;
        check (v1aSame, "Rectifier Red v2 V1A and low-end HPs untouched", v312.stages[0].gain);
        check (v312.stages[1].gain >= 11.7f && v312.stages[2].gain >= 9.6f,
               "Rectifier Red v2 V2A/V2B drive restored (V2B gain)", v312.stages[2].gain);
        check (v312.preampOutRecoveryDrive == 0.0f && v312.recoveryOutDcHz >= 10.0,
               "Rectifier Red v2 keeps v3.10 DC blocker & clean Preamp Out", v312.recoveryOutDcHz);

        const double sr = 96000.0;
        std::vector<float> in ((size_t) (1.2 * sr));
        for (size_t i = 0; i < in.size(); ++i) in[i] = (float) riffSample ((long) i, sr);

        auto rectSetup = [] (int preampOut, int boost) {
            return [=] (juce::AudioProcessor& p) {
                setP (p, "preamp_model", 0); setP (p, "channel", 0); setP (p, "preamp_out", (float) preampOut);
                setP (p, "pre_gain", 8.0f); setP (p, "pre_bass", 6.5f); setP (p, "pre_mid", 4.5f); setP (p, "pre_treble", 7.5f);
                setP (p, "od_enable", (float) boost); setP (p, "od_type", 0); setP (p, "od_drive", 0.0f); setP (p, "od_tone", 5.0f); setP (p, "od_level", 10.0f);
            };
        };
        const auto mFull = analyze (renderSignal (sr, in, rectSetup (0, 1)), sr);
        const auto mPre  = analyze (renderSignal (sr, in, rectSetup (1, 0)), sr);
        check (mFull.finite && std::abs (mFull.dcPct) < 1.0, "Rectifier Red v2 Full Amp DC/RMS < 1% (%)", mFull.dcPct);
        check (mFull.finite && std::abs (mFull.asymDb) < 3.5, "Rectifier Red v2 Full Amp peak asymmetry soft (< 3.5 dB)", mFull.asymDb);
        check (mPre.finite  && std::abs (mPre.dcPct) < 1.0,  "Rectifier Red v2 Preamp Out DC/RMS < 1% (%)", mPre.dcPct);
    }

    // 4. 5150-inspired: solvedTriodes enabled, Power5150 DC ~0, Input Cal +12 dB increases saturation
    {
        const auto& v5 = defaultVoicing5150();
        check (v5.solvedTriodes && v5.powerOutDcHz >= 10.0 && v5.useInputNetwork,
               "5150-inspired solvedTriodes=true, Power5150 DC blocker & High/Normal on", v5.powerOutDcHz);

        const double sr = 96000.0;
        std::vector<float> in ((size_t) (1.2 * sr));
        for (size_t i = 0; i < in.size(); ++i) in[i] = (float) riffSample ((long) i, sr);

        auto f5Setup = [] (float trimKnob, int boost) {
            return [=] (juce::AudioProcessor& p) {
                setP (p, "preamp_model", 1); setP (p, "m5150_channel", 1); setP (p, "m5150_input", 1);
                setP (p, "m5150_lead_pre", 7.0f); setP (p, "m5150_low", 5.0f); setP (p, "m5150_mid", 4.0f); setP (p, "m5150_high", 7.5f);
                setP (p, "m5150_lead_post", 5.0f); setP (p, "input_trim", trimKnob);
                setP (p, "m5150_od_enable", (float) boost); setP (p, "m5150_od_type", 0);
                setP (p, "m5150_od_drive", 0.0f); setP (p, "m5150_od_tone", 5.0f); setP (p, "m5150_od_level", 10.0f);
            };
        };
        const auto m0  = analyze (renderSignal (sr, in, f5Setup (5.0f, 0)), sr);
        const auto m12 = analyze (renderSignal (sr, in, f5Setup (7.5f, 0)), sr);
        const auto mB1 = analyze (renderSignal (sr, in, f5Setup (5.0f, 1)), sr);
        check (m0.finite && std::abs (m0.dcPct) < 1.0 && std::abs (mB1.dcPct) < 1.0,
               "5150-inspired Lead DC/RMS < 1% Boost OFF & ON (%)", std::max (std::abs (m0.dcPct), std::abs (mB1.dcPct)));
        check (m12.spreadDb < m0.spreadDb - 0.15,
               "Input Cal +12 dB measurably tightens 5150 Lead 20 ms spread (dB delta)", m12.spreadDb - m0.spreadDb);
    }

    // 5. Aliasing bound & Rectifier THD restored (96 kHz, 3137 Hz sine)
    {
        const double sr = 96000.0;
        // Realistic guitar 3.1 kHz harmonic level (-24 dBFS) for aliasing floor <= -70 dB,
        // plus -12 dBFS hot sine for THD restoration check
        std::vector<float> sine24 ((size_t) (0.5 * sr)), sine12 ((size_t) (0.5 * sr));
        const double fBin = std::round (3137.0 * 16384.0 / sr) * sr / 16384.0; // bin-aligned ~3134.8 Hz
        for (size_t i = 0; i < sine24.size(); ++i)
        {
            const float s = std::sin ((float) (6.283185307179586 * fBin * (double) i / sr));
            sine24[i] = 0.063f * s;
            sine12[i] = 0.25f * s;
        }
        auto rectOd = [] (juce::AudioProcessor& p) {
            setP (p, "preamp_model", 0); setP (p, "channel", 0); setP (p, "pre_gain", 8.0f); setP (p, "pre_treble", 7.5f);
            setP (p, "od_enable", 1); setP (p, "od_type", 0); setP (p, "od_drive", 0.0f); setP (p, "od_tone", 5.0f); setP (p, "od_level", 10.0f);
        };
        auto f5Od = [] (juce::AudioProcessor& p) {
            setP (p, "preamp_model", 1); setP (p, "m5150_channel", 1); setP (p, "m5150_lead_pre", 7.0f); setP (p, "m5150_high", 7.5f);
            setP (p, "m5150_od_enable", 1); setP (p, "m5150_od_type", 0); setP (p, "m5150_od_drive", 0.0f); setP (p, "m5150_od_tone", 5.0f); setP (p, "m5150_od_level", 10.0f);
        };
        double thdR = 0, ihrR24 = 0, thd5 = 0, ihr524 = 0, ihrR12 = 0;
        sineThdAndIhr (renderSignal (sr, sine12, rectOd), sr, fBin, thdR, ihrR12);
        sineThdAndIhr (renderSignal (sr, sine24, rectOd), sr, fBin, thd5, ihrR24);
        sineThdAndIhr (renderSignal (sr, sine24, f5Od),   sr, fBin, thd5, ihr524);
        check (thdR > -12.5, "Rectifier Red v2 + OD-808 3137 Hz THD restored (> -12.5 dB)", thdR);
        check (ihrR12 < -70.0, "Rectifier + OD-808 -12 dBFS 3137 Hz IHR_<20k < -70 dB (v3.7.2 was -39)", ihrR12);
        check (ihrR24 < -70.0 && ihr524 < -70.0, "96 kHz 8x OS aliasing IHR_<20k <= -70 dB at -24 dBFS (worst)", std::max (ihrR24, ihr524));
    }

    // 6. Orange bit-identical (Boost OFF) at matched oversampling rate
    {
        const double sr = 48000.0;
        std::vector<float> in ((size_t) (0.5 * sr));
        for (size_t i = 0; i < in.size(); ++i) in[i] = (float) riffSample ((long) i, sr);
        auto orangeOff = [] (juce::AudioProcessor& p) {
            setP (p, "preamp_model", 0); setP (p, "channel", 1); setP (p, "pre_gain", 7.0f); setP (p, "od_enable", 0);
        };
        OversampledNonlinear::legacyRateFactor = true;
        JuicyboiAudioProcessor::rev310RedVoicing = true;
        const auto a = renderSignal (sr, in, orangeOff);
        JuicyboiAudioProcessor::rev310RedVoicing = false;
        const auto b = renderSignal (sr, in, orangeOff);
        OversampledNonlinear::legacyRateFactor = false;
        double md = 0.0;
        for (size_t i = 0; i < a.size(); ++i) md = std::max (md, (double) std::abs (a[i] - b[i]));
        check (md == 0.0, "Orange (Boost OFF) voicing bit-identical to Rev3.10/3.11", md);
    }

    // 7. State save/load round-trip
    {
        std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
        p->setPlayConfigDetails (1, 2, 96000.0, 256);
        setP (*p, "preamp_model", 1); setP (*p, "m5150_input", 0); setP (*p, "od_level", 10.0f);
        p->prepareToPlay (96000.0, 256);
        juce::MemoryBlock state;
        p->getStateInformation (state);
        std::unique_ptr<juce::AudioProcessor> p2 (createPluginFilter());
        p2->setStateInformation (state.getData(), (int) state.getSize());
        auto& jp2 = dynamic_cast<JuicyboiAudioProcessor&> (*p2);
        const bool ok = jp2.apvts.getRawParameterValue ("m5150_input")->load() < 0.5f
                     && std::abs (jp2.apvts.getRawParameterValue ("od_level")->load() - 10.0f) < 0.01f;
        check (ok, "State save/load round-trip preserves settings", ok ? 1.0 : 0.0);
    }

    // 8. Rev3.12.1: 5150-inspired 768 kHz real-time headroom, Newton convergence & stereo hot-input stability
    {
        // (a) Fast table evaluator matches direct Koren/Cohen-Helie law (< -105 dB RMS)
        {
            const auto& tbl = triode::ax7Tables();
            const auto& t = triode::ax7();
            double e2 = 0.0, s2 = 0.0;
            for (int iv = -20; iv <= 40; ++iv)
            {
                const double vgk = (double) iv * 0.25;
                double d1, d2, df1, df2;
                const double igRef = triode::gridCurrent (t, vgk, d1);
                const double igFst = tbl.gridCurrentFast (t, vgk, df1);
                e2 += (igFst - igRef) * (igFst - igRef);
                s2 += igRef * igRef;
                for (double vpk : { 20.0, 120.0, 260.0 })
                {
                    const double ipRef = triode::plateCurrent (t, vgk, vpk, d1, d2);
                    const double ipFst = tbl.plateCurrentFast (t, 1.0 / t.kp, 1.0 / t.mu, 2.0 / t.kg1, vgk, vpk, df1, df2);
                    e2 += (ipFst - ipRef) * (ipFst - ipRef);
                    s2 += ipRef * ipRef;
                }
            }
            const double errDb = 10.0 * std::log10 ((e2 + 1e-30) / (s2 + 1e-30));
            check (errDb < -105.0, "5150-inspired fast Ax7Tables vs direct Koren/Cohen-Helie (< -105 dB)", errDb);
        }

        // (b) 768 kHz Cascade5150 driven real-time budget (< 70% RT; v3.12.0 was ~104% RT)
        //     and quadratic-predictor Newton convergence (< 1.25 it/sample; v3.12.0 was ~1.9)
        {
            const double osFs = 768000.0;
            const int N = 192000; // 0.25 s at 768 kHz
            std::vector<float> drv ((size_t) N);
            for (int i = 0; i < N; ++i)
                drv[(size_t) i] = (float) riffSample (i, osFs);

            Voicing5150 v5;
            Cascade5150 c5;
            c5.configure (v5, false);
            c5.setPreGain (7.0f);
            c5.setHighInput (true);
            c5.prepare (osFs);
            c5.snap();
            volatile float sink = 0.0f;
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < N; ++i) { c5.beginFrame(); sink += c5.process (drv[(size_t) i], 0); }
            const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
            const double rtPct = (ms / 250.0) * 100.0;
            check (rtPct < 70.0, "5150-inspired Cascade5150 @ 768 kHz driven < 70% RT (%)", rtPct);

            TriodeStage st;
            st.prepare (osFs, v5.tubes[1]);
            st.setFastSolver (true);
            long long itSum = 0;
            for (int i = 0; i < N; ++i) { (void) st.process (20.0 * (double) drv[(size_t) i], 0); itSum += st.lastIterations(); }
            const double avgIt = (double) itSum / (double) N;
            check (avgIt < 1.25, "5150-inspired TriodeStage @ 768 kHz avg Newton iterations < 1.25", avgIt);
        }

        // (c) Stereo (2-in/2-out) 5150 Lead + OD-808 at 96 kHz with +12 dB Input Cal stays finite & DC-clean
        {
            const double sr = 96000.0;
            const int bs = 512;
            std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
            p->setPlayConfigDetails (2, 2, sr, bs);
            setP (*p, "preamp_model", 1); setP (*p, "m5150_channel", 1); setP (*p, "m5150_input", 1);
            setP (*p, "m5150_lead_pre", 8.0f); setP (*p, "input_trim", 10.0f);
            setP (*p, "m5150_od_enable", 1); setP (*p, "m5150_od_level", 10.0f);
            setP (*p, "m5150_cab_enable", 0);
            p->prepareToPlay (sr, bs);
            p->reset();
            juce::AudioBuffer<float> buf (2, bs);
            juce::MidiBuffer midi;
            const int total = (int) (0.5 * sr);
            std::vector<float> outL, outR;
            outL.reserve ((size_t) total); outR.reserve ((size_t) total);
            for (int t = 0; t < total; t += bs)
            {
                const int len = std::min (bs, total - t);
                buf.setSize (2, len, false, true, true);
                for (int i = 0; i < len; ++i)
                {
                    const float x = (float) riffSample (t + i, sr);
                    buf.setSample (0, i, x);
                    buf.setSample (1, i, x);
                }
                p->processBlock (buf, midi);
                for (int i = 0; i < len; ++i) { outL.push_back (buf.getSample (0, i)); outR.push_back (buf.getSample (1, i)); }
            }
            const auto mL = analyze (outL, sr), mR = analyze (outR, sr);
            check (mL.finite && mR.finite && std::abs (mL.dcPct) < 1.0 && std::abs (mR.dcPct) < 1.0,
                   "5150-inspired stereo +12 dB Input Cal + OD-808 finite & DC < 1% (%)", std::max (std::abs (mL.dcPct), std::abs (mR.dcPct)));
        }
    }


    // 9. Rev3.12.1: whole-plugin wall-clock real-time budget, both amps, 48 kHz and 96 kHz.
    //    Times processBlock only (render time vs audio duration). A duplicated stereo
    //    input must stay close to the mono cost: the 5150 cascade runs once.
    {
        auto measure = [&] (double sr, int inCh, bool dup, const char* params) -> double
        {
            const int bs = 512;
            const int total = (int) sr; // 1 s
            std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
            p->setPlayConfigDetails (inCh, 2, sr, bs);
            for (auto& kv : juce::StringArray::fromTokens (juce::String (params), ",", ""))
            {
                if (kv.isEmpty()) continue;
                setP (*p, kv.upToFirstOccurrenceOf ("=", false, false).trim().toRawUTF8(),
                      kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
            }
            p->prepareToPlay (sr, bs);
            p->reset();
            juce::AudioBuffer<float> buf (std::max (2, inCh), bs);
            juce::MidiBuffer midi;
            double best = 1.0e9;
            for (int rep = 0; rep < 2; ++rep)
            {
                double secs = 0.0;
                for (int t = 0; t < total; t += bs)
                {
                    const int len = std::min (bs, total - t);
                    buf.setSize (std::max (2, inCh), len, false, false, true);
                    buf.clear();
                    for (int i = 0; i < len; ++i)
                    {
                        const float x = (float) riffSample (t + i, sr);
                        for (int c = 0; c < inCh; ++c)
                            buf.setSample (c, i, (dup || c == 0) ? x : 0.7f * x);
                    }
                    const auto t0 = std::chrono::steady_clock::now();
                    p->processBlock (buf, midi);
                    secs += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
                }
                best = std::min (best, secs / (total / sr) * 100.0);
            }
            return best;
        };

        for (double sr : { 48000.0, 96000.0 })
        {
            const double rect = measure (sr, 1, true, "od_enable=1");
            const double lead = measure (sr, 1, true, "preamp_model=1,m5150_channel=1,m5150_od_enable=1");
            const double leadDup = measure (sr, 2, true, "preamp_model=1,m5150_channel=1,m5150_od_enable=1");
            const double leadSt = measure (sr, 2, false, "preamp_model=1,m5150_channel=1,m5150_od_enable=1");
            std::printf ("  RT %.0f Hz  Rect+OD mono %.2f%%  5150 Lead+OD mono %.2f%%  dup-stereo %.2f%%  true-stereo %.2f%%\n",
                         sr, rect, lead, leadDup, leadSt);
            // Budgets leave room for a loaded machine, but fail the v3.12.0 overload
            // (whole-plugin 5150 was well above real time) and a duplicated-stereo double run.
            check (rect < 60.0, "Rectifier + OD whole plugin < 60% RT", rect);
            check (lead < 65.0, "5150-inspired Lead + OD mono whole plugin < 65% RT", lead);
            check (leadDup < 65.0, "5150-inspired Lead + OD duplicated-stereo < 65% RT", leadDup);
            check (leadDup < lead * 1.35 + 5.0, "duplicated stereo 5150 stays near mono cost", leadDup - lead);
            (void) leadSt;
        }
    }

    return gFail;
}
