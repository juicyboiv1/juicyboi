# Rev3.11.0 — 5150-Inspired High/Normal Input, V2A Cold-Stage Rebuild & Early Saturation

Date: 2026-12-29 (CT). Branch `feature/rev3.11-5150-input-v2a` off `rev3.10.0` (`05eaec6`).

## Summary

Addresses three findings from the 5150-inspired input and stage-tap audit against Cory's dry DI (`raw_di_riff.wav`, 96 kHz):

1. **HIGH / NORMAL Input Jack Switch (`m5150_input`)** — Models both inputs of the Peavey EVH 5150 (shared by Lead and Rhythm, 5150-inspired amp only; Rectifier Red v2 and Orange remain bit-identical).
2. **V2A Cold-Clipper Rebuild + Post-V2A C1 Coupling High-Pass** — Replaces the v3.10 one-sided V2A curve (+25.5 dB peak asymmetry, +0.399 DC/RMS, +20.7 dB 20–80 Hz bloom) with a curve derived from the real 39K unbypassed cold stage (R1 100K plate, R15 39K cathode) plus the exact post-V2A C1 0.022 µF coupling high-pass (11.17 Hz).
3. **Earlier Cascade Saturation (Level-Matched)** — Moves saturation earlier into V1A and V1B so hard pick attacks clip V1A and mid-stage saturation builds sooner, level-matched within 0.03 dB of v3.10.0 at Lead Pre 6.

## Schematic Sources

- **[S1]** Peavey EVH 5150 preamp schematic, *"VIALEN 120 PREAMP BD."*, drawing `81501510`, sheet 1 of 3, rev B, 5-FEB-92 (`el34world.com/charts/Schematics/Files/Peavey/5150_evh.pdf`).
- **[S2]** *"EVH 5150 Initial Preamp Stage"* redraw, sheet 1 (`prowessamplifiers.com/schematics/post/peavey_evh5150.pdf`).
- **[S3]** Peavey 5150 Operating Guide, INPUTS section and front-panel drawing (*"HIGH GAIN"* / *"NORMAL (6 dB pad)"*).
- **[S4]** Peavey 6505 212 combo schematic, input stage sheet (`Peavey_6505_212.pdf`).
- **[S5]** Peavey 6505-20MHC (*"6505+ Micro Head"*) schematic, sheet 2 (`Peavey_6505-20MHC.pdf`) — single input (R21 10K, C27 100 nF, R12 1M, C37 39 pF, R138 68.1K), equivalent to the 5150 HIGH jack.

## 1. HIGH / NORMAL Input Network (`InputNetwork5150`)

From [S1][S2][S4]:
- **HIGH (J37):** `R27 22K || R30 22K` = **11 kΩ** series, no shunt (Thevenin `Vth = 1.0 · Vin`, `Rth = 11 kΩ`).
- **NORMAL (J39):** `R30 22K` series with `R27 22K` to ground (Thevenin `Vth = 0.5 · Vin`, `Rth = 11 kΩ`).
- **Common network:** `C20 39 pF` to ground at the input node → `C15 0.1 µF` series coupling → `R25 1 MΩ` grid leak to ground → `R22 68 kΩ` grid stopper → V1A grid (`C_miller ≈ 136 pF`).

Because the Thevenin source impedance looking back into the jacks is identically **11 kΩ** in both modes, the 3-node trapezoidal MNA inverse matrix is constant at a given sample rate and switching `HIGH ↔ NORMAL` is a 20 ms smoothed input pad (`1.0 ↔ 0.5`), mathematically exact at both endpoints and click-free during transitions:
- HIGH at 1 kHz: **−0.13 dB** (within 0.13 dB of v3.10 direct feed).
- NORMAL at 1 kHz: **−6.15 dB** (**−6.02 dB** re HIGH).
- Corners (both modes): LF −3 dB **1.57 Hz** (`C15 0.1 µF`), HF −3 dB **14.9 kHz** (`R22 68K + C_miller 136 pF + C20 39 pF`).

Parameter: `m5150_input` (`AudioParameterChoice { "Normal", "High" }`, default `1` = **High**), appended last in `createParameterLayout()`. Pre-3.11 sessions without `m5150_input` automatically load as **High** via `setStateInformation`.

