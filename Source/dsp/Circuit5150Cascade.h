#pragma once

// Rev3.14: Full component-level Peavey EVH 5150 preamp cascade (Lead + Rhythm),
// read directly off factory Peavey drawing 81501510, sheet 1 & 2 of 3 (5-FEB-92):
//
//   J37 HIGH / J39 NORMAL (InputNetwork5150: R27 22K, R30 22K, C20 39pF, C15 0.1uF, R25 1M, R22 68K)
//     -> V1A (V1+ 318V, R2 220K, R12 1.82K || C3 1uF)
//     -> PreGainNetwork (C6 .022uF; Lead: R29 470K||C17 .0022uF -> VR2 1M||R41 1M, R40 1M||C19 .001uF;
//                        Rhythm: K4 Crunch R43 2.2M||C13 470p + R23 39K/C63 .1u -> R19 470K||C51 270p,
//                        VA1 1M||R21 1M, C27 180p [+ Bright C10 470p])
//     -> R82 470K -> V1B (V1+ 318V, R3 100K, R17 1.82K || C4 1uF; Rhythm K1A adds C26 22uF -> 23uF)
//     -> C2 .022uF -> R6 470K -> R9 1M (Rhythm K1B shunts R20 220K, lifted by Crunch)
//     -> V2A cold clipper (V1+ 318V, R1 100K, R15 39K unbypassed)
//     -> C1 .022uF -> C46 .001uF to gnd, R11 330K to gnd, R7 220K grid stopper
//     -> V2B (V2+ 339V, R4 220K, R13 1.82K || C5 1uF)
//     -> R32 1M -> C57 .022uF -> R101 100K -> V5B (V2+ 339V, R96 220K, R102 2.2K unbypassed)
//     -> R87 1M -> C56 .022uF -> V5A local-NFB inverting tone-stack driver
//        (V2+ 339V, R86 100K, R93 2.2K, R91 1M to gnd, R88 1M plate-to-grid NFB from C58 .022uF)
//     -> R89 470K -> shared passive TMB (Lead5150Tone) -> Post Gain -> Power5150
//
// Supply voltages V1+ (318 V) and V2+ (339 V) come from the sheet 2 power-supply
// ladder (475 V plate rail -> R59 4K -> V3+ -> R60 22K -> V2+ -> R61 10K -> V1+).
// Every preamp triode runs solved 12AX7 physics on the Rev3.12.1 Ax7Tables fast
// solver with NO artificial cathode-shelf undo (ShelfEq), preserving the full
// -15.8 dB low-end tightening of the three real 1.82K || 1uF cathode networks.

#include "Amp5150.h"

#include <array>
#include <cmath>
#include <algorithm>

namespace jb::dsp
{
/** Exact solved 12AX7 V5A inverting local-NFB tone-stack driver (drawing 81501510,
    sheet 1 of 3):
      V5B plate (~124K) -> R87 1M -> C56 .022uF -> V5A grid (R91 1M to gnd)
      V5A: V2+ 339V, R86 100K plate, R93 2.2K unbypassed cathode
      V5A plate -> C58 .022uF -> vOut (fed back to V5A grid through R88 1M)
      vOut loaded by R89 470K + R24 33K = 503K.
    Solved implicitly per sample via 2x2 Newton-Raphson on (u = Vgk, w = Vpk) using
    Ax7Tables (zero feedback delay, exact shunt-shunt negative feedback physics). */
class V5ANfbStage5150
{
public:
    static constexpr double kBPlus = 339.0;    // V2+ from sheet 2 R59 4K / R60 22K ladder
    static constexpr double kRa    = 100.0e3;  // R86 100K
    static constexpr double kRk    = 2.2e3;    // R93 2.2K unbypassed
    static constexpr double kRs    = 1.124e6;  // V5B plate (~124K) + R87 1M
    static constexpr double kC56   = 22.0e-9;  // C56 .022uF
    static constexpr double kR91   = 1.0e6;    // R91 1M grid leak
    static constexpr double kR88   = 1.0e6;    // R88 1M plate-to-grid local NFB
    static constexpr double kC58   = 22.0e-9;  // C58 .022uF output coupling
    static constexpr double kRLoad = 503.0e3;  // R89 470K + R24 33K

