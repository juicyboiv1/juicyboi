#pragma once

#include "Filters.h"
#include "SpeakerLoad.h"

#include <array>
#include <vector>
#include <cmath>
#include <algorithm>

namespace jb::dsp
{
/** Rev3.5 Rectifier power section: phase inverter -> 4x push-pull pentodes
    (6L6GC or EL34) -> output transformer, with global negative feedback (Vintage,
    LDR19 ON) or without (Modern, LDR19 OFF; Rev3.5.1), and a power-supply sag model.
    The rectifier is the Silicon Diode (the 5U4 tube-rectifier model is kept in
    RectSupply for the docs / probes but not exposed from Rev3.5.1).
    Values and sources: docs/rectifier-power.md.

    Dual Rectifier power-amp sheet: PI V5A/V5B 12AX7 long-tailed pair (plate loads
    R281 82K / R104 "90K", tail R341 470 + R353 10K + R372 4.7K), C31/C32 .047u into
    R223/R222 220K bias feeds, 1.5K grid stoppers, 1K/2W screen resistors, four
    power tubes V6-V9 (two per side), OT 562105 (8-16 ohm tap -> FB). NFB: FB -> C81
    .1u -> R276 47K -> LDR19 -> R372 4.7K at the PI tail (ON in Red Vintage / Orange
    Normal, OFF in Red Modern / Orange Modern; switching-matrix LDR table).
    Bias supply F: -51 V (6L6) / -39 V (EL34) (BIAS SELECT).
    Power-supply sheet: 350-0-350 VAC HT, RECT SELECT = 4x 1N4007 (two per leg) or
    two paralleled 5U4 (GB); reservoir 2x 220u/300V in series (110u); node A 460 V
    (OT centre tap), choke -> node B 454 V (screens, C64 30u), R602 2.7K -> node C
    422 V (PI and preamp, C63 30u).

    Model:
    - Tubes: Koren pentode equations (Koren, "Improved vacuum tube models for SPICE"
      Table 1: 6L6GC MU 8.7 EX 1.35 KG1 1460 KG2 4500 KP 48 KVB 12; EL34 MU 11 EX 1.35
      KG1 650 KG2 4200 KP 60 KVB 24). Screens through their 1K resistors.
    - Static push-pull solve into the reflected load (v_half = Raa/4 (I1 - I2)) with
      the global NFB solved in closed form for every input (no loop delay), stored
      as 2D tables over (input, supply ratio). Built once per process on the message
      thread; the audio thread only does bilinear lookups.
    - Supply: averaged (ripple-free) capacitor-input rectifier with the three
      filter nodes A/B/C integrated at the oversampled rate. Plate current loads A,
      screen current loads B, node C (PI / preamp) is a fixed resistive load. The
      screen-supply ratio s = VB / VB0 selects the table row (plates follow VA / VA0
      ~ s); node C sets the phase-inverter/recovery headroom (piHeadroom()).
    Real-time safe: no allocation after prepare(). */
namespace rectpower
{
struct Pentode
{
    double mu, ex, kg1, kg2, kp, kvb;
    double biasV;   // fixed bias at F (Dual Rectifier bias supply, BIAS SELECT)
    double rp;      // datasheet plate resistance (class A1), for the output impedance
};

/** Koren Table 1 + Dual Rectifier bias + datasheet rp (RCA 6L6GC 22.5k, Philips EL34 15k). */
inline constexpr Pentode p6L6GC { 8.7, 1.35, 1460.0, 4500.0, 48.0, 12.0, -51.0, 22.5e3 };
inline constexpr Pentode pEL34  { 11.0, 1.35, 650.0, 4200.0, 60.0, 24.0, -39.0, 15.0e3 };

/** Circuit values (power-amp and power-supply sheets; docs/rectifier-power.md). */
struct Circuit
{
    // phase inverter: 12AX7 (mu 100, rp 62.5k) LTP, per-side gain (mu/2) RL/(RL+rp),
    // RL = plate load || 220K bias feed: (82K||220K + 90K||220K)/2 -> 24.9
    double piGainPerSide = 24.9;
    double couplingHpHz = 15.4;     // C31/C32 .047u into R223/R222 220K
    double gridClampV = 2.0;        // grid conduction (1.5K stopper, ~30K PI source): soft clamp knee
    double rScreen = 1000.0;        // 1K/2W per tube
    double screenScale = 0.47;      // Koren Ig2 x 0.47 = RCA 6L6GC AB1 zero-signal Ic2 (5.6 mA / 2 tubes @ 450/400 V, -37 V)
    double raa = 2800.0;            // RCA 6L6GC AB1 2 tubes 5.6k -> 4 tubes (2 per side) 2.8k plate-to-plate
    double tapOhms = 8.0;           // FB taken from the 8-16 ohm tap
    double nfbBeta = 4.7e3 / (47.0e3 + 4.7e3); // R372 / (R276 + R372)
    // power supply
    double vacHT = 350.0;           // 350-0-350 VAC
    double diodeDrop = 2.0 * 1.1;   // 2x 1N4007 in series per leg (1.1 V max @ 1 A)
    double vA0 = 460.0, vB0 = 454.0, vC0 = 422.0; // schematic node voltages (A, B, C)
    double cA = 110.0e-6;           // 2x 220u/300V in series
    double cB = 30.0e-6, cC = 30.0e-6; // C64, C63 (C61-C64 30u/500V)
    double r602 = 2700.0;           // B -> C
    double windingOhms = 67.0;      // 5U4GB data sheet: effective plate-supply resistance per plate (450 VAC, 275 mA)
    double mainsHz = 60.0;
    double tubeDropV = 44.0, tubeDropA = 0.225; // 5U4GB: 44 V at 225 mA per plate (Child 3/2 law fit: 50 V @ 275, 54 V @ 300)
    int    rectTubes = 2;           // two 5U4 in parallel
};

/** One (tube type, NFB) static closed-loop table over (input volts at the PI, supply ratio). */
struct Table
{
    static constexpr int nU = 1025, nS = 25;
    static constexpr double uMax = 64.0, sMin = 0.5, sMax = 1.1;
    std::vector<float> y, iA, iB;   // [s * nU + u]: 8-ohm tap volts, plate (node A) and screen (node B) amps
    double openGain = 0.0;          // dy/de at idle (s = 1), open loop
    double closedGain = 0.0;        // dy/du at idle (s = 1)
    double idlePlateA = 0.0, idleScreenA = 0.0; // all four tubes, s = 1
    double zOpen = 0.0, zClosed = 0.0;          // output impedance at the 8 ohm tap
};

inline double softplus (double x) noexcept { return x > 30.0 ? x : std::log1p (std::exp (x)); }

/** Koren: plate current without the knee term, A(eg, eg2) = 2 E1^EX / KG1. */
inline double korenSpace (const Pentode& t, double eg, double eg2) noexcept
{
    if (eg2 <= 0.0) return 0.0;
    const auto e1 = eg2 / t.kp * softplus (t.kp * (1.0 / t.mu + eg / eg2));
    return 2.0 * std::pow (e1, t.ex) / t.kg1;
}
inline double korenScreen (const Pentode& t, double eg, double eg2, double scale) noexcept
{
    const auto v = eg + eg2 / t.mu;
    return v > 0.0 ? scale * std::pow (v, 1.5) / t.kg2 : 0.0;
}

struct SideState { double space, screenA; };

/** One side (two tubes): screen voltage through its 1K resistor, solved by Newton. */
inline SideState solveSide (const Pentode& t, const Circuit& c, double vg, double vB) noexcept
{
    double vg2 = vB;
    for (int k = 0; k < 12; ++k)
    {
        const auto v = vg + vg2 / t.mu;
        const auto i = korenScreen (t, vg, vg2, c.screenScale);
        const auto f = vg2 - vB + c.rScreen * i;
        const auto d = 1.0 + (v > 0.0 ? c.rScreen * c.screenScale * 1.5 * std::sqrt (v) / t.kg2 / t.mu : 0.0);
        const auto nv = std::max (1.0, vg2 - f / d);
        if (std::abs (nv - vg2) < 1.0e-9) { vg2 = nv; break; }
        vg2 = nv;
    }
    return { korenSpace (t, vg, vg2), korenScreen (t, vg, vg2, c.screenScale) };
}

inline double gridClamp (double vg, double knee) noexcept
{
    return vg <= 0.0 ? vg : knee * std::tanh (vg / knee);
}

struct OpenPoint { double y, iA, iB; };

/** Open-loop static push-pull output for differential PI input e (volts) at supply ratio s. */
inline OpenPoint openLoop (const Pentode& t, const Circuit& c, double e, double s) noexcept
{
    const auto vA = c.vA0 * s, vB = c.vB0 * s;
    const auto g1 = gridClamp (t.biasV + c.piGainPerSide * e, c.gridClampV);
    const auto g2 = gridClamp (t.biasV - c.piGainPerSide * e, c.gridClampV);
    const auto s1 = solveSide (t, c, g1, vB), s2 = solveSide (t, c, g2, vB);
    const auto a1 = 2.0 * s1.space, a2 = 2.0 * s2.space; // two tubes per side
    const auto r4 = c.raa / 4.0, kvb = t.kvb;
    auto at = [kvb] (double ep) { return ep > 0.0 ? std::atan (ep / kvb) : 0.0; };
    auto dat = [kvb] (double ep) { return ep > 0.0 ? (1.0 / kvb) / (1.0 + (ep / kvb) * (ep / kvb)) : 0.0; };
    // g(v) = v - r4 (a1 atan((vA - v)/kvb) - a2 atan((vA + v)/kvb)), increasing in v
    double lo = -vA, hi = vA, v = 0.0;
    for (int k = 0; k < 60; ++k)
    {
        const auto gv = v - r4 * (a1 * at (vA - v) - a2 * at (vA + v));
        if (gv > 0.0) hi = v; else lo = v;
        const auto dg = 1.0 + r4 * (a1 * dat (vA - v) + a2 * dat (vA + v));
        auto nv = v - gv / dg;
        if (! (nv > lo && nv < hi)) nv = 0.5 * (lo + hi);
        if (std::abs (nv - v) < 1.0e-7) { v = nv; break; }
        v = nv;
    }
    const auto ip1 = a1 * at (vA - v), ip2 = a2 * at (vA + v);
    const auto n = std::sqrt (c.raa / c.tapOhms); // full primary : tap
    return { 2.0 * v / n, ip1 + ip2, 2.0 * (s1.screenA + s2.screenA) };
}

inline Table buildTable (const Pentode& t, bool nfb, const Circuit& c = {})
{
    Table tb;
    tb.y.resize ((size_t) (Table::nU * Table::nS));
    tb.iA.resize (tb.y.size());
    tb.iB.resize (tb.y.size());
    const auto beta = nfb ? c.nfbBeta : 0.0;
    {
        const double h = 1.0e-3;
        tb.openGain = (openLoop (t, c, h, 1.0).y - openLoop (t, c, -h, 1.0).y) / (2.0 * h);
        tb.closedGain = tb.openGain / (1.0 + beta * tb.openGain);
        const auto p0 = openLoop (t, c, 0.0, 1.0);
        tb.idlePlateA = p0.iA; tb.idleScreenA = p0.iB;
        tb.zOpen = t.rp * c.tapOhms / c.raa;   // both sides conducting: rp p-p = rp (2 per side)
        tb.zClosed = tb.zOpen / (1.0 + beta * tb.openGain);
    }
    // Closed loop u = e + beta y(e) is monotonic in e: sample the open loop on a
    // dense e grid, then resample (u, y, iA, iB) onto the uniform u grid.
    constexpr int nE = 4097;
    std::vector<double> ue ((size_t) nE), ye ((size_t) nE), ae ((size_t) nE), be ((size_t) nE);
    for (int si = 0; si < Table::nS; ++si)
    {
        const auto s = Table::sMin + (Table::sMax - Table::sMin) * si / (Table::nS - 1);
        for (int k = 0; k < nE; ++k)
        {
            const auto e = -Table::uMax + 2.0 * Table::uMax * k / (nE - 1);
            const auto p = openLoop (t, c, e, s);
            ue[(size_t) k] = e + beta * p.y; ye[(size_t) k] = p.y; ae[(size_t) k] = p.iA; be[(size_t) k] = p.iB;
        }
        size_t j = 0;
        for (int ui = 0; ui < Table::nU; ++ui)
        {
            const auto u = -Table::uMax + 2.0 * Table::uMax * ui / (Table::nU - 1);
            while (j + 2 < (size_t) nE && ue[j + 1] < u) ++j;
            const auto du = ue[j + 1] - ue[j];
            const auto f = du > 0.0 ? std::clamp ((u - ue[j]) / du, 0.0, 1.0) : 0.0;
            const auto k = (size_t) (si * Table::nU + ui);
            tb.y[k]  = (float) (ye[j] + f * (ye[j + 1] - ye[j]));
            tb.iA[k] = (float) (ae[j] + f * (ae[j + 1] - ae[j]));
            tb.iB[k] = (float) (be[j] + f * (be[j + 1] - be[j]));
        }
    }
    return tb;
}

/** Shared, built once per process (thread-safe static init). Call from prepare(), not the audio thread. */
inline const Table& table (int tube, bool nfb)
{
    if (tube == 0)
    {
        if (nfb) { static const Table t = buildTable (p6L6GC, true); return t; }
        static const Table t = buildTable (p6L6GC, false); return t;
    }
    if (nfb) { static const Table t = buildTable (pEL34, true); return t; }
    static const Table t = buildTable (pEL34, false); return t;
}
} // namespace rectpower

/** Per-voice power-section settings (ChannelVoicing::power). */
struct RectPowerVoicing
{
    // PI input volts per unit of recovery output (the fixed Master/loop setting),
    // one value per power-amp mode:
    //   Vintage (LDR19 ON, global NFB): 7. A hard chug drives the output stage ~1-2 dB
    //     into the rails (light compression) while the palm-mute gaps stay open.
    //   Modern (LDR19 OFF, no NFB): 0 = automatic, driveVintage x closed-loop gain /
    //     open-loop gain (6L6), so Modern has the same small-signal level and the same
    //     clip point in input volts as Vintage and differs only by what removing the
    //     NFB changes (sharper knee, 3x higher output impedance, bigger 4x12 bump).
    //     A positive value overrides it (sweep tool only).
    float driveVintage = 7.0f;
    float driveModern = 0.0f;
    float makeup = 1.0f;     // level after the 1 / (gain x drive) normalisation
};

/** Averaged power supply A/B/C with a Silicon / Tube rectifier blend. */
class RectSupply
{
public:
    void prepare (double fs, const rectpower::Circuit& c, double idlePlateA, double idleScreenA)
    {
        cir = c; dt = 1.0 / fs;
        // Silicon source: winding resistance (5U4GB data sheet "effective plate-
        // supply resistance" 67 ohm per plate, its 450 VAC / 275 mA example) plus
        // the capacitor-input ripple term 1 / (4 f C) at 60 Hz; the open-circuit
        // voltage is then whatever makes node A idle at the schematic's 460 V
        // (so the 350 VAC label is read as the in-circuit idle voltage).
        iC0 = (c.vB0 - c.vC0) / c.r602;
        rCh = (c.vA0 - c.vB0) / (idleScreenA + iC0);
        rEq = c.windingOhms + 1.0 / (4.0 * c.mainsHz * c.cA);
        e0 = c.vA0 + rEq * (idlePlateA + idleScreenA + iC0);
        rLoadC = c.vC0 / iC0;
        // tube rectifier: headroom h = rEq I + Vd(I), Vd = drop (I / (n Iref))^(2/3)
        for (int k = 0; k < tubeN; ++k)
        {
            const auto h = tubeHMax * k / (tubeN - 1);
            double lo = 0.0, hi = h / rEq + 1.0e-9;
            for (int it = 0; it < 80; ++it)
            {
                const auto mid = 0.5 * (lo + hi);
                const auto f = rEq * mid + c.tubeDropV * std::pow (mid / (c.rectTubes * c.tubeDropA), 2.0 / 3.0) - h;
                (f > 0.0 ? hi : lo) = mid;
            }
            tubeI[(size_t) k] = 0.5 * (lo + hi);
        }
    }

