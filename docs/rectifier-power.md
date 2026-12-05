# Rev3.5 / Rev3.5.1 — Rectifier power section (6L6 / EL34, Modern / Vintage, Silicon Diode)

Applies to the Rectifier amp only (Red, Orange). The 5150 path is unchanged and bit-identical
to Rev3.4.1.

**Rev3.5.1 summary.** The power amp is modelled in the **Silicon Diode** configuration only, and
exposes the schematic's **Modern** and **Vintage** channel modes. The TUBE/DIODE toggle is gone
(the Tube rectifier is no longer reachable). The Red **V1/V2** toggle is gone: Red always uses the
Red v2 voicing.

## Controls and compatibility

| Parameter | ID | Values | Default |
|---|---|---|---|
| Rectifier Power Amp | `rect_power` | off / on | **on** |
| Rectifier Power Tubes | `rect_power_tubes` | 6L6 / EL34 | **6L6** |
| Rectifier Rect Select (legacy, ignored) | `rect_rectifier` | Silicon Diode / Tube | Silicon Diode |
| Rectifier Power Amp Mode (Rev3.5.1) | `rect_mode` | Modern / Vintage | **Modern** |
| Red Voice (legacy, always v2) | `red_voice` | v1 / v2 | v2 |

* `rect_power`, `rect_power_tubes` and `rect_rectifier` are appended after the PITCH parameters
  (Rev3.5.0); `rect_mode` is appended after them (last). Host indices of all earlier parameters
  are unchanged. They belong to the Rectifier set only.
* `rect_rectifier` and `red_voice` are **kept so old sessions and host automation still load**, but
  they are non-automatable, have no control on the head, and are ignored: the rectifier is always
  the Silicon Diode (a stored Tube choice renders bit-identically to Diode, checked by
  RectPowerTest) and Red always uses the Red v2 voicing.
* **Modern** = no power-amp negative feedback (LDR19 off); **Vintage** = NFB on (LDR19 on). See
  "Modern vs Vintage" below. The schematic's channel LDR table gives RD MDRN / OR MOD and
  RD VINT / OR NORM; one global switch drives all three voices.
* **Session migration**
  * *Rev3.4.1 and older* (no `rect_power` in the state): power section **OFF**. Output is
    bit-identical to Rev3.4.1 (`Tests/rect-rev3.4.1-poweroff.f32`, captured once from 877eca5 with
    `tools/rectpower/capture_poweroff.cpp` + `Tests/PowerOffRender.h`; seven scenarios, max error 0).
    **Exception (intentional change):** a session saved with Red **V1** now renders as Red v2,
    because V1 is no longer reachable. Six of the seven fixture scenarios (all that were already
    v2, plus Orange and the restored 3.4.1 session) stay bit-identical; the Red v1 scenario now
    equals the Red v2 render and differs from Rev3.4.1's v1 (RectPowerTest checks this).
  * *Rev3.5.0* (power section present, no `rect_mode`): `rect_mode` is set to **Vintage**, so the
    session sounds exactly as saved (Rev3.5.0 Diode was the NFB-on Vintage path; verified bit-identical).
    A saved Tube rectifier is ignored (Diode), and a saved Red V1 loads as v2.
  * *Fresh instances:* POWER on, 6L6, **Modern**.
* **Preamp Out** bypasses the power section: POWER on renders the same as POWER off, bit for bit.
  All power switches dim in that case.
