# Rev3.6.0: back to the Rev2.4 amp tone

Cory on Rev3.5.1: "It still sounds fuzzy and like neck pickup breakup." He wants
"the original aggressive hi gain tone we were close to when we originally copied the
Dual Rectifier Rev E schematic". That tone is Rev2.2 to Rev2.4, Nov 21-22 2026 (Red v2
"very close" on Nov 22; Rev2.3/2.4 added the approved low end, chug and gain, and
Rev2.4 rebuilt the 5150). Reference commit: **Rev2.4 = b49d7e0** (tag `rev2.4`);
earlier reference Rev2.2 = 4f60c1e.

## What changed between Rev2.4 and Rev3.5.1 in the amp path

| Build | Amp change | Effect |
|---|---|---|
| Rev3 (926ef71) | every preamp tube's static curve replaced by a solved 12AX7 stage (Koren plate, grid current, coupling-cap bias shift) | fewer upper harmonics: earlier A/B showed the Rev2.4 curves had +1.7 dB bite and +3 dB fizz |
| Rev3.4.0 / 3.4.1 | 5150: V1A cathode give-back 0.2, power bias -0.40 -> -0.20, zOpen 24 -> 86 -> 47 ohm | more 4x12 bump after the distortion; bite lower re total |
| Rev3.5 / 3.5.1 | Rectifier power section, default ON (6L6, Modern) | +3.4 dB 60-150 Hz, sub-45 Hz -11 dB, crest -2 dB, longer LF tail: low-end bloom |

Nothing else between Rev2.4 and Rev3.5.1 changed the amp signal path (diffed:
ToneStack, SoftClip, SpeakerLoad, Filters, DiodeClipper, Lead Presence / Resonance and
the Red v2 / Orange voicings are unchanged apart from the added triode fields).

## What Rev3.6 restores (the default path, no switch)

* **Rectifier (Red v2, Orange) and 5150 (Lead, Rhythm):** the Rev2.4 static
  triode curves (`shape::triode`, the same gain/bias/hardness/makeup per stage) run
  again. `ChannelVoicing::solvedTriodes` / `Voicing5150::solvedTriodes` default to
  `false`; `true` brings back the Rev3-3.5.1 solved stages for tests and tools only
  (TriodeTune, A/B). There is no user-facing switch.
* **5150 power section and load:** power bias back to -0.40 and zOpen back to 24 ohm
  (Rev2.4 values). The V1A give-back only acted on the solved stages, so it is moot.
* **Red v2 4x12 bump (Rev2.3)** runs as in Rev2.4.
* **Input Cal:** default 5 = 0 dB, exactly Rev2.4's Input default, and both amps hear
  the same trimmed guitar as Rev2.4 did at default. Not changed.

## What is kept from Rev3.x

GUI (brushed metal, hex grille, metal badge, six-toggle Rectifier head), TUNE, PITCH,
Boost (Rev3.1 component-level tone/level), GEQ-7 (Rev3.2 circuit), GATE, cab IR + HPF/LPF,
per-amp settings, Preamp Out, the 5150 output ceiling, adaptive oversampling (4x at
44.1/48 kHz as in Rev2.4, 2x at 88.2/96, 1x at 176.4/192), amp/cascade skipping and the
real-time safety work. Plugin name / ID stay `juicyboi Rev3` / `Jcb3`, so settings
carry over.

**Power section:** default OFF. The PWR / EL34-6L6 / VINT-MDRN toggles stay. When ON it
replaces the Red v2 bump with its own 4x12 load (`out += wP * (pw - out)`, where `pw`
comes from the recovery output before the bump), so the low end is never counted
twice. Turning it on brings back the Rev3.5-style bloom (60-150 Hz +3.4 dB, centroid
about 280 Hz instead of 436 Hz on Red v2 Gain 7), which is why it is off.

**Output ceiling:** transparent (bit-identical) at or below 0.70 (-3.1 dBFS). The
Rev2.4 tone at default Input Cal peaks between -6.4 and -8.8 dBFS on the test riffs,
so it never engages at normal levels; it only catches Presence/Resonance-extreme or
very hot input peaks before the interface clips.

## Old sessions

