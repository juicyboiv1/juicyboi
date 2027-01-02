// Capture tool for Tests/rect-rev3.4.1-poweroff.f32 (877eca5) and, Rev3.6, Tests/rect-rev2.4-poweroff.f32
// (built ONCE against the Rev2.4 tree b49d7e0 with Tests/PowerOffRender.h copied in). See Tests/PowerOffRender.h.
// Built ONCE against the Rev3.4.1 tree (877eca5) as a juce console app:
//   juicyboi_capture_poweroff <Tests dir> <out.f32>
#include "PowerOffRender.h"
#include <cstdio>
int main (int argc, char** argv)
{
    if (argc < 3) { std::fprintf (stderr, "usage: %s <testdir> <out.f32>\n", argv[0]); return 2; }
    juce::ScopedJuceInitialiser_GUI init;
    std::FILE* f = std::fopen (argv[2], "wb");
    if (f == nullptr) return 1;
    for (int c = 0; c < jbtest::poConfigs; ++c)
    {
        const auto y = jbtest::poRender (c, argv[1]);
        if ((int) y.size() != jbtest::poSamples) { std::fprintf (stderr, "scenario %d failed\n", c); return 1; }
        std::fwrite (y.data(), sizeof (float), y.size(), f);
        double pk = 0; for (auto v : y) pk = std::max (pk, (double) std::abs (v));
        std::printf ("scenario %d peak %.4f\n", c, pk);
    }
    std::fclose (f);
    return 0;
}