    void prepare (double fs) noexcept
    {
        // Quiescent DC operating point (C56 & C58 open at DC)
        double u = -1.5, w = 220.0;
        const auto& tub = triode::ax7();
        for (int it = 0; it < 40; ++it)
        {
            double dipu, dipw, digu;
            const double ip = triode::plateCurrent (tub, u, w, dipu, dipw);
            const double ig = triode::gridCurrent (tub, u, digu);
            const double vk = kRk * (ip + ig);
            const double vg = -kR91 * ig;
            const double vp = kBPlus - kRa * ip;
            const double f1 = u - (vg - vk);
            const double f2 = w - (vp - vk);
            const double j11 = 1.0 + kR91 * digu + kRk * (dipu + digu);
            const double j12 = kRk * dipw;
            const double j21 = (kRa + kRk) * dipu + kRk * digu;
            const double j22 = 1.0 + (kRa + kRk) * dipw;
            const double det = j11 * j22 - j12 * j21;
            const double du = (f1 * j22 - f2 * j12) / det;
            const double dw = (j11 * f2 - j21 * f1) / det;
            u -= du; w -= dw;
            if (std::abs (du) < 1.0e-12 && std::abs (dw) < 1.0e-10) break;
        }
        double d1, d2, d3;
        uq = u; wq = w;
        vpq = kBPlus - kRa * triode::plateCurrent (tub, u, w, d1, d2);
        vgq = -kR91 * triode::gridCurrent (tub, u, d3);

        // Precompute trapezoidal companion admittances for C56 and C58
        gC56 = 2.0 * kC56 * fs;
        gIn  = gC56 / (1.0 + kRs * gC56);
        gC58 = 2.0 * kC58 * fs;
        g88  = 1.0 / kR88;
        const double g91   = 1.0 / kR91;
        const double gLoad = 1.0 / kRLoad;
        invDenOut = 1.0 / (gC58 + g88 + gLoad);
        const double gGridEff  = gIn + g91 + g88 * (1.0 - g88 * invDenOut);
        const double gFb       = g88 * gC58 * invDenOut;
        gFbOff                 = g88 * invDenOut;
        const double gPlateEff = (1.0 / kRa) + gC58 * (1.0 - gC58 * invDenOut);
        const double invDetGP  = 1.0 / (gGridEff * gPlateEff - gFb * gFb);
        a11 = gPlateEff * invDetGP;
        a12 = gFb       * invDetGP;
        a22 = gGridEff  * invDetGP;

        // Ensure shared Ax7Tables are initialised off the audio thread
        (void) triode::ax7Tables();
        reset();
    }

    void reset() noexcept
    {
        for (auto& s : st)
            s = { uq, wq, -vgq, 0.0, vpq, 0.0 };
    }

    void copyChannelState (int from, int to) noexcept { st[(size_t) to] = st[(size_t) from]; }

