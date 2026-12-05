// Rev3.3.4 click / dropout probe (docs/5150-clicks.md).
// usage: juicyboi_clickprobe [blocks|auto|cpu|alloc|all] [cfg-filter]
//   blocks: static settings, guitar-like riff, rendered at fixed block sizes
//           32/64/128/256/512 and a random variable block size (1..512),
//           at 44.1/48/96 kHz. Every render is compared with the 512-sample
//           render (the processor must be block-size invariant with static
//           settings) and scanned with a click detector.
//   auto  : the same riff while knobs/switches are automated (per block).
//   cpu   : per-block processBlock time: mean / p99 / p99.9 / worst, in us and
//           % of the block period, at 64/128/256 samples.
//   alloc : counts heap allocations (operator new + malloc) inside processBlock.
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "LeadFixture.h"
#include "Parameters.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <new>
#include <ctime>
#include <random>
#include <string>
#include <vector>

extern juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();

//==============================================================================
// Allocation hook (only counts while gCount is set, i.e. inside processBlock).
static std::atomic<bool> gCount { false };
static std::atomic<long> gAllocs { 0 };
extern "C" void* __libc_malloc (size_t);
extern "C" void* __libc_calloc (size_t, size_t);
extern "C" void* __libc_realloc (void*, size_t);
extern "C" void  __libc_free (void*);
#include <execinfo.h>
#include <unistd.h>
static thread_local bool tGuard = false;
static thread_local bool tAudio = false; // only the thread calling processBlock counts
static void noteAlloc()
{
    if (! tAudio || ! gCount.load (std::memory_order_relaxed) || tGuard) return;
    ++gAllocs;
    if (std::getenv ("JB_ALLOC_TRACE") != nullptr)
    {
        tGuard = true;
        void* frames[40];
        const int n = backtrace (frames, 40);
        backtrace_symbols_fd (frames, n, 2);
        (void) ! write (2, "----\n", 5);
        tGuard = false;
    }
}
extern "C" void* malloc (size_t n)            { noteAlloc(); return __libc_malloc (n); }
extern "C" void* calloc (size_t a, size_t b)  { noteAlloc(); return __libc_calloc (a, b); }
extern "C" void* realloc (void* p, size_t n)  { noteAlloc(); return __libc_realloc (p, n); }
extern "C" void  free (void* p)               { __libc_free (p); }

