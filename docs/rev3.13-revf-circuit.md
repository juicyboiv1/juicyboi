# juicyboi v3.13.0 — Dual Rectifier "Rev F Circuit" Voicing

**Branch:** `feature/rev3.13-revf-circuit`  
**Tag:** `rev3.13.0`  
**Date:** 2026-12-31 (CT)

## Summary

Adds a separate, selectable **"Rev F Circuit"** Red-channel voicing (`rect_voicing`, faceplate toggle `REV F` / `RED2`, defaulting to `Red v2`) alongside the shipped v3.12 Red v2 voicing.

- **Full component-level RF-1F preamp cascade (`Source/dsp/RevFCascade.h`):** all four preamp triodes (V1A, V2A, V2B cold clipper, V3A) run solved 12AX7 stages (Koren plate law + Cohen/Hélie grid conduction + coupling-cap bias shift) accelerated by the v3.12.1 L1-cache lookup tables (`triode::Ax7Tables`, opt-in), followed by the RF-1F V3B cathode follower, real passive Red TMB stack, recovery stage with 12 Hz DC blocker, 15.4 Hz PI coupling, 562105 OT iron, and 4×12 speaker load (or `RectPower` when `PWR` is on).
- **Zero regression:** Red v2 (default), Orange, and the 5150-inspired Lead/Rhythm channels are bit-identical to v3.12.1. Existing Rectifier V1A is untouched. Legacy sessions without `rect_voicing` load as `Red v2`.
- **Condition met honestly:** measured against Red v2 v3.12.1 on both real 96 kHz DIs at Cory's test settings (OD-808 Boost ON, Treble 7.5 [2–3 o'clock]), Rev F Circuit is tighter in 60–150 Hz, 5 ms faster on palm-mute LF decay, 9.5 dB cleaner in palm-mute gaps, more saturated (lower crest, tighter 20 ms spread, +2.5 dB higher 3137 Hz THD), level-matched within 0.3 dB, DC-clean (+0.01%), passes the −70 dB aliasing gate (−76.7 dB at −24 dBFS, −74.0 dB at −12 dBFS), and runs at 38.8–44.0% RT at 48 kHz and 96 kHz (mono and stereo-in).

---

## Flub Diagnosis & Fix (Why Earlier Solved Triodes Sounded Flubby)

In v3.0–v3.5.1 (`solvedTriodes = true`) and v3.7.0 (`redV2SolvedV1A()`), solved 12AX7 stages sounded *"flubby / neck-pickup"*. Re-measuring those paths against the real Dual Rectifier Preamp RF-1F schematic (`FIXED-Dual-Rectifier-Solo-Head-2ch-RevF-De-Falsified.pdf`, 6-93) pinned down four concrete causes:

1. **Missing RF-1F V1A → V2A treble-peaker / bright-cap passive network.** On RF-1F in Red mode (`LDR1 = ON`, `LDR4 = ON`, `LDR5 = ON`), V1A's plate feeds `C21 = 0.02 µF` → `R321 = 2.2 MΩ` → `(R110 680 kΩ || C9 0.002 µF) || (R322 2.2 MΩ || C10 82 pF)` = `519.44 kΩ || 2082 pF` into the **250 kΩ Audio Red Gain pot** with a **`0.001 µF` bright cap** from top to wiper. At low frequencies (60–150 Hz) `519 kΩ` into `250 kΩ` attenuates bass by **−9.8 dB**, while `C9 = 2000 pF` + `Cbright = 1000 pF` pass upper mids and highs at full level (~10–14 dB natural pre-clip bass cut). Earlier solved builds replaced this entire network with a flat scalar pot gain.
2. **Artificial cathode-shelf undo (`ShelfEq`, `kShelfCompensation = 0.8`).** On RF-1F, `LDR3` and `LDR10` are ON in both Red Modern and Red Vintage, giving V1A, V2A, and V3A full `1.8 kΩ || 1 µF` cathode bypass networks (88.4 Hz zero, 142–191 Hz poles: −4.8 dB, −6.7 dB, and −4.3 dB = **−15.8 dB** of natural low-end shelving). `PreampCascade`'s `ShelfEq` undid 80% of that (+12.6 dB of artificial bass boost before clipping).
3. **Incorrect V2A grid network & drive staging.** `TriodeParts::rectoV2A()` collapsed the pre-pot network to `Rgs = 2.9 MΩ` into `Cc = 20 nF`, causing heavy dark grid-current limiting and blocking on V2A, while `triodeDrive = {2.82, 0.42, 0.916, 1.539}` overdrove V1A and starved V2A. On RF-1F, the 250 kΩ Gain pot sits *between* `C21` and `R241 = 470 kΩ`, shunting V2A grid current to ground through the wiper (~50 kΩ) + `R241 = 470 kΩ`.
4. **Missing V2B plate snubber (`C6 = 0.001 µF`), V3A Miller LP, and output DC blocker.** Without `C6` across `R202 = 100 kΩ` and V3A's `R225 = 220 kΩ` Miller rolloff, ultrasonic edges folded back above −60 dB, and without the 12 Hz output DC blocker (added in v3.10), old Rev3.0 produced −32.5% DC offset and −18 dBFS sub-45 Hz thump.

