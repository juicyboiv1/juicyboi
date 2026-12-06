# Rev3.7: a tighter Rectifier (Red v2)

> **This branch (`feature/rev3.7-rect-tight-v1a`) is the listening variant:** Red v2 =
> `redV2SolvedV1A()` (Rev3.7 + solved V1A, bare cathode). Fixture `rect-rev3.7-v1a.f32`.
> The default Rev3.7 is branch `feature/rev3.7-rect-tight`.

Cory on Rev3.6 (Dec 5 2026): "The 5150 currently is by far the best its been. I want the
rectifier to be a bit closer in tightness, hi gain juicyness, and agressiveness if possible."
Rev3.6.0 is bookmarked as tag `rev3.6.0` / branch `bookmark/rev3.6.0` (2018179).

Rule for every change here: a real Dual Rectifier part (Mesa/Boogie schematic
`Boogie_dualrectifier.pdf`: preamp sheet RF-1F 6-93, power-amp sheet, LDR table on the
switching sheet), kept only if it tightens (shorter LF tail, higher crest, less 60-150 Hz
mush before the 4x12 bump) without losing more than 0.5 dB above 1.5 kHz versus Rev3.6 and
without lowering the centroid. The 5150 and Orange must stay bit-identical to Rev3.6.

## Result

| | Rev3.6 | **Rev3.7 (default)** |
|---|---|---|
| Red v2 | Rev2.4 curves, no V3A cathode shelf, nothing after the recovery stage | + V3A cathode shelf (R293 1.8K, C33 1µF) + PI → power-grid coupling (C31/C32 .047µF, R223/R222 220K), level-matched |
| Orange, 5150 Lead/Rhythm | | bit-identical to Rev3.6 (max diff 0 at 44.1/48/96 kHz) |
| Solved V1A | | measured, **not** default: `redV2SolvedV1A()` (branch `feature/rev3.7-rect-tight-v1a`) |

The Rev3.6 Red v2 is still in the code (`voicings::redV2Rev36()`, test hook
`JuicyboiAudioProcessor::rev36RedVoicing`), so every Rev2.4 / Rev3.6 null still runs.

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
| Solved V1A, give-back 0.8 (Rev3 value) | no | Neutral to slightly darker. With the two parts above, G7 centroid -2 Hz and 6-10 kHz -0.25 dB; G9 crest -0.2 dB through the cab. Fails "tighter, not darker" |
| Solved V1A, bare cathode (no give-back EQ) | listening variant only | Tightens further through the cab: crest +0.4 / +0.0, LF tail -0.5 / -0.7 ms, palm gap -0.7 dB, palm crest +0.4 / +0.2, centroid +30 / +42 Hz. Costs another ~1.1 dB of 60-150 Hz ("without losing low end"). Branch `feature/rev3.7-rect-tight-v1a` |
| V2B coupling at the schematic 5.4 Hz | no | Flub: +2 dB sub, +4 ms tail, crest down |

`postRecoveryGain` (+0.98 dB, POWER-off Red path only) brings the riff level back to
Rev3.6 (-0.03 / +0.02 dB at Gain 7 / 9), so the A/B isn't a loudness change. On sustained
low-E test tones (fixture sine mixes), Red v2 reads 0.3-0.8 dB quieter than Rev3.6, because
those tones are mostly low end.

## Rev3.7 vs Rev3.6 vs the 5150

Raw (cab off):