namespace
{
constexpr double twoPi = 6.283185307179586;

void setParam (juce::AudioProcessor& p, const juce::String& id, float plain)
{
    auto& proc = dynamic_cast<JuicyboiAudioProcessor&> (p);
    if (auto* param = proc.apvts.getParameter (id))
        param->setValueNotifyingHost (param->convertTo0to1 (plain));
    else { std::fprintf (stderr, "no param %s\n", id.toRawUTF8()); std::abort(); }
}

struct Cfg { const char* name; std::function<void (juce::AudioProcessor&)> set; };

void common (juce::AudioProcessor& p)
{
    for (auto* pre : { "", "m5150_" })
    {
        setParam (p, juce::String (pre) + "cab_enable", 0.0f);
        setParam (p, juce::String (pre) + "gate_enable", 0.0f);
    }
}

std::vector<Cfg> configs()
{
    using namespace jb::params;
    std::vector<Cfg> c;
    c.push_back ({ "RectRedV2-g8", [] (auto& p) { setParam (p, id::preampModel, 0); setParam (p, id::gain, 8); setParam (p, id::redVoice, 1); } });
    c.push_back ({ "RectOrange-g10", [] (auto& p) { setParam (p, id::preampModel, 0); setParam (p, id::channel, 1); setParam (p, id::gain, 10); } });
    c.push_back ({ "5150Lead-p7", [] (auto& p) { setParam (p, id::preampModel, 1); setParam (p, id::m5150Channel, 1); setParam (p, id::m5150LeadPre, 7); } });
    c.push_back ({ "5150Lead-p10", [] (auto& p) { setParam (p, id::preampModel, 1); setParam (p, id::m5150Channel, 1); setParam (p, id::m5150LeadPre, 10);
                                                  setParam (p, id::m5150LeadPost, 8); } });
    c.push_back ({ "5150Lead-p10-pres", [] (auto& p) { setParam (p, id::preampModel, 1); setParam (p, id::m5150Channel, 1); setParam (p, id::m5150LeadPre, 10);
                                                       setParam (p, id::leadPresence, 10); setParam (p, id::leadResonance, 10); setParam (p, id::m5150LeadPost, 10); } });
    c.push_back ({ "5150Rhy-crunch", [] (auto& p) { setParam (p, id::preampModel, 1); setParam (p, id::m5150Channel, 0); setParam (p, id::m5150Crunch, 1);
                                                    setParam (p, id::m5150Bright, 1); setParam (p, id::m5150RhythmPre, 10); } });
    c.push_back ({ "5150Lead-boost", [] (auto& p) { setParam (p, id::preampModel, 1); setParam (p, id::m5150Channel, 1); setParam (p, id::m5150LeadPre, 9);
                                                    setParam (p, "m5150_od_enable", 1); setParam (p, "m5150_od_drive", 0); setParam (p, "m5150_od_level", 10); } });
    c.push_back ({ "5150Lead-cabfilt", [] (auto& p) { setParam (p, id::preampModel, 1); setParam (p, id::m5150Channel, 1); setParam (p, id::m5150LeadPre, 9);
                                                      setParam (p, "m5150_cab_enable", 1); setParam (p, "m5150_cab_hpf", 120); setParam (p, "m5150_cab_lpf", 4000); } });
    c.push_back ({ "5150Lead-gate-eq", [] (auto& p) { setParam (p, id::preampModel, 1); setParam (p, id::m5150Channel, 1); setParam (p, id::m5150LeadPre, 9);
                                                      setParam (p, "m5150_gate_enable", 1); setParam (p, "m5150_eq_enable", 1); setParam (p, "m5150_eq_800", -6); } });
    c.push_back ({ "5150Lead-pitch", [] (auto& p) { setParam (p, id::preampModel, 1); setParam (p, id::m5150Channel, 1); setParam (p, id::m5150LeadPre, 9);
                                                    setParam (p, "m5150_pitch_on", 1); setParam (p, "m5150_pitch_transpose", 1); setParam (p, "m5150_pitch_shift", -2); } });
    if (const char* spec = std::getenv ("JB_CFG")) // "id=value,id=value" ad-hoc config
        c.push_back ({ "custom", [spec] (auto& p) { for (auto& kv : juce::StringArray::fromTokens (spec, ",", ""))
                                                        setParam (p, kv.upToFirstOccurrenceOf ("=", false, false), kv.fromFirstOccurrenceOf ("=", false, false).getFloatValue()); } });
    c.push_back ({ "5150Lead-tuneron", [] (auto& p) { setParam (p, id::preampModel, 1); setParam (p, id::m5150Channel, 1); setParam (p, id::m5150LeadPre, 9); } });
    return c;
}

// Guitar-like riff: palm-muted E2 chugs, power chords, a single-note line,
// silences, a hard pick spike. Deterministic.
struct Riff
{
    double sr;
    double operator() (long t) const
    {
        const double tt = (double) t / sr;
        const double bar = std::fmod (tt, 4.0);
        auto pluck = [&] (double f, double start, double dec, double a)
        {
            const double u = tt - start;
            if (u < 0) return 0.0;
            double s = 0, n = 1;
            for (int k = 1; k <= 12; ++k) { if (f * k > 0.45 * sr) break; s += std::sin (twoPi * f * k * u) / n; n *= 1.5; }
            return a * std::exp (-u * dec) * s * std::min (1.0, u / 0.0005);
        };
        double x = 0;
        if (bar < 1.0) { const double ph = std::fmod (bar, 0.125); x = pluck (82.41, tt - ph, 25.0, 0.25); }
        else if (bar < 2.0) { const double ph = std::fmod (bar - 1.0, 0.5);
                              x = pluck (82.41, tt - ph, 3.0, 0.2) + pluck (123.47, tt - ph, 3.0, 0.2) + pluck (164.81, tt - ph, 3.0, 0.15); }
        else if (bar < 3.0) { static const double notes[] { 329.6, 392.0, 440.0, 493.9, 587.3, 659.3, 587.3, 493.9 };
                              const int k = (int) ((bar - 2.0) / 0.125); const double ph = std::fmod (bar - 2.0, 0.125);
                              x = pluck (notes[k], tt - ph, 6.0, 0.3); }
        else if (bar < 3.5) x = 0.0; // silence (gate / denormal territory)
        else { const double ph = bar - 3.5; x = pluck (55.0, tt - ph, 2.0, 0.45); }
        return x;
    }
};

struct Render { std::vector<float> y; std::vector<double> blockUs, blockCpuUs; std::vector<int> blockLen; long allocs = 0; };

using Automation = std::function<void (juce::AudioProcessor&, long /*sample*/, double sr)>;

using Input = std::function<double (long)>;
Render render (const Cfg& c, double sr, int bs, bool variable, double seconds, const Automation& autom = {},
               bool countAllocs = false, unsigned seed = 1, const Input& input = {})
{
    std::unique_ptr<juce::AudioProcessor> p (createPluginFilter());
    const int prep = variable ? 512 : bs;
    p->setPlayConfigDetails (1, 2, sr, prep);
    common (*p);
    c.set (*p);
    if (std::string (c.name).find ("tuneron") != std::string::npos) setParam (*p, "tuner_on", 0.0f);
    p->prepareToPlay (sr, prep);
    Riff riff { sr };
    Render r;
    const long n = (long) (seconds * sr);
    r.y.reserve ((size_t) n + 1024);
    juce::AudioBuffer<float> buf (2, 4096);
    juce::MidiBuffer midi;
    std::mt19937 rng (seed);
    std::uniform_int_distribution<int> dist (1, 512);
    long t = 0;
    while (t < n)
    {
        const int len = variable ? dist (rng) : bs;
        if (autom) autom (*p, t, sr);
        buf.setSize (2, len, false, false, true);
        buf.clear();
        for (int i = 0; i < len; ++i) buf.setSample (0, i, (float) (input ? input (t + i) : riff (t + i)));
        tAudio = true;
        if (countAllocs) gCount = true;
        timespec c0 {}, c1 {};
        clock_gettime (CLOCK_THREAD_CPUTIME_ID, &c0);
        const auto t0 = std::chrono::steady_clock::now();
        p->processBlock (buf, midi);
        const auto us = std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t0).count();
        clock_gettime (CLOCK_THREAD_CPUTIME_ID, &c1);
        gCount = false;
        r.blockCpuUs.push_back (1e6 * (double) (c1.tv_sec - c0.tv_sec) + 1e-3 * (double) (c1.tv_nsec - c0.tv_nsec));
        gCount = false;
        r.blockUs.push_back (us);
        r.blockLen.push_back (len);
        for (int i = 0; i < len; ++i) r.y.push_back (buf.getSample (0, i));
        t += len;
    }
    r.allocs = gAllocs.exchange (0);
    r.y.resize ((size_t) n);
    return r;
}