* All switches cross-fade over 25 ms, so they are click-free (RectPowerTest, ClickProbe).
* **GUI:** the Rectifier head has six evenly spaced 42 px toggles on a 52 px pitch, with their
  labels: PWR/OFF, EL34/6L6, VINT/MDRN, ON/STBY, 5150/RECT, ORNG/RED, then the pilot lamp. The
  Rev plate is narrower, there is no divider and no branding. Tubes and mode dim while POWER is off;
  all three power switches dim in Preamp Out. The group is hidden on the 5150 faceplate, whose
  layout is unchanged. Screenshots: `/workspace/juicyboi-shots/rev3.5.1/rev3.5.1-*.png`.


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
OR MOD and RD MDRN. LDR20 (R276 ∥ 47K, "more feedback") is ON only in OR CLN. Rev3.5.0 used the
NFB-on (Vintage) path for every voice. Rev3.5.1 exposes both: `rect_mode` Vintage = NFB on,
Modern = NFB off (the NFB-off table already existed as `RectPowerVoicing::nfb = false`).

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
* the 5U4 Child-law drop (table, 512 points) is still in the code for reference, but unused since Rev3.5.1.

Idle node A with the Silicon Diode: **6L6 460 V, EL34 448 V** (the Rev3.5.0 Tube rectifier gave 441 / 419 V; no longer exposed).
Sag feeds back into the power stage: node B sets the screen ratio that indexes the table, and
plates follow it. Sag also reaches the PI / recovery headroom (node C / 422 V).

## Modern vs Vintage (Rev3.5.1)

### What the schematic says
The channel LDR table (page 6) was re-read row by row for RD MDRN against RD VINT (and OR MOD
against OR NORM). **Only two LDRs differ:**

| LDR | Function | Modern | Vintage |
|---|---|---|---|
| LDR19 | power-amp NFB (R276 47K path) | **OFF** | ON |
| LDR7 | across R354 10K in a shunt branch at the tone-stack output (R283 22K → C7 .003µ → R354 10K → ground) | OFF | ON |

LDR20 is OFF in both. All other rows (1–6, 8–10, 14–16) are identical.

* **LDR19 is modelled:** Modern has no NFB.
* **LDR7 is NOT modelled.** The shunt branch loads the tone-stack output, so its effect depends on the
  source impedance of the tone-stack wiper, and the existing tone stack is a solved, unloaded
  network. The scan topology of that branch is also ambiguous. My estimate is about 1–2 dB of treble
  difference at most. It is documented here instead of guessed. Modern therefore differs from Vintage
  by the NFB only.

### Drive matching
With no NFB the open-loop gain is 21.9 (6L6) / 49.75 (EL34) against closed-loop 7.32 / 9.01.
At the same `drive`, Modern would be about 3× louder and clip much earlier. The drive is therefore
matched automatically: `driveModern = driveVintage × closedGain(6L6) / openGain(6L6)` = **2.34**.
Modern then has the same small-signal level and the same clip point (in input volts) as Vintage,
with no new free constant (`RectPowerVoicing{ driveVintage = 7, driveModern = 0 (auto), makeup = 1 }`).
The output normalisation uses each mode's own gain and drive. For EL34 the 6L6 table's
normalisation is kept for both modes, as before.

### Output impedance and the 4x12 load
Removing the NFB loses the damping of the speaker resonance:

| | Zo | 4x12 bump at 106 Hz |
|---|---|---|
| 6L6 Modern | 64.3 Ω | +11.2 dB |
| 6L6 Vintage | 21.5 Ω | +8.3 dB |
| EL34 Modern | 42.9 Ω | +10.3 dB |
| EL34 Vintage | 7.8 Ω | +5 dB |

(Rev3.4.1 / POWER off: +3 dB.) All four tables are built in `prepare()` (about 75–95 ms each, ≈ 0.3 s
on the message thread) and blended by weight, so the switches stay cross-faded and click-free.

## Voicing
* `makeup = 1`: the small-signal mid-band gain is unity.
* `driveVintage = 7`: PI-input volts per unit of recovery output; it stands in for the real amp's
  Master / FX-loop setting, which the schematic does not fix. Drive sweep 5–16 (Rev3.5.0): 5–6 is
  nearly clean, ≥ 8 closes the palm-mute gaps; 7 gives light compression with open gaps.
* `driveModern` is derived (above). A free Modern drive was tried at 2.34, 3.5, 5 and 7: because
  the output normalisation divides by the drive, a larger drive lowers the peak level a lot (7 gave
  a 0.178 peak), so matching the clip point was the only choice that needed no extra constant.

