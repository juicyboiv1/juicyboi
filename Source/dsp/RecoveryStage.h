#pragma once

#include "Filters.h"
#include "SoftClip.h"

#include <cmath>
#include <algorithm>

namespace jb::dsp
{
/** Post-tone-stack recovery stage (Rev2.2; Rev3.10 output DC blocker & softer curve).

    Both reference amps follow their passive TMB with more tube gain before
    the power section: the Dual Rectifier's FX-loop send/return recovery
    triodes and phase inverter, the 5150's effects-loop/phase-inverter
    triodes. Rev2.1 had no nonlinearity after the stack, so the stack's real
    insertion loss and mid scoop were only made up with clean gain, and the
    output carried ~2-3 dB less harmonic energy (re the fundamental) than
    Rev1's behavioural EQ at the same knobs.

    This is a behavioural stand-in for that recovery gain, not a solved tube
    stage: coupling HP -> asymmetric triode curve (shape::triode) driven by
    `drive`, normalised to UNITY small-signal gain so it adds compression and
    harmonics after the stack without changing the clean level. drive = 0 is
    an exact bypass. The drive is fixed per channel (it stands in for a typical
    Master/loop setting; the real stage would track the Master knob).
    Rev3.10: optional unconditional output DC blocker (outDcHz > 0) removes any
    rectified DC offset from the curve whenever the nonlinearity runs (k >= 1e-3);
    at k < 1e-3 the input HP has already removed DC and the bypass stays
    bit-identical for clean/unconfigured voices (Orange, 5150, pre-3.10 fixtures).
    Runs inside the 4x oversampled region. */
class RecoveryStage
{
public:
    struct Settings
    {
        float drive = 0.0f, bias = 0.10f, positive = 1.30f, negative = 1.00f;
        bool  mirror = false;   // flip the curve's asymmetry (sets which half flattens first)
        float outGain = 1.0f;   // fixed level trim after the stage
        double hpHz = 12.0;
        double outDcHz = 0.0;   // Rev3.10: output DC blocker corner (0 = off)
    };

    void prepare (double sampleRate, const Settings& s) noexcept
    {
        cfg = s;
        hp.setup (OnePole::Type::highPass, s.hpHz, sampleRate);
        hp.reset();
        outDcOn = s.outDcHz > 0.0;
        outDc.setup (OnePole::Type::highPass, outDcOn ? s.outDcHz : 12.0, sampleRate);
        outDc.reset();
        // small-signal slope of shape::triode at the bias point (positive branch for bias >= 0)
        const auto t = std::tanh ((double) s.bias * (double) (s.bias >= 0.0f ? s.positive : s.negative));
        invSlope = (float) (1.0 / (1.0 - t * t));
        drive = s.drive;
    }

    /** Per-sample drive (e.g. crossfaded between channels or Full Amp <-> Preamp Out). */
    inline float process (float x, float k, int ch) noexcept
    {
        const auto u = hp.process (x, ch);
        if (k < 1.0e-3f)
        {
            if (outDcOn) (void) outDc.process (u, ch); // keep DC blocker warm for crossfades
            return u;                                  // bit-identical bypass (input HP already strips DC)
        }
        // outGain belongs to the configured drive; fade it with k so a channel
        // crossfade towards a clean (k = 0) voicing ends at exactly unity.
        const auto g = cfg.drive > 0.0f ? 1.0f + (cfg.outGain - 1.0f) * std::min (k / cfg.drive, 1.0f) : 1.0f;
        const auto v = cfg.mirror ? -u : u;
        const auto y = shape::triode (v * k, cfg.bias, cfg.positive, cfg.negative) * (invSlope / k);
        const auto out = (cfg.mirror ? -y : y) * g;
        return outDcOn ? outDc.process (out, ch) : out;
    }

    inline float process (float x, int ch) noexcept { return process (x, drive, ch); }

    float getDrive() const noexcept { return drive; }
    void reset() noexcept { hp.reset(); outDc.reset(); }
    void copyChannelState (int from, int to) noexcept { hp.copyChannelState (from, to); outDc.copyChannelState (from, to); }

private:
    Settings cfg;
    OnePole hp, outDc;
    bool outDcOn = false;
    float invSlope = 1.0f, drive = 0.0f;
};
} // namespace jb::dsp
