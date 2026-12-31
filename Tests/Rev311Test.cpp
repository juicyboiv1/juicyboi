// Rev3.11 (docs/rev3.11-5150-input-v2a.md): 5150-inspired High/Normal input switch,
// real 39K cold-stage V2A + C1 0.022 uF coupling HP (11.17 Hz), and earlier V1A/V1B saturation.
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "Parameters.h"
#include "dsp/Amp5150.h"
#include "dsp/Od808Stage.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <memory>
#include <vector>

namespace
{
using namespace jb::dsp;

int gFail = 0;
void check (bool ok, const char* msg, double v = 0.0)
{
    std::printf ("  rev3.11: %-68s %s (%.4f)\n", msg, ok ? "ok" : "FAIL", v);
    if (! ok) ++gFail;
}

void setP (JuicyboiAudioProcessor& p, const char* id, float plain)
{
    auto* param = p.apvts.getParameter (id);
    jassert (param != nullptr);
    param->setValueNotifyingHost (param->convertTo0to1 (plain));
}

double dB20 (double x) { return 20.0 * std::log10 (std::max (1e-20, x)); }
double dB10 (double x) { return 10.0 * std::log10 (std::max (1e-30, x)); }

void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2.0 * kPi / (double) len;
        const std::complex<double> wlen (std::cos (ang), std::sin (ang));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w (1.0);
            for (size_t j = 0; j < len / 2; ++j)
            {
                const auto u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}

double band20_80ShareDb (const std::vector<float>& x, double fs)
{
    const size_t N = 8192, hop = N / 2;
    std::vector<double> win (N);
    for (size_t i = 0; i < N; ++i) win[i] = 0.5 * (1.0 - std::cos (2.0 * kPi * (double) i / (double) (N - 1)));
    std::vector<std::complex<double>> buf (N);
    double low = 0.0, tot = 0.0;
    for (size_t pos = 0; pos + N <= x.size(); pos += hop)
    {
        for (size_t i = 0; i < N; ++i) buf[i] = { x[pos + i] * win[i], 0.0 };
        fft (buf);
        for (size_t k = 1; k < N / 2; ++k)
        {
            const double f = (double) k * fs / (double) N;
            if (f < 20.0 || f > 12000.0) continue;
            const double p = std::norm (buf[k]);
            tot += p;
            if (f < 80.0) low += p;
        }
    }
    return dB10 (low / std::max (1e-30, tot));
}

double measuredInputNet (bool high, double f, double fs)
{
    InputNetwork5150 n;
    n.setHighInput (high);
    n.prepare (fs);
    n.snap();
    const int settle = (int) (0.35 * fs), len = (int) std::ceil (20.0 * fs / f);
    double ss = 0.0, sc = 0.0;
    for (int i = 0; i < settle + len; ++i)
    {
        const double ph = 2.0 * kPi * f * (double) i / fs;
        n.beginFrame();
        const double y = n.process ((float) std::sin (ph), 0);
        if (i >= settle) { ss += y * std::sin (ph); sc += y * std::cos (ph); }
    }
    return 2.0 * std::sqrt (ss * ss + sc * sc) / (double) len;
}

std::vector<float> makeRiff (double fs, double sec)
{
    const size_t n = (size_t) (fs * sec);
    std::vector<float> out (n);
    for (size_t i = 0; i < n; ++i)
    {
        const double t = (double) i / fs;
        const double env = 0.15 + 0.85 * std::exp (-std::fmod (t, 0.25) * 9.0);
        // A5 power chord (A2 110 Hz + E3 165 Hz + A3 220 Hz + E4 330 Hz):
        // difference tone 165 - 110 = 55 Hz sits squarely inside 20-80 Hz when rectified.
        const double s = 0.22 * std::sin (2.0 * kPi * 110.0 * t)
                       + 0.18 * std::sin (2.0 * kPi * 165.0 * t + 0.3)
                       + 0.14 * std::sin (2.0 * kPi * 220.0 * t + 0.7)
                       + 0.09 * std::sin (2.0 * kPi * 330.0 * t + 1.1);
        out[i] = (float) (s * env);
    }
    return out;
}

struct HookGuard
{
    bool prev310, prev311, prev372, prev39, prev310R, prevRed, prevOd, prevOd3;
    HookGuard()
        : prev310  (JuicyboiAudioProcessor::rev3105150Voicing.exchange (false)),
          prev311  (JuicyboiAudioProcessor::rev3115150Voicing.exchange (true)),
          prev372  (JuicyboiAudioProcessor::rev372RedVoicing.exchange (false)),
          prev39   (JuicyboiAudioProcessor::rev39RedVoicing.exchange (false)),
          prev310R (JuicyboiAudioProcessor::rev310RedVoicing.exchange (true)),
          prevRed  (JuicyboiAudioProcessor::legacyRedVoice.exchange (false)),
          prevOd   (Od808Stage::legacyMakeup.exchange (false)),
          prevOd3  (Od808Stage::rev310Calibration.exchange (true)) {}
    ~HookGuard()
    {
        JuicyboiAudioProcessor::rev3105150Voicing = prev310;
        JuicyboiAudioProcessor::rev3115150Voicing = prev311;
        JuicyboiAudioProcessor::rev372RedVoicing  = prev372;
        JuicyboiAudioProcessor::rev39RedVoicing   = prev39;
        JuicyboiAudioProcessor::rev310RedVoicing  = prev310R;
        JuicyboiAudioProcessor::legacyRedVoice    = prevRed;
        Od808Stage::legacyMakeup                  = prevOd;
        Od808Stage::rev310Calibration             = prevOd3;
    }
};
} // namespace

