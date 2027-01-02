# Rev3.7 / Rev3.8: a tighter Rectifier (Red v2)

Cory on Rev3.6 (Dec 5 2026): "The 5150 currently is by far the best its been. I want the
rectifier to be a bit closer in tightness, hi gain juicyness, and agressiveness if possible."
Rev3.6.0 is bookmarked as tag `rev3.6.0` / branch `bookmark/rev3.6.0` (2018179).

Rule for every change here: a real Dual Rectifier part (Mesa/Boogie schematic
`Boogie_dualrectifier.pdf`: preamp sheet RF-1F 6-93, power-amp sheet, LDR table on the
switching sheet), kept only if it tightens (shorter LF tail, higher crest, less 60-150 Hz
mush before the 4x12 bump) without losing more than 0.5 dB above 1.5 kHz versus Rev3.6 and
without lowering the centroid. The 5150 and Orange must stay bit-identical to Rev3.6.

## Rev3.8 (branch feature/rev3.8-v1a-hybrid): hybrid V1A

Cory on Rev3.7.0: "V1A introduced some flubbyness and neck pickup sound back into the amps.
Less aggressive again. Is there a compromise to keep the aggression while gaining the more
realistic amp like breath with V1A?" Rev3.8 keeps the Rev2.4 `shape::triode` curve for V1A
(its transfer and harmonics, the aggressive part) and adds only the solved stage's slow
dynamics, as a slowly varying offset on the curve's bias (`HybridBias`, ChannelVoice.h;
`PreampCascade::hybridV1A`). No linear path is added (both envelopes follow EVEN, rectified
quantities, and `shape::triode` subtracts curve(bias) with the same offset bias), so there is
no cathode-shelf LF loss and no LF gain: the flub can't come back through it.

Parts (Rev E preamp sheet RF-1F, `TriodeParts` rectoV1A / rectoV2A, docs/triode.md section 2):

| term | what | time constants | strength at amount 1 |
|---|---|---|---|
| cathode | R291 1.8K / C31 1µF: the bias walks with the mean plate-current change (even part of the stage's current) | attack Ck·(Rk ‖ (Ra+rp)/(µ+1)) = 1µF·(1.8K ‖ 2.80K) = 1.10 ms; release Ck·Rk = 1.8 ms | kCath = 2K = 1.21 (K = wp/wz − 1 = 0.606, the V1A shelf's loop gain) |
| grid / coupling | V1A is DC-coupled (R10K series, 1M to ground: no cap, no bias shift at its own grid). The slow shift is at the next coupling: V1A plate (220K ‖ rp = 48K) → C21 .02µF → 1.3M, charged by V2A grid current through the 2.9M wiper path. Overdrive past the curve knee (1/posHardness) shifts V1A colder | attack C21·(48K + 2.9M) = 59 ms; release C21·(48K + 1.3M) = 27 ms | kGrid = 4 (calibration, not a part value) |

**Amount 0.5** (`voicings::redV2()` = `redV2Rev371()` + `rectoV1AHybrid (0.5f)`): the cathode
term sits exactly at the schematic K. Sweep (amount 0.3 / 0.4 / 0.5 / 0.6 / 0.75 / 1, all pass
the tone gate): crest peaks at 0.4-0.6 (G7 +0.17..+0.18 dB raw), the pick-level and even-order
dynamics keep growing with amount, the hard-vs-soft brightness gap shrinks with amount
(-10 Hz at 0.5, -14 Hz at 1), and at 1 G7 crest drops (-0.08). Sweeps of the two terms alone:
the cathode term makes hard picks brighter but more compressed, the grid term gives hard picks
more level and less brightness; 2K / 4 at 0.5 is the balance point.

Gate against Rev3.7.1 (amount 0.5): 60-150 Hz +0.01 / +0.00 dB (limit +0.3), centroid -1 / -1 Hz
(limit -10), 1.5-4k -0.00 / -0.02 dB and 4-6k +0.01 / -0.02 dB (limit -0.3), crest +0.18 / +0.08 dB
raw and +0.01 / -0.01 dB through the cab stand-in (limit -0.2), palm LF decay -0.01 ms, LF tail
-0.02 / 0.00 ms (not longer). Dynamics (`JB_FR_PICK=1`, `tools/tone/pick_dyn.py`): hard-vs-soft
level +0.48 vs +0.40 dB (G7), +0.20 vs +0.18 dB (G9); hard-vs-soft even/odd harmonic ratio
+3.52 vs +3.14 dB (G7), +3.28 vs +3.04 dB (G9). Bias recovery (smoketest `hybrid`, the Red v2
cascade at 192 kHz): a hard E2 pick moves the V1A bias by 0.167 curve units, a soft pick by
0.010; it is back under 0.1 % 150 ms after the mute (27 ms release). Not every pick number
rises: the hard-vs-soft centroid gap is 40.8 vs 50.3 Hz (G7) and 60.9 vs 63.7 Hz (G9), and
the >1.5 kHz gap 1.66 vs 1.89 / 2.31 vs 2.44 dB, i.e. hard picks get more level and more
even-order weight, not more fizz. The output-level recovery after a hard pick (post 20 / 100 ms)
does not move at G7 / G9 (the V2A/V2B clippers behind V1A swamp it); the bias recovery is
measured directly instead.

