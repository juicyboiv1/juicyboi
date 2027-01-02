# 5150 pops and clicks (Rev3.3.4)

Cory reported pops and clicks on the 5150 in Rev3 (v3.3.3). He was running Standalone
through a Focusrite Scarlett 4i4, on the M3 MacBook Air and/or the Intel Mac Mini.
This page covers what was measured, what was found and what changed in Rev3.3.4.
The 5150-inspired voicing and every Rectifier path stay bit-identical below the new
output ceiling, and every existing fixture still nulls.

## How it was tested (offline, Linux x86-64, Release + LTO)

`juicyboi_clickprobe` (Tests/ClickProbe.cpp) runs 12 configurations, covering both
amps, boost, cab filters, gate + EQ, PITCH and tuner. It uses a deterministic riff:
palm-muted E2 chugs, power chords, a single-note line, silence and a hard low pick.

| Mode | Check |
|---|---|
| `blocks` | every render at 32 / 64 / 128 / 256 / random 1..512 blocks vs 512, at 44.1 / 48 / 96 kHz |
| `periodic` | 60 Hz-periodic input; residual y[n] - y[n-P] (solver glitches, state resets and NaNs all show up here) |
| `auto` | Pre / Post / Presence / Resonance / model / channel automation; third-difference click detector vs local RMS |
| `alloc` | malloc / calloc / realloc hook, counting only on the processBlock thread |
| `cpu` | per-block **thread** CPU time (CLOCK_THREAD_CPUTIME_ID): mean, p99, p99.9, worst |
| `level` | peak and number of samples above 0 dBFS |

## Findings

1. **The 5150 output goes past 0 dBFS. This is the most likely audible cause.** The 5150
   has no Master. Presence and Resonance are linear closed-loop responses applied after
   the power-section stand-in, and Resonance 10 adds up to +9.2 dB of low end. Nothing
   after them limits the level, so chugs peak above full scale. In a Standalone build
   the Scarlett then hard-clips every peak, which sounds like crackle and pops on each
   palm mute.

   | Setting | Peak | Samples over 0 dBFS (8 s riff) |
   |---|---|---|
   | Lead Pre 7, Resonance 10 | +1.92 dBFS | 14,291 |
   | Pre 10, Post 10, Presence + Resonance 10 | +2.25 dBFS | 28,155 |
   | Presence / Resonance 7 | about +1.0 dBFS | |

   On the real amp the same boost happens inside the NFB loop, where the power tubes run
   out of swing. Rev3.3.4 adds `dsp::OutputCeiling` to the 5150 output, after the gate:
   - bit-transparent at |x| <= 0.70 (-3.1 dBFS);
   - above that, a C1-continuous tanh knee toward 0.966 (-0.3 dBFS), so full scale is
     never reached.

   After the fix those settings peak at -0.30 to -0.50 dBFS, with 0 samples over.

2. **Dropouts at high sample rates and on slow CPUs.** Oversampling was a fixed 4x, so at
   96 kHz the nonlinear section ran at 384 kHz, and at 192 kHz at 768 kHz. The inaudible
   amp's oversampler, tone stack and power stage also kept running on silence. At
   192 kHz the 5150 averaged 85 % of a core per block, with p99 at 124 %; a block that
   misses its deadline is a click. At 48 kHz the p99.9 was 31-36 % on this Xeon, which is
   tight on a 2018-era Intel Mac Mini with small buffers.

   Fixes:
   - The oversampling factor follows the host rate, keeping the internal rate at
     about 176-192 kHz: 4x at <= 50 kHz (44.1 and 48 kHz are unchanged), 2x at
     88.2 / 96 kHz, 1x at 176.4 / 192 kHz.
   - An amp that cannot be heard is skipped completely: no up/downsampling, no
     TMB / recovery / power / Presence / Resonance / load.
   - A path that wakes up restarts from rest, and its crossfade weight starts at 0.

