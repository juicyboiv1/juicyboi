# Tight, hard-hitting 5150 (Rev3.4)

> **Rev3.4.1:** `zOpen` is now 47 ohm instead of 86 ohm. At 86 ohm the +10 dB 4x12
> bump buried the bite ("neck pickup"). See docs/tone-fuzz.md. The other two Rev3.4
> changes stay.

Cory's brief: get the 5150 back to the aggressive, tight high-gain tone, **without losing
low end**. Tightness has to come from speed and control: faster attack and recovery on
palm mutes, less bias-shift blocking, smear and sag bloom, and punchier notes. It must
not come from a pre-distortion bass cut.

## What Rev3 changed (diagnosis)

These are A/B renders of palm-muted chugs (E2, 160 bpm 16ths), a D gallop and an open E.
They were made with `juicyboi_tonerender` at 48 kHz, with cab, gate, EQ and boost off.
The table compares Rev2.4 (b49d7e0) with Rev3 (926ef71); v3.3.3 is identical to Rev3 for
the 5150.

- **Sub-bass and DC went up.** Sub-45 Hz rose by +3 to +4 dB re total, and the DC mean
  rose from 0.022 to 0.036-0.040.
  - The solved stages restore 80 % of each cathode-bypass bass loss
    (`kShelfCompensation` 0.8) before the clipping stages.
  - The power-section stand-in is a one-sided asymmetric curve (bias -0.40), which
    rectifies the low E into DC and sub.
  - Resonance then multiplies that by 2.9.
- **Recovery got slower and the bite dropped.** The LF tail after a mute is +5 ms
  longer, and at Pre 9 the attack slowed from 7.5 to 18.8 ms. Upper-mid bite
  (1.5-4 kHz) is 2.7 dB lower in absolute level, and fizz is 4 dB lower.

## Rev3.4 changes (component-level, defaults only)

Old sessions load unchanged. No parameter, range or default changed: these are voicing
constants in `Voicing5150` (Source/dsp/Amp5150.h).

| Constant | Rev3 | Rev3.4 | Justification |
|---|---|---|---|
| V1A cathode give-back (`stageShelfCompensation[0]`) | 0.8 | **0.2** | R12 1.8 K / C3 1 uF: shelf from 88 Hz. 0.2 is close to the bare schematic, so less sub-bass reaches the clipping stages. V1B / V2B keep 0.8, which holds the steady low-E weight. |
| Power-stage bias (`powerBias`) | -0.40 | **-0.20** | The 5150 output is push-pull (4x 6L6GC), which cancels even order. Half the asymmetry stays for the single-ended V3A driver and the phase inverter. DC is halved. |
| Open-loop output impedance (`zOpen`) | 24 ohm | **86 ohm** | 6L6GC rp is about 22.5 k (datasheet, class A1) and Raa about 1.9 k. That gives 47 ohm (both sides) to 95 ohm (one side, class B) at the 4 ohm tap, and 95-190 ohm at the 8 ohm tap. The 4x12 resonance bump comes back **after** the distortion: chug weight without pre-clip flub. |

Rejected options, measured with `tools/tone/explore5150.cpp`:

| Option | Result | Why rejected |
|---|---|---|
| Give-back 0.2 on **every** stage | Chugs fine | -7.8 dB at 60-150 Hz on a sustained low E at Pre 6, because the low end is cut before the clipper. |
| zOpen 47 | Only +0.4 dB LF | -1.6 dB on the sustained low E, and weaker palm gaps. |
| Bias 0 | | Palm gap worse. |
| More power-stage drive | | Loses level. |

## A/B metrics (plugin renders)

Level is in dBFS. "re" means relative to the total. Attack is the time to 90 % of peak.
The palm gap is the level between chugs relative to the peak (more negative is better
defined). Tail is the time for the LF to fall 40 dB after a mute (lower is tighter).

### 5150 Lead, Pre 7, Post 5

| Metric | Rev2.4 | Rev3 | **Rev3.4** |
|---|---|---|---|
| level | -14.78 | -14.48 | **-13.00** |
| **LF 60-150 Hz (absolute)** | -17.21 | -17.02 | **-14.96 (+2.1 dB)** |
| sub < 45 Hz re | -16.4 | -13.4 | **-20.9** |
| bite 1.5-4 kHz (absolute) | -31.9 | -34.6 | -34.6 |
| attack to 90 % | 33.0 ms | 18.3 ms | **15.2 ms** |
| palm gap re peak | -8.0 | -6.6 | -6.4 |
| LF punch (peak / sustain) | 1.86 | 1.82 | **2.32** |
| crest | 6.9 | 6.2 | **6.6** |
| DC mean | 0.022 | 0.036 | **0.017** |