GUI: Added a 6th toggle switch (`HIGH` / `NORMAL`) to the 5150-inspired faceplate in `AmpHead`, alongside `STBY`, `5150/RECT`, `LEAD/RHY`, `BRT`, and `CRN` (revision plate narrowed from 150 → 116 px for even spacing, zero overlap).

## 2. V2A Cold-Clipper Rebuild & Post-V2A C1 Coupling HP

In v3.10.0, V2A used voicing values `drive = 4.2, bias = +0.32, pos = 3.20, neg = 0.72, atten = 0.68`, which clipped almost one-sided (`+0.911 / −0.049`, `+25.5 dB` peak asymmetry, `+0.399` DC/RMS) and rectified the guitar envelope into **+20.7 dB** of extra 20–80 Hz energy.

Solving the real 5150 V2A stage (`f5150V2A` in `TriodeParts.h`: `V1 = 290 V`, `R1 = 100 kΩ` plate, `R15 = 39 kΩ` unbypassed cathode [S1]) via `TriodeStage` shows:
- Small-signal gain ≈ `1.46` (low due to unbypassed 39K cathode degeneration).
- Cutoff ceiling at `+8.60 V` on the positive plate swing vs `−12.16..−18.41 V` on the negative swing at 8–12 Vpk drive (**−3.1 to −6.6 dB** asymmetry — nowhere near +25.5 dB).
- Post-V2A coupling network [S1]: V2A plate impedance `R1 || (rp + (μ+1)·R15) ≈ 97.6 kΩ` + `R7 220 kΩ` + `R11 330 kΩ` = `647.6 kΩ` with `C1 0.022 µF` → exact −3 dB corner **11.17 Hz**.

v3.11.0 updates V2A to `drive = 3.5, bias = −0.10, pos = 0.90, neg = 1.35, atten = 0.37` followed by an unconditional **11.17 Hz** one-pole high-pass (`v2aOutHpHz = 11.17`).

## 3. Earlier Saturation (Voicing Sweep, Level-Matched)

Swept against `raw_di_riff.wav` (96 kHz, 0.0–7.5 s) after fixing V2A:
- **V1A:** `drive 1.4 → 4.8`, `attenuation 0.72 → 0.22` (hard pick attacks now clip V1A: `0.0% → 0.9%` past knee, while small-signal level stays controlled so Rhythm Pre 5 remains clean).
- **Pre Gain Trim:** `3.0 → 3.3`.
- **V1B:** `drive 7.0 → 9.5`, `attenuation 0.48 → 0.37` (V1B saturation more than doubles: `2.3% → 5.3%`).
- **Cascade Output Gain:** `0.72 → 0.70` (level-matched to v3.10.0 within `0.03 dB` at Lead Pre 6).

## Measured Results (`raw_di_riff.wav`, 96 kHz, 0.0–7.5 s, Cascade Output)

