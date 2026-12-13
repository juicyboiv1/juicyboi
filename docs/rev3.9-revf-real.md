# Rev3.9.0: Red v2, more real amp, less digital fizz (V1A untouched)

Branch `feature/rev3.9-rect-revf-real`, from `rev3.7.2` (b7abe86). Version badge `v3.9.0`.
Cory (Dec 12 2026, A/B in Pro Tools, Boost ON, Treble about 2-3 o'clock): 3.7.2 is tighter and
more aggressive and beat Tone3000. He wants a bit more gain, more usable Bass/Mid, and a less
digital, fizzy top, without the flub that came back both times V1A was touched (3.7.0, 3.8.1).

V1A is the exact Rev3.7.2 curve. Orange, the 5150 (Lead and Rhythm), and Red v1 are unchanged.
`Tests/Rev39Test.cpp` checks that Orange (POWER off, Vintage and Modern) and the 5150 Lead and Rhythm render bit-identically (max diff 0) against
the Rev3.7.2 voicing. POWER still defaults to OFF. All earlier fixture tests run on the Rev3.7.2 voicing
through the `JuicyboiAudioProcessor::rev372RedVoicing` hook. `voicings::redV2Rev372()` is kept, and in FullRender it is `JB_FR_VOICE="r.rev372=1"`.

## Changes (all Red v2 only, `voicings::redV2Rev39()`)
1. **V3B cathode follower** (`Source/dsp/RevFStages.h` CathodeFollowerV3B). It sits between the cascade and the TMB. Values from the RF-1F sheet:
   - V3B is DC-coupled to the V3A plate (R224 220K, 213 V). The cathode runs on R203 100K at 216 V.
   - The TMB load is R273 47K above the C23/C24 .02u corner (84.7 Hz).
   - **Sink limit:** `hp < -(216 V + lp) / 3.128`, about -69 V at idle. This limit hits only content above 85 Hz, so the chug fundamental is not limited.
   - **Grid conduction:** Vgk is -3 V and the follower gain A is 0.984 (12AX7). Grid conduction starts after 156 V of swing.
   - **Calibration:** `v3bVoltsPerUnit = 150`. The model has no measured plate swing, so this value was chosen by measurement: at 400 the stage cost 2.8 dB of bite, and at 150 it is gentle.
2. **562105 OT iron on the POWER-off path** (OtIron). Placed after the recovery stage and the PI coupling, before the 4x12 bump. It uses the Red share and fades out under Preamp Out.
   - Frohlich core saturation (DAFx-2011, Macak & Schimmel) on the leaky flux integral.
   - A first-order leakage / winding-capacitance roll-off at 14 kHz.
   - No Mesa core, leakage or capacitance data exists (reference-notes TRANSFORMERS.md section 7), so `ironSatLevel 0.5`, `b 0.5`, `amount 0.5` and `14 kHz` are calibrations.
   - A stronger saturation setting (0.2 / 1.0) was rejected. It rectified chugs into sub-bass: +5 dB below 45 Hz, and palm sub got worse by 6.6 dB.
3. **V2A / V2B +1.0 dB stage gain.** V2A goes from 10.5 to 11.781 and V2B from 8.6 to 9.649. The gain is applied after the Gain pot and after the 80 Hz and 150 Hz interstage high-passes. V1A is unchanged.
   - +1.5 dB was tested first. It added 0.37 dB of 60-150 Hz and 0.25 ms of palm LF decay, so it failed the tightness gate.
4. **Bass pot law: 10 % at mid-rotation, down from 15 %** (`TmbComponents::bassTaper`). This is a calibration. The RF-1F network values are unchanged, and RF-1F does not print the taper.
   - The 1M bass rheostat only acts over its first ~20 % of resistance, so the old law spent knob 5-10 on about 1 dB.
   - Mid stays linear on the 25K pot (RF-1F). Its range is set by the 25K value, and no source supports changing it.
   - Correction to TRANSFORMERS.md: the red "RevF = 100K Linear, RevC = 220K Linear" mark on the de-falsified Rev F sheet is on the **preamp PRESENCE pot**, which is printed 25K. It is not on the Bass pot. The presence pot was not changed in 3.9.0 (open item).

## Not done in 3.9.0 (open)
RectPower (POWER ON) is unchanged:
- raa is still 2800 (562105 measured: 1.87-2.08 kOhm).
- Speaker-in-NFB, the C81 shelf and core saturation are not modelled there.

RectPower is shared by Red and Orange, so changing it would break Orange's POWER-on bit-identity unless the tables are blended per channel. This is the next step if Cory wants it. The POWER toggle on the Rev3.9 Red v2 was re-verified as click-free.

## Measurements
Setup:
- `juicyboi_fullrender`, 48 kHz, 256-sample blocks, cab off, Red v2 Gain 7, Treble 7.5.
- `JB_FR_SET` sets the knobs, and `tools/tone/rect_tight.py` computes the metrics.
- Baseline is `r.rev372=1` in the same binary.

See the report in the commit message and below.

| Red v2 G7, Treble 7.5 | 3.7.2 raw | 3.9.0 raw | 3.7.2 Boost | 3.9.0 Boost |
|---|---|---|---|---|
| level dBFS | -15.06 | -15.34 | -14.96 | -15.19 |
| 60-150 Hz dBFS (boom) | -19.85 | -20.43 | -22.95 | -23.45 |
| <45 Hz | -45.13 | -46.11 | -43.85 | -44.86 |
| 1.5-4k dBFS / re total | -25.59 / -10.53 | -25.80 / -10.46 | -24.16 / -9.20 | -24.40 / -9.22 |
| 6-10k dBFS (fizz) | -37.39 | -38.08 | -36.35 | -36.99 |
| 6-10k re 1.5-4k | -11.80 | -12.28 | -12.19 | -12.59 |
| lick centroid Hz | 1755 | 1653 | 1613 | 1524 |
| LF tail -40 ms | 18.90 | 17.40 | 31.00 | 30.17 |
| palm LF decay ms | 14.77 | 14.79 | 17.34 | 17.35 |
| palm gap LF dB | -22.35 | -20.51 | -17.88 | -16.80 |
| palm sub re dB | -27.42 | -28.01 | -26.39 | -27.06 |
| palm crest dB | 7.54 | 7.71 | 8.02 | 8.68 |

Bass / Mid sweep (Boost on, Treble 7.5; 60-150 Hz for Bass, 500-1.5k for Mid, dBFS):

| | 2 | 5 | 8 | 2->8 |
|---|---|---|---|---|
| Bass 3.7.2 | -26.05 | -22.95 | -21.90 | +4.15 |
| Bass 3.9.0 | -26.95 | -23.45 | -21.75 | +5.20 |
| Mid 3.7.2 | -22.66 | -21.47 | -20.69 | +1.97 |
| Mid 3.9.0 | -22.80 | -21.63 | -20.85 | +1.95 |

Rev39Test (riff, <150 Hz): Bass 2->8 is +5.08 dB in 3.7.2 and +6.25 dB in 3.9.0.

Gate notes:
- Palm LF decay is +0.01 ms with Boost and +0.02 ms raw, which is equal within resolution.
- The palm gap LF is 1.1-1.8 dB fuller because V2A/V2B sustain more.
- Bite in absolute dB is -0.2 dB. Relative to the total it is unchanged.