* Any session saved before Rev3.6 (no `jb_tone_revision` in the state, including the
  Standalone's own saved state) loads with **POWER off**: Rev3.5.x defaulted it ON, and
  leaving it on would keep the bloom Cory is trying to lose. Tubes and VINT/MDRN load as
  saved, so turning PWR back on restores the saved power setting. Rev3.6 states store
  `jb_tone_revision = 36` and restore POWER as saved.
* Every knob loads as saved, but the amp now sounds like Rev2.4, not Rev3.5.1. This is
  an intentional tone change, so these sessions are not bit-identical to 3.5.1.
* Red v1 sessions keep loading as Red v2 (Rev3.5.1).

## Verification

`juicyboi_fullrender` (Tests/FullRender.cpp) at the Rev2.4 commit (worktree on b49d7e0,
same FullRender.cpp) and at Rev3.6, 48 kHz, 256-sample blocks, cab off, full default
chain with only the amp and gain set: palm-muted E chugs, D gallop + held chord, open
low E, E4-E5 lead lick. Metrics: `tools/tone/rev36_bands.py <cfg> Rev2.4=<dir> Rev3.6=<dir>
Rev3.5.1=<dir>`; bands are absolute dBFS RMS over all four signals.

**Waveform null vs Rev2.4** (max sample difference, all four signals):

| Config | 48 kHz | 44.1 kHz | 48 kHz random 1-512 blocks, stereo in |
|---|---|---|---|
| Red v2 Gain 7 | 3.2e-6 (-110 dBFS) | 2.5e-6 | 3.2e-6 |
| Red v2 Gain 9 | 3.2e-6 | | |
| Orange Gain 7 / 9 | 3.5e-6 / 3.3e-6 | 2.9e-6 | 3.5e-6 |
| 5150 Lead Pre 7 / 9 | 4.5e-7 / 4.1e-7 | 3.8e-7 | 4.5e-7 |
| 5150 Rhythm Pre 7 | 0 | 0 | 0 |

The few-ULP residue is float summation order in the Rev3 restructured loops
(about -110 dBFS, inaudible). At 96 kHz Rev3.6 oversamples 2x where Rev2.4 ran 4x, so the
waveforms are offset by the different filter latency; every band is still within 0.01 dB
and the centroid within 1 Hz.

**Band table (dBFS; Rev3.6 is identical to Rev2.4 to 0.01 dB in every row):**

| | Red v2 G7: 2.4 / 3.6 / 3.5.1 | Red v2 G9: 2.4 / 3.6 / 3.5.1 | Lead P7: 2.4 / 3.6 / 3.5.1 | Lead P9: 2.4 / 3.6 / 3.5.1 |
|---|---|---|---|---|
| total | -15.27 / -15.27 / -13.32 | -14.81 / -14.81 / -13.01 | -15.47 / -15.47 / -15.38 | -14.68 / -14.68 / -14.67 |
| <45 Hz | -27.88 / -27.88 / -39.27 | -27.46 / -27.46 / -38.32 | -30.59 / -30.59 / -35.21 | -30.45 / -30.45 / -33.75 |
| 60-150 | -19.22 / -19.22 / -15.81 | -18.65 / -18.65 / -14.96 | -19.14 / -19.14 / -18.43 | -17.54 / -17.54 / -17.03 |
| 150-500 | -21.09 / -21.09 / -20.15 | -20.78 / -20.78 / -20.74 | -21.66 / -21.66 / -21.59 | -21.33 / -21.33 / -21.58 |
| 500-1.5k | -25.98 / -25.98 / -26.15 | -25.44 / -25.44 / -26.10 | -24.65 / -24.65 / -25.77 | -25.07 / -25.07 / -26.28 |
| 1.5-4k | -27.92 / -27.92 / -28.14 | -27.68 / -27.68 / -28.45 | -28.88 / -28.88 / -30.40 | -30.03 / -30.03 / -31.43 |
| 4-6k | -36.06 / -36.06 / -36.10 | -35.74 / -35.74 / -36.25 | -37.52 / -37.52 / -40.03 | -38.84 / -38.84 / -41.14 |
| 6-10k | -39.85 / -39.85 / -39.77 | -39.34 / -39.34 / -39.40 | -40.39 / -40.39 / -43.73 | -41.35 / -41.35 / -44.70 |
| centroid Hz | 436 / 436 / 304 | 430 / 430 / 284 | 424 / 424 / 316 | 325 / 325 / 254 |
| lick centroid Hz | 1600 / 1600 / 1571 | 1568 / 1568 / 1499 | 1350 / 1350 / 1230 | 1155 / 1155 / 1068 |
| crest dB | 7.51 / 7.51 / 5.57 | 7.02 / 7.02 / 5.05 | 6.92 / 6.92 / 6.07 | 5.99 / 5.99 / 5.68 |
| attack ms | 3.71 / 3.71 / 3.24 | 3.49 / 3.49 / 3.57 | 33.0 / 33.0 / 15.2 | 7.5 / 7.5 / 15.8 |
| LF tail -40 dB ms | 20.4 / 20.4 / 34.3 | 26.2 / 26.2 / 39.9 | 20.7 / 20.7 / 24.2 | 28.9 / 28.9 / 31.7 |

(Rev3.5.1 Red v2 is its fresh-instance default, power section ON. With power off,
Rev3.5.1 Red v2 G7 differs from Rev2.4 mainly by the solved triodes.)

What that means: on the Rectifier, Rev3.5.1 put +3.4 to +3.7 dB into 60-150 Hz, cut the
sub-45 Hz region by 11 dB, squashed the crest by 2 dB and let the low end ring 14 ms
longer, which pulled the centroid from 436 to 304 Hz (the "neck pickup" darkness). On the
5150, Rev3.5.1 was 1.1-1.5 dB down in 500 Hz-4 kHz and 2.3-3.4 dB down above 4 kHz
(the solved stages' missing upper harmonics), so it read as fuzzy and dull. Rev3.6 puts
both back exactly where Rev2.4 was. Orange G7 and Rhythm Pre 7 also match Rev2.4 to 0.01 dB.

## Tests

* `PreampModelTest` (legacyRegression): Boost-off Rectifier renders (Red v1 via the
  legacy hook, Red v2, Orange) null against `rect-rev2.3.f32` (= Rev2.4 Rectifier,
  max error 2.9e-6); boosted configs within 0.17 dB of Rev2.4 (Rev3.1 Boost stage kept).
* `ResonanceTest` section 7: 5150 defaults null vs `lead-rev2.4.f32`, Red v2 vs
  `lead-rev2.3.f32`; Boost/EQ configs within 1.5 dB of Rev2.4.
* `PerAmpTest`: Rev2.3 sessions render as Rev2.3 did (Boost/EQ off: null).
* `RectPowerTest`: defaults OFF/6L6/Modern; power-off scenarios null vs
  `rect-rev2.4-poweroff.f32` (captured ONCE from b49d7e0 with
  `tools/rectpower/capture_poweroff.cpp`; Boost scenario within 1 dB, Boost + GEQ-7
  within 2 dB, the Rev3.1/3.2 circuits being kept); pre-3.6 sessions load OFF with
  tubes/mode kept; Rev3.6 states round-trip POWER; the power checks switch POWER on
  explicitly.
* `PitchShiftTest` section 3: PITCH off is bit-identical to `rev3.6-bypass.f32`
  (captured ONCE from the Rev3.6 build after the Rev2.4 nulls above passed).
* `Amp5150Test`: the Resonance-0 bump is +5.4 dB again (zOpen 24 ohm).
* `SmokeTest` accepts `JB_ONLY=legacy,perAmp,...` to run a subset while developing.

Do not regenerate the Rev2.4 fixtures from feature code to bless a failure.

## Smoketest, ClickProbe, RealtimeTest (Linux x86-64, Release)

* `juicyboi_smoketest`: **ALL OK** (includes RealtimeTest: block-size invariance 0 diff on
  5150 / 5150+PITCH / Red v2, ceiling bit-transparent at |x| <= 0.70, amp skipping
  bit-identical, oversampling 4x/2x/1x, 96/192 kHz level within 0.02 dB of 48 kHz).
* `juicyboi_clickprobe all`: every render at 32/64/128/256/random blocks equals the
  512-block render (max diff 0) at 44.1/48/96 kHz for all 12 configurations; 0 heap
  allocations in processBlock; no sample over 0 dBFS (5150 Pre/Presence 10 peaks 0.961).
  CPU at 48 kHz / 128 samples: Red v2 mean 4.0 %, p99.9 5.5 %; 5150 Lead mean 5.3-5.4 %,
  p99.9 6.8-7.6 % of the block period (the static curves are cheaper than the solved stages).
  The raw third-difference transient counts are of the same order as the Rev3.3.x build
  (they flag pick attacks out of silence); the Rectifier's largest ratio is higher than
  with the solved stages because the Rev2.4 curves have a sharper pick edge, which is
  part of the Rev2.4 sound (Rev3.6 nulls against Rev2.4 there).