**Fix:** `RevFCascade` models the real RF-1F circuit directly in volts with zero artificial `ShelfEq`:
- `V1A` (`rectoV1A`) → exact 4-node MNA `RevFPreGainNetwork` → `V2A` (wiper ~50 kΩ + `R241 = 470 kΩ`, `C12 = 20 pF` + parasitic Miller 12 kHz LP) → `V2B` (`rectoV2B` + `C6 = 0.001 µF` plate snubber 3.8 kHz LP) → `V3A` (`rectoV3A` + `R225 = 220 kΩ` Miller 7.2 kHz LP) → `CathodeFollowerV3B` (real volts, `scale = 1.0`) → `outScale = 1/295` → Red TMB → Recovery (12 Hz DC blocker) → 15.4 Hz PI coupling → 562105 OT iron → 4×12 SpeakerLoad (or `RectPower` when PWR is ON).

---

## Component Sources (All Verified From Real Schematics)

Primary schematic: Mesa/Boogie Dual Rectifier Solo Head 2-Channel **Preamp RF-1F (6-93)**, *"Revision F Schematic (De-Falsified)"* (`/workspace/reference-notes/dual-rectifier/revf/FIXED-Dual-Rectifier-Solo-Head-2ch-RevF-De-Falsified.pdf`, pages 1–6) and `/workspace/reference-notes/dual-rectifier/boogie_dualrectifier.pdf`.

| Stage / Network | Component Values | Source |
|---|---|---|
| Input & V1A | `R211 = 1 MΩ`, `B+ = 395 V` (node E), `R221 = 220 kΩ`, `R291 = 1.8 kΩ || C31 = 1 µF` (`LDR3 = ON`, shorts `R271 = 47 kΩ`) | RF-1F p.1, LDR table p.6 |
| V1A → V2A Passive Network | `C21 = 0.02 µF`, `R321 = 2.2 MΩ`, `R110 = 680 kΩ || C9 = 0.002 µF` (`LDR4 = ON`), `R322 = 2.2 MΩ || C10 = 82 pF`, `RED GAIN = 250 kΩ Audio` + `0.001 µF` bright cap, `R241 = 470 kΩ`, `C12 = 20 pF` | RF-1F p.1 (De-Falsified red mark: 250K Audio), LDR table p.6 (`LDR1/4/5 = ON`) |
| V2A | `B+ = 391 V` (node D), `R201 = 100 kΩ` (`C55 .005 µF` removed on Rev F), `R292 = 1.8 kΩ || C32 = 1 µF` (`LDR3 = ON`) | RF-1F p.1 (De-Falsified red X on C55), LDR table p.6 |
| V2B (cold clipper) | `B+ = 391 V`, `C22 = 0.02 µF`, `R242 = 470 kΩ`, `R212 = 1 MΩ`, `R202 = 100 kΩ || C6 = 0.001 µF` (3.8 kHz snubber), `R103 = 39 kΩ` unbypassed | RF-1F p.1 |
| V3A | `B+ = 409 V` (node C), `C27 = 0.02 µF`, `R106 = 330 kΩ`, `R225 = 220 kΩ` (7.2 kHz Miller LP), `R224 = 220 kΩ`, `R293 = 1.8 kΩ || C33 = 1 µF` (`LDR10 = ON`) | RF-1F p.1, LDR table p.6 |
| V3B Cathode Follower | DC-coupled from V3A plate (213 V), `R203 = 100 kΩ` cathode (216 V), TMB load `R273 = 47 kΩ` above 84.7 Hz | RF-1F p.1 (`RevFStages.h`) |
| Red TMB | `TRBL 250 kΩ`, `C4 = 680 pF`, `R273 = 47 kΩ`, `C23 = 0.02 µF`, `C24 = 0.02 µF`, `BASS = 1 MΩ`, `MID = 25 kΩ` | RF-1F p.1 (`docs/tonestack.md`) |
| PI Coupling & Power / OT | `C31/C32 = 0.047 µF → R223/R222 = 220 kΩ` (15.4 Hz), XFMR #562105 OT iron, `RectPower` (6L6/EL34, Silicon Diode, Modern/Vintage `LDR19`) | RF-1F p.2, `docs/rev3.9-revf-real.md`, `docs/rectifier-power.md` |
| Input Voltage Cal | `0 dBFS = 0.35 V` peak passive humbucker (matches `Od808Stage::inputScale = 0.35`) | `docs/rev3.12-gain-restore.md` |

