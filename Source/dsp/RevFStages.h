#pragma once

#include "Filters.h"
#include "ChannelVoice.h"

#include <array>
#include <cmath>
#include <algorithm>

namespace jb::dsp
{
/** Rev3.9 Red v2: V3B cathode follower (Dual Rectifier preamp sheet RF-1F, 6-93).

    V3B (12AX7) is DC-coupled to the V3A plate (R224 220K, 213 V) and drives the
    Red/Orange TMB from its cathode (R203 100K to ground, 216 V). Two limits the
    Rev2.4 curve cascade did not have:
      - Sink limit (negative swings): the tube can only pull the cathode down as
        fast as R203 discharges it. With the stack's slope resistor R273 47K as the
        load above the bass/mid caps' corner (C23 || C24 .02u + .02u with 47K:
        84.7 Hz), the follower cuts off when hp / 47K > (216 V + v) / 100K, i.e.
        hp < -(216 + lp) / (1 + 100K/47K) = -(216 + lp) / 3.128 (~ -69 V at idle).
        Below 84.7 Hz the caps decouple the load, so the low end is NOT limited:
        the limit falls on the upper-mid / treble part of the wave (the brittle
        edges of the static clipper output), not on the chug fundamental.
      - Grid conduction (positive swings): Vgk idles at -3 V (213 V grid, 216 V
        cathode); with follower gain A = mu Rk / (rp + (mu + 1) Rk) = 0.984
        (12AX7 mu 100, rp 62.5K, Rk 100K) the grid reaches -0.5 V after
        2.5 / (1 - A) = 156 V of swing, then R224 220K soft-limits the peak.
    Both are soft knees (unity below 60 % of the limit). voltsPerUnit maps the
    normalised cascade output to V3A plate volts: a CALIBRATION (no measured plate
    swing exists for this behavioural cascade), chosen by measurement so the stage
    compresses peaks gently (docs/rev3.9-revf-real.md). voltsPerUnit = 0: bypass. */
class CathodeFollowerV3B
{
public:
    static constexpr double cathodeV = 216.0, sinkDiv = 1.0 + 100.0 / 47.0, loadHz = 84.7, gridLimitV = 156.0;

    void prepare (double fs, double voltsPerUnit) noexcept
    {
        scale = voltsPerUnit;
        lp.setup (OnePole::Type::lowPass, loadHz, fs);
        reset();
    }
    void reset() noexcept { lp.reset(); }
    void copyChannelState (int from, int to) noexcept { lp.copyChannelState (from, to); }
    bool enabled() const noexcept { return scale > 0.0; }

    static inline double knee (double u) noexcept // u >= 0, limit at 1
    {
        constexpr double a = 0.6;
        return u <= a ? u : a + (1.0 - a) * std::tanh ((u - a) / (1.0 - a));
    }

    inline float process (float x, int ch) noexcept
    {
        if (scale <= 0.0) return x;
        const auto v = (double) x * scale;
        const auto l = (double) lp.process ((float) v, ch);
        auto h = v - l;
        const auto tn = std::max (1.0, (cathodeV + l) / sinkDiv);
        if (h < 0.0) h = -tn * knee (-h / tn);
        auto y = l + h;
        if (y > 0.0) y = gridLimitV * knee (y / gridLimitV);
        return (float) (y / scale);
    }

private:
    double scale = 0.0;
    OnePole lp;
};

/** Rev3.9 Red v2, POWER-off path: a subtle 562105 output-transformer "iron" touch.
    Core saturation (Frohlich B = H / (c + b|H|), as recommended by Macak & Schimmel,
    DAFx-2011, for push-pull OTs): flux = leaky integral of the signal (1/f: low notes
    saturate first), magnetising-current excess u / (1 - b|u|) - u subtracted from the
    signal, so loud low palm mutes get their peaks rounded (tighter, no extra boom) and
    single notes are untouched. Followed by a first-order leakage-inductance / winding
    capacitance roll-off. No Mesa 562105 core, leakage or capacitance data is published
    (reference-notes TRANSFORMERS.md section 7): saturation level, b and the HF corner
    are CALIBRATIONS (by measurement), bounded by the comparable 100 W OT data there.
    satLevel = 0: bypass. */
class OtIron
{
public:
    void prepare (double fs, double satLevel, double frohlichB, double hfHz, double amount) noexcept
    {
        level = satLevel; b = frohlichB; amt = amount;
        dt = 1.0 / fs;
        leak = 1.0 - std::exp (-2.0 * kPi * 5.0 / fs);    // 5 Hz leak: no DC flux build-up
        // flux of a full-level (satLevel) 80 Hz sine = satLevel / (2 pi 80) -> u = 0.5
        phiRef = satLevel > 0.0 ? 2.0 * satLevel / (2.0 * kPi * 80.0) : 1.0;
        lp.setup (OnePole::Type::lowPass, hfHz, fs);
        reset();
    }
    void reset() noexcept { phi.fill (0.0); lp.reset(); }
    bool enabled() const noexcept { return level > 0.0; }

    inline float process (float x, int ch) noexcept
    {
        if (level <= 0.0) return x;
        auto& p = phi[(size_t) ch];
        p += (double) x * dt - leak * p;
        const auto u = std::clamp (p / phiRef, -1.0, 1.0);
        const auto ex = u / (1.0 - b * std::abs (u)) - u;   // Frohlich magnetising excess
        const auto y = (double) x - amt * ex * level;
        return lp.process ((float) y, ch);
    }

private:
    double level = 0.0, b = 0.5, amt = 0.0, dt = 1.0 / 192000.0, leak = 0.0, phiRef = 1.0;
    std::array<double, kMaxChannels> phi {};
    OnePole lp;
};
} // namespace jb::dsp