## Measurements (Red v2 Gain 7, 48 kHz; `juicyboi_rectpowerprobe <dir> 0 1`, `tools/tone/metrics.py`, `tools/rectpower/sagmetrics.py`)

POWER off is bit-identical to Rev3.4.1, so the "Rev3.4.1 / off" column is also POWER off.
**Vintage is bit-identical to Rev3.5.0 Diode** (verified with `cmp`).

| metric | Rev3.4.1 / off | Vintage 6L6 (= 3.5.0 Diode) | **Modern 6L6** | Vintage EL34 | Modern EL34 |
|---|---|---|---|---|---|
| level dBFS | −14.81 | −12.65 | −12.16 | −12.72 | −10.37 |
| LF 60–150 Hz dB | −18.69 | −15.25 | −14.36 | −15.91 | −12.96 |
| LF 60–150 re total dB | −3.88 | −2.61 | −2.20 | −3.19 | −2.59 |
| bite 1.5–4k re total dB | −17.40 | −19.93 | **−21.29** | −18.22 | −21.09 |
| bite 1.5–4k absolute dB | −32.22 | −32.58 | **−33.45** | −30.95 | −31.46 |
| fizz 6–10k re total dB | −32.03 | −34.10 | −34.67 | −32.59 | −33.91 |
| attack to 90 % ms | 3.80 | 3.64 | 3.24 | 3.60 | 2.96 |
| palm gap re peak dB | −6.45 | −5.40 | −4.83 | −5.00 | −2.35 |
| LF punch (peak/sustain) dB | 3.16 | 4.20 | 4.70 | 3.60 | 4.27 |
| LF tail −40 dB ms | 25.9 | 21.9 | **34.3** | 24.9 | 29.3 |
| crest dB | 8.25 | 5.79 | 5.57 | 5.99 | 3.74 |
| open-E bloom (sag) dB | −0.19 | −0.18 | −0.06 | −0.16 | −0.33 |
| chug hit dBFS | −9.10 | −7.65 | −7.70 | −8.00 | −7.72 |
| LF hit dBFS | −13.94 | −10.07 | −8.88 | −10.98 | −7.68 |
| riff droop dB | 0 | −0.021 | −0.012 | −0.020 | −0.019 |
| chord sag dB | −0.78 | −0.45 | −0.26 | −0.72 | −0.41 |
| sub < 45 Hz re total dB | −11.1 | −26.4 | −25.5 | −25.1 | −20.8 |
| supply sag, node A (riff) | — | 32 V | 34 V | 20 V | 29 V |
| signal peak (ceiling 0.966) | 0.470 | 0.454 | 0.468 | 0.461 | 0.491 |

CPU (Linux box, Red v2, 48 kHz, 128-sample blocks): off 17.0 %, Modern 6L6 16.6 %, Vintage 6L6 16.5 %,
Modern EL34 16.5 %, Vintage EL34 16.3 % of real time. The four-table blend is not measurable
against run-to-run noise on this box (the numbers are within ±0.5 points). Not measured on the
Intel Mac Mini.

### Does Modern restore the 1.5–4 kHz bite? **No.**
* Modern 6L6 bite is **lower**: −21.29 dB re total (Vintage −19.93) and −33.45 dB absolute
  (Vintage −32.58, Rev3.4.1 −32.22), about 0.9 dB below Vintage and 1.2 dB below Rev3.4.1.
* EL34 Modern has more absolute bite than 6L6 (−31.46 dB, 0.76 dB above Rev3.4.1) but its
  relative bite is lower than EL34 Vintage (−21.09 against −18.22 dB).
* Cause: without NFB, Zo rises from 21.5 to 64.3 Ω (6L6), so the 4x12 bump grows from +8.3 to
  +11.2 dB at 106 Hz and the low end takes a bigger share of the total.