    /** Charging current of the blended rectifier at reservoir voltage vA. */
    double rectifierCurrent (double vA, double tubeAmt) const noexcept
    {
        const auto h = e0 - vA;
        if (h <= 0.0) return 0.0;
        const auto iSi = h / rEq;
        if (tubeAmt <= 0.0) return iSi;
        const auto x = std::min (h, tubeHMax) * (tubeN - 1) / tubeHMax;
        const auto i0 = (size_t) std::min ((int) x, tubeN - 2);
        const auto f = x - (double) i0;
        const auto iT = tubeI[i0] + f * (tubeI[i0 + 1] - tubeI[i0]);
        return iSi + tubeAmt * (iT - iSi);
    }

    struct Nodes { double a, b, c; };

    /** Steady state for constant loads (used on reset). */
    Nodes equilibrium (double iPlate, double iScreen, double tubeAmt) const noexcept
    {
        Nodes n { cir.vA0, cir.vB0, cir.vC0 };
        for (int it = 0; it < 200; ++it)
        {
            // C: (B - C)/r602 = C / rLoadC; B: (A - B)/rCh = iScreen + iBC; A: rect(A) = iPlate + iAB
            n.c = n.b * rLoadC / (rLoadC + cir.r602);
            const auto iBC = (n.b - n.c) / cir.r602;
            const auto iAB = iScreen + iBC;
            const auto need = iPlate + iAB;
            double lo = 0.0, hi = e0;
            for (int k = 0; k < 60; ++k) { const auto mid = 0.5 * (lo + hi); (rectifierCurrent (mid, tubeAmt) > need ? lo : hi) = mid; }
            n.a = 0.5 * (lo + hi);
            n.b = n.a - iAB * rCh;
        }
        return n;
    }

