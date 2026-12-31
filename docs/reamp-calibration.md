# Level-Calibrated Reamp Protocol

Before tuning any juicyboi amp or overdrive model against a real hardware amp or pedal, calibrate the reamp chain level so the hardware receives the **exact peak voltage ($V_{pp}$)** that a real guitar pickup delivers to its input jack.

## Why This Matters

In `v3.10.0`, juicyboi's Rectifier Red v2 and OD-808 were calibrated against a Triple Rectifier reamp routed through a passive Radial ProAV1 wired backwards with no level calibration. Because the reamp path attenuated the signal below real guitar pickup level, the hardware amp was underdriven — causing `v3.10.0` to cut ~18 dB of V2A/V2B/Recovery drive and −13.56 dB of OD-808 push.

## Step-by-Step Calibration

1. **Measure the real guitar DI peak:**
   - Record a short open-chord and hard palm-mute pass directly into the interface Hi-Z input (e.g., Focusrite Scarlett instrument input) with typical tracking gain (peaks around −6 to −1 dBFS).
   - Measure the real guitar's actual peak-to-peak voltage ($V_{pp}$) at the guitar jack using a high-impedance oscilloscope probe (10 MΩ) or true-RMS AC voltmeter on a steady struck note (typical passive humbucker: **0.4–1.0 $V_{pp}$**, i.e., ~0.2–0.5 $V_{pk}$; hot active pickup: **1.0–2.0 $V_{pp}$**).
2. **Generate a 1 kHz calibration sine at the DI's peak level:**
   - Generate a 1 kHz sine WAV whose peak amplitude matches the DI's peak dBFS (e.g., −1.0 dBFS = 0.89 full-scale).
3. **Set the reamp output to match real pickup voltage:**
   - Route the DAW line output through an active or transformer reamp box (e.g., Radial ProRMP / X-Amp, **not** an uncalibrated backwards passive DI) into the amp or pedal input.
   - Play the 1 kHz calibration sine and measure the AC RMS voltage at the amp/pedal input jack ($V_{rms} = V_{pk} / sqrt{2}$).
   - Trim the DAW output or reamp level knob until $V_{pk}$ at the amp input equals the real guitar's measured $V_{pk}$ (e.g., **0.35 $V_{pk}$ = 0.247 $V_{rms}$** for a typical passive humbucker at −1 dBFS).
4. **Record the 1 kHz calibration tone through the hardware:**
   - Capture 2 seconds of the 1 kHz tone at the beginning of every reamp pass (amp clean/bypass or FX send, and overdrive pedal bypass + engaged at Drive 0 / Tone 5 / Level 10) and log the exact measured $V_{rms}$, DAW output dBFS, interface preamp gain, and amp knob positions in the session notes.
5. **Verify before DSP tuning:**
   - Confirm that the reamp dry-to-hardware gain ratio matches the live guitar-to-hardware reference within **±0.5 dB** before fitting any digital stage gain, bias, or pedal makeup to the recording.