The four-way table (48 kHz, 256-sample blocks, cab off unless "cab" = the JB_CAB stand-in;
Rev3.6 = tag rev3.6.0 voicing, Rev3.7.0 = solved V1A, Rev3.7.1 = V3A + PI, Rev3.8 = Rev3.7.1 +
hybrid V1A 0.5, 5150 = Lead at the same Gain):

### raw G7
| metric | R3.6 | R3.7.0 | R3.7.1 | R3.8 | 5150 |
|---|---|---|---|---|---|
| 60-150 | -19.22 | -20.69 | -19.84 | -19.83 | -19.14 |
| 150-500 | -21.09 | -19.91 | -20.38 | -20.37 | -21.66 |
| 1.5-4k | -27.92 | -26.72 | -26.99 | -26.99 | -28.88 |
| 4-6k | -36.06 | -34.88 | -35.10 | -35.09 | -37.52 |
| 6-10k | -39.85 | -38.80 | -38.90 | -38.91 | -40.39 |
| centroid Hz | 436 | 530 | 498 | 497 | 424 |
| lick centroid Hz | 1600 | 1625 | 1609 | 1608 | 1350 |
| crest dB | 7.51 | 7.80 | 7.82 | 8.00 | 6.92 |
| LF tail -40 ms | 20.35 | 17.21 | 18.92 | 18.90 | 20.65 |
| palm LF decay ms | 15.14 | 14.20 | 14.78 | 14.77 | 16.25 |
| palm gap LF dB | -23.84 | -23.01 | -22.32 | -22.35 | -19.69 |
| palm punch dB | -0.71 | -0.44 | -0.78 | -0.75 | -0.99 |
| palm crest dB | 7.36 | 7.30 | 6.84 | 6.80 | 5.76 |
### cab G7
| metric | R3.6 | R3.7.0 | R3.7.1 | R3.8 | 5150 |
|---|---|---|---|---|---|
| 60-150 | -16.96 | -18.28 | -17.50 | -17.49 | -16.86 |
| 150-500 | -19.55 | -18.41 | -18.86 | -18.85 | -20.21 |
| 1.5-4k | -25.69 | -24.49 | -24.77 | -24.77 | -26.65 |
| 4-6k | -37.01 | -35.79 | -36.04 | -36.03 | -38.49 |
| 6-10k | -45.92 | -44.96 | -44.99 | -45.00 | -46.72 |
| centroid Hz | 364 | 443 | 414 | 414 | 349 |
| lick centroid Hz | 1520 | 1538 | 1526 | 1525 | 1270 |
| crest dB | 9.85 | 10.91 | 10.48 | 10.49 | 8.22 |
| LF tail -40 ms | 23.85 | 22.92 | 23.38 | 23.38 | 26.31 |
| palm LF decay ms | 18.76 | 17.68 | 18.20 | 18.19 | 19.15 |
| palm gap LF dB | -14.92 | -16.20 | -15.50 | -15.53 | -13.96 |
| palm punch dB | -1.07 | -0.25 | -0.73 | -0.68 | -0.54 |
| palm crest dB | 7.68 | 8.26 | 7.84 | 7.85 | 7.30 |
### pick G7
```
                         R3.6     R3.7.0     R3.7.1       R3.8
hard-soft dB             0.26       0.32       0.40       0.48
hard-soft cent Hz       45.37      56.35      50.32      40.76
hard-soft HF dB          2.06       1.49       1.89       1.66
hard-soft even/odd dB       3.86       0.27       3.14       3.52
post  20ms dB           -0.01      -0.06      -0.03      -0.02
post 100ms dB            0.06      -0.02       0.00       0.00
post 250ms dB            0.00      -0.00      -0.00      -0.00
post 500ms dB            0.01       0.01       0.01       0.01
```
### raw G9
| metric | R3.6 | R3.7.0 | R3.7.1 | R3.8 | 5150 |
|---|---|---|---|---|---|
| 60-150 | -18.65 | -19.95 | -19.12 | -19.12 | -17.54 |
| 150-500 | -20.78 | -19.47 | -20.07 | -20.06 | -21.33 |
| 1.5-4k | -27.68 | -26.17 | -26.78 | -26.80 | -30.03 |
| 4-6k | -35.74 | -34.20 | -34.84 | -34.86 | -38.84 |
| 6-10k | -39.34 | -37.99 | -38.42 | -38.43 | -41.35 |
| centroid Hz | 430 | 531 | 484 | 483 | 325 |
| lick centroid Hz | 1568 | 1645 | 1574 | 1572 | 1155 |
| crest dB | 7.02 | 7.21 | 7.55 | 7.63 | 5.99 |
| LF tail -40 ms | 26.19 | 16.21 | 17.35 | 17.35 | 28.88 |
| palm LF decay ms | 15.75 | 14.88 | 15.35 | 15.34 | 17.33 |
| palm gap LF dB | -17.42 | -17.77 | -16.71 | -16.74 | -16.87 |
| palm punch dB | -0.96 | -0.89 | -1.12 | -1.09 | -1.32 |
| palm crest dB | 6.97 | 7.16 | 6.56 | 6.50 | 5.13 |
### cab G9
| metric | R3.6 | R3.7.0 | R3.7.1 | R3.8 | 5150 |
|---|---|---|---|---|---|
| 60-150 | -16.37 | -17.57 | -16.77 | -16.78 | -15.30 |
| 150-500 | -19.24 | -17.96 | -18.55 | -18.53 | -19.89 |
| 1.5-4k | -25.45 | -23.94 | -24.56 | -24.58 | -27.83 |
| 4-6k | -36.72 | -35.14 | -35.81 | -35.83 | -39.84 |
| 6-10k | -45.43 | -44.09 | -44.52 | -44.53 | -47.66 |
| centroid Hz | 357 | 441 | 399 | 398 | 270 |
| lick centroid Hz | 1481 | 1547 | 1485 | 1483 | 1102 |
| crest dB | 9.78 | 10.14 | 10.11 | 10.10 | 8.08 |
| LF tail -40 ms | 26.27 | 23.69 | 24.42 | 24.42 | 30.31 |
| palm LF decay ms | 22.97 | 21.90 | 22.49 | 22.49 | 19.93 |
| palm gap LF dB | -10.66 | -11.58 | -10.92 | -10.95 | -11.19 |
| palm punch dB | -1.40 | -0.70 | -1.14 | -1.10 | -1.02 |
| palm crest dB | 7.34 | 7.74 | 7.51 | 7.51 | 6.68 |
### pick G9
```
                         R3.6     R3.7.0     R3.7.1       R3.8
hard-soft dB             0.25       0.08       0.18       0.20
hard-soft cent Hz       56.45      29.16      63.70      60.89
hard-soft HF dB          2.63       1.23       2.44       2.31
hard-soft even/odd dB       2.54       1.24       3.04       3.28
post  20ms dB            0.19      -0.01       0.06       0.06
post 100ms dB            0.31       0.10       0.15       0.15
post 250ms dB           -0.00      -0.00      -0.00      -0.00
post 500ms dB            0.00       0.01       0.00       0.00
```