    inline double process (double vs, int ch) noexcept
    {
        auto& s = st[(size_t) ch];
        const double iEq56 = gC56 * s.vC56 + s.iC56;
        const double iEq58 = gC58 * s.vC58 + s.iC58;
        const double rhsG  = gIn * vs - (gIn / gC56) * iEq56 - gFbOff * iEq58;
        const double rhsP  = (kBPlus / kRa) + (1.0 - gC58 * invDenOut) * iEq58;
        const double vg0   = a11 * rhsG + a12 * rhsP;
        const double vp0   = a12 * rhsG + a22 * rhsP;

        double u = s.u, w = s.w;
        const auto& tbl = triode::ax7Tables();
        const auto& tub = triode::ax7();
        const double invKp = 1.0 / tub.kp, invMu = 1.0 / tub.mu, twoKg1 = 2.0 / tub.kg1;

        for (int it = 0; it < 12; ++it)
        {
            double dipu, dipw, digu;
            const double ip = tbl.plateCurrentFast (tub, invKp, invMu, twoKg1, u, w, dipu, dipw);
            const double ig = tbl.gridCurrentFast (tub, u, digu);
            const double vk = kRk * (ip + ig);
            const double vg = vg0 - a11 * ig - a12 * ip;
            const double vp = vp0 - a12 * ig - a22 * ip;
            const double f1 = u - (vg - vk);
            const double f2 = w - (vp - vk);
            if (std::abs (f1) < 1.0e-7 && std::abs (f2) < 1.0e-5) break;
            const double j11 = 1.0 + (a11 + kRk) * digu + (a12 + kRk) * dipu;
            const double j12 = (a12 + kRk) * dipw;
            const double j21 = (a12 + kRk) * digu + (a22 + kRk) * dipu;
            const double j22 = 1.0 + (a22 + kRk) * dipw;
            const double det = j11 * j22 - j12 * j21;
            const double du = std::clamp ((f1 * j22 - f2 * j12) / det, -4.0, 4.0);
            const double dw = std::clamp ((j11 * f2 - j21 * f1) / det, -40.0, 40.0);
            u -= du;
            w = std::max (0.0, w - dw);
        }
        s.u = u; s.w = w;

        double d1, d2, d3;
        const double ip   = tbl.plateCurrentFast (tub, invKp, invMu, twoKg1, u, w, d1, d2);
        const double ig   = tbl.gridCurrentFast (tub, u, d3);
        const double vg   = vg0 - a11 * ig - a12 * ip;
        const double vp   = vp0 - a12 * ig - a22 * ip;
        const double vOut = (gC58 * vp - iEq58 + g88 * vg) * invDenOut;

        const double iIn = gIn * (vs - vg) - (gIn / gC56) * iEq56;
        s.vC56 = (vs - kRs * iIn) - vg;
        s.iC56 = gC56 * s.vC56 - iEq56;
        s.vC58 = vp - vOut;
        s.iC58 = gC58 * s.vC58 - iEq58;
        return vOut;
    }

private:
    double uq = -1.5, wq = 220.0, vpq = 220.0, vgq = 0.0;
    double gC56 = 0.0, gIn = 0.0, gC58 = 0.0, g88 = 0.0, invDenOut = 0.0, gFbOff = 0.0;
    double a11 = 0.0, a12 = 0.0, a22 = 0.0;
    struct State { double u, w, vC56, iC56, vC58, iC58; };
    std::array<State, kMaxChannels> st {};
};

/** Full component-level Peavey EVH 5150 (drawing 81501510) preamp cascade.
    One instance per channel (Lead or Rhythm). Runs at the oversampled rate and
    outputs normalised signal into Lead5150Tone -> Post Gain -> Power5150. */
class Circuit5150Cascade
{
public:
    // 0 dBFS DAW full-scale = 0.35 V peak passive humbucker (same as RevFCascade & Od808Stage)
    static constexpr double inVoltsPerUnit = 0.35;
    // Supply rails from sheet 2 power-supply ladder (475 V -> R59 4K -> R60 22K -> R61 10K)
    static constexpr double kV1 = 318.0;
    static constexpr double kV2 = 339.0;
    // Real Miller / snubber RC corners from drawing 81501510:
    //   V1B: R82 470K (+ ~100K pot wiper) x ~120pF Miller -> 2300 Hz (docs/5150.md)
    //   V2A->V2B: C46 1nF on (V2A plate ~90K || R11 330K = 70.7K) -> 2250 Hz
    //   V2B grid: R7 220K (+ 70.7K) x ~122pF Miller -> 4480 Hz
    //   V5B grid: (1.048M || 100K = 91.3K) x ~65pF Miller -> 26800 Hz
    //   Output LP: 12 kHz power-section / OT bandwidth stand-in (same as Cascade5150)
    static constexpr double v1bMillerLpHz = 2300.0;  // docs/5150.md: R82 470K x ~120pF Miller
    static constexpr double v2aMillerLpHz = 30000.0; // docs/5150.md: R6 470K x ~11pF cold-stage Miller
    static constexpr double c46SnubberHz  = 2250.0;  // C46 1nF on (V2A plate ~90K || R11 330K = 70.7K)
    static constexpr double v2bMillerLpHz = 4480.0;  // R7 220K (+ 70.7K) x ~122pF Miller
    static constexpr double v5bMillerLpHz = 19400.0; // (V2B plate 48K + R32 1M) || R101 100K = 91.3K x ~90pF Miller
    static constexpr double v5aMillerLpHz = 2200.0;  // docs/5150.md: V5A R87 1M + V5B plate input/Miller corner
    static constexpr double outLpHz       = 12000.0;
    // Rhythm K1B R20 220K shunt at V2A grid: (1M||220K)/(470K+1M||220K) / (1M/1.47M)
    static constexpr double rhythmV2aGridLoss = 0.408;
    // Output normalisation from real V5A output volts (~+-118 V) into Lead5150Tone,
    // level-matched to Cascade5150 (v3.13.0) at Pre 7.5, Boost ON.
    static constexpr float outScale = 1.0f / 172.0f;

