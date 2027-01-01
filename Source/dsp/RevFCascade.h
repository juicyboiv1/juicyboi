#pragma once

// Rev3.13: Full component-level Mesa/Boogie Dual Rectifier Rev F Red-channel
// preamp cascade. Every component value is read directly off the Dual Rectifier
// Preamp RF-1F schematic (6-93, "Revision F Schematic (De-Falsified)"):
//
//   Input jack -> R211 1M -> V1A (B+ 395V, R221 220K, R291 1.8K || C31 1uF; LDR3 ON)
//     -> C21 .02uF -> R321 2.2M to gnd
//     -> (R110 680K || C9 .002uF via LDR4 ON) || (R322 2.2M || C10 82pF)
//     -> RED GAIN pot 250K Audio (De-Falsified RF-1F) with .001uF bright cap top->wiper
//     -> R241 470K + C12 20pF -> V2A (B+ 391V, R201 100K [C55 removed], R292 1.8K || C32 1uF; LDR3 ON)
//     -> C22 .02uF + R242 470K -> R212 1M -> V2B cold clipper (B+ 391V, R202 100K || C6 .001uF, R103 39K)
//     -> C27 .02uF -> R106 330K -> R225 220K -> V3A (B+ 409V, R224 220K, R293 1.8K || C33 1uF; LDR10 ON)
//     -> DC-coupled V3B cathode follower (R203 100K, 216V, R273 47K TMB load) -> Red TMB
//
// All four preamp triodes run solved 12AX7 stages (Koren plate + Cohen/Helie grid
// current + coupling-cap bias shift) using the Rev3.12.1 table-accelerated solver
// (Ax7Tables, opt-in) with NO artificial cathode-shelf undo (ShelfEq), so the three
// real 1.8K || 1uF cathode networks (-15.8 dB total below ~90 Hz) and the RF-1F
// V1A->V2A treble-peaker/bright-cap network naturally keep palm mutes tight.

#include "Triode.h"
#include "TriodeParts.h"
#include "RevFStages.h"
#include "Filters.h"

#include <array>
#include <cmath>
#include <algorithm>

namespace jb::dsp
{
/** Exact 4-node MNA trapezoidal solver of the RF-1F V1A plate -> V2A grid
    passive network in Red mode (LDR1=ON, LDR4=ON, LDR5=ON):
      Vin -[rs 48.7K]- n0 -[C21 20n]- n1 -[Rser 519.44K || Cser 2082pF]- T
      n1 -[R321 2.2M]- gnd
      T -[Rtop || Cbright 1000pF]- W -[Rbot]- gnd
    The 4x4 inverse is rebuilt every 8 frames while the Gain pot slews (20 ms). */
class RevFPreGainNetwork
{
public:
    static constexpr double rs      = 48.7e3;                                  // V1A plate: R221 220K || rp ~62.5K
    static constexpr double c21     = 20.0e-9;                                 // C21 .02uF coupling
    static constexpr double r321    = 2.2e6;                                   // R321 2.2M leak to ground
    static constexpr double rSer    = (680.0e3 * 2.2e6) / (680.0e3 + 2.2e6);   // R110 680K (LDR4 ON) || R322 2.2M
    static constexpr double cSer    = 2000.0e-12 + 82.0e-12;                   // C9 .002uF (LDR4 ON) + C10 82pF
    static constexpr double rPot    = 250.0e3;                                 // RED GAIN 250K Audio (De-Falsified RF-1F)
    static constexpr double cBright = 1000.0e-12;                              // .001uF bright cap top->wiper

    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        slewFrames = std::max (1, (int) std::round (0.020 * fs));
        gs = 1.0 / rs;
        gc[0] = 2.0 * c21 * fs;
        gc[1] = 2.0 * cSer * fs;
        gc[2] = 2.0 * cBright * fs;
        knobNow = knobTarget;
        counter = 0;
        rebuild();
        reset();
    }

    void reset() noexcept
    {
        for (auto& ch : st)
            for (auto& c : ch) c = {};
    }

    void copyChannelState (int from, int to) noexcept { st[(size_t) to] = st[(size_t) from]; }