The 5150 Lead / Rhythm and Orange render bit-identical to Rev3.6 at 44.1, 48 and 96 kHz
(max diff 0), and Red v1 / Orange are bit-identical to Rev3.7.1 in `rev38Regression`.

Fixtures: `rect-rev3.8.f32` (Rectifier only) captured ONCE from the Rev3.8 build with
`JB_CAPTURE_REV38=1` after the gate, the Rev3.7.1 / Rev3.6 / Rev2.4 nulls and the 5150 / Orange
bit-identity passed (reason: Red v2 changes on purpose). `rev37Regression` now checks
`rect-rev3.7.1.f32` through the `rev371RedVoicing` hook (= hybrid amount 0), so Rev3.7.1 still
nulls. FullRender keys: `r.hyb=<amount>`, `r.hybKc`, `r.hybKg`, `r.rev371=1`, `r.v1a=1`.

## Rev3.7.1 (Dec 6 2026): V1A off again

Cory on Rev3.7.0: "V1A introduced some flubbyness and neck pickup sound back into the amps.
Less aggressive again." Rev3.7.1 makes the V3A shelf + PI coupling voicing (tag
`rev3.7.0-v3a-pi`, bdf76c4) the Red v2 default again: `voicings::redV2()`. The solved-V1A
voicing stays in the code as `voicings::redV2SolvedV1A()` (FullRender `JB_FR_VOICE="r.v1a=1"`)
and as tag `rev3.7.0` (5378fec). Rev3.7.1 renders null (max diff 0) against the bdf76c4 build
for Red v2 G7/G9 on all five riffs; Orange and the 5150 Lead are bit-identical to Rev3.6.
Fixture: `rect-rev3.7.1.f32` (the 6b497cf V3A + PI capture, renamed from
`rect-rev3.7-nov1a.f32`; not regenerated); the V1A capture is kept as `rect-rev3.7.0-v1a.f32`.
Everything below "Result" describes the Rev3.7.0 investigation; where it says "default" for the
V1A voicing, read Rev3.7.0. The Rev3.7.0-without-V1A numbers (columns "PI+V3A") are Rev3.7.1.