struct ClickStats { int clicks = 0; long firstAt = -1; double worstRatio = 0; long worstAt = -1; bool finite = true; double peak = 0; };

// Click detector: third difference (removes the smooth music) against a
// running robust (RMS over +-10 ms, excluding the +-0.5 ms neighbourhood)
// level. A sample whose |d3| is > 12x the local level and > 1e-3 counts.
ClickStats detect (const std::vector<float>& y, double sr, long skip)
{
    ClickStats s;
    const long n = (long) y.size();
    std::vector<double> d (y.size(), 0.0);
    for (long i = 3; i < n; ++i)
    {
        if (! std::isfinite (y[(size_t) i])) s.finite = false;
        s.peak = std::max (s.peak, (double) std::abs (y[(size_t) i]));
        d[(size_t) i] = (double) y[(size_t) i] - 3.0 * y[(size_t) i - 1] + 3.0 * y[(size_t) i - 2] - y[(size_t) i - 3];
    }
    std::vector<double> cs (y.size() + 1, 0.0);
    for (long i = 0; i < n; ++i) cs[(size_t) i + 1] = cs[(size_t) i] + d[(size_t) i] * d[(size_t) i];
    const long W = (long) (0.010 * sr), E = (long) (0.0005 * sr) + 2;
    long lastClick = -100000;
    for (long i = std::max (skip, W); i + W < n; ++i)
    {
        const double tot = cs[(size_t) (i + W)] - cs[(size_t) (i - W)];
        const double ex  = cs[(size_t) (i + E)] - cs[(size_t) (i - E)];
        const double lvl = std::sqrt (std::max (0.0, tot - ex) / (double) (2 * (W - E)));
        const double a = std::abs (d[(size_t) i]);
        const double ratio = a / (lvl + 1e-7);
        if (ratio > s.worstRatio && a > 1e-4) { s.worstRatio = ratio; s.worstAt = i; }
        if (a > 1e-3 && ratio > 12.0 && i - lastClick > E)
        {
            ++s.clicks; lastClick = i;
            if (s.firstAt < 0) s.firstAt = i;
        }
    }
    return s;
}

