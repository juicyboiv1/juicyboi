# Rev3.5 — Rectifier power section (6L6 / EL34, Silicon Diode / Tube rectifier)

Applies to the Rectifier amp only (Red v1, Red v2, Orange). The 5150 path is unchanged
and bit-identical to Rev3.4.1.

## Controls and compatibility

| Parameter | ID | Values | Default |
|---|---|---|---|
| Rectifier Power Amp | `rect_power` | off / on | **on** |
| Rectifier Power Tubes | `rect_power_tubes` | 6L6 / EL34 | **6L6** |
| Rectifier Rect Select | `rect_rectifier` | Silicon Diode / Tube | **Silicon Diode** |

* The three parameters are appended **after** the PITCH parameters (the end of the list),
  so the host indices of every earlier parameter are unchanged. They belong to the Rectifier
  set only; the 5150 keeps its own fixed power section.
* **Old sessions:** a state without `rect_power` (anything saved before Rev3.5) loads with the
  power section **OFF** (`setStateInformation` inserts `rect_power = 0` before the defaults
  pass). With POWER off the output is **bit-identical to Rev3.4.1**. This is proven by
  `Tests/rect-rev3.4.1-poweroff.f32`, captured once from the Rev3.4.1 build (877eca5) with
  `tools/rectpower/capture_poweroff.cpp` + `Tests/PowerOffRender.h`. It covers seven scenarios:
  Red v2 defaults, Red v2 Gain 9 + OD-808, Red v1, Orange + SD-1 + GEQ, Red v2 Preamp Out,
  Red v2 Gain 10 / cab off, and a restored Rev3.4.1 session (`Tests/rev3.4.1-state-redv2g7.bin`).
  Max error is 0.
* **Fresh instances** start with POWER on, 6L6 and Silicon Diode.
* **Preamp Out** (`preamp_out`, the line-level / effects-return output) bypasses the power section
  automatically: with Preamp Out engaged, POWER on renders the same as POWER off, bit for bit
  (RectPowerTest checks this for all three voices). The switches dim on the head in that case.
* All switches cross-fade over 25 ms (`rectPowerFadeSeconds`), so they are click-free
  (RectPowerTest section 5, ClickProbe).
* GUI: a compact PWR/OFF, EL34/6L6 and TUBE/DIODE toggle group on the Rectifier head, left of STBY,
  with an engraved divider and a narrower Rev3 plate. It has no branding and the panel's existing
  brushed-metal finish. The group is hidden on the 5150 faceplate, whose layout is unchanged.
  Tubes and rectifier dim while POWER is off, and all three dim in Preamp Out.
  Screenshots: `/workspace/juicyboi-shots/rev3.5/rev3.5-*.png`.

## Signal path

At the oversampled rate (the adaptive 4x / 2x / 1x scheme is kept), the chain is:
TMB → recovery (the FX-loop / PI stand-in, with headroom scaled by supply node C) →
**RectPower** → GEQ → … → cab → Master → **output ceiling**.

RectPower runs these stages:

1. C31/C32 coupling HP at 15.4 Hz.
2. 4x12 SpeakerLoad, with the amp's closed-loop output impedance.
3. PI gain.
4. Static closed-loop push-pull table, indexed by (input, supply ratio).
5. Supply step.

With POWER on, the Rev2.3 Red v2 SpeakerLoad (Zo 3.7 Ω, +3 dB) is **replaced** by the power
section's own load. The low end is therefore not counted twice, and Red v1 and Orange now get
the 4x12 interaction too. While POWER is on, the 5150's `OutputCeiling` (knee 0.70, ceiling
0.966) is applied after Master.

The load sits *before* the rail-limited table. A pentode is a current source, so the
4x12 impedance peak raises the plate swing, and that swing clips on the rails. A hard-driven
amp therefore clips its own bump, as a real one does.

## Component values and sources

Schematic: Mesa/Boogie Dual Rectifier (`Boogie_dualrectifier.pdf`). Page renders are in
`/workspace/rectpower/pg-1..6.png`.