## Result (Rev3.7.0)

| | Rev3.6 | **Rev3.7 (default)** |
|---|---|---|
| Red v2 | Rev2.4 curves, no V3A cathode shelf, nothing after the recovery stage, V1A on the Rev2.4 curve | + V3A cathode shelf (R293 1.8K, C33 1µF) + PI -> power-grid coupling (C31/C32 .047µF, R223/R222 220K) + **solved V1A** (R221 220K, R291 1.8K / C31 1µF bare cathode, R211 1M, grid current), level-matched |
| Orange, 5150 Lead/Rhythm | | bit-identical to Rev3.6 (max diff 0 at 44.1/48/96 kHz) |

Bookmarks: Rev3.6.0 = tag `rev3.6.0` / branch `bookmark/rev3.6.0` (2018179). Rev3.7 **without**
V1A (V3A shelf + PI coupling only) = tag `rev3.7.0-v3a-pi` (bdf76c4), if V1A's cost to the
low end isn't liked. The Rev3.6 Red v2 is still in the code (`voicings::redV2Rev36()`, test
hook `JuicyboiAudioProcessor::rev36RedVoicing`). Since Rev3.7.1 `redV2()` is the V3A + PI voicing and `redV2SolvedV1A()` the Rev3.7.0 one.

## Method

`juicyboi_fullrender` (Tests/FullRender.cpp) at 48 kHz, 256-sample blocks, full default chain,
cab off. Rev3.7 additions: `JB_FR_PALM=1` adds `palmE` (E2 8ths at 140 bpm, 150 ms hold
then a 5 ms palm mute, the BassProbe chug), and `JB_FR_VOICE="r.key=value;..."` overrides
Red v2 voicing fields before prepareToPlay (keys in `applyVoice()`), so each part was A/B'd
on the real plugin in seconds. Metrics: `tools/tone/rect_tight.py label=dir/cfg ...`
(rev36_bands.py metrics plus the palm-mute set below). `JB_CAB=1` runs the renders through a
generic closed-back 4x12 stand-in first (HP 75 Hz, +4 dB at 110 Hz, +3 dB at 2.5 kHz,
LP 5.5 kHz). No IR ships with the repo and the headless cab has no IR loaded, so this answers
"how much survives a cab", it is not a cab model.

* palm LF decay: ms from the mute until the 60-150 Hz envelope is 20 dB below its hit peak
* palm gap LF: 60-150 Hz RMS in the muted gap re the hit (more negative = tighter)
* palm sub re: <45 Hz re total over the palm riff
* palm crest / punch: peak/RMS over the riff; 60-150 Hz first 30 ms re the sustain

## Diagnosis: why Red v2 felt looser than the 5150

Raw output (cab off), Rev3.6:

* **Sub-bass.** Red v2 carried far more sub-45 Hz than the 5150: -27.9 vs -30.6 dBFS
  on the riffs, and -14.5 vs -20.4 dB re total under palm mutes.
* **Where it comes from: the recovery stage.** Switching it off (`recDrive=0`) drops
  sub-45 Hz by 15 dB (-27.9 -> -43.1) and palm sub from -14.5 to -30.6 dB. Its asymmetric
  curve (bias 0.40) rectifies every chug into DC and sub-bass at the picking rate, and the
  Rev2.4 chain has nothing after it to remove that. The real amp does: after the phase
  inverter, C31/C32 .047µF couple into R223/R222 220K at the power-tube grids (15.4 Hz,
  power-amp sheet). RectPower (POWER on) already has that coupling; the POWER-off path didn't.
* **Rev2.3 4x12 bump: not the cause.** Without it, 60-150 Hz drops 2.6 dB but sub is
  unchanged, and the LF tail gets longer (28 ms) because the chug fundamental falls
  relative to the decay. It adds chug weight after the distortion, as intended.
* **Pre-clip coupling: not the fix.** The schematic V2A->V2B coupling (5.4 Hz instead of
  the 150 Hz stand-in) adds +2.4 dB of 60-150 Hz, +2 dB of sub and +4 ms of LF tail, and
  drops crest. This is the flub docs/red-v2-bass.md found; the stand-ins stay.
* **Missing V3A cathode shelf.** On RF-1F, V3A has R293 1.8K with C33 1µF (via R277 47K,
  shorted by LDR10). The LDR table has LDR10 ON in RD MDRN and RD VINT, so the cathode
  is fully bypassed. That gives a low shelf (12AX7 at the V3A operating point,
  TriodeParts rectoV3A): zero 88.4 Hz, pole 142 Hz, -4.1 dB below. The Rev2.4 cascade
  omits it (docs/red-v2-bass.md section 1 noted this). V3A comes after the V2B clipper,
  so this trims low-end mush going into V3A without starving the clipping stages.
