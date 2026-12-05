# "Fuzzy, neck-pickup" report (Rev3.4.1)

Cory's report on Rev3.4.0 (102e85a): "everything sounds a bit fuzzy now and like I'm on
my neck pickup. The distortion is generally just less aggressive overall. On both amps."

## Method

`juicyboi_fullrender` (Tests/FullRender.cpp) renders the full default chain (only the amp
and gain set) for palm-muted E chugs, a D gallop with a held chord, an open low E and a
single-note lick (E4-E5). It runs at any sample rate and block size (including random
variable blocks), with mono or stereo input, and it can save a session's state in one build
and restore it in another. It builds against every tree back to Rev2.4.

Builds compared: Rev2.4 (b49d7e0), Rev3 (926ef71), v3.2.2 (297dbd4), Rev3.3.4 (38e92bc),
Rev3.4.0 (102e85a) and Rev3.4.1.

## Findings

### Shared causes checked (none found)

| Suspect | Result |
|---|---|
| Adaptive oversampling (3.3.4) | 44.1 and 48 kHz still run 4x: Rectifier output is **bit-identical** to v3.2.2 (max diff 0). At 88.2/96 kHz (now 2x) the spectrum is within 0.01 dB below 10 kHz and 0.06 dB above (the half-band chain and latency differ, so not bit-identical). |
| PITCH pedal off | Bit-identical, including with every PITCH knob and mode changed (PitchShiftTest). |
| Block size / input layout | 64, 128, 256, 1024 and random 1-512 sample blocks, mono and stereo input: Rectifier bit-identical to v3.2.2. |
| Restored state | A v3.2.2 session restored into Rev3.4.0 renders identically (the 18 PITCH parameters load at their defaults with the pedal off; no ID or index shift). |
| 5150 output ceiling | 5150 output only; the Rectifier path never passes through it. |
| Amp skipping / wake from rest, tuner timer | No effect on the rendered audio (bit-identical). |
| Cab section | Unchanged since v3.2.2 (HPF 20 Hz / LPF 20 kHz = true bypass). |

**`git bisect` result (69cc37f..102e85a):** Rev3.3.4 (38e92bc) is bit-identical to v3.2.2
for both amps (max diff 0 on every render). The only audio change in the Rev3.3 series is
**102e85a (Rev3.4.0), and only on the 5150**. The Rectifier has not changed since Rev3.

### Root cause on the 5150: the Rev3.4.0 zOpen 86 ohm 4x12 bump

Rev3.4.0 made three changes. Each was isolated with `tools/tone/explore5150.cpp` (Lead,
Pre 7). Only `zOpen` darkens the amp:

| Change alone | bite 1.5-4 kHz re total | 6-10 kHz re total | 60-150 Hz abs |
|---|---|---|---|
| zOpen 24 -> 86 ohm | **-2.7 dB** | **-2.7 dB** | +3.7 dB |
| V1A give-back 0.8 -> 0.2 | +1.4 dB | +1.4 dB | -0.8 dB |
| Power bias -0.40 -> -0.20 | -0.1 dB | +0.2 dB | -0.9 dB |

At 86 ohm the closed-loop output impedance at Resonance 0 is 28.7 ohm (damping factor
about 0.2, which is what an amp with no feedback would have). The 4x12 resonance comes out
**+10.2 dB at 100 Hz** (Q 3). The 100 Hz boom covers the pick attack: absolute bite stays
the same, but the balance moves into the low end.

### Rev3.4.1 change

| Constant | Rev3.4.0 | **Rev3.4.1** | Justification |
|---|---|---|---|
| `zOpen` | 86 ohm | **47 ohm** | 4x 6L6GC: rp about 22.5 k (datasheet, class A1). With both push-pull halves conducting (rp/2 per side) that is 22.5 k plate-to-plate, reflected through Raa 1.9 k : 4 ohm = **47 ohm**. The speaker-resonance ripple sits in that region; 86 ohm was near the one-side class-B end of the range in docs/tone-tight.md. |

V1A give-back 0.2 and power bias -0.20 stay as they are. So do the click fix, the
adaptive oversampling and the performance work.

Closed loop at Resonance 0: 15.7 ohm. The 4x12 bump is **+7.8 dB** re 1 kHz (Rev3.4.0:
+10.0; Rev3.3.3: +5.4). Resonance 10 adds +3.1 dB on top.

## Plugin renders, 48 kHz (44.1 kHz within 0.02 dB)

Absolute dBFS, cab off, chugs + gallop + open E + lick.

### 5150 Lead, Pre 7

