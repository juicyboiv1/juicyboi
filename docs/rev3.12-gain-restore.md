# juicyboi v3.12.0 — Gain Restoration, Solved 5150 Triodes & 4×/8× Oversampling

**Branch:** `feature/rev3.12-gain-restore`  
**Tag:** `rev3.12.0`  
**Date:** 2026-12-30 (CT)

## Root Cause Summary (from `v3.11.0` regression audit)

After `v3.10.0` / `v3.11.0`, Cory reported both amps felt *"fuzzy, low gain, and half legged, even with overdrive on"*, and turning Input Cal up barely added gain. Diagnosis against `v3.7.2` on Cory's primary DI (`raw_di_2026-12-30.wav`, 96 kHz, peak −1.04 dBFS) and secondary DI (`raw_di_riff.wav`, 96 kHz, peak −5.80 dBFS) pinned down three causes:

1. **OD-808 push cut −13.56 dB in `v3.10.0`** (`Od808Stage::makeup` 4.7643 → 1.0) while hot DAW DIs (−1 dBFS = 0.89 V in unscaled clipper units) drove the 1N914 diodes into fuzz at Drive 0 and starved V1A on both amps.
2. **Rectifier Red v2 V2A/V2B/Recovery cut −18 dB in `v3.10.0`** when tuned against an uncalibrated backwards-ProAV1 Triple Rectifier reamp that underdrove the hardware amp.
3. **Static `tanh` gain ceiling & DC offset on 5150-inspired Lead:** `solvedTriodes = false` pinned V1A/downstream stages to static asymptotes so Input Cal barely increased saturation, three ~2.2 kHz interstage LPs damped upper harmonics, and `Power5150` lacked an output DC blocker (+12–13.5% DC/RMS).

## Changes in v3.12.0

### P1 — OD-808 Voltage Calibration & Level 10 Push (`Source/dsp/Od808Stage.h/.cpp`)
- Calibrated clipper input voltage scaling to **`inputScale = 0.35`** (0 dBFS DAW full-scale = 0.35 V peak into the 1N914 op-amp clipper, matching a real passive humbucker pickup) so Drive 0 delivers a clean/lightly-clipped mid-focused push instead of diode fuzz on hot DIs, while Drive 5–10 smoothly drives the 1N914 pair.
- Restored post-clipper output makeup to **`makeup = 10.8`** so Drive 0 / Tone 5 / Level 10 slams V1A at **+0.70 dBFS RMS** (+15.4 dB over `v3.11.0`, +1.85 dB over `v3.7.2`), restoring Rectifier V1A `Sat80` from `2.7%` back to `30.3%`.
- OD-808 tone network (`PedalTone`) is unchanged. **SD-1** (`Sd1Stage::makeup = 3.8637`, active RMS −11.35 dB at Level 1.0) did not share the `v3.10` regression and is left untouched.

### P2 — Rectifier Red v2 Drive Restoration (`Source/dsp/ChannelVoice.h`)
- Added `redV2Rev312()` starting from `redV2Rev39()`: restores **V2A gain 11.781** (bias 0.30, pos 2.1, neg 1.0), **V2B gain 9.649** (bias 0.35, pos 2.2, neg 1.1), cascade **makeup 0.49**, and Full-Amp **recoveryDrive 3.0** (soft asymmetry: bias 0.26, pos 1.25, neg 1.00, `recoveryOutGain = 1.30` level-matched), and raises OT iron HF corner to 20 kHz.
- **Preserved from `v3.10`:** unconditional **12 Hz output DC blocker** (`DC/RMS = −0.01% / 0.00%`) and **clean Preamp Out FX-send buffer** (`preampOutRecoveryDrive = 0.0f`).
- **Untouched:** V1A (`stages[0]`), all low-end high-passes (inputTight 65 Hz, V2A 80 Hz, V2B 150 Hz, V3A cathode shelf, 15.4 Hz PI coupling), and **Orange** channel (bit-identical with Boost OFF at matched oversampling).

### P3 — 5150-Inspired Solved 12AX7 Triodes & Power5150 DC Blocker (`Source/dsp/Amp5150.h`)
- Enabled **`Voicing5150::solvedTriodes = true`** across all 6 stages using the Peavey EVH 5150 schematic parts in `TriodeParts.h` (drawing 81501510, sheet 1–3: V1A R2 220K/R12 1.8K||C3 1µF; V1B R3 100K/R17 1.8K||C4 1µF; V2A R1 100K/R15 39K unbypassed; V2B R4 220K/R13 1.8K||C5 1µF; V5B R96 220K/R102 2.2K; V5A R86 100K/R93 2.2K).
- Updated V1B Miller LP to **3500 Hz** (R82 470K × ~97 pF Miller when C19 1nF bright cap bypasses the pot upper leg at HF) and V5A effective clipping Miller LP to **4800 Hz** (R87/R88/R91 1.5M × ~22 pF effective Miller under heavy clipping); kept C46 1nF (2100 Hz) on V2B and `v3.11`'s HIGH/NORMAL input network and V2A C1 0.022 µF coupling HP (11.17 Hz).
- Added **`powerOutDcHz = 12.0`** after `Power5150` (push-pull `powerBias = -0.24`, `powerDrive = 2.8`, `powerOut = 0.44` level-matched), dropping output DC/RMS from **+12.0–13.5% → −0.01%** and peak asymmetry from **+3.18 dB → +0.24/+0.43 dB**.