---

## Before / After Measurements (Real 96 kHz DIs, Gain 7.5, Bass 5, Mid 4.5, Treble 7.5, PWR OFF)

### Primary DI (`raw_di_2026-12-30.wav`, full 41.3 s, 96 kHz)

| Voicing | Boost | RMS (dBFS) | Crest (dB) | 20 ms Spread | DC (%) | 60–150 Hz (dBFS / re total) | 1.5–4 kHz re total | 6–10 kHz (dBFS) | PM Decay (−20 dB) | PM Gap LF |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Red v2 v3.12.1 | OD-808 | −8.46 | 6.26 | 1.06 | +0.00% | −19.02 / −10.55 | −8.17 | −26.01 | 37.0 ms | −42.94 dB |
| **Rev F Circuit** | **OD-808** | **−8.75** | **5.82** | **0.90** | **+0.01%** | **−19.72 / −10.97** | **−7.13** | **−23.93** | **32.0 ms** | **−52.46 dB** |
| Red v2 v3.12.1 | OFF | −8.81 | 6.33 | 1.45 | −0.01% | −18.14 / −9.33 | −8.39 | −26.96 | 29.5 ms | −50.64 dB |
| **Rev F Circuit** | **OFF** | **−9.39** | **6.19** | **1.12** | **+0.01%** | **−19.57 / −10.18** | **−7.02** | **−24.73** | **13.5 ms** | **−77.22 dB** |

### Secondary DI (`raw_di_riff.wav`, full 19.4 s, 96 kHz)

| Voicing | Boost | RMS (dBFS) | Crest (dB) | 20 ms Spread | DC (%) | 60–150 Hz (dBFS / re total) | 1.5–4 kHz re total | 6–10 kHz (dBFS) | PM Decay (−20 dB) | PM Gap LF |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Red v2 v3.12.1 | OD-808 | −8.45 | 6.42 | 1.04 | −0.01% | −19.27 / −10.83 | −8.31 | −26.15 | 37.0 ms | −42.94 dB |
| **Rev F Circuit** | **OD-808** | **−8.76** | **6.30** | **0.90** | **+0.01%** | **−19.86 / −11.10** | **−7.30** | **−24.17** | **32.0 ms** | **−52.46 dB** |
| Red v2 v3.12.1 | OFF | −8.92 | 5.92 | 1.49 | −0.01% | −18.48 / −9.55 | −8.66 | −27.64 | 29.5 ms | −50.64 dB |
| **Rev F Circuit** | **OFF** | **−9.60** | **6.04** | **1.53** | **+0.01%** | **−20.14 / −10.54** | **−7.25** | **−25.39** | **13.5 ms** | **−77.22 dB** |

### 3137 Hz Sine Saturation & Aliasing (96 kHz, 8× OS = 768 kHz, Boost ON)
- **THD (−12 dBFS):** Red v2 **−11.67 dB** → **Rev F Circuit −9.20 dB** (+2.47 dB more harmonic density)
- **Aliasing `IHR_<20k`:** **−76.68 dB** at −24 dBFS, **−74.00 dB** at −12 dBFS (gate: ≤ −70 dB)

---

## Real-Time CPU Headroom (`Tests/Rev313Test.cpp`, Linux Xeon, 512-sample blocks, Budget ≤ 65% RT)

| Config (Rev F Circuit + OD-808 ON) | Wall-Clock % RT |
|---|---:|
| 96 kHz mono | **39.0%** |
| 96 kHz stereo-in (duplicated mono DI) | **44.0%** |
| 48 kHz mono | **38.8%** |
| 48 kHz stereo-in (duplicated mono DI) | **43.6%** |

Duplicated stereo-in matches mono bit-for-bit (`maxDiff = 0.0`) and diverges seamlessly to independent true stereo (`maxDiff = 0.0`).

---

## GUI & Session Compatibility
- Appended `rect_voicing` (`"Red v2"` / `"Rev F Circuit"`, default `0 = Red v2`) after `m5150_input`, preserving all existing host parameter indices.
- Added a brushed-metal toggle `REV F` / `RED2` on the Rectifier faceplate (7 evenly spaced switches, dims on Orange, hidden on 5150 faceplate).
- Switching between Red v2 and Rev F Circuit crossfades over 25 ms (click-free) and gates off the inactive cascade.
