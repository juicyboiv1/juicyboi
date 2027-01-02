# Rev3.14 — Component-Level Peavey EVH 5150 Circuit Voicing

Adds an opt-in **"5150 Circuit"** voicing (`m5150_voicing`, default `Standard`, faceplate `STD`/`CIRC` switch on the 5150 panel) implementing the full component-level Peavey EVH 5150 preamp cascade (Lead and Rhythm channels) read directly off factory Peavey drawing **81501510** (sheets 1–3, 5-FEB-92). All existing paths (`5150 Standard`, `Rectifier Red v2`, `Rev F Circuit`, `Orange`) remain bit-identical.

## Diagnosis of Current 5150 (`Cascade5150`)

Inspection of `Source/dsp/Amp5150.h` and `Source/dsp/TriodeParts.h` against factory drawing 81501510 revealed three root causes of low-end flub and upper-harmonic fuzz in the legacy 5150 model:

1. **Artificial cathode-shelf undo (`ShelfEq`):** `Cascade5150` applied `shelfCompensation = 0.8` on V1B and V2B (and `0.2` on V1A), artificially restoring ~+9.6 dB of sub-90 Hz bass that the three real `1.82K || 1 µF` cathode networks remove (−15.8 dB total). Six hand-tuned behavioral HPs (`25/45/55/70/65/25 Hz`) were compensating for this.
2. **Broken interstage `StageParts` and artificial `triodeDrive` scaling:** `f5150V1B()` double-counted C6/R29/pot; `f5150V2B()` placed `R7 = 220K` into `Rs` instead of `Rgs` (leaving `Rgs = 1K`, removing grid-current limiting); and `triodeDrive` + `preGainTrim = 4.0` overrode the real `R32 1M / R101 100K` (−21.2 dB) divider into V5B.
3. **Factory-schematic topology of V5A (`R88 = 1M` local negative feedback):** On factory Peavey drawing 81501510 (sheet 1 of 3), `R88 = 1M` is **not** a series grid stopper; it connects from the output side of `C58 = .022 µF` back to V5A's grid (pin 2), with `C56 = .022 µF` feeding pin 2 directly and `R91 = 1M` to ground. V5A is therefore a shunt-shunt local-NFB inverting tone-stack driver (`Av ≈ −R88/R87 ≈ −0.9`, linearized virtual-ground grid, low output impedance), not a 25× clipping stage. Modeling V5A as an open-loop clipper produced square-wave fuzz and a ~140 ms C56 cutoff-recovery thump on palm mutes.

## Schematic Component Values (`Source/dsp/Circuit5150Cascade.h`)

All values read directly from Peavey drawing **81501510** (sheets 1 & 2, 5-FEB-92) and `docs/5150.md`:

- **Supply rails (sheet 2 ladder):** 475 V plate rail → `R59 4K` → `V3+` (~449 V) → `R60 22K` → **`V2+ = 339 V`** → `R61 10K` → **`V1+ = 318 V`**.
- **Input:** `InputNetwork5150` (`R27 22K`, `R30 22K`, `C20 39 pF`, `C15 0.1 µF`, `R25 1M`, `R22 68K`), `inVoltsPerUnit = 0.35 V`.
- **V1A:** `V1+ 318 V`, `R2 220K`, `R12 1.82K || C3 1 µF` (no `ShelfEq`).
- **Pre Gain Network:** exact MNA `PreGainNetwork` (Lead: `C6 .022 µF`, `R29 470K || C17 2.2 nF`, `VR2 1M || R41 1M`, `R40 1M || C19 1 nF`; Rhythm: `K4` Crunch `R43 2.2M || C13 470 pF` + `R23 39K / C63 .1 µF`, `R19 470K || C51 270 pF`, `VA1 1M || R21 1M`, `C27 180 pF` + Bright `C10 470 pF`).
- **V1B:** `V1+ 318 V`, `R3 100K`, `R17 1.82K || C4 1 µF` (Rhythm `K1A` adds `C26 22 µF` → `23 µF`), `R82 470K` (`lpV1B = 2.3 kHz`).
- **V2A (cold clipper):** `V1+ 318 V`, `R1 100K`, `R15 39K` unbypassed, `C2 .022 µF`, `R6 470K`, `R9 1M` (Rhythm `K1B` shunts `R20 220K`, lifted by Crunch), `lpV2A = 30 kHz`.
- **V2B:** `V2+ 339 V`, `R4 220K`, `R13 1.82K || C5 1 µF`, `C1 .022 µF`, `C46 1 nF` (`2.25 kHz`), `R11 330K`, `R7 220K` grid stopper (`lpV2B = 4.48 kHz`).
- **V5B:** `V2+ 339 V`, `R96 220K`, `R102 2.2K` unbypassed, `R32 1M`, `C57 .022 µF`, `R101 100K` (`lpV5B = 19.4 kHz`).
- **V5A (`V5ANfbStage5150`):** exact implicit 2×2 Newton-Raphson solver on `Ax7Tables` with `V2+ 339 V`, `R86 100K`, `R93 2.2K`, `R87 1M`, `C56 .022 µF`, `R91 1M`, `R88 1M` plate-to-grid NFB from `C58 .022 µF`, loaded by `R89 470K + R24 33K = 503K`, `lpV5A = 2.2 kHz` (`docs/5150.md`).
- **Output:** `outLpHz = 12 kHz`, `outScale = 1.0f / 172.0f` into shared `Lead5150Tone` → Post Gain → `Power5150`.