double maxDiff (const std::vector<float>& a, const std::vector<float>& b, long& at)
{
    double m = 0; at = -1;
    for (size_t i = 0; i < std::min (a.size(), b.size()); ++i)
    {
        const double d = std::abs ((double) a[i] - (double) b[i]);
        if (d > m) { m = d; at = (long) i; }
    }
    return m;
}

bool match (const char* name, const char* filter) { return filter == nullptr || std::string (name).find (filter) != std::string::npos; }

int blocks (const char* filter)
{
    int fails = 0;
    for (const auto& c : configs())
    {
        if (! match (c.name, filter)) continue;
        for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            const auto ref = render (c, sr, 512, false, 8.0);
            const auto rs = detect (ref.y, sr, (long) (0.05 * sr));
            std::printf ("%-18s %5.1fk bs 512 : peak %.3f clicks %3d worst %6.1fx @%.3fs%s\n", c.name, sr / 1000, rs.peak, rs.clicks,
                         rs.worstRatio, rs.worstAt / sr, rs.finite ? "" : "  NON-FINITE");
            for (int bs : { 32, 64, 128, 256, -1 })
            {
                const auto r = render (c, sr, bs < 0 ? 0 : bs, bs < 0, 8.0);
                long at; const auto md = maxDiff (r.y, ref.y, at);
                const auto st = detect (r.y, sr, (long) (0.05 * sr));
                const bool bad = md > 1e-3 || st.clicks > rs.clicks || ! st.finite;
                fails += bad ? 1 : 0;
                std::printf ("%-18s %5.1fk bs %3s : max |diff vs 512| %.2e @%.4fs  clicks %3d worst %6.1fx%s\n", c.name, sr / 1000,
                             bs < 0 ? "var" : std::to_string (bs).c_str(), md, at / sr, st.clicks, st.worstRatio, bad ? "  <-- BLOCK-DEPENDENT" : "");
            }
        }
    }
    return fails;
}

int automation (const char* filter)
{
    using namespace jb::params;
    struct A { const char* name; Automation f; };
    const std::vector<A> autos {
        { "leadpre-sweep", [] (auto& p, long t, double sr) { setParam (p, id::m5150LeadPre, (float) (5.0 + 5.0 * std::sin (twoPi * 0.5 * t / sr))); } },
        { "tone-sweep", [] (auto& p, long t, double sr) { const auto u = t / sr;
              setParam (p, id::m5150Low, (float) (5 + 5 * std::sin (twoPi * 0.7 * u))); setParam (p, id::m5150Mid, (float) (5 + 5 * std::sin (twoPi * 0.9 * u)));
              setParam (p, id::m5150High, (float) (5 + 5 * std::sin (twoPi * 1.1 * u))); } },
        { "post-sweep", [] (auto& p, long t, double sr) { setParam (p, id::m5150LeadPost, (float) (5 + 5 * std::sin (twoPi * 0.6 * t / sr))); } },
        { "pres-res-sweep", [] (auto& p, long t, double sr) { const auto u = t / sr;
              setParam (p, id::leadPresence, (float) (5 + 5 * std::sin (twoPi * 0.8 * u))); setParam (p, id::leadResonance, (float) (5 + 5 * std::sin (twoPi * 0.45 * u))); } },
        { "cabfilt-sweep", [] (auto& p, long t, double sr) { const auto u = t / sr; setParam (p, "m5150_cab_enable", 1);
              setParam (p, "m5150_cab_hpf", (float) (20 * std::pow (15.0, 0.5 + 0.5 * std::sin (twoPi * 0.5 * u))));
              setParam (p, "m5150_cab_lpf", (float) (2000 * std::pow (10.0, 0.5 + 0.5 * std::sin (twoPi * 0.3 * u)))); } },
        { "channel-toggle", [] (auto& p, long t, double sr) { setParam (p, id::m5150Channel, (float) ((t / (long) (0.37 * sr)) & 1)); } },
        { "bright-crunch", [] (auto& p, long t, double sr) { setParam (p, id::m5150Channel, 0); setParam (p, id::m5150RhythmPre, 8);
              setParam (p, id::m5150Crunch, (float) ((t / (long) (0.41 * sr)) & 1)); setParam (p, id::m5150Bright, (float) ((t / (long) (0.29 * sr)) & 1)); } },
        { "pitch-toggle", [] (auto& p, long t, double sr) { setParam (p, "m5150_pitch_transpose", 1); setParam (p, "m5150_pitch_shift", -5);
              setParam (p, "m5150_pitch_on", (float) ((t / (long) (0.53 * sr)) & 1)); } },
        { "whammy-sweep", [] (auto& p, long t, double sr) { setParam (p, "m5150_pitch_on", 1); setParam (p, "m5150_pitch_whammy", 1); setParam (p, "m5150_pitch_shift", 12);
              setParam (p, "m5150_pitch_sweep", (float) (0.5 + 0.5 * std::sin (twoPi * 0.5 * t / sr))); } },
        { "boost-toggle", [] (auto& p, long t, double sr) { setParam (p, "m5150_od_enable", (float) ((t / (long) (0.47 * sr)) & 1)); } },
        { "gate-on", [] (auto& p, long, double) { setParam (p, "m5150_gate_enable", 1); setParam (p, "m5150_gate_threshold", -50); } },
        { "model-toggle", [] (auto& p, long t, double sr) { setParam (p, id::preampModel, (float) ((t / (long) (0.61 * sr)) & 1)); } },
        { "preampout-toggle", [] (auto& p, long t, double sr) { setParam (p, id::preampOut, (float) ((t / (long) (0.43 * sr)) & 1)); } },
        { "static", {} },
    };
    const Cfg lead { "5150Lead-p9", [] (auto& p) { setParam (p, id::preampModel, 1); setParam (p, id::m5150Channel, 1); setParam (p, id::m5150LeadPre, 9); } };
    const Cfg rect { "RectRedV2-g9", [] (auto& p) { setParam (p, id::preampModel, 0); setParam (p, id::gain, 9); setParam (p, id::redVoice, 1); } };
    int fails = 0;
    for (const auto& a : autos)
    {
        if (! match (a.name, filter)) continue;
        for (int bs : { 64, -1 })
        {
            const double sr = 48000.0;
            const auto r5 = render (lead, sr, bs < 0 ? 0 : bs, bs < 0, 8.0, a.f);
            const auto s5 = detect (r5.y, sr, (long) (0.05 * sr));
            std::printf ("auto %-17s bs %3s 5150: clicks %3d worst %6.1fx @%.3fs peak %.3f%s\n", a.name, bs < 0 ? "var" : std::to_string (bs).c_str(),
                         s5.clicks, s5.worstRatio, s5.worstAt / sr, s5.peak, s5.finite ? "" : " NON-FINITE");
            if (! s5.finite) ++fails;
        }
    }
    (void) rect;
    return fails;
}