    void setGain01 (double g01) noexcept { knobTarget = std::clamp (g01, 0.0, 1.0); }
    void snap() noexcept { knobNow = knobTarget; rebuild(); }

    inline void beginFrame() noexcept
    {
        if (++counter < 8) return;
        counter = 0;
        if (std::abs (knobNow - knobTarget) > 1.0e-9)
        {
            const auto stepMax = 8.0 / (double) slewFrames;
            knobNow += std::clamp (knobTarget - knobNow, -stepMax, stepMax);
            rebuild();
        }
    }

    inline double process (double xIn, int ch) noexcept
    {
        static constexpr int ca[3] { 0, 1, 2 };
        static constexpr int cb[3] { 1, 2, 3 };
        auto& s = st[(size_t) ch];
        double b[4] { gs * xIn, 0.0, 0.0, 0.0 };
        double ieq[3];
        for (int k = 0; k < 3; ++k)
        {
            ieq[k] = gc[k] * s[k].v + s[k].i;
            b[ca[k]] += ieq[k];
            b[cb[k]] -= ieq[k];
        }
        double v[4];
        for (int r = 0; r < 4; ++r)
            v[r] = inv[r][0] * b[0] + inv[r][1] * b[1] + inv[r][2] * b[2] + inv[r][3] * b[3];
        for (int k = 0; k < 3; ++k)
        {
            s[k].v = v[ca[k]] - v[cb[k]];
            s[k].i = gc[k] * s[k].v - ieq[k];
        }
        return v[3];
    }

private:
    void rebuild() noexcept
    {
        // Two-decade audio taper (10% at mid-rotation, matching Amp5150::audioTaper)
        const double a = (std::pow (10.0, 2.0 * std::clamp (knobNow, 0.0, 1.0)) - 1.0) / 99.0;
        const double rTop = std::max (10.0, (1.0 - a) * rPot);
        const double rBot = std::max (10.0, a * rPot);
        double G[4][4] {};
        auto addR = [&] (int p, int q, double g)
        {
            if (p >= 0) G[p][p] += g;
            if (q >= 0) G[q][q] += g;
            if (p >= 0 && q >= 0) { G[p][q] -= g; G[q][p] -= g; }
        };
        addR (0, -1, gs);
        addR (0,  1, gc[0]);
        addR (1, -1, 1.0 / r321);
        addR (1,  2, 1.0 / rSer + gc[1]);
        addR (2,  3, 1.0 / rTop + gc[2]);
        addR (3, -1, 1.0 / rBot);

        double aug[4][8] {};
        for (int r = 0; r < 4; ++r)
        {
            for (int c = 0; c < 4; ++c) aug[r][c] = G[r][c];
            aug[r][4 + r] = 1.0;
        }
        for (int i = 0; i < 4; ++i)
        {
            int piv = i;
            for (int r = i + 1; r < 4; ++r)
                if (std::abs (aug[r][i]) > std::abs (aug[piv][i])) piv = r;
            for (int c = 0; c < 8; ++c) std::swap (aug[i][c], aug[piv][c]);
            const double d = aug[i][i];
            for (int c = 0; c < 8; ++c) aug[i][c] /= d;
            for (int r = 0; r < 4; ++r)
                if (r != i)
                {
                    const double f = aug[r][i];
                    for (int c = 0; c < 8; ++c) aug[r][c] -= f * aug[i][c];
                }
        }
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c) inv[r][c] = aug[r][4 + c];
    }

    struct Cap { double v = 0.0, i = 0.0; };
    double fs = 96000.0, gs = 0.0;
    double gc[3] {};
    double inv[4][4] {};
    std::array<std::array<Cap, 3>, kMaxChannels> st {};
    double knobTarget = 0.75, knobNow = 0.75;
    int slewFrames = 1920, counter = 0;
};

/** Full component-level Dual Rectifier Rev F Red-channel preamp cascade:
    V1A -> RevFPreGainNetwork -> V2A -> V2B (+ C6 1nF snubber) -> V3A -> V3B CF.
    Runs at the oversampled rate; outputs normalised signal into the shared Red TMB. */