| metric | 3.6 G7 | 3.7 G7 | 3.7+V1A G7 | 3.6 G9 | 3.7 G9 | 3.7+V1A G9 | 5150 P7 | 5150 P9 | Orange G7 | Orange G9 |
|---|---|---|---|---|---|---|---|---|---|---|
| level dBFS | -15.27 | -15.30 | -15.34 | -14.81 | -14.79 | -14.74 | -15.47 | -14.68 | -16.70 | -15.16 |
| <45 | -27.88 | -45.60 | -44.87 | -27.46 | -45.16 | -44.84 | -30.59 | -30.45 | -44.40 | -42.79 |
| 60-150 | -19.22 | -19.84 | -20.69 | -18.65 | -19.12 | -19.95 | -19.14 | -17.54 | -21.93 | -19.98 |
| 150-500 | -21.09 | -20.38 | -19.91 | -20.78 | -20.07 | -19.47 | -21.66 | -21.33 | -21.82 | -20.37 |
| 500-1.5k | -25.98 | -25.08 | -24.77 | -25.44 | -24.54 | -24.15 | -24.65 | -25.07 | -25.17 | -24.44 |
| 1.5-4k | -27.92 | -26.99 | -26.72 | -27.68 | -26.78 | -26.17 | -28.88 | -30.03 | -26.93 | -25.49 |
| 4-6k | -36.06 | -35.10 | -34.88 | -35.74 | -34.84 | -34.20 | -37.52 | -38.84 | -36.76 | -34.65 |
| 6-10k | -39.85 | -38.90 | -38.80 | -39.34 | -38.42 | -37.99 | -40.39 | -41.35 | -43.53 | -40.73 |
| centroid Hz | 436 | 498 | 530 | 430 | 484 | 531 | 424 | 325 | 576 | 557 |
| lick centroid Hz | 1600 | 1609 | 1625 | 1568 | 1574 | 1645 | 1350 | 1155 | 1363 | 1503 |
| crest dB | 7.51 | 7.82 | 7.80 | 7.02 | 7.55 | 7.21 | 6.92 | 5.99 | 9.22 | 8.06 |
| attack ms | 3.71 | 3.31 | 5.64 | 3.49 | 3.24 | 3.10 | 32.98 | 7.51 | 26.03 | 26.22 |
| LF tail -40 ms | 20.35 | 18.92 | 17.21 | 26.19 | 17.35 | 16.21 | 20.65 | 28.88 | 13.02 | 13.48 |
| bite 1.5-4k re | -12.64 | -11.69 | -11.38 | -12.87 | -11.99 | -11.43 | -13.41 | -15.35 | -10.23 | -10.33 |
| palm LF decay ms | 15.14 | 14.78 | 14.20 | 15.75 | 15.35 | 14.88 | 16.25 | 17.33 | 6.37 | 11.02 |
| palm gap LF dB | -23.84 | -22.32 | -23.01 | -17.42 | -16.71 | -17.77 | -19.69 | -16.87 | -30.01 | -29.09 |
| palm punch dB | -0.71 | -0.78 | -0.44 | -0.96 | -1.12 | -0.89 | -0.99 | -1.32 | 2.05 | 0.58 |
| palm sub re dB | -14.46 | -27.39 | -27.39 | -14.24 | -26.72 | -26.77 | -20.35 | -20.45 | -33.00 | -31.96 |
| palm crest dB | 7.36 | 6.84 | 7.30 | 6.97 | 6.56 | 7.16 | 5.76 | 5.13 | 9.83 | 8.08 |

Through the cab stand-in:

| metric | 3.6 G7 | 3.7 G7 | 3.7+V1A G7 | 3.6 G9 | 3.7 G9 | 3.7+V1A G9 | 5150 P7 | 5150 P9 | Orange G7 | Orange G9 |
|---|---|---|---|---|---|---|---|---|---|---|
| level dBFS | -13.65 | -13.47 | -13.54 | -13.16 | -12.94 | -12.94 | -13.79 | -12.94 | -15.02 | -13.41 |
| <45 | -54.28 | -55.31 | -55.62 | -52.47 | -53.16 | -53.51 | -51.75 | -50.13 | -55.71 | -53.66 |
| 60-150 | -16.96 | -17.50 | -18.28 | -16.37 | -16.77 | -17.57 | -16.86 | -15.30 | -19.63 | -17.73 |
| 150-500 | -19.55 | -18.86 | -18.41 | -19.24 | -18.55 | -17.96 | -20.21 | -19.89 | -20.49 | -18.94 |
| 500-1.5k | -25.48 | -24.58 | -24.26 | -24.95 | -24.05 | -23.64 | -24.14 | -24.61 | -24.65 | -23.92 |
| 1.5-4k | -25.69 | -24.77 | -24.49 | -25.45 | -24.56 | -23.94 | -26.65 | -27.83 | -24.67 | -23.24 |
| 4-6k | -37.01 | -36.04 | -35.79 | -36.72 | -35.81 | -35.14 | -38.49 | -39.84 | -37.57 | -35.50 |
| 6-10k | -45.92 | -44.99 | -44.96 | -45.43 | -44.52 | -44.09 | -46.72 | -47.66 | -49.14 | -46.46 |
| centroid Hz | 364 | 414 | 443 | 357 | 399 | 441 | 349 | 270 | 531 | 502 |
| lick centroid Hz | 1520 | 1526 | 1538 | 1481 | 1485 | 1547 | 1270 | 1102 | 1438 | 1543 |
| crest dB | 9.85 | 10.48 | 10.91 | 9.78 | 10.11 | 10.14 | 8.22 | 8.08 | 12.24 | 11.01 |
| attack ms | 6.17 | 5.73 | 5.60 | 6.36 | 5.92 | 5.69 | 6.00 | 4.91 | 16.99 | 8.68 |
| LF tail -40 ms | 23.85 | 23.38 | 22.92 | 26.27 | 24.42 | 23.69 | 26.31 | 30.31 | 19.00 | 19.69 |
| bite 1.5-4k re | -12.04 | -11.30 | -10.95 | -12.29 | -11.62 | -11.00 | -12.86 | -14.88 | -9.65 | -9.82 |
| palm LF decay ms | 18.76 | 18.20 | 17.68 | 22.97 | 22.49 | 21.90 | 19.15 | 19.93 | 9.49 | 14.18 |
| palm gap LF dB | -14.92 | -15.50 | -16.20 | -10.66 | -10.92 | -11.58 | -13.96 | -11.19 | -24.07 | -20.50 |
| palm punch dB | -1.07 | -0.73 | -0.25 | -1.40 | -1.14 | -0.70 | -0.54 | -1.02 | 1.66 | 0.22 |
| palm sub re dB | -42.21 | -42.56 | -42.74 | -41.58 | -42.32 | -42.62 | -40.21 | -40.08 | -42.51 | -41.70 |
| palm crest dB | 7.68 | 7.84 | 8.26 | 7.34 | 7.51 | 7.74 | 7.30 | 6.68 | 9.53 | 8.20 |