* **V1A.** At the Rev2.4 drive, V1A runs nearly clean. A solved V1A changes pick feel
  and blocking slightly, not the low end, unless its bare cathode shelf is kept.
* **Tone stack.** The Red TMB is the real network (docs/tonestack.md) and was not touched.
  The 5150's extra "juice" partly comes from 500 Hz-1.5 kHz: at P7 it has +1.3 dB more
  there than Red v2 G7. It is also more compressed (crest 1.6 dB lower through the cab).
  Those are voicing and gain-staging differences, not missing parts (see "Not done").

Per-part A/B (Red v2 Gain 7, raw):

| metric | Rev3.6 | no 4x12 bump | no recovery | V2B coupl 5.4Hz | +PI coupling | +V3A shelf | +V1A s0.8 | +V1A bare |
|---|---|---|---|---|---|---|---|---|
| level dBFS | -15.27 | -16.82 | -15.33 | -14.47 | -15.59 | -15.99 | -15.37 | -15.64 |
| <45 | -27.88 | -27.89 | -43.07 | -25.80 | -45.37 | -28.78 | -27.95 | -28.05 |
| 60-150 | -19.22 | -21.80 | -18.95 | -16.85 | -19.36 | -20.69 | -19.38 | -20.26 |
| 1.5-4k | -27.92 | -27.93 | -27.25 | -28.03 | -27.92 | -27.98 | -28.05 | -27.96 |
| 6-10k | -39.85 | -39.85 | -40.54 | -39.81 | -39.85 | -39.89 | -40.08 | -40.07 |
| centroid Hz | 436 | 578 | 440 | 362 | 443 | 491 | 433 | 466 |
| crest dB | 7.51 | 7.89 | 6.72 | 7.33 | 6.89 | 8.34 | 8.08 | 7.75 |
| LF tail -40 ms | 20.35 | 28.02 | 20.21 | 24.35 | 19.81 | 19.65 | 20.17 | 19.40 |
| palm gap LF dB | -23.84 | -26.11 | -24.05 | -20.37 | -22.75 | -23.11 | -23.77 | -23.76 |
| palm sub re dB | -14.46 | -12.11 | -30.63 | -11.57 | -27.20 | -14.72 | -14.64 | -14.90 |
| palm crest dB | 7.36 | 7.69 | 6.05 | 6.87 | 6.68 | 7.50 | 7.42 | 7.58 |

Through the cab stand-in, Gain 7 / Gain 9 (what reaches the ear):

| metric | Rev3.6 | +PI coupling | +V3A shelf | +V1A s0.8 | PI+V3A | PI+V3A+V1A s0.8 | PI+V3A+V1A bare |
|---|---|---|---|---|---|---|---|
| level dBFS | -13.65 | -13.72 | -14.39 | -13.73 | -14.45 | -14.55 | -14.84 |
| <45 | -54.28 | -54.50 | -56.05 | -54.43 | -56.29 | -56.40 | -56.91 |
| 60-150 | -16.96 | -17.09 | -18.35 | -17.10 | -18.48 | -18.67 | -19.58 |
| 1.5-4k | -25.69 | -25.70 | -25.75 | -25.83 | -25.75 | -25.89 | -25.79 |
| 6-10k | -45.92 | -45.93 | -45.97 | -46.18 | -45.97 | -46.22 | -46.25 |
| centroid Hz | 364 | 369 | 409 | 362 | 414 | 412 | 443 |
| crest dB | 9.85 | 9.96 | 10.32 | 9.86 | 10.48 | 10.55 | 10.91 |
| LF tail -40 ms | 23.85 | 23.92 | 23.35 | 23.75 | 23.38 | 23.25 | 22.92 |
| palm gap LF dB | -14.92 | -14.88 | -15.65 | -15.18 | -15.50 | -15.66 | -16.20 |
| palm sub re dB | -42.21 | -42.34 | -42.41 | -42.17 | -42.56 | -42.58 | -42.74 |
| palm crest dB | 7.68 | 7.62 | 7.88 | 7.80 | 7.84 | 7.95 | 8.26 |