### P4 — Full-Quality 8× @ 96 kHz / 16× @ 44.1 & 48 kHz Oversampling (`Source/dsp/OversampledNonlinear.h`)

- Internal nonlinear rate is now **~705.6–768 kHz** at every host rate: **16× at ≤50 kHz** (44.1/48 kHz), **8× at ≤100 kHz** (88.2/96 kHz), **4× above 100 kHz** (176.4/192 kHz). Latency is reported via `setLatencySamples()` (65 samples at 96 kHz / 256-sample blocks in the smoketest).
- The first cut (8×/4×/2×, ~352.8–384 kHz) only reached −59.6 dB `IHR_<20k` (aliases of harmonics ~118–128 of the 3137 Hz test tone), so the rate was doubled. Final, 96 kHz, 3137 Hz sine: Rectifier + OD-808 at −12 dBFS **−76.54 dB** (v3.7.2: −39.25 dB); worst case at −24 dBFS **−83.34 dB**. The Rev312Test thresholds are an honest **−70 dB**.
- Click/glitch verification (`juicyboi_clickprobe periodic`, `blocks`, `auto`, `alloc`): **OK (0 flagged)**. The large per-config "clicks N worst X" counts printed in `blocks` mode are informational transient counts on hard-clipped pick attacks; they are not flags, and block-size invariance is exact (max diff 0).
- Note: the measured table below was rendered with the first-cut 4×/8× oversampling; the doubled rate changes only content above ~20 kHz folding, not the stage drive or gain staging.

### P5 — Level-Calibrated Reamp Protocol (`docs/reamp-calibration.md`)
- Documented a 1 kHz sine $V_{pp}$ calibration protocol to prevent future underdriven hardware reamp calibrations.

## Measured Verification (Primary DI, 96 kHz, Input Cal 0 dB)

| Amp & Version | Boost | RMS (dBFS) | Crest (dB) | 20ms Spread | Asym (dB) | DC (%) | PM Decay | 20–80 Hz | 1–4 kHz | 5–12 kHz | Fizz/1k | THD (3137 Hz) | IHR <20k |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Rect `v3.7.2` | OFF | −14.40 | 8.42 | 1.66 | −4.53 | −0.03 | +0.03 | −18.97 | −5.42 | −17.13 | −8.45 | −11.64 | −43.44 |
| Rect `v3.11.0` | OFF | −14.01 | 7.02 | 2.15 | −0.16 | −0.01 | −0.34 | −20.68 | −5.36 | −19.57 | −11.48 | −15.32 | −77.36 |
| **Rect `v3.12.0`** | **OFF** | **−14.68** | **6.56** | **1.66** | **−2.40** | **−0.01** | **+0.31** | **−19.93** | **−6.04** | **−17.34** | **−8.48** | **−11.73** | **−62.37** |
| Rect `v3.7.2` | OD-808 | −13.91 | 7.62 | 1.22 | −3.40 | −0.01 | +0.32 | −19.95 | −5.08 | −16.13 | −8.19 | −11.38 | −39.25 |
| Rect `v3.11.0` | OD-808 | −13.37 | 6.62 | 1.14 | −0.16 | 0.00 | −0.23 | −20.67 | −5.00 | −17.50 | −9.90 | −15.31 | −76.08 |
| **Rect `v3.12.0`** | **OD-808** | **−14.43** | **6.16** | **1.20** | **−1.58** | **0.00** | **+0.47** | **−20.05** | **−5.84** | **−16.60** | **−8.44** | **−11.65** | **−59.11** |
| 5150 `v3.7.2` | OFF | −12.82 | 6.14 | 2.49 | +2.98 | +16.33 | −0.85 | −15.81 | −5.15 | −16.69 | −9.82 | −9.44 | −70.19 |
| 5150 `v3.11.0` | OFF | −12.84 | 5.78 | 2.16 | +2.89 | +12.01 | −0.84 | −20.68 | −4.86 | −16.65 | −9.80 | −9.70 | −102.33 |
| **5150 `v3.12.0`** | **OFF** | **−13.23** | **4.48** | **1.65** | **+0.24** | **−0.01** | **−0.88** | **−24.69** | **−4.64** | **−14.69** | **−7.68** | **−9.04** | **−60.83** |
| 5150 `v3.7.2` | OD-808 | −12.16 | 5.40 | 1.18 | +2.81 | +18.08 | −0.53 | −24.29 | −4.72 | −14.75 | −8.11 | −9.41 | −52.50 |
| 5150 `v3.11.0` | OD-808 | −12.38 | 5.46 | 1.50 | +3.18 | +13.46 | −0.77 | −24.31 | −4.73 | −15.47 | −8.99 | −9.71 | −72.87 |
| **5150 `v3.12.0`** | **OD-808** | **−13.21** | **4.53** | **1.35** | **+0.43** | **−0.01** | **−0.49** | **−26.01** | **−5.33** | **−14.66** | **−7.40** | **−9.00** | **−57.87** |