    void reset (const Nodes& n) noexcept { for (auto& s : st) s = n; }

    /** One oversampled step; returns the node voltages after it. */
    inline const Nodes& step (int ch, double iPlate, double iScreen, double tubeAmt) noexcept
    {
        auto& n = st[(size_t) ch];
        const auto iR = rectifierCurrent (n.a, tubeAmt);
        const auto iAB = (n.a - n.b) / rCh, iBC = (n.b - n.c) / cir.r602, iCL = n.c / rLoadC;
        n.a += dt / cir.cA * (iR - iPlate - iAB);
        n.b += dt / cir.cB * (iAB - iScreen - iBC);
        n.c += dt / cir.cC * (iBC - iCL);
        return n;
    }
    const Nodes& nodes (int ch) const noexcept { return st[(size_t) ch]; }
    double sourceResistance() const noexcept { return rEq; }
    double chokeResistance() const noexcept { return rCh; }
    double openCircuitVolts() const noexcept { return e0; }

private:
    static constexpr int tubeN = 512;
    static constexpr double tubeHMax = 400.0;
    rectpower::Circuit cir;
    double dt = 1.0 / 192000.0, e0 = 492.8, iC0 = 0.0119, rCh = 400.0, rEq = 240.0, rLoadC = 35.0e3;
    std::array<double, tubeN> tubeI {};
    std::array<Nodes, kMaxChannels> st {};
};

/** The power section (one per Rectifier): table lookups + supply + 4x12 load. */
class RectPower
{
public:
    void prepare (double fsOs, const RectPowerVoicing& v, const SpeakerLoadParams& speaker)
    {
        voicing = v;
        fs = fsOs;
        for (int m = 0; m < 2; ++m)          // m: 0 Modern (no NFB), 1 Vintage (NFB)
            for (int t = 0; t < 2; ++t)      // t: 0 6L6, 1 EL34
                tabs[m][t] = &rectpower::table (t, m == 1);
        // the 6L6 supply calibration is the factory one (schematic voltages); idle
        // currents are the same for both modes (y(0) = 0)
        supply.prepare (fsOs, cir, tabs[1][0]->idlePlateA, tabs[1][0]->idleScreenA);
        for (int t = 0; t < 2; ++t)
            for (int r = 0; r < 2; ++r)
                eq[t][r] = supply.equilibrium (tabs[1][t]->idlePlateA, tabs[1][t]->idleScreenA, (double) r);
        // Small-signal output level matched between modes (6L6 table for both tubes, as
        // before): outScale = makeup / (gain x drive).
        drive[1] = v.driveVintage;
        drive[0] = v.driveModern > 0.0f ? v.driveModern
                                        : (float) ((double) v.driveVintage * tabs[1][0]->closedGain / tabs[0][0]->closedGain);
        outScale[1] = (float) (1.0 / (tabs[1][0]->closedGain * (double) v.driveVintage)) * v.makeup;
        outScale[0] = (float) (1.0 / (tabs[0][0]->closedGain * (double) drive[0])) * v.makeup;
        coupling.setup (OnePole::Type::highPass, cir.couplingHpHz, fsOs);
        spkBase = speaker;
        zNow = zTarget = tabs[0][0]->zClosed;
        load.prepare (fsOs, withZ (zNow));
        reset (0.0f, 0.0f);
    }