int rev311Test()
{
    gFail = 0;
    HookGuard guard;
    std::printf ("\n--- Rev3.11 5150-inspired Input + V2A cold stage + early saturation ---\n");

    // 1. InputNetwork5150: High within 0.2 dB of 0 dB at 1 kHz, Normal = -6.02 dB re High,
    //    and time-domain MNA matches analytic nodal magnitude (< 0.1 dB).
    {
        const double fs = 192000.0;
        const double hi1k = dB20 (measuredInputNet (true, 1000.0, fs));
        const double lo1k = dB20 (measuredInputNet (false, 1000.0, fs));
        const double diff = lo1k - hi1k;
        check (std::abs (hi1k) < 0.20, "InputNetwork5150 HIGH within 0.2 dB of 0 dB at 1 kHz", hi1k);
        check (std::abs (diff - (-6.0206)) < 0.10, "InputNetwork5150 NORMAL = -6.02 dB re HIGH at 1 kHz", diff);

        double worst = 0.0;
        for (bool hi : { true, false })
            for (double f : { 100.0, 1000.0, 10000.0 })
            {
                const double m = dB20 (measuredInputNet (hi, f, fs));
                const double a = dB20 (InputNetwork5150::magnitude (hi, f));
                worst = std::max (worst, std::abs (m - a));
            }
        check (worst < 0.10, "InputNetwork5150 time-domain matches analytic nodal (< 0.1 dB)", worst);
    }

    // 2. HIGH <-> NORMAL switch is click-free on live audio
    {
        const double fs = 48000.0;
        const int bs = 128;
        std::unique_ptr<juce::AudioProcessor> up (createPluginFilter());
        auto& p = dynamic_cast<JuicyboiAudioProcessor&> (*up);
        p.setPlayConfigDetails (1, 2, fs, bs);
        p.prepareToPlay (fs, bs);
        setP (p, jb::params::id::preampModel, 1.0f); // 5150-inspired
        setP (p, jb::params::id::m5150Channel, 1.0f); // Lead
        setP (p, jb::params::id::m5150LeadPre, 6.0f);
        setP (p, jb::params::id::m5150Input, 1.0f); // High

        juce::MidiBuffer midi;
        std::vector<float> out;
        double ph = 0.0;
        int flipSample = -1;
        for (int b = 0; b < 120; ++b)
        {
            if (b == 60) { setP (p, jb::params::id::m5150Input, 0.0f); flipSample = (int) out.size(); }
            juce::AudioBuffer<float> buf (2, bs);
            for (int i = 0; i < bs; ++i)
            {
                const float s = 0.25f * (float) std::sin (ph);
                ph += 2.0 * kPi * 110.0 / fs;
                buf.setSample (0, i, s);
                buf.setSample (1, i, 0.0f);
            }
            p.processBlock (buf, midi);
            for (int i = 0; i < bs; ++i) out.push_back (buf.getSample (0, i));
        }
        double refJump = 0.0, atJump = 0.0;
        for (int i = flipSample - 1024; i < flipSample - 16; ++i)
            refJump = std::max (refJump, (double) std::abs (out[(size_t) i] - out[(size_t) (i - 1)]));
        for (int i = flipSample - 8; i < flipSample + 1024; ++i)
            atJump = std::max (atJump, (double) std::abs (out[(size_t) i] - out[(size_t) (i - 1)]));
        check (atJump <= 1.25 * refJump + 1e-4, "HIGH -> NORMAL switch click-free (jump ratio)", atJump / (refJump + 1e-12));
    }

    // 3. V2A cold stage: DC near 0, peak asymmetry reduced vs v3.10, and 20-80 Hz share reduced
    {
        const double fs = 96000.0;
        const auto riff = makeRiff (fs, 1.5);
        auto runV2A = [&] (const Voicing5150& v, double& dcRms, double& asymDb, double& lowShareDb)
        {
            Cascade5150 c;
            c.configure (v, false);
            c.setPreGain (6.0f);
            c.setHighInput (true);
            c.prepare (fs);
            c.snap();
            std::vector<float> out (riff.size());
            bool finite = true;
            for (size_t i = 0; i < riff.size(); ++i)
            {
                c.beginFrame();
                out[i] = c.process (riff[i], 0);
                if (! std::isfinite (out[i])) finite = false;
            }
            check (finite, v.v2aOutHpHz > 0.0 ? "v3.11 Lead cascade output finite (no NaNs)" : "v3.10 Lead cascade output finite", 1.0);
            lowShareDb = band20_80ShareDb (out, fs);

            // Direct V2A stage measurement
            const auto& s = v.stages[2];
            OnePole v2aOutHp;
            if (v.v2aOutHpHz > 0.0) v2aOutHp.setup (OnePole::Type::highPass, v.v2aOutHpHz, fs);
            double sum = 0.0, sq = 0.0, pPos = 0.0, pNeg = 0.0;
            for (size_t i = 0; i < riff.size(); ++i)
            {
                float y = -shape::triode (riff[i] * 0.6f * s.drive, s.bias, s.positive, s.negative) * s.attenuation;
                if (v.v2aOutHpHz > 0.0) y = v2aOutHp.process (y, 0);
                if (i >= (size_t) (0.25 * fs))
                {
                    sum += y; sq += (double) y * y;
                    pPos = std::max (pPos, (double) y);
                    pNeg = std::min (pNeg, (double) y);
                }
            }
            const double n = (double) (riff.size() - (size_t) (0.25 * fs));
            dcRms = std::abs (sum / n) / std::max (1e-12, std::sqrt (sq / n));
            asymDb = std::abs (dB20 (std::abs (pPos) / std::max (1e-12, std::abs (pNeg))));
        };

        double dc310 = 0, asym310 = 0, low310 = 0;
        double dc311 = 0, asym311 = 0, low311 = 0;
        runV2A (voicing5150Rev310(), dc310, asym310, low310);
        runV2A (defaultVoicing5150(), dc311, asym311, low311);
        check (dc311 < 0.01 && dc311 < dc310 * 0.1, "V2A output DC/RMS near 0 (< 0.01)", dc311);
        check (asym311 < 6.0 && asym311 < asym310 - 15.0, "V2A peak asymmetry reduced to real cold-stage range (< 6 dB)", asym311);
        check (low311 < low310 - 2.0, "Lead 20-80 Hz share reduced by > 2 dB vs v3.10", low311 - low310);
    }

    // 4. Rectifier (Red v2) and Orange remain bit-identical regardless of m5150_input
    {
        const double fs = 48000.0;
        const int bs = 256;
        const auto riff = makeRiff (fs, 0.5);
        auto renderRect = [&] (float chVal, float m5150InVal, bool use310Hook)
        {
            JuicyboiAudioProcessor::rev3105150Voicing = use310Hook;
            std::unique_ptr<juce::AudioProcessor> up (createPluginFilter());
            auto& p = dynamic_cast<JuicyboiAudioProcessor&> (*up);
            p.setPlayConfigDetails (1, 2, fs, bs);
            p.prepareToPlay (fs, bs);
            setP (p, jb::params::id::preampModel, 0.0f); // Rectifier
            setP (p, jb::params::id::channel, chVal);
            setP (p, jb::params::id::m5150Input, m5150InVal);
            juce::MidiBuffer midi;
            std::vector<float> out (riff.size());
            for (size_t pos = 0; pos + (size_t) bs <= riff.size(); pos += (size_t) bs)
            {
                juce::AudioBuffer<float> buf (2, bs);
                for (int i = 0; i < bs; ++i) { buf.setSample (0, i, riff[pos + (size_t) i]); buf.setSample (1, i, 0.0f); }
                p.processBlock (buf, midi);
                for (int i = 0; i < bs; ++i) out[pos + (size_t) i] = buf.getSample (0, i);
            }
            JuicyboiAudioProcessor::rev3105150Voicing = false;
            return out;
        };

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto a = renderRect ((float) ch, 1.0f, true);
            const auto b = renderRect ((float) ch, 0.0f, false);
            double maxDiff = 0.0;
            for (size_t i = 0; i < a.size(); ++i) maxDiff = std::max (maxDiff, (double) std::abs (a[i] - b[i]));
            check (maxDiff <= 0.0, ch == 0 ? "Rectifier Red v2 bit-identical to v3.10" : "Rectifier Orange bit-identical to v3.10", maxDiff);
        }
    }

    // 5. State save/load of m5150_input and legacy-session default High
    {
        std::unique_ptr<juce::AudioProcessor> up1 (createPluginFilter());
        auto& p1 = dynamic_cast<JuicyboiAudioProcessor&> (*up1);
        check (p1.apvts.getRawParameterValue (jb::params::id::m5150Input)->load() > 0.5f, "m5150_input defaults to High (1)", p1.apvts.getRawParameterValue (jb::params::id::m5150Input)->load());

        setP (p1, jb::params::id::m5150Input, 0.0f); // Normal
        juce::MemoryBlock saved;
        p1.getStateInformation (saved);

        std::unique_ptr<juce::AudioProcessor> up2 (createPluginFilter());
        auto& p2 = dynamic_cast<JuicyboiAudioProcessor&> (*up2);
        p2.setStateInformation (saved.getData(), (int) saved.getSize());
        check (p2.apvts.getRawParameterValue (jb::params::id::m5150Input)->load() < 0.5f, "m5150_input restores Normal (0) from state", p2.apvts.getRawParameterValue (jb::params::id::m5150Input)->load());

        // Legacy session: strip m5150_input from XML and load over processor currently at Normal -> must reset to High (1)
        auto xml = juce::AudioProcessor::getXmlFromBinary (saved.getData(), (int) saved.getSize());
        if (xml != nullptr)
        {
            for (auto* child : xml->getChildIterator())
                if (child->getStringAttribute ("id") == jb::params::id::m5150Input)
                { xml->removeChildElement (child, true); break; }
            juce::MemoryBlock legacy;
            juce::AudioProcessor::copyXmlToBinary (*xml, legacy);
            p2.setStateInformation (legacy.getData(), (int) legacy.getSize());
        }
        check (p2.apvts.getRawParameterValue (jb::params::id::m5150Input)->load() > 0.5f, "Legacy session without m5150_input loads as High (1)", p2.apvts.getRawParameterValue (jb::params::id::m5150Input)->load());
    }

    return gFail;
}
