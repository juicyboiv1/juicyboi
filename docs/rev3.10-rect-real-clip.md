# Rev3.10.0 — Real-Clipping Fix for Red v2 & Physical OD-808 Calibration

**Branch:** `feature/rev3.10-rect-real-clip`  
**Tag:** `rev3.10.0`  
**Reference hardware:** Real Multi-Watt 3-Channel Triple Rectifier preamp out (CH 3 Modern, 150 W, Gain ~3:30, Bass ~1:30, Mid ~11:30, Treble ~12:30–1:00, Presence ~9:30, Effects Send) and real Maxon OD808 (Drive 0, Tone 12:00, Balance 100%) reamped with the same 96 kHz dry DI (`raw_di_riff.wav`, clean matched window DI 0.0–7.5 s).

## Summary of Changes

1. **`RecoveryStage` symmetry & unconditional output DC blocker (`Source/dsp/RecoveryStage.h`, `ChannelVoice.h`, `PluginProcessor.cpp`):**
   - Added an optional unconditional output DC blocker (`outDcHz = 12.0 Hz` on Red v2; `0.0` by default so Orange, the 5150-inspired amp, and pre-3.10 fixtures remain bit-identical). Previously, Preamp Out bypassed `rectPostHp` and leaked a `-30.9%` DC/RMS offset alongside a hard `+0.27` positive rail wall (`-9.2 dB` peak asymmetry).
   - Configured Red v2 Preamp Out recovery as a clean FX-send buffer (`preampOutRecoveryDrive = 0.0f`, smoothly crossfaded with `preampOutMixOs`) and softened Full-Amp recovery (`drive = 1.2f, bias = 0.04f, positive = 1.03f, negative = 1.00f, outGain = 1.0f`) so Full-Amp asymmetry stays within `±1.0 dB`.
2. **Red v2 V2A / V2B gain re-staging (`Source/dsp/ChannelVoice.h` `redV2Rev310()`):**
   - **V1A (`stages[0]`) and low-end high-passes (`inputTight` 65 Hz, V2B 150 Hz HP) are untouched.**
   - Re-staged V2A (`gain 11.781 -> 7.5`, `bias 0.30 -> 0.24`, `posHardness 2.1 -> 1.8`) and V2B (`gain 9.649 -> 3.2`, `bias 0.35 -> 0.26`, `posHardness 2.2 -> 1.7`), with cascade `makeup 0.49 -> 0.62`. This eliminates V2B's 63.7%-rail-pinned square-wave collapse (down to 21.1%) and opens 20 ms dynamic spread from `1.93 dB` to `4.79 dB` while preserving 1–4 kHz bite and tight palm-mute decay.
3. **OD-808 Level 10 calibration (`Source/dsp/Od808Stage.h/.cpp`):**
   - Calibrated `Od808Stage::makeup` from `4.7643` (+13.56 dB artificial makeup) to `1.0` so `Drive 0 / Tone 5 / Level 10` (`wiper = 1.0`) matches the real physical Maxon OD808 circuit at Balance 100% (1N914 antiparallel clipper + 723 Hz post-LP + active tone + emitter-follower buffer). SD-1 is untouched.
4. **Version & regression tests:**
   - Bumped CMake version `3.9.0 -> 3.10.0`.
   - Added `Tests/Rev310Test.cpp` (13 checks: Preamp Out DC offset, Preamp Out & Full Amp symmetry, 20 ms dynamic spread, Orange & 5150-inspired amp bit-identity with Boost OFF, calibrated OD-808 physical ceiling, click-free Full Amp <-> Preamp Out switching).

## Measured Results (DI 0.0–7.5 s, 96 kHz, Red v2 CH 3 Modern knobs, Preamp Out)

### Boost OFF

| Signal | RMS (dBFS) | Peak (dBFS) | Crest (dB) | Peak Asym (dB) | DC / RMS | 20 ms Spread (dB) | 1–4 kHz Share (dB) | 4–12 kHz Share (dB) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| **Real Triple Rectifier** | −21.55 | −12.09 | 9.47 | +0.12 | 0.000 | 5.19 | −9.11 | −15.70 |
| **juicyboi v3.9.0** | −16.27 | −8.21 | 8.07 | −9.19 | −0.309 | 1.93 | −5.57 | −14.74 |
| **juicyboi v3.10.0** | **−15.73** | **−7.56** | **8.17** | **+0.07** | **0.000** | **4.79** | **−5.37** | **−16.46** |
| *juicyboi v3.10.0 (Full Amp, PWR off)* | *−14.84* | *−7.55* | *7.29* | *−0.59* | *0.000* | *4.03* | *−6.21* | *−17.80* |

### Boost ON (OD-808: Drive 0, Tone 5, Level 10)

| Signal | RMS (dBFS) | Peak (dBFS) | Crest (dB) | Peak Asym (dB) | DC / RMS | 20 ms Spread (dB) | 1–4 kHz Share (dB) | 4–12 kHz Share (dB) |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| **Real Triple Rectifier + OD808** | −24.09 | −14.04 | 10.05 | +0.84 | 0.000 | 4.97 | −8.37 | −14.48 |
| **juicyboi v3.9.0 + OD-808** | −15.72 | −8.08 | 7.64 | −9.32 | −0.295 | 1.27 | −5.22 | −13.52 |
| **juicyboi v3.10.0 + OD-808** | **−14.69** | **−7.57** | **7.13** | **−0.15** | **0.000** | **1.92** | **−4.83** | **−14.18** |
| *juicyboi v3.10.0 + OD-808 (Full Amp, PWR off)* | *−14.05* | *−7.77* | *6.27* | *−0.15* | *0.000* | *1.16* | *−5.53* | *−15.48* |

## Verification
- `juicyboi_smoketest`: **ALL OK** (0 failures across all suites including `Rev310Test`, `Rev39Test`, `PedalToneTest`, `PreampOutTest`, `RectPowerTest`, `Amp5150Test`, `RealtimeTest`).
- `juicyboi_clickprobe`: **OK (0 flagged)**.