    /** Back to idle (supply at its steady state, diode rectifier, for the given tube / mode). */
    void reset (float el34Amt, float vintageAmt) noexcept
    {
        const auto t = el34Amt > 0.5f ? 1 : 0, m = vintageAmt > 0.5f ? 1 : 0;
        supply.reset (eq[t][0]);
        coupling.reset();
        load.reset();
        zNow = zTarget = tabs[m][t]->zClosed;
        load.setParams (fs, withZ (zNow));
        counter = 0;
    }

    /** Once per oversampled frame: slews the output impedance with the tube / mode blend. */
    void beginFrame (float el34Amt, float vintageAmt) noexcept
    {
        const auto z0 = tabs[0][0]->zClosed + (double) el34Amt * (tabs[0][1]->zClosed - tabs[0][0]->zClosed);
        const auto z1 = tabs[1][0]->zClosed + (double) el34Amt * (tabs[1][1]->zClosed - tabs[1][0]->zClosed);
        zTarget = z0 + (double) vintageAmt * (z1 - z0);
        if (++counter < 32) return;
        counter = 0;
        if (std::abs (zNow - zTarget) > 1.0e-6)
        {
            zNow += 0.25 * (zTarget - zNow);
            if (std::abs (zNow - zTarget) < 1.0e-4) zNow = zTarget;
            load.setParams (fs, withZ (zNow));
        }
    }