    void configure (bool rhythmChannel) noexcept { rhythm = rhythmChannel; }

    void prepare (double sampleRate) noexcept
    {
        inputNet.prepare (sampleRate);
        if (! rhythm) preNet.setParts (leadPreParts());
        else          preNet.setParts (rhythmPreParts (brightNow, crunchNow));
        preNet.prepare (sampleRate);

        // Exact drawing 81501510 StageParts (no ShelfEq cathode-shelf undo)
        v1a.prepare (sampleRate, { kV1, 220.0e3, 1.82e3, 1.0e-6,                    0.0,     11.0e3,  1.0e6,  68.0e3 });
        v1b.prepare (sampleRate, { kV1, 100.0e3, 1.82e3, rhythm ? 23.0e-6 : 1.0e-6, 0.0,    100.0e3, 10.0e6, 470.0e3 });
        v2a.prepare (sampleRate, { kV1, 100.0e3, 39.0e3, 0.0,                       22.0e-9, 508.0e3, 1.0e6,   1.0e3 });
        v2b.prepare (sampleRate, { kV2, 220.0e3, 1.82e3, 1.0e-6,                    22.0e-9,  90.0e3, 330.0e3, 220.0e3 });
        v5b.prepare (sampleRate, { kV2, 220.0e3, 2.2e3,  0.0,                       22.0e-9, 1.048e6, 100.0e3,  1.0e3 });
        v5a.prepare (sampleRate);

        v1a.setFastSolver (true);
        v1b.setFastSolver (true);
        v2a.setFastSolver (true);
        v2b.setFastSolver (true);
        v5b.setFastSolver (true);

        lpV1B.setup (OnePole::Type::lowPass, v1bMillerLpHz, sampleRate);
        lpV2A.setup (OnePole::Type::lowPass, v2aMillerLpHz, sampleRate);
        lpC46.setup (OnePole::Type::lowPass, c46SnubberHz, sampleRate);
        lpV2B.setup (OnePole::Type::lowPass, v2bMillerLpHz, sampleRate);
        lpV5B.setup (OnePole::Type::lowPass, v5bMillerLpHz, sampleRate);
        lpV5A.setup (OnePole::Type::lowPass, v5aMillerLpHz, sampleRate);
        lpOut.setup (OnePole::Type::lowPass, outLpHz, sampleRate);

        smoothing = (float) (1.0 - std::exp (-1.0 / (0.030 * sampleRate)));
        crunchNow = crunchTarget;
        brightNow = brightTarget;
        if (rhythm) preNet.setParts (rhythmPreParts (brightNow, crunchNow));
        preNet.snap();
        reset();
    }