class RevFCascade
{
public:
    // Input voltage calibration: 0 dBFS DAW full-scale = 0.35 V peak passive humbucker
    // (identical to Od808Stage::inputScale = 0.35 V; OD-808 Level 10 drives ~1.2-1.5 V peak into V1A).
    static constexpr double inVoltsPerUnit = 0.35;
    // V2A grid stopper R241 470K x (C12 20pF + effective parasitic Cgp under clipping ~28pF) -> 12 kHz
    static constexpr double v2aMillerLpHz  = 12000.0;
    // V2B plate snubber C6 .001uF across R202 100K || rp (~42K conducting) -> 3.8 kHz
    static constexpr double v2bSnubberLpHz = 3800.0;
    // V3A Miller LP: R225 220K grid stopper + V2B plate 100K x ~69pF effective Miller -> 7.2 kHz
    static constexpr double v3aMillerLpHz  = 7200.0;
    // Output normalisation from real V3B cathode volts (~+-180 V) into the shared Red TMB,
    // level-matched to Red v2 v3.12.1 at Gain 7.5, Boost ON.
    static constexpr float outScale = 1.0f / 295.0f;

    /** RF-1F V2A parts when C21 & the 250K Red Gain pot are solved externally by RevFPreGainNetwork:
        V2A sees the wiper DC-referenced to ground (~50K Thevenin) + R241 470K grid stopper. */
    static triode::StageParts revFV2AParts() noexcept
    {
        return { 391.0, 100.0e3, 1.8e3, 1.0e-6, 0.0, 50.0e3, 10.0e6, 470.0e3 };
    }

    void prepare (double sampleRate) noexcept
    {
        v1a.prepare (sampleRate, triodeparts::rectoV1A());
        v2a.prepare (sampleRate, revFV2AParts());
        v2b.prepare (sampleRate, triodeparts::rectoV2B());
        v3a.prepare (sampleRate, triodeparts::rectoV3A());
        // Opt into the Rev3.12.1 L1-cache Ax7Tables fast solver for real-time 768 kHz headroom
        v1a.setFastSolver (true);
        v2a.setFastSolver (true);
        v2b.setFastSolver (true);
        v3a.setFastSolver (true);

        preNet.prepare (sampleRate);
        lpV2A.setup (OnePole::Type::lowPass, v2aMillerLpHz, sampleRate);
        lpV2B.setup (OnePole::Type::lowPass, v2bSnubberLpHz, sampleRate);
        lpV3A.setup (OnePole::Type::lowPass, v3aMillerLpHz, sampleRate);
        v3b.prepare (sampleRate, 1.0); // V3A output is already in real volts
        reset();
    }

    void reset() noexcept
    {
        v1a.reset(); v2a.reset(); v2b.reset(); v3a.reset();
        preNet.reset();
        lpV2A.reset(); lpV2B.reset(); lpV3A.reset();
        v3b.reset();
    }

    void copyChannelState (int from, int to) noexcept
    {
        v1a.copyChannelState (from, to);
        v2a.copyChannelState (from, to);
        v2b.copyChannelState (from, to);
        v3a.copyChannelState (from, to);
        preNet.copyChannelState (from, to);
        lpV2A.copyChannelState (from, to);
        lpV2B.copyChannelState (from, to);
        lpV3A.copyChannelState (from, to);
        v3b.copyChannelState (from, to);
    }

    void setGain (float gain01) noexcept { preNet.setGain01 ((double) gain01); }
    void snap() noexcept { preNet.snap(); }
    inline void beginFrame() noexcept { preNet.beginFrame(); }

    inline float process (float xIn, int ch) noexcept
    {
        double s = (double) xIn * inVoltsPerUnit;
        s = v1a.process (s, ch);
        s = preNet.process (s, ch);
        s = (double) lpV2A.process ((float) s, ch);
        s = v2a.process (s, ch);
        s = v2b.process (s, ch);
        s = (double) lpV2B.process ((float) s, ch);
        s = v3a.process (s, ch);
        s = (double) lpV3A.process ((float) s, ch);
        return v3b.process ((float) s, ch) * outScale;
    }

private:
    TriodeStage v1a, v2a, v2b, v3a;
    RevFPreGainNetwork preNet;
    OnePole lpV2A, lpV2B, lpV3A;
    CathodeFollowerV3B v3b;
};
} // namespace jb::dsp