    /** Phase-inverter / recovery headroom from node C (1 = idle diode). */
    float piHeadroom (int ch) const noexcept { return (float) (supply.nodes (ch).c / cir.vC0); }

    /** x = recovery-stage output. Returns the 8-ohm tap signal (normalised) into the 4x12 load.
        el34Amt: 0 = 6L6, 1 = EL34; vintageAmt: 0 = Modern (no NFB), 1 = Vintage (NFB).
        The rectifier is the Silicon Diode (Tube rectifier is not exposed from Rev3.5.1). */
    inline float process (float x, int ch, float el34Amt, float vintageAmt) noexcept
    {
        const auto& n = supply.nodes (ch);
        const auto s = std::clamp (n.b / cir.vB0, rectpower::Table::sMin, rectpower::Table::sMax);
        // The 4x12 interaction is a load-impedance effect: the pentodes are near
        // current sources, so the speaker's resonance raises the plate swing at
        // f0 and the plates then run into the supply rail like any other swing.
        // Applying it before the (rail-limited, closed-loop) static curve keeps
        // the full small-signal bump but lets a hard-driven amp clip it, as on
        // the real amp, instead of adding +8 dB of bass after the clipping.
        const auto dr = drive[0] + vintageAmt * (drive[1] - drive[0]);
        const auto u = (double) load.process (coupling.process (x, ch), ch) * (double) dr;
        // bilinear index
        const auto fu = std::clamp ((u + rectpower::Table::uMax) * (rectpower::Table::nU - 1) / (2.0 * rectpower::Table::uMax),
                                    0.0, (double) (rectpower::Table::nU - 1) - 1.0e-9);
        const auto fs_ = (s - rectpower::Table::sMin) * (rectpower::Table::nS - 1) / (rectpower::Table::sMax - rectpower::Table::sMin);
        const auto iu = (int) fu, is = std::min ((int) fs_, rectpower::Table::nS - 2);
        const auto au = (float) (fu - iu), as = (float) (fs_ - is);
        auto look = [&] (const std::vector<float>& t)
        {
            const auto k = (size_t) (is * rectpower::Table::nU + iu), k2 = k + (size_t) rectpower::Table::nU;
            const auto r0 = t[k] + au * (t[k + 1] - t[k]);
            const auto r1 = t[k2] + au * (t[k2 + 1] - t[k2]);
            return r0 + as * (r1 - r0);
        };
        float y = 0.0f, iA = 0.0f, iB = 0.0f;
        // 2x2 blend (mode x tube); only the tables with weight are read (one in the settled state)
        for (int m = 0; m < 2; ++m)
        {
            const auto wm = m == 1 ? vintageAmt : 1.0f - vintageAmt;
            if (wm <= 0.0f) continue;
            for (int t = 0; t < 2; ++t)
            {
                const auto w = wm * (t == 1 ? el34Amt : 1.0f - el34Amt);
                if (w <= 0.0f) continue;
                y  += w * outScale[m] * look (tabs[m][t]->y);
                iA += w * look (tabs[m][t]->iA);
                iB += w * look (tabs[m][t]->iB);
            }
        }
        supply.step (ch, (double) iA, (double) iB, 0.0);
        return y;
    }

    const rectpower::Table& tableFor (int tube, bool vintage = true) const noexcept { return *tabs[vintage ? 1 : 0][(size_t) (tube != 0)]; }
    const RectSupply& getSupply() const noexcept { return supply; }
    RectSupply::Nodes idleNodes (int tube, int tubeRect) const noexcept { return eq[tube != 0][tubeRect != 0]; }
    double outputImpedance() const noexcept { return zNow; }
    SpeakerLoadParams speakerParams() const noexcept { return withZ (zNow); }

private:
    SpeakerLoadParams withZ (double z) const noexcept { auto p = spkBase; p.zout = z; return p; }

    rectpower::Circuit cir {};
    RectPowerVoicing voicing {};
    const rectpower::Table* tabs[2][2] {};   // [mode: 0 Modern, 1 Vintage][tube: 0 6L6, 1 EL34]
    RectSupply supply;
    RectSupply::Nodes eq[2][2] {};
    OnePole coupling;
    SpeakerLoad load;
    SpeakerLoadParams spkBase {};
    double fs = 192000.0, zNow = 10.0, zTarget = 10.0;
    float outScale[2] { 1.0f, 1.0f };
    float drive[2] { 7.0f, 7.0f };
    int counter = 0;
};
} // namespace jb::dsp