    void reset() noexcept
    {
        inputNet.reset(); preNet.reset();
        v1a.reset(); v1b.reset(); v2a.reset(); v2b.reset(); v5b.reset(); v5a.reset();
        lpV1B.reset(); lpV2A.reset(); lpC46.reset(); lpV2B.reset(); lpV5B.reset(); lpV5A.reset(); lpOut.reset();
    }

    void copyChannelState (int from, int to) noexcept
    {
        inputNet.copyChannelState (from, to);
        preNet.copyChannelState (from, to);
        v1a.copyChannelState (from, to);
        v1b.copyChannelState (from, to);
        v2a.copyChannelState (from, to);
        v2b.copyChannelState (from, to);
        v5b.copyChannelState (from, to);
        v5a.copyChannelState (from, to);
        lpV1B.copyChannelState (from, to);
        lpV2A.copyChannelState (from, to);
        lpC46.copyChannelState (from, to);
        lpV2B.copyChannelState (from, to);
        lpV5B.copyChannelState (from, to);
        lpV5A.copyChannelState (from, to);
        lpOut.copyChannelState (from, to);
    }

    void setPreGain (float knob) noexcept { preNet.setKnob ((double) knob); }
    void setHighInput (bool high) noexcept { inputNet.setHighInput (high); }
    void setSwitches (bool bright, bool crunch) noexcept
    {
        brightTarget = bright ? 1.0f : 0.0f;
        crunchTarget = crunch ? 1.0f : 0.0f;
    }

    void snap() noexcept
    {
        inputNet.snap();
        crunchNow = crunchTarget;
        brightNow = brightTarget;
        if (rhythm) preNet.setParts (rhythmPreParts (brightNow, crunchNow));
        preNet.snap();
    }

    inline void beginFrame() noexcept
    {
        if (rhythm && (std::abs (crunchNow - crunchTarget) > 1.0e-5f || std::abs (brightNow - brightTarget) > 1.0e-5f))
        {
            crunchNow += smoothing * (crunchTarget - crunchNow);
            brightNow += smoothing * (brightTarget - brightNow);
            if (std::abs (crunchNow - crunchTarget) <= 1.0e-5f) crunchNow = crunchTarget;
            if (std::abs (brightNow - brightTarget) <= 1.0e-5f) brightNow = brightTarget;
            if (++morphCounter >= 8) { morphCounter = 0; preNet.setParts (rhythmPreParts (brightNow, crunchNow)); }
            if (crunchNow == crunchTarget && brightNow == brightTarget) preNet.setParts (rhythmPreParts (brightNow, crunchNow));
        }
        inputNet.beginFrame();
        preNet.beginFrame();
    }

    inline float process (float xIn, int ch) noexcept
    {
        double s = (double) inputNet.process (xIn, ch) * inVoltsPerUnit;
        s = v1a.process (s, ch);
        s = (double) preNet.process ((float) s, ch);
        s = (double) lpV1B.process ((float) s, ch);
        s = v1b.process (s, ch);
        if (rhythm)
            s *= rhythmV2aGridLoss + (double) crunchNow * (1.0 - rhythmV2aGridLoss);
        s = v2a.process (s, ch);
        s = (double) lpV2B.process (lpC46.process ((float) s, ch), ch);
        s = v2b.process (s, ch);
        s = (double) lpV5B.process ((float) s, ch);
        s = v5b.process (s, ch);
        s = (double) lpV5A.process ((float) s, ch);
        s = v5a.process (s, ch);
        s = (double) lpOut.process ((float) s, ch);
        return (float) s * outScale;
    }

private:
    bool rhythm = false;
    InputNetwork5150 inputNet;
    PreGainNetwork preNet;
    TriodeStage v1a, v1b, v2a, v2b, v5b;
    V5ANfbStage5150 v5a;
    OnePole lpV1B, lpV2A, lpC46, lpV2B, lpV5B, lpV5A, lpOut;
    float smoothing = 0.001f, crunchNow = 0.0f, crunchTarget = 0.0f, brightNow = 0.0f, brightTarget = 0.0f;
    int morphCounter = 0;
};
} // namespace jb::dsp