void cpu (const char* filter)
{
    for (const auto& c : configs())
    {
        if (! match (c.name, filter)) continue;
        for (int bs : { 64, 128, 256 })
        {
            const double sr = std::getenv ("JB_SR") != nullptr ? std::atof (std::getenv ("JB_SR")) : 48000.0;
            auto r = render (c, sr, bs, false, 10.0);
            // thread CPU time (immune to the VM descheduling us); wall clock worst is printed too
            auto v = r.blockCpuUs;
            auto wall = r.blockUs; std::sort (wall.begin(), wall.end());
            v.erase (v.begin(), v.begin() + std::min<size_t> (v.size(), 20)); // warm-up
            const double period = 1e6 * bs / sr;
            double mean = 0; for (auto x : v) mean += x; mean /= (double) v.size();
            auto sorted = v; std::sort (sorted.begin(), sorted.end());
            const auto pct = [&] (double q) { return sorted[(size_t) std::min ((double) sorted.size() - 1, q * (double) sorted.size())]; };
            std::printf ("%-18s %3.0fk bs %3d: mean %7.1f us (%5.1f%%)  p99 %7.1f (%5.1f%%)  p99.9 %7.1f (%5.1f%%)  worst %7.1f us (%5.1f%% of %5.0f us)\n",
                         c.name, sr / 1000, bs, mean, 100 * mean / period, pct (0.99), 100 * pct (0.99) / period, pct (0.999), 100 * pct (0.999) / period,
                         sorted.back(), 100 * sorted.back() / period, period);
            std::printf ("%-18s        wall-clock worst %7.1f us (VM scheduling noise included)\n", c.name, wall.back());
        }
    }
}