## Measurements (96 kHz, 8× OS, Boost ON, Pre 7.5, Low 5, Mid 5, High 7.0, Post 5)

### Real DI Comparison (Cab ON)

| DI / Voicing | RMS (dBFS) | Crest (dB) | DC (% RMS) | 60–150 Hz (dB re RMS) | 1.5–4 kHz (dB re RMS) | 6–10 kHz (dB re RMS) |
|---|---:|---:|---:|---:|---:|---:|
| `raw_di_2026-12-30.wav` — 5150 Std | −16.45 | 5.58 | +0.03% | −7.89 | −11.96 | −20.90 |
| `raw_di_2026-12-30.wav` — **5150 Circuit** | **−16.51** | **6.34** | **+0.05%** | **−7.98 (−0.10)** | **−11.13 (+0.83)** | **−21.25 (−0.35)** |
| `raw_di_2026-12-30.wav` — Rev F Circuit | −15.51 | 6.58 | +0.04% | −8.27 | −9.23 | −17.32 |
| `raw_di_riff.wav` — 5150 Std | −16.20 | 5.13 | +0.03% | −11.35 | −8.89 | −17.62 |
| `raw_di_riff.wav` — **5150 Circuit** | **−16.63** | **5.77** | **−0.01%** | **−11.92 (−0.57)** | **−8.35 (+0.54)** | **−18.27 (−0.65)** |
| `raw_di_riff.wav` — Rev F Circuit | −14.90 | 5.32 | +0.06% | −12.84 | −6.70 | −14.87 |

### Dynamics, Saturation, Aliasing & Real-Time CPU

- **Palm-mute LF decay (96 kHz, Cab ON, Boost ON):** 5150 Std `35.0 ms` vs **5150 Circuit `25.5 ms`** (**−9.5 ms faster**, faster than Rev F `33.0 ms`).
- **Guitar-band saturation (220 Hz sine, −12 dBFS, Cab OFF, Boost ON):** 5150 Std `−11.78 dB` vs **5150 Circuit `−9.05 dB`** (**+2.73 dB more saturated**).
- **Aliasing (3137 Hz bin-snapped sine, 96 kHz 8× OS, Cab OFF, Boost ON):** `IHR_<20k = −89.69 dB` at −24 dBFS, `−84.55 dB` at −12 dBFS (gate: `<= −70 dB`).
- **RT% CPU (budget `<= 65%`):** 96 kHz mono `48.5%`, 96 kHz dup stereo `50.0%`, 48 kHz mono `48.5%`, 48 kHz dup stereo `49.5%`.
- **Legacy bit-identity:** Rectifier Red v2, Rev F Circuit, Orange, and duplicated-stereo vs mono all `0.0000` max diff; mid-riff `STD`↔`CIRC` toggle click-free (25 ms crossfade).