### 5150 Lead, Pre 9

| Metric | Rev2.4 | Rev3 | **Rev3.4** |
|---|---|---|---|
| **LF 60-150 Hz** | -15.38 | -15.66 | **-13.54 (+2.1 dB)** |
| sub < 45 Hz re | -17.5 | -13.3 | **-20.9** |
| bite (absolute) | -33.5 | -37.0 | -36.7 |
| attack | 7.5 ms | 18.8 ms | **15.8 ms** |
| LF tail -40 dB | 28.9 ms | 33.4 ms | **28.5 ms** |
| LF punch | 3.09 | 2.72 | **3.37** |
| crest | 6.0 | 5.7 | **6.2** |
| DC mean | 0.021 | 0.040 | **0.019** |

### 5150 Rhythm Crunch, Pre 8

| Metric | Rev2.4 | Rev3 | **Rev3.4** |
|---|---|---|---|
| **LF 60-150 Hz** | -14.39 | -16.57 | **-13.94 (+2.6 dB)** |
| sub < 45 Hz re | -18.3 | -13.0 | **-19.6** |
| bite (absolute) | -38.7 | -42.1 | -41.6 |
| attack | 8.7 ms | 18.3 ms | **10.3 ms** |
| LF tail -40 dB | 22.3 ms | 27.9 ms | **24.1 ms** |
| LF punch | 2.94 | 3.53 | **4.03** |
| crest | 5.9 | 6.5 | **6.8** |

### Sustained low E (whole-processor fixture mix: 82.4 + 41.2 + 733 Hz), 60-150 Hz energy

| Setting | Rev2.4 | Rev3 | **Rev3.4** |
|---|---|---|---|
| Defaults (Lead Pre 6) | 48.1 | 50.2 | **50.4** |
| Pre 8 + SD-1 + EQ, Presence 6 | 42.8 | 43.6 | **45.8** |
| Presence 10 + OD-808 | 37.7 | 39.1 | **41.1** |

The 60-150 Hz energy does not drop anywhere versus Rev3 or Rev2.4. It is +2 to +2.6 dB on
riffs, and flat to +2.2 dB on a sustained low E.

## Summary

- **Low end:** more of it (+2 dB at 60-150 Hz), and it lands after the distortion.
- **Sub and DC:** sub-45 Hz mud is 7.5 dB lower and DC is halved, which frees headroom
  and reduces flub.
- **Attack and recovery:** attack is faster (Lead 18 -> 15 ms, Crunch 18 -> 10 ms), and
  recovery after a mute is quicker at high gain (tail 33 -> 28 ms at Pre 9).
- **Punch:** LF punch is +0.5 dB and crest is +0.4-0.5 dB.
- **Bite:** upper-mid bite is unchanged in absolute level, so it is still about 2.7 dB
  under Rev2.4. For more bite, use **Presence 3**, which adds about +2.7 dB at 1.5-4 kHz
  and 6-10 kHz. The Presence default was not changed, so old sessions sound the same.

## Side effects

- **Resonance range.** The 4x12 bump at Resonance 0 is now +10.0 dB (it was +5.4 dB), so
  Resonance adds 2.6 dB on top at the cab peak (it was 3.1 dB). LeadResonance's own
  low-end lift (up to +9.2 dB) is unchanged. Amp5150Test now asks for > 2.5 dB.
- **Level.** Riff level is up about 1.5 dB. The Rev3.3.4 output ceiling keeps peaks below
  -0.3 dBFS.

## Red v2 (Rectifier)

Checked, and left unchanged: it stays bit-identical, as do all Rectifier fixtures.

Rev3 vs Rev2.4 at Gain 7:
- sub +2 dB, LF -1.3 dB, tail +5.5 ms;
- attack the same (3.8 ms), palm gap -7.4 -> -6.5.

The same cathode give-back is the likely cause. A Red v2 retune would be a separate,
deliberate Rectifier change with new fixtures.

## Reproduce

| Step | Command |
|---|---|
| Plugin renders | `juicyboi_tonerender <dir>` (Tests/ToneRender.cpp; builds against Rev2.4+ trees) |
| Metrics | `python3 tools/tone/metrics.py rev3=<dir>/lead7- new=<dir2>/lead7-` |
| Build the explorer | `g++ -O2 -std=c++17 -I Source tools/tone/explore5150.cpp Source/dsp/ToneStack.cpp -o explore5150` |
| Run the explorer | `explore5150 <dir> pre=7 sc0=0.2 zopen=86 ...` (plain C++ 5150 chain with key=value overrides) |