### Power amp (page 2)
| Part | Value | Used as |
|---|---|---|
| V5A/V5B | 12AX7 LTP PI | per-side gain (µ/2)·RL/(RL+rp), µ 100, rp 62.5k |
| R281 / R104 | 82K / "90K" plate loads, ∥ 220K bias feeds | RL → per-side gain **24.9** |
| R341 + R353 + R372 | 470 + 10K + 4.7K tail | R372 4.7K = NFB injection |
| C31/C32 → R223/R222 | .047µ → 220K | coupling HP **15.4 Hz** |
| grid stoppers | 1.5K | grid-conduction soft clamp (knee 2 V) |
| screen resistors | 1K / 2W | `rScreen` 1000 Ω per tube |
| V6–V9 | 4 power tubes, 2 per side | Raa 2.8k plate-to-plate |
| OT 562105 | FB from the 8–16 Ω tap | `tapOhms` 8 |
| NFB | FB → C81 .1µ → R276 47K → LDR19 → R372 4.7K | β = 4.7k/(47k+4.7k) = **0.0909** |
| Bias F (page 4) | −51 V (6L6) / −39 V (EL34), BIAS SELECT | fixed bias |

**NFB per channel** (LDR table, page 6): LDR19 is ON in OR NORM, OR CLN and RD VINT, and OFF in
OR MOD and RD MDRN. LDR20 (R276 ∥ 47K, "more feedback") is ON only in OR CLN. Rev3.5 maps
**Red → RD VINT** (the Red v1/v2 voicings are the Vintage Red per `docs/red-v2-bass.md`) and
**Orange → OR NORM**. NFB is therefore ON for all three voices.
`RectPowerVoicing::nfb` keeps an NFB-off (Modern) table available for a future Modern
switch, but it is not exposed.

### Tubes (Koren pentode model)
Source: N. Koren, "Improved vacuum tube models for SPICE simulations", Table 1.
The values match the LTspice Koren library.

| | MU | EX | KG1 | KG2 | KP | KVB | bias | rp (datasheet) |
|---|---|---|---|---|---|---|---|---|
| 6L6GC | 8.7 | 1.35 | 1460 | 4500 | 48 | 12 | −51 V | 22.5k (RCA) |
| EL34 | 11 | 1.35 | 650 | 4200 | 60 | 24 | −39 V | 15k (Philips) |

* **Check against RCA 6L6GC, AB1 at −37 V / 400 V:** Koren gives 56.7 mA per tube against the
  datasheet's 58 mA.
* **Screen current:** Koren Ig2 × 0.47 matches RCA's zero-signal Ic2 of 5.6 mA for two tubes.
* **Raa:** RCA AB1 two-tube Raa is 5.6k, so four tubes (two per side) give 2.8k.

Resulting closed-loop tables at idle:

| | open gain | NFB | idle (4 tubes) | Zo at 8 Ω tap (closed) | 4x12 bump |
|---|---|---|---|---|---|
| 6L6GC | 21.9 | 9.5 dB | 120.6 mA | 21.5 Ω | ≈ +8.3 dB @ 106 Hz |
| EL34 | 49.75 | 14.8 dB | 231 mA | 7.8 Ω | ≈ +5 dB |

### Supply (page 4)
| Part | Value |
|---|---|
| HT | 350-0-350 VAC |
| RECT SELECT | 4× 1N4007 (2 per leg, 1.1 V each) **or** 2× 5U4 (GB) in parallel |
| Reservoir | 2× 220µF/300V in series (110 µF), 150K bleeders |
| Node A (OT CT) | 460 V |
| Choke → node B (screens), C64 30µ | 454 V |
| R602 2.7K → node C (PI/preamp), C63 30µ | 422 V |
| C61–C64 | 30 µF / 500 V |

5U4GB datasheet:

* Tube drop 44 V at 225 mA per plate. A Child 3/2-law fit gives 50 V @ 275 mA and 54 V @ 300 mA,
  which matches the sheet.