Before the 4x12 bump (`r.spkRes=0`), the 60-150 Hz mush the gate asks about:

| metric | 3.6 pre-bump G7 | 3.7 pre-bump G7 | 3.6 pre-bump G9 | 3.7 pre-bump G9 |
|---|---|---|---|---|
| 60-150 | -21.80 | -22.43 | -21.24 | -21.71 |
| crest dB | 7.89 | 8.03 | 7.72 | 8.06 |
| LF tail -40 ms | 28.02 | 26.17 | 27.12 | 25.60 |
| palm gap LF dB | -26.11 | -24.32 | -19.33 | -18.54 |
| palm crest dB | 7.69 | 8.22 | 7.30 | 7.89 |

In words: Red v2 Rev3.7 is about 1 dB brighter and more upfront above 150 Hz at the same
loudness. Its centroid is 50-60 Hz higher (raw) and 40-50 Hz higher (cab), with crest
+0.3-0.6 dB and a shorter LF tail (Gain 9 raw 26 -> 17 ms). The sub thump under palm
mutes is gone (raw -13 dB re total). 60-150 Hz is 0.4-0.6 dB lower in absolute level.
One raw metric got worse: the palm gap (-23.8 -> -22.3 dB at G7). The coupling cap's
recovery after each mute leaves a small sub-bass tail, which is real-amp behaviour. Through
the cab, the gap improves (-14.9 -> -15.5 dB).

Compared with the 5150: Red v2 now has less sub than the 5150, a shorter LF tail and
cleaner palm-mute gaps through the cab (-15.5 vs -14.0 dB at G7); its palm punch reading is
still a little under the 5150's (-0.73 vs -0.54 dB). It is still brighter and less compressed (crest
10.5 vs 8.2 through the cab), and it has 0.4 dB less 500 Hz-1.5 kHz at Gain 7.

## Not done (needs Cory's ear first)

* **More "juice" like the 5150:** denser saturation (lower crest) and more 500 Hz-1.5 kHz.
  On the Rectifier these come from gain staging and the TMB (Mid 25K). Neither is a missing
  schematic part, so neither was changed without a listening test. Try Mid +1 or +2 on Red first.
* **Orange:** it shares V3A (LDR10 is also ON in OR MOD) and the PI coupling. It is
  already the tightest voice (sub -44 dBFS, tail 13 ms), and Cory didn't ask, so it is untouched.

## Code

* `ChannelVoicing`: `cathodeShelfMask` (per stage, `CathodeShelfCut` from the stage's real
  Rk/Ck in Triode.h), `postRecoveryHpHz` / `postRecoveryGain`, plus
  `solvedStageMask`, `stageShelfCompensation` and `solvedMaskDrive` (per-stage solved 12AX7
  on top of the Rev2.4 curves). All default to Rev3.6 behaviour; `voicings::redV2()` sets
  the Rev3.7 values, `redV2Rev36()` is Rev3.6 and `redV2SolvedV1A()` is the V1A variant.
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
* `rect-rev3.7.f32` (new, Rectifier only) was captured ONCE from this build
  (`JB_CAPTURE_REV37=1`) after the gate, the 5150/Orange bit-identity and the Rev3.6 nulls
  passed. Reason: Red v2 changes on purpose. `rev37Regression` checks Red v2 nulls against it,
  Orange is bit-identical to Rev3.6, and Red v2 really changed.
* ResonanceTest: the 5150 and Orange fixture configs are bit-identical to Rev3.6 on the Rev3.7
  default, and Red v2 is within 1.5 dB.
* RectPowerTest 2b: Rev3.7 POWER-off Red v2 is within 1 dB of Rev2.4, and Red v1 (hook)
  still nulls.
* PitchShiftTest: on the Rev3.7 default, PITCH off with every PITCH setting changed is
  bit-identical to PITCH untouched.