| Case | V2A Peak +/− | V2A Asym (dB) | V2A DC/RMS | V2A Δ(20–80) (dB) | Out RMS (dBFS) | Crest (dB) | 20 ms Spread (dB) | 20–80 Hz (dB) | 2–5 kHz (dB) | Mute Decay (dB) | Stage Sat % (V1A/V1B/V2A/V2B/V5B/V5A) |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| **v3.10 Lead Pre 6** | +0.911/−0.049 | +25.5 | +0.3988 | +20.7 | −5.36 | 4.66 | 4.90 | −17.4 | −13.2 | 3.64 | 0.0 / 2.3 / 8.9 / 26.3 / 34.5 / 57.2 |
| **v3.11 Lead Pre 6 HIGH** | **+0.244/−0.388** | **−4.0** | **−0.0001** | **+4.6** | **−5.39** | **4.31** | **3.88** | **−23.1** | **−13.2** | **2.83** | **0.9 / 5.3 / 4.4 / 20.3 / 31.9 / 59.1** |
| **v3.11 Lead Pre 6 NORMAL** | +0.228/−0.377 | −4.4 | −0.0001 | +4.6 | −6.52 | 5.49 | 6.69 | −23.3 | −13.8 | 5.50 | 0.0 / 0.7 / 0.9 / 9.4 / 18.7 / 42.5 |
| v3.10 Lead Pre 8 | +0.954/−0.049 | +25.9 | +0.4683 | +17.3 | −4.57 | 3.83 | 2.37 | −17.8 | −13.3 | 1.48 | 0.0 / 8.6 / 19.1 / 43.8 / 49.6 / 70.9 |
| v3.11 Lead Pre 8 HIGH | +0.267/−0.402 | −3.6 | −0.0002 | +3.5 | −4.65 | 3.51 | 1.88 | −22.6 | −13.4 | 1.13 | 0.9 / 15.3 / 11.3 / 33.8 / 46.9 / 72.8 |
| v3.11 Lead Pre 8 NORMAL | +0.247/−0.391 | −4.0 | −0.0001 | +4.1 | −5.40 | 4.34 | 3.77 | −22.2 | −14.0 | 2.57 | 0.0 / 4.7 / 4.2 / 19.7 / 30.8 / 58.9 |
| v3.10 Rhythm Pre 5 | +0.148/−0.043 | +10.7 | +0.0735 | +11.4 | −18.54 | 14.92 | 22.32 | −29.8 | −13.2 | 17.48 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.1 |
| **v3.11 Rhythm Pre 5 HIGH** | +0.083/−0.111 | −2.6 | 0.0000 | −0.3 | −17.26 | 15.16 | 21.54 | −33.7 | −13.0 | 16.36 | 0.9 / 0.0 / 0.0 / 0.0 / 0.0 / 0.5 |
| v3.11 Rhythm Pre 5 NORMAL | +0.049/−0.065 | −2.4 | 0.0000 | −0.2 | −21.68 | 18.16 | 23.22 | −37.3 | −13.0 | 17.76 | 0.0 / 0.0 / 0.0 / 0.0 / 0.0 / 0.0 |
| v3.10 Rhythm Pre 8 Crunch | +0.725/−0.049 | +23.5 | +0.3462 | +15.0 | −6.24 | 5.72 | 6.00 | −16.1 | −15.6 | 3.55 | 0.0 / 0.0 / 1.2 / 7.4 / 16.7 / 43.6 |
| **v3.11 Rhythm Pre 8 Crunch HIGH** | +0.218/−0.329 | −3.6 | 0.0000 | −0.9 | −6.07 | 5.20 | 4.67 | −20.8 | −15.7 | 2.72 | 0.9 / 0.0 / 0.0 / 8.2 / 17.6 / 48.4 |
| v3.11 Rhythm Pre 8 Crunch NORMAL | +0.180/−0.283 | −3.9 | 0.0000 | −0.9 | −7.61 | 6.76 | 8.02 | −21.5 | −17.1 | 5.27 | 0.0 / 0.0 / 0.0 / 1.7 / 7.1 / 29.5 |

### What Changed for Rhythm

Because Lead and Rhythm share the input jacks, V1A, V1B, V2A, and C1/R7/R11 on the real 5150 schematic [S1], all three changes apply to Rhythm as well:
- **Rhythm Pre 5 (clean):** Stays clean (V1B–V5B 0.0%, V5A 0.5%, subtle V1A peak rounding 0.9% on hard attacks), V2A DC drops `+0.0735 → 0.0000`, V2A 20–80 Hz rise drops `+11.4 → −0.3 dB`, and cascade 20–80 Hz drops `−29.8 → −33.7 dB`. Switching to NORMAL drops output 4.4 dB into ultra-clean territory (0.0% saturation on all 6 stages).
- **Rhythm Pre 8 + Crunch:** V2A DC drops `+0.3462 → 0.0000`, V2A 20–80 Hz rise drops `+15.0 → −0.9 dB`, and cascade 20–80 Hz drops **−4.7 dB** (`−16.1 → −20.8 dB`) at matched output level (`−6.24 → −6.07 dBFS`).

## Verification

- `juicyboi_smoketest`: **ALL OK** (0 failures across all 24 suites, including 14 new `Rev311Test` checks).
- `juicyboi_clickprobe`: **OK (0 flagged)** across fixed/variable block sizes, 44.1/48/96 kHz, automation, CPU, and real-time allocation checks.
- Rectifier Red v2 and Orange verified **bit-identical** (`maxDiff = 0.0`) to v3.10.0 regardless of `m5150_input`.