int alloc (const char* filter)
{
    int fails = 0;
    for (const auto& c : configs())
    {
        if (! match (c.name, filter)) continue;
        // first block may legitimately be the first call; still report it
        const auto r = render (c, 48000.0, 0, true, 3.0, {}, true);
        std::printf ("%-18s allocations inside processBlock (variable blocks, 3 s): %ld\n", c.name, r.allocs);
        if (r.allocs > 0) ++fails;
    }
    return fails;
}
// Periodic test: a steady 60 Hz-periodic chord (120 + 180 Hz) at several
// levels. After 2 s the output must be periodic too: e[n] = y[n] - y[n-P].
// Any glitch (solver failure, state reset, discontinuity) shows up as a
// spike in e against its own RMS.
int periodic (const char* filter)
{
    int fails = 0;
    for (const auto& c : configs())
    {
        if (! match (c.name, filter)) continue;
        if (std::string (c.name).find ("pitch") != std::string::npos) continue; // not time-invariant
        for (double sr : { 48000.0, 96000.0 })
            for (double amp : { 0.02, 0.1, 0.3, 0.8 })
            {
                const long P = (long) (sr / 60.0);
                Input in = [=] (long t) { const double u = (double) t / sr;
                    return amp * 0.5 * (std::sin (twoPi * 120.0 * u) + std::sin (twoPi * 180.0 * u + 0.3)); };
                const auto r = render (c, sr, 64, false, 4.0, {}, false, 1, in);
                const long a = (long) (2.0 * sr), n = (long) r.y.size();
                double e2 = 0, emax = 0, ymax = 0; long at = -1;
                for (long i = a; i < n; ++i)
                {
                    const double e = (double) r.y[(size_t) i] - (double) r.y[(size_t) (i - P)];
                    e2 += e * e; ymax = std::max (ymax, (double) std::abs (r.y[(size_t) i]));
                    if (std::abs (e) > emax) { emax = std::abs (e); at = i; }
                }
                const double erms = std::sqrt (e2 / (double) (n - a));
                const bool bad = emax > 1e-3 && emax > 20.0 * erms;
                fails += bad ? 1 : 0;
                std::printf ("periodic %-18s %4.0fk in %.2f: out peak %.3f  |y-y(P)| rms %.2e max %.2e @%.4fs%s\n", c.name, sr / 1000, amp, ymax, erms, emax,
                             at / sr, bad ? "  <-- GLITCH" : "");
            }
    }
    return fails;
}

// Output level: peak / RMS of the riff and of a 0.5 FS chord.
void level (const char* filter)
{
    for (const auto& c : configs())
    {
        if (! match (c.name, filter)) continue;
        const auto r = render (c, 48000.0, 256, false, 8.0);
        double pk = 0, e = 0; long over = 0;
        for (auto v : r.y) { pk = std::max (pk, (double) std::abs (v)); e += (double) v * v; over += std::abs (v) > 1.0f ? 1 : 0; }
        std::printf ("level %-18s riff: peak %6.2f dBFS  rms %6.2f dBFS  samples > 0 dBFS: %ld\n", c.name, 20 * std::log10 (pk + 1e-12),
                     10 * std::log10 (e / (double) r.y.size() + 1e-24), over);
    }
}

void dump (const char* filter)
{
    for (const auto& c : configs())
    {
        if (! match (c.name, filter)) continue;
        const auto r = render (c, 48000.0, 128, false, 8.0);
        const auto path = std::string ("/tmp/click-") + c.name + ".f32";
        if (auto* f = std::fopen (path.c_str(), "wb")) { std::fwrite (r.y.data(), 4, r.y.size(), f); std::fclose (f); }
        std::printf ("wrote %s\n", path.c_str());
    }
}
void fixtures()
{
    for (int c = 0; c < leadfixture::numConfigs; ++c)
    {
        const auto r = leadfixture::render (c);
        const auto path = "/tmp/fix-" + std::to_string (c) + ".f32";
        if (auto* f = std::fopen (path.c_str(), "wb")) { std::fwrite (r.data(), 4, r.size(), f); std::fclose (f); }
        std::printf ("wrote %s\n", path.c_str());
    }
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const std::string mode = argc > 1 ? argv[1] : "all";
    const char* filter = argc > 2 ? argv[2] : nullptr;
    int fails = 0;
    if (mode == "blocks" || mode == "all") fails += blocks (filter);
    if (mode == "auto" || mode == "all") fails += automation (filter);
    if (mode == "cpu" || mode == "all") cpu (filter);
    if (mode == "alloc" || mode == "all") fails += alloc (filter);
    if (mode == "periodic" || mode == "all") fails += periodic (filter);
    if (mode == "dump") dump (filter);
    if (mode == "level") level (filter);
    if (mode == "fixtures") fixtures();
    std::printf ("%s (%d flagged)\n", fails ? "FLAGGED" : "OK", fails);
    return 0;
}