* Effective plate-supply resistance is 67 Ω per plate (450 VAC, 40 µF, 275 mA → 460 V).

The averaged (ripple-free) supply model uses:

* source resistance R_eq = 67 + 1/(4·60 Hz·110 µF) = **104.9 Ω**;
* open-circuit e0 = 460 + R_eq·I_idle = 473.9 V;
* choke + DCR chosen for the sheet's 6 V A→B drop at idle (484.7 Ω);
* node C as a resistive load for the sheet's 32 V B→C drop;
* the Tube rectifier adds the 5U4 Child-law drop (table, 512 points).

Idle node A: **6L6 Diode 460 V, 6L6 Tube 441 V, EL34 Diode 448 V, EL34 Tube 419 V.**
Sag feeds back into the power stage: node B sets the screen ratio that indexes the table, and
plates follow it. Sag also reaches the PI / recovery headroom (node C / 422 V).

## Voicing (one free constant)
`RectPowerVoicing{ nfb = true, drive = 7, makeup = 1 }`.

* `makeup = 1`: the small-signal mid-band gain is unity. All level change comes from the 4x12
  bump and compression.
* `drive`: PI-input volts per unit of recovery output. It stands in for the real amp's
  Master / FX-loop setting, which the schematic does not fix.

Drive sweep 5–16, Red v2 Gain 7, Diode (sweep outputs in `/workspace/rectpower/e*`):

* drive 5–6 is nearly clean (the bump ring-up lengthens the attack metric to 5.6–7.5 ms);
* drive ≥ 8 closes the palm-mute gaps (−4.4 dB at 8, −1.8 dB at 16, against −6.45 dB off).

**7** is the compromise: light power-amp compression with open gaps.

## Measurements (Red v2 Gain 7, 48 kHz; `juicyboi_rectpowerprobe final 7 1`, `tools/tone/metrics.py`, `tools/rectpower/sagmetrics.py`)

POWER off is bit-identical to Rev3.4.1, so the "Rev3.4.1" column is also POWER off.

| metric | Rev3.4.1 / off | **Diode 6L6** | Tube 6L6 | EL34 Diode | EL34 Tube |
|---|---|---|---|---|---|
| level dBFS | −14.81 | −12.65 | −13.22 | −12.72 | −13.23 |
| LF 60–150 Hz dB | −18.69 | **−15.25** | −15.82 | −15.91 | −16.41 |
| chug hit dBFS | −9.10 | **−7.65** | −8.37 | −8.00 | −8.53 |
| LF hit (60–150) dBFS | −13.94 | **−10.07** | −10.60 | −10.98 | −11.47 |
| bite 1.5–4k re total | −17.40 | −19.93 | −19.88 | −18.22 | −18.24 |
| bite 1.5–4k absolute | −32.22 | −32.58 | −33.10 | −30.95 | −31.47 |
| crest (compression) dB | 8.25 | **5.79** | 5.85 | 5.99 | 5.96 |
| attack to 90 % ms | 3.80 | 3.64 | 3.55 | 3.60 | 3.57 |
| palm gap re peak dB | −6.45 | −5.40 | −5.25 | −5.00 | −4.97 |
| LF tail −40 dB ms | 25.9 | **21.9** | 22.6 | 24.9 | 17.2 |
| open-E bloom (sag) dB | −0.19 | **−0.18** | −0.40 | −0.16 | −0.30 |
| riff droop (chugs 13–15 re 1–3) dB | 0 | −0.021 | −0.039 | −0.020 | −0.045 |
| supply sag, node A (riff) | — | 32 V | 47 V | 20 V | 25 V |
| sub < 45 Hz re total | −11.1 | −26.4 | −26.1 | −25.1 | −24.9 |
| DC mean | −0.044 | 0.000 | 0.000 | 0.000 | 0.000 |

Other voices (fullrender, Gain 7, block 128, off → Diode):