| metric | Rev3.6 | +PI coupling | +V3A shelf | PI+V3A | PI+V3A+V1A s0.8 | PI+V3A+V1A bare |
|---|---|---|---|---|---|---|
| level dBFS | -13.16 | -13.24 | -13.86 | -13.92 | -14.01 | -14.23 |
| <45 | -52.47 | -52.59 | -53.99 | -54.15 | -54.30 | -54.81 |
| 60-150 | -16.37 | -16.50 | -17.63 | -17.76 | -17.99 | -18.86 |
| 1.5-4k | -25.45 | -25.45 | -25.54 | -25.54 | -25.46 | -25.23 |
| 6-10k | -45.43 | -45.43 | -45.50 | -45.50 | -45.60 | -45.39 |
| centroid Hz | 357 | 361 | 395 | 399 | 406 | 441 |
| crest dB | 9.78 | 9.88 | 10.18 | 10.11 | 9.89 | 10.14 |
| LF tail -40 ms | 26.27 | 25.81 | 24.62 | 24.42 | 24.25 | 23.69 |
| palm gap LF dB | -10.66 | -10.60 | -11.06 | -10.92 | -11.04 | -11.58 |
| palm sub re dB | -41.58 | -41.79 | -42.13 | -42.32 | -42.39 | -42.62 |
| palm crest dB | 7.34 | 7.33 | 7.52 | 7.51 | 7.51 | 7.74 |

Gate decisions:

| Part | Kept? | Why |
|---|---|---|
| V3A cathode shelf (R293 1.8K, C33 1µF, LDR10 ON) | **yes** | The audible tightener. Through the cab: crest +0.5 / +0.4 dB, LF tail -0.5 / -1.65 ms, palm gap -0.7 / -0.4 dB, centroid +45 / +38 Hz. Above 1.5 kHz: -0.06 to -0.09 dB. Costs 1.3-1.4 dB of 60-150 Hz before level matching |
| PI -> power-grid coupling (C31/C32 .047µF, R223/R222 220K, 15.4 Hz) | **yes** | Raw: sub-45 Hz -17.5 dB, palm sub -12.7 dB, LF tail -0.5 ms, peaks -0.9 dB (headroom). Raw crest -0.6 dB is the DC thump leaving the peaks. Through the cab it is nearly inaudible (crest +0.1). Together with the V3A shelf it passes every gate item at both gains |
| Solved V1A, give-back 0.8 (Rev3 value) | no | Neutral to slightly darker (G7 centroid -2 Hz, 6-10 kHz -0.25 dB; G9 crest -0.2 dB through the cab) |
| Solved V1A, bare cathode (give-back 0) | **yes** | Passes the gate: not darker. Above 1.5 kHz +0.2..+0.6 dB, centroid +30 / +42 Hz (cab), LF tail -0.5 / -0.7 ms, palm gap -0.7 dB, palm crest +0.4 / +0.2 dB. Cost: another ~0.8 dB of 60-150 Hz (-1.1 dB through the cab stand-in; -1.3 dB total vs Rev3.6 raw). Intermediate give-back (0.3 / 0.5) gives back 0.25 / 0.5 dB of that and keeps about 0.15 dB less bite; the bare schematic cathode is the default because the gate asked for less 60-150 Hz mush before the bump. If it takes too much weight off the low end, set `stageShelfCompensation[0]` in `redV2()` to 0.5, or use tag `rev3.7.0-v3a-pi` |
| V2B coupling at the schematic 5.4 Hz | no | Flub: +2 dB sub, +4 ms tail, crest down |

`postRecoveryGain` (V3A + PI: +0.98 dB; with V1A: +1.30 dB, POWER-off Red path only) brings
the riff level back to Rev3.6 (V3A + PI alone: -0.03 / +0.02 dB; with V1A: -0.07 / +0.07 dB
at Gain 7 / 9), so the A/B isn't a loudness change. On sustained
low-E test tones (fixture sine mixes), Red v2 reads 0.3-1.4 dB quieter than Rev3.6, because
those tones are mostly low end.

## Rev3.7 (final, with V1A) vs Rev3.6 vs the 5150

Raw (cab off), final tip:

| metric | 3.6 G7 | 3.7 G7 | 3.6 G9 | 3.7 G9 | 5150 P7 | 5150 P9 | Orange G7 |
|---|---|---|---|---|---|---|---|
| level dBFS | -15.27 | -15.34 | -14.81 | -14.74 | -15.47 | -14.68 | -16.70 |
| <45 | -27.88 | -44.87 | -27.46 | -44.84 | -30.59 | -30.45 | -44.40 |
| 60-150 | -19.22 | -20.69 | -18.65 | -19.95 | -19.14 | -17.54 | -21.93 |
| 150-500 | -21.09 | -19.91 | -20.78 | -19.47 | -21.66 | -21.33 | -21.82 |
| 500-1.5k | -25.98 | -24.77 | -25.44 | -24.15 | -24.65 | -25.07 | -25.17 |
| 1.5-4k | -27.92 | -26.72 | -27.68 | -26.17 | -28.88 | -30.03 | -26.93 |
| 4-6k | -36.06 | -34.88 | -35.74 | -34.20 | -37.52 | -38.84 | -36.76 |
| 6-10k | -39.85 | -38.80 | -39.34 | -37.99 | -40.39 | -41.35 | -43.53 |
| centroid Hz | 436 | 530 | 430 | 531 | 424 | 325 | 576 |
| lick centroid Hz | 1600 | 1625 | 1568 | 1645 | 1350 | 1155 | 1363 |
| crest dB | 7.51 | 7.80 | 7.02 | 7.21 | 6.92 | 5.99 | 9.22 |
| attack ms | 3.71 | 5.64 | 3.49 | 3.10 | 32.98 | 7.51 | 26.03 |
| LF tail -40 ms | 20.35 | 17.21 | 26.19 | 16.21 | 20.65 | 28.88 | 13.02 |
| palm LF decay ms | 15.14 | 14.20 | 15.75 | 14.88 | 16.25 | 17.33 | 6.37 |
| palm gap LF dB | -23.84 | -23.01 | -17.42 | -17.77 | -19.69 | -16.87 | -30.01 |
| palm punch dB | -0.71 | -0.44 | -0.96 | -0.89 | -0.99 | -1.32 | 2.05 |
| palm sub re dB | -14.46 | -27.39 | -14.24 | -26.77 | -20.35 | -20.45 | -33.00 |
| palm crest dB | 7.36 | 7.30 | 6.97 | 7.16 | 5.76 | 5.13 | 9.83 |

Through the cab stand-in:

| metric | 3.6 G7 | 3.7 G7 | 3.6 G9 | 3.7 G9 | 5150 P7 | 5150 P9 | Orange G7 |
|---|---|---|---|---|---|---|---|
| level dBFS | -13.65 | -13.54 | -13.16 | -12.94 | -13.79 | -12.94 | -15.02 |
| <45 | -54.28 | -55.62 | -52.47 | -53.51 | -51.75 | -50.13 | -55.71 |
| 60-150 | -16.96 | -18.28 | -16.37 | -17.57 | -16.86 | -15.30 | -19.63 |
| 150-500 | -19.55 | -18.41 | -19.24 | -17.96 | -20.21 | -19.89 | -20.49 |
| 500-1.5k | -25.48 | -24.26 | -24.95 | -23.64 | -24.14 | -24.61 | -24.65 |
| 1.5-4k | -25.69 | -24.49 | -25.45 | -23.94 | -26.65 | -27.83 | -24.67 |
| 4-6k | -37.01 | -35.79 | -36.72 | -35.14 | -38.49 | -39.84 | -37.57 |
| 6-10k | -45.92 | -44.96 | -45.43 | -44.09 | -46.72 | -47.66 | -49.14 |
| centroid Hz | 364 | 443 | 357 | 441 | 349 | 270 | 531 |
| lick centroid Hz | 1520 | 1538 | 1481 | 1547 | 1270 | 1102 | 1438 |
| crest dB | 9.85 | 10.91 | 9.78 | 10.14 | 8.22 | 8.08 | 12.24 |
| attack ms | 6.17 | 5.60 | 6.36 | 5.69 | 6.00 | 4.91 | 16.99 |
| LF tail -40 ms | 23.85 | 22.92 | 26.27 | 23.69 | 26.31 | 30.31 | 19.00 |
| palm LF decay ms | 18.76 | 17.68 | 22.97 | 21.90 | 19.15 | 19.93 | 9.49 |
| palm gap LF dB | -14.92 | -16.20 | -10.66 | -11.58 | -13.96 | -11.19 | -24.07 |
| palm punch dB | -1.07 | -0.25 | -1.40 | -0.70 | -0.54 | -1.02 | 1.66 |
| palm sub re dB | -42.21 | -42.74 | -41.58 | -42.62 | -40.21 | -40.08 | -42.51 |
| palm crest dB | 7.68 | 8.26 | 7.34 | 7.74 | 7.30 | 6.68 | 9.53 |

Before the 4x12 bump (`r.spkRes=0`), the 60-150 Hz mush the gate asks about (V3A + PI only,
the V1A build adds -0.8 dB more 60-150 Hz here):

| metric | 3.6 pre-bump G7 | 3.7 pre-bump G7 | 3.6 pre-bump G9 | 3.7 pre-bump G9 |
|---|---|---|---|---|
| 60-150 | -21.80 | -22.43 | -21.24 | -21.71 |
| crest dB | 7.89 | 8.03 | 7.72 | 8.06 |
| LF tail -40 ms | 28.02 | 26.17 | 27.12 | 25.60 |
| palm gap LF dB | -26.11 | -24.32 | -19.33 | -18.54 |
| palm crest dB | 7.69 | 8.22 | 7.30 | 7.89 |