3. **The PITCH pedal depended on block size.** `GrainShifter` ran its period analysis once
   per block, so output differed with the host buffer size: max difference 0.5-0.67 vs
   512-sample blocks. That gives grain-boundary discontinuities that move with the
   buffer. The analysis now runs per sample, and the output is bit-identical at every
   block size.

4. **Ruled out**, with evidence:
   - Every 5150 and Rectifier configuration is bit-exactly block-size and rate invariant
     (max diff 0 at 32 / 64 / 128 / 256 / random vs 512, at 44.1 / 48 / 96 kHz).
   - The periodicity residual is exactly 0: no Newton non-convergence, no state resets,
     no NaN or denormal bursts.
   - processBlock makes 0 heap allocations on the audio thread. An earlier count of 1
     came from the tuner / JUCE threads; a later count of 11 came from the probe's own
     `push_back`.
   - The GUI shares no locks with the audio thread, and editor timers repaint only on
     change.
   - Automation sweeps flag nothing beyond pick attacks.

5. **Also seen, but not a click (Rev3.4 tone work):** the asymmetric power stage
   (bias -0.40) puts DC (mean 0.036) and sub-45 Hz energy into the 5150, and Resonance
   multiplies it by 2.9. That uses up headroom and makes palm mutes smear. See
   docs/tone-tight.md.

## CPU per block, thread time, before (a1d729c, v3.3.3) vs after (Rev3.3.4)

Linux Xeon VM, one pinned core, Release + LTO. Shown as % of the block's real-time
budget at 128 samples. Values marked "worst" include rare VM steal outliers, so p99.9 is
the useful worst-case figure.

| Amp / rate | Before mean | Before p99.9 | After mean | After p99.9 |
|---|---|---|---|---|
| Red v2, Gain 8, 48 kHz | 17.6 % | 25.3 % | 15.3 % | 21.9 % |
| 5150 Lead Pre 7, 48 kHz | 24.8 % | 34.2 % | 23.1 % | 36.7 % (noise; 64-sample: 36.2 -> 35.0 %) |
| 5150 Pre 10, Presence + Resonance 10, 48 kHz | 25.3 % | 35.5 % | 23.8 % | 34.0 % |
| Red v2, 96 kHz | 32.6 % | 47.0 % | 16.7 % | 24.8 % |
| 5150 Lead Pre 7, 96 kHz | 45.5 % | 61.0 % | 23.7 % | 34.3 % |
| 5150 Pre 10, Presence + Resonance 10, 96 kHz | 44.0 % | 60.0 % | 23.3 % | 33.9 % |
| Red v2, 192 kHz | 61.0 % | 94.8 % | 15.2 % | 24.9 % |
| 5150 Lead Pre 7, 192 kHz | 85.6 % | 139.4 % | 23.8 % | 33.4 % |
| 5150 Pre 10, Presence + Resonance 10, 192 kHz | 79.4 % | 127.8 % | 22.5 % | 34.4 % |

To reproduce: `JB_SR=96000 juicyboi_clickprobe cpu 5150Lead-p7`.

## What still needs Cory's Mac

These cannot be confirmed offline. Please tell us:
- which Mac the clicks happen on (M3 Air or Intel Mini), or both;
- the Standalone audio settings: buffer size and sample rate (Options -> Audio/MIDI
  Settings);
- the 5150 settings: Pre, Post, Presence, Resonance, and whether the boost, gate, EQ,
  PITCH and tuner were on;
- when the clicks happen: steady on every chug (clipping), random (dropouts), only when
  turning knobs, or only when switching amps or channels;
- whether the Scarlett's input or output halo, or Focusrite Control's meters, go red;
- whether the clicks stop with Resonance or Post lowered, or with a bigger buffer.

If the clicks are steady on chugs with Resonance or Presence up, finding 1 is fixed. If
they are random and stop with a bigger buffer, finding 2 applies; please send the Mac
model, the buffer size and Activity Monitor's CPU reading for the app.