Plot: `/workspace/reference-notes/regression-v311/compare_v312.png`.

## v3.12.1 — 5150-Inspired Solved-Triode Real-Time Performance Fix (`Source/dsp/Triode.h`)

- **Symptom:** On real-time 96 kHz Standalone playback (Intel Mac Mini), the 5150-inspired amp produced continuous crackling/static as soon as guitar volume was turned up (quiet with volume down), while Rectifier played normally.
- **Root cause:** With v3.12.0's 8× oversampling at 96 kHz (768 kHz internal rate) and `solvedTriodes = true`, the six Koren/Cohen-Helie Newton-Raphson stages ran near the real-time limit on silence and jumped above real time as soon as pickup noise or guitar signal arrived (~1.9 Newton iterations/sample × 6 stages × 768 kHz), overflowing the audio thread deadline. This is a CPU overload, not NaN/Inf or a solver blow-up. Rectifier uses static curves and stayed real-time.
- **Fix (full quality preserved: solved triodes and 16× @ 44.1/48 kHz, 8× @ 96 kHz stay):**
  - Added read-only lookup tables (`triode::Ax7Tables`, built once off the audio thread) for the default 12AX7 Koren softplus/sigmoid, `e1^0.4`, and Cohen-Helie grid current. Table vs direct evaluation: **−169.7 dB** RMS.
  - The fast path is opt-in (`TriodeStage::setFastSolver`) and enabled only by the 5150-inspired cascade. It uses a quadratic predictor with a linear fallback and a `(1e-4 V, 1e-2 V)` step tolerance, cutting average Newton iterations from ~1.9 to 1.00.
  - `prepare()` and `cathodeShelf()` still use the original `solveOperatingPoint()`, and every other `TriodeStage` keeps the reference solver, so Rectifier and Orange stay bit-identical to v3.12.0.
  - Duplicated stereo input: when a host sends the same guitar on both channels and channel 1's 5150 memory is known to match channel 0, the 5150 boost, cascades, tone stack and power stage run on channel 0 only and the result and state are copied to channel 1. True stereo (channels differ) still runs both channels. Standalone already folds its inputs to mono. Rectifier / Orange processing is unchanged.
- **Accuracy vs the v3.12.0 reference solver (real DI, 4 s, 512-sample blocks):**
  - 5150 Lead + OD: RMS difference **−117.9 dB** at 96 kHz and **−117.6 dB** at 48 kHz (max diff ~6.7e-6).
  - 5150 Rhythm + OD: RMS difference **−111.1 dB** at 96 kHz and **−111.0 dB** at 48 kHz.
  - Rectifier + OD and Orange: **max diff 0** (bit-identical).
  - Duplicated-stereo 5150 output matches the mono render exactly, and a right channel that later diverges matches an independent mono render of that channel exactly (max diff 0) at 48 kHz and 96 kHz.
- **Measured CPU, processBlock only, real DI, 512-sample blocks, Linux Xeon:**
  - 96 kHz: 5150 Lead + OD mono **48.9% RT**; duplicated stereo **49.9% RT** (was ~91% before the duplicate-channel collapse). Rectifier + OD mono **33.8% RT**.
  - 48 kHz: 5150 Lead + OD mono **47.7% RT**; duplicated stereo **48.6% RT**. Rectifier + OD mono **33.1% RT**.
  - Offline render wall time, which includes file I/O, 5150 Lead + OD: 96 kHz **132.7% → 63.9%**, 48 kHz **129.5% → 58.3%**. v3.12.0 was above real time; that is the overload that produced the static.
- **Regression:** `Tests/Rev312Test.cpp` times whole-plugin `processBlock` for Rectifier + OD and 5150 Lead + OD at 48 kHz and 96 kHz, including duplicated stereo, and fails over the budget (Rectifier 60% RT, 5150 65% RT, duplicated stereo within 1.35× mono + 5 points).
