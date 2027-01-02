// Rev3.5 Rectifier power section: table / supply numbers for docs/rectifier-power.md.
// build: g++ -O2 -std=c++20 -I Source tools/rectpower/rectpower_dump.cpp -o /tmp/rectpower_dump
#include "dsp/RectPower.h"
#include <chrono>
#include <cstdio>
using namespace jb::dsp;
int main()
{
    const char* names[] { "6L6GC", "EL34" };
    for (int t = 0; t < 2; ++t)
        for (int nfb = 1; nfb >= 0; --nfb)
        {
            const auto t0 = std::chrono::steady_clock::now();
            const auto& tb = rectpower::table (t, nfb != 0);
            const auto ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();
            std::printf ("%s nfb=%d: build %.0f ms  A_open %.2f  A_closed %.2f  (NFB %.1f dB)  idle plate %.1f mA screen %.2f mA (4 tubes)  Zopen %.1f  Zclosed %.2f ohm\n",
                         names[t], nfb, ms, tb.openGain, tb.closedGain, 20 * std::log10 (tb.openGain / tb.closedGain),
                         tb.idlePlateA * 1e3, tb.idleScreenA * 1e3, tb.zOpen, tb.zClosed);
            SpeakerLoadParams sp { 6.4, 25.0, 106.0, 3.0, tb.zClosed };
            std::printf ("   4x12 bump: 60 %.2f  80 %.2f  106 %.2f  150 %.2f  200 %.2f  1k %.2f dB\n",
                         20 * std::log10 (SpeakerLoad::magnitude (sp, 60)), 20 * std::log10 (SpeakerLoad::magnitude (sp, 80)),
                         20 * std::log10 (SpeakerLoad::magnitude (sp, 106)), 20 * std::log10 (SpeakerLoad::magnitude (sp, 150)),
                         20 * std::log10 (SpeakerLoad::magnitude (sp, 200)), 20 * std::log10 (SpeakerLoad::magnitude (sp, 1000)));
            // static curve at s = 1 (row) and s = 0.85
            for (double s : { 1.0, 0.85 })
            {
                const int si = (int) std::lround ((s - rectpower::Table::sMin) / (rectpower::Table::sMax - rectpower::Table::sMin) * (rectpower::Table::nS - 1));
                std::printf ("   s=%.2f u->y(8ohm V) [iA mA]:", s);
                for (double u : { 1.0, 2.0, 4.0, 6.0, 8.0, 12.0, 16.0, 24.0, 48.0 })
                {
                    const int ui = (int) std::lround ((u + rectpower::Table::uMax) / (2 * rectpower::Table::uMax) * (rectpower::Table::nU - 1));
                    const auto k = (size_t) (si * rectpower::Table::nU + ui);
                    std::printf ("  %g:%.1f[%.0f]", u, tb.y[k], tb.iA[k] * 1e3);
                }
                std::printf ("\n");
            }
        }
    RectSupply sup; rectpower::Circuit c;
    const auto& t6 = rectpower::table (0, true);
    sup.prepare (192000.0, c, t6.idlePlateA, t6.idleScreenA);
    std::printf ("supply: E0 %.1f V  Req %.1f ohm  Rchoke %.1f ohm\n", sup.openCircuitVolts(), sup.sourceResistance(), sup.chokeResistance());
    for (int t = 0; t < 2; ++t)
        for (int r = 0; r < 2; ++r)
        {
            const auto& tb = rectpower::table (t, true);
            const auto n = sup.equilibrium (tb.idlePlateA, tb.idleScreenA, r);
            const auto nf = sup.equilibrium (0.40, 0.03, r);
            std::printf ("  %s %s: idle A %.1f B %.1f C %.1f   @400mA plate/30mA screen: A %.1f B %.1f C %.1f\n", names[t], r ? "TUBE " : "DIODE",
                         n.a, n.b, n.c, nf.a, nf.b, nf.c);
        }
    return 0;
}