* What Modern does give: more low end (+0.9 dB at 60–150 Hz over Vintage, +4.3 dB over Rev3.4.1,
  and LF hit +1.2 dB over Vintage), more compression (crest 5.57 dB), faster attack, a looser
  open-E bloom, and fewer palm-mute gaps. A longer tail is the price: **34 ms against 22 ms**
  (6L6), the lost damping of the speaker resonance. EL34 Modern is about 2.3 dB louder than 6L6
  Modern, with a crest of only 3.7 dB.
* Raising bite would need either a datasheet HF term for the V30 voice coil (Celestion does not
  publish one for guitar speakers) or a non-physical EQ. Neither was added. LDR7, which is the
  one other Modern/Vintage difference and sits on the tone stack, might change the treble by
  about 1–2 dB, but its direction is not established from the scan, so it was not applied.

## Not modelled (caveats)
* **LDR7** (Modern / Vintage tone-stack shunt), described above.
* SPONGY/BOLD primary switch, blocking distortion / bias shift, the C81 31 Hz NFB shelf, and the
  PI HF caps (C1/C2 120p, C3 75p).
* Orange Presence (C52 .1µ + 26K) and LDR20 "more feedback" (OR CLN).
* The Tube rectifier is no longer reachable (the supply code remains in the source, unused).
* A single `rect_mode` switch drives all voices (Orange Normal/Modern, Red Vintage/Modern).
* Red V1 is no longer reachable; old V1 sessions load as v2. `Tests/rect-rev3.4.1-poweroff.f32`
  still contains the V1 scenario as captured; it is checked against the v2 render instead.
* Preamp-cascade B+ does not follow the sag; only the recovery / PI headroom follows node C.
* Ripple, mains frequency (fixed at 60 Hz) and transformer regulation are folded into R_eq.
* The drive is a voicing constant, not a schematic value.
* Switching Modern/Vintage changes the output level by the amounts in the table (about +0.5 dB
  6L6, +2.3 dB EL34) as well as the tone.

## Tests and tools
* `Tests/RectPowerTest.cpp` (in `juicyboi_smoketest`) covers:
  * parameter order, defaults (Modern, Diode) and non-automatable legacy parameters;
  * the power-off fixture, three ways: with the legacy-v1 test hook all seven scenarios equal the fixture;
    as shipped, every scenario except Red v1 equals it; Red v1 renders as Red v2;
  * Rev3.4.1 session → OFF; Rev3.5.1 sessions restore as saved; a synthesised Rev3.5.0 state
    loads as Vintage;
  * Preamp Out bypass (Red and Orange);
  * Modern ≠ Vintage, Modern Zo > 2× Vintage Zo;
  * diode idles at 460 V and sags; a stored Tube rectifier is ignored;
  * hot input at max settings staying ≤ 0.966 over tube × voice × mode;
  * click-free `rect_power`, `rect_power_tubes` and `rect_mode` toggles;
  * 256 vs 64 block invariance.
* `JuicyboiAudioProcessor::legacyRedVoice` is a **test hook only** (set at the start of the
  smoke test) that lets the older Red v1 fixture tests keep exercising v1; it is off in the plugin.
* `EditorTest`: no `red_voice` control on the head; the six toggles are the same width, within
  1 px of an even pitch, right of the Rev plate and left of the knobs; dimming; hidden on the 5150.
* `juicyboi_rectpowerprobe <outdir> <modern-drive|0=auto> <makeup> [gain voice channel cab]` renders
  off / mod / vint / el34mod / el34vint and prints the supply readout. `juicyboi_rectpowerprobe cpu`
  measures CPU. `FullRender` has rp7/rp9/rv1/org × off/mod/vint configs.
* `tools/rectpower/rectpower_dump.cpp` prints tables and equilibria; `tools/rectpower/sagmetrics.py`
  gives the hit, droop and sag metrics.
* ClickProbe (`juicyboi_clickprobe all`): OK (0 flagged), 0 allocations in processBlock. It runs
  with the default (POWER off in its configs) state; the power switches are covered by
  RectPowerTest's click-free toggle tests.