In words: Red v2 Rev3.7 is 1.2-1.5 dB brighter and more upfront above 150 Hz at the same
loudness, its centroid is +80..+100 Hz (raw, G7 / G9) and +80 Hz (cab), the LF tail is
shorter (G9 raw 26 -> 16 ms, G7 20 -> 17 ms), crest is +0.2..+0.3 dB raw and +0.4..+1.1 dB
through the cab, and the sub thump under palm mutes is gone (raw -13 dB re total).
Costs: 60-150 Hz is 1.3-1.5 dB lower in absolute level (that is the "tighter" trade, and
the main thing to listen for); raw G7 pick attack reads 5.6 ms vs 3.7 ms (90 % of peak, a
metric that jumps with the sub thump leaving the envelope; G9 is 3.5 -> 3.1 ms); raw
palm gap G7 is 0.8 dB worse (-23.8 -> -23.0 dB) and G9 is 0.35 dB better, through the cab
both improve (-14.9 -> -16.2, -10.7 -> -11.6 dB).

Against the 5150: Red v2 now has less sub than the 5150, a shorter LF tail than the 5150 at
both gains, and through the cab a cleaner palm gap (-16.2 vs -14.0 dB at G7). It is still
less compressed (crest 10.9 vs 8.2 through the cab) and 1.5 dB brighter in 1.5-4 kHz,
which is the "hi gain juice" difference that the schematic parts here do not touch.

## Not done (needs Cory's ear first)

* **More "juice" like the 5150:** denser saturation (lower crest). On the Rectifier that
  comes from gain staging, not a missing schematic part, so it was not changed without a
  listening test. The Rev2.4 stage gains / hardness (V1B..V3A) are the next lever.
* **Orange:** it shares V3A (LDR10 is also ON in OR MOD) and the PI coupling. It is
  already the tightest voice (sub -44 dBFS, tail 13 ms), and Cory didn't ask, so it is untouched.

## Code

* `ChannelVoicing`: `cathodeShelfMask` (per stage, `CathodeShelfCut` from the stage's real
  Rk/Ck in Triode.h; solved V1A through `solvedStageMask` bit 0), `postRecoveryHpHz` / `postRecoveryGain`, plus
  `solvedStageMask`, `stageShelfCompensation` and `solvedMaskDrive` (per-stage solved 12AX7
  on top of the Rev2.4 curves). All default to Rev3.6 behaviour; `voicings::redV2()` sets
  the Rev3.7.1 values (V3A shelf + PI coupling), `redV2SolvedV1A()` adds the Rev3.7.0 solved
  V1A, and `redV2Rev36()` is Rev3.6.
* PluginProcessor: `rectPostHp` after the recovery stage, weighted by the Red v2 share and
  faded out by Preamp Out. With Preamp Out the real amp's own PI coupling follows the FX
  return. POWER on: RectPower still gets the uncoupled recovery output, because it has its
  own C31/C32 coupling, so nothing is doubled.
* No parameter, ID or state change. Sessions and per-amp settings load as before
  (`jb_tone_revision` stays 36). Red v2 sounds like Rev3.7. The Red v1 legacy hook, Orange
  and the 5150 are untouched.

## Tests

* Rev2.4 / Rev3.6 nulls (`legacyRegression`, ResonanceTest section 7, RectPowerTest
  section 2, PitchShiftTest section 3 `rev3.6-bypass.f32`) run on the Rev3.6 Red v2 voicing
  (`rev36RedVoicing` hook). No Rev2.4 or Rev3.6 fixture was regenerated.
* `rect-rev3.7.1.f32` (Rectifier only) is the V3A + PI capture from 6b497cf
  (`JB_CAPTURE_REV37=1`, captured once after the 5150/Orange bit-identity and the Rev3.6 nulls
  passed; renamed from `rect-rev3.7-nov1a.f32` in Rev3.7.1, not regenerated).
  `rect-rev3.7.0-v1a.f32` is the Rev3.7.0 capture with V1A (b731df2), kept as a reference. Reason: Red v2 changes on purpose. `rev37Regression` checks Red v2 nulls against it,
  Orange is bit-identical to Rev3.6, and Red v2 really changed.
* ResonanceTest: the 5150 and Orange fixture configs are bit-identical to Rev3.6 on the Rev3.7
  default, and Red v2 is within 1.5 dB.
* RectPowerTest 2b: Rev3.7 POWER-off Red v2 is within 1.5 dB of Rev2.4 (those fixtures are
  low-E sines; the shelves take 0.8-1.4 dB of them, riffs are level-matched), and Red v1
  (hook) still nulls. Check 5 (POWER / tube / mode toggle mid-riff) now tests both
  directions and compares with the steady-state 2nd difference: the EL34 pick attack of the
  higher-crest Red v2 is 0.162 steady and 0.162 after the 0->1 toggle (the fade adds
  nothing), vs 0.074 on 6L6.
* PitchShiftTest: on the Rev3.7 default, PITCH off with every PITCH setting changed is
  bit-identical to PITCH untouched.