| Band | v3.2.2 / 3.3.4 | Rev3.4.0 | **Rev3.4.1** |
|---|---|---|---|
| level | -15.47 | -14.28 | **-15.38** |
| sub < 45 Hz | -28.45 | -35.19 | **-35.21** (-6.8 dB vs 3.3.4) |
| 60-150 Hz | -18.91 | -16.74 | **-18.43** (+0.5 dB vs 3.3.4) |
| 200-500 Hz | -25.09 | -25.03 | -25.21 |
| 1.5-4 kHz | -29.68 | -30.39 | -30.40 |
| 2-6 kHz | -31.68 | -32.45 | -32.45 |
| 6-10 kHz | -43.09 | -43.73 | -43.73 |
| bite re level | -14.21 | -16.11 | **-15.02** |
| spectral centroid | 363 Hz | 269 Hz | **317 Hz** |

On the riffs alone (no lick), 1.5-4 kHz is the same in every build (-36.05 / -36.15 /
-36.16), and Rev3.4.1 has the most 60-150 Hz above Rev3.3.4 without the boom.

The single-note lick is about 1 dB quieter and 0.8 dB lower in bite than 3.3.4 in both
Rev3.4 builds. That comes from V1A give-back 0.2, which feeds less 100-600 Hz into V1B.

### 5150 Lead, Pre 9

| Band | v3.2.2 | Rev3.4.0 | **Rev3.4.1** |
|---|---|---|---|
| 60-150 Hz | -17.55 | -15.32 | **-17.03** (+0.5 dB) |
| sub < 45 Hz | -27.52 | -33.73 | **-33.75** |
| centroid | 288 Hz | 217 Hz | **255 Hz** |

### Dynamics (explorer, Lead Pre 7: Rev3.3.3 / Rev3.4.0 / Rev3.4.1)

| Metric | Rev3.3.3 | Rev3.4.0 | Rev3.4.1 |
|---|---|---|---|
| attack to 90 % | 18.0 ms | 15.0 ms | 14.9 ms |
| palm gap re peak | -6.6 dB | -6.5 dB | -6.2 dB |
| LF tail -40 dB | 25.6 ms | 26.5 ms | **23.9 ms** |
| LF punch | 1.78 dB | 2.28 dB | 2.06 dB |

At Pre 9 the attack is 18.5 / 15.5 / 15.5 ms. At Crunch 8 the 60-150 Hz band is
-16.6 / -13.9 / -15.6 dB.

### Rectifier

The Rectifier is bit-identical across v3.2.2, Rev3.3.4, Rev3.4.0 and Rev3.4.1 (max diff 0
at 44.1 and 48 kHz and at every block size tested). It still has its pre-3.3 sound.

Compared with Rev2.4, the Rev3 solved stages changed Red v2 Gain 7 as follows:
- sub-45 Hz +2.1 dB re total and 60-150 Hz -1.3 dB;
- LF tail 20.4 -> 25.9 ms and palm gap -7.4 -> -6.5 dB;
- at Gain 9, bite -1.1 dB re total.

The same cathode give-back (0.8 on V1A) is the likely cause. A Red v2 V1A retune would be a
deliberate Rectifier change. It is not in this release.

## Remaining gap vs Rev2.4 (not changed here)

The Rev3 solved triode stages make fewer upper harmonics than the Rev2.4 static curves.
Swapping them back (explorer `behavioural`) gives +1.7 dB absolute bite and +3 dB fizz at
the same settings. The loss is spread across all six stages; no single stage causes it.
Closing that gap means retuning the Rev3 triode drive staging. That is a separate project.

## Things to check on the player's side

- Scarlett **INST** on for the guitar input. With INST off, the line input loads the
  pickups and takes the top end off: that sounds like a dull neck pickup on every amp.
  Also turn Air mode off for A/B tests, and check the input gain.
- The PITCH LED off on **both** amps. The pedal is per amp, so check it after switching.
- Cab HPF 20 Hz and LPF 20 kHz, and the same IR loaded on both amps.
- The build blocks' cleanup removes every `juicyboi*` plug-in and app, including Rev1 and
  Rev2. If the reference was Rev2, it was the Rev2.4 voicing, not v3.2.2.

## Reproduce

| Step | Command |
|---|---|
| Render | `juicyboi_fullrender <dir> 48000 256 0` (add `- 2 1` for stereo input and variable blocks) |
| Restore a state from another build | `juicyboi_fullrender <dir> 48000 256 0 <dirWithStates>` |
| Explorer | `explore5150 <dir> zopen=47 pre=7` (docs/tone-tight.md) |
| Tests | `juicyboi_smoketest`: ResonanceTest (lead-rev3.4.1.f32), PitchShiftTest (rev3.4.1-bypass.f32), Amp5150Test (bump +7.8 dB, below +9 dB) |