* **Red v1:** LF 60–150 −27.5 → −21.2 dB; chug hit −12.4 → −10.2 dB; crest 10.2 → 8.8 dB.
* **Orange:** LF −22.5 → −16.7 dB; chug hit −11.8 → −7.6 dB; crest 10.0 → 6.5 dB.
* **Red v2 Gain 9, Diode / Tube:** chug hit −7.7 / −8.5 dBFS against −8.5 off.

CPU (this Linux box, Red v2, 48 kHz, 128-sample blocks): off 15.7 %, Diode 16.3 %, Tube 16.4 %,
EL34 16.7 % of real time. The power section adds about 0.6–1 point, about 4–7 % relative.
It has not been measured on the Intel Mac Mini.

### Against the tone rule
* **Low end kept and hitting harder:** 60–150 Hz is +3.4 dB, the LF chug hit is +3.9 dB, and
  sub-45 Hz mud and DC are removed.
* **Diode tighter than Tube:**
  * B+ sag is 32 V against 47 V, and node A idles 19 V higher.
  * Chugs hit +0.7 dB harder (LF +0.5 dB).
  * Sag bloom is about half (−0.18 dB against −0.40 dB), and riff droop is about half.
  * The low-end tail after the last mute is 0.7 ms shorter.
  * The "attack to 90 %" metric is 0.09 ms *faster* for Tube. That is an artifact: Tube's
    sag clips the chug peak earlier, so 90 % of a *lower* peak is reached sooner. Its chug
    peak is 0.7 dB lower.
* **More compression:** crest 8.25 → 5.79 dB.
* **Upper-mid bite: NOT met relative to the total.**
  * Bite re total is −2.5 dB with 6L6 and −0.8 dB with EL34. The physical cause is the 6L6's
    21.5 Ω closed-loop Zo, which gives a +8.3 dB 4x12 bump against Rev3.4.1's +3 dB.
  * Absolute bite at the same Master is −0.4 dB with 6L6 and +1.3 dB with EL34.
  * Raising bite would need either a datasheet HF term for the V30 voice coil, which Celestion
    does not publish (the guitar-speaker tables have no Le), or a non-physical EQ. Neither was added.

## Not modelled (caveats)
* SPONGY/BOLD primary switch, blocking distortion / bias shift, the C81 31 Hz NFB shelf, and the
  PI HF caps (C1/C2 120p, C3 75p).
* Orange Presence (C52 .1µ + 26K), LDR20 "more feedback" (OR CLN) and LDR7.
* Red Modern / Orange Modern (NFB off): not exposed; all voices use the NFB-on table.
* Preamp-cascade B+ does not follow the sag; only the recovery / PI headroom follows node C.
* Ripple, mains frequency (fixed at 60 Hz) and transformer regulation are folded into R_eq.
* `drive` is a voicing constant, not a schematic value.

## Tests and tools
* `Tests/RectPowerTest.cpp` (in `juicyboi_smoketest`) covers:
  * parameter order and defaults;
  * the power-off fixture;
  * Rev3.4.1 session → OFF, and Rev3.5 sessions restoring as saved;
  * Preamp Out bypass (3 voices);
  * Tube idle below Diode and Tube sag > 1.2× Diode;
  * hot input at max settings staying ≤ 0.966;
  * click-free toggles;
  * 256 vs 64 block invariance.
* Legacy fixture tests (PreampModel, Resonance, ToneStack, PreampOut, PITCH bypass, LeadFixture)
  pin POWER off, since they describe pre-Rev3.5 sound.
* `juicyboi_rectpowerprobe <outdir> <drive> <makeup> [gain voice channel cab]` renders and
  prints the supply readout. `juicyboi_rectpowerprobe cpu` measures CPU.
* `tools/rectpower/rectpower_dump.cpp` prints tables and equilibria.
  `tools/rectpower/sagmetrics.py` gives the hit, droop and sag metrics.
* ClickProbe (`juicyboi_clickprobe all`): OK (0 flagged), and 0 allocations in processBlock.
