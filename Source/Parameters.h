#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace jb::params
{
// Parameter IDs (stable — do not rename once presets exist)
namespace id
{
    inline constexpr const char* inputTrim  = "input_trim";
    inline constexpr const char* odEnable   = "od_enable";
    inline constexpr const char* odType     = "od_type"; // Boost type: 0 = OD-808, 1 = SD-1
    inline constexpr const char* odDrive    = "od_drive";
    inline constexpr const char* odTone     = "od_tone";
    inline constexpr const char* odLevel    = "od_level";
    inline constexpr const char* leadPresence = "lead_presence"; // 5150 closed-loop approximation, 0=reference
    inline constexpr const char* leadResonance = "lead_resonance"; // 5150 NFB Resonance (VR8/C12), 0=reference
    inline constexpr const char* preampModel = "preamp_model"; // 0 Rectifier, 1 5150-inspired Lead
    inline constexpr const char* channel    = "channel";
    inline constexpr const char* redVoice   = "red_voice"; // legacy (Rev3.5.1: ignored, Red is always v2); was 0 = v1, 1 = v2
    inline constexpr const char* gain       = "pre_gain";
    inline constexpr const char* bass       = "pre_bass";
    inline constexpr const char* mid        = "pre_mid";
    inline constexpr const char* treble     = "pre_treble";
    inline constexpr const char* presence   = "pre_presence";
    inline constexpr const char* master     = "master";
    inline constexpr const char* bypass     = "bypass";
    // Graphic EQ (post-ToneStack / pre-Cab): 7 bands ±15 dB + Level ±15 dB
    inline constexpr const char* eqEnable   = "eq_enable";
    inline constexpr const char* eq100      = "eq_100";
    inline constexpr const char* eq200      = "eq_200";
    inline constexpr const char* eq400      = "eq_400";
    inline constexpr const char* eq800      = "eq_800";
    inline constexpr const char* eq1k6      = "eq_1k6";
    inline constexpr const char* eq3k2      = "eq_3k2";
    inline constexpr const char* eq6k4      = "eq_6k4";
    inline constexpr const char* eqLevel    = "eq_level";
    inline constexpr const char* eqBands[] = { eq100, eq200, eq400, eq800, eq1k6, eq3k2, eq6k4 };
    inline constexpr const char* cabEnable  = "cab_enable";
    inline constexpr const char* cabMicBlend  = "cab_mic_blend"; // kept ID for session compat; UI = "IR Blend" (0 = IR A, 1 = IR B)
    inline constexpr const char* cabLevel     = "cab_level";
    inline constexpr const char* gateEnable    = "gate_enable";
    inline constexpr const char* gateThreshold = "gate_threshold";
    inline constexpr const char* gateHold      = "gate_hold";
    inline constexpr const char* gateRelease   = "gate_release";
}

// Rev2.4: the 5150 amp's own controls (appended; every legacy index unchanged).
namespace id
{
    inline constexpr const char* m5150Channel     = "m5150_channel";      // 0 = Rhythm, 1 = Lead
    inline constexpr const char* m5150Bright      = "m5150_bright";       // Rhythm Bright switch
    inline constexpr const char* m5150Crunch      = "m5150_crunch";       // Rhythm Crunch switch
    inline constexpr const char* m5150RhythmPre   = "m5150_rhythm_pre";
    inline constexpr const char* m5150LeadPre     = "m5150_lead_pre";
    inline constexpr const char* m5150Low         = "m5150_low";
    inline constexpr const char* m5150Mid         = "m5150_mid";
    inline constexpr const char* m5150High        = "m5150_high";
    inline constexpr const char* m5150RhythmPost  = "m5150_rhythm_post";
    inline constexpr const char* m5150LeadPost    = "m5150_lead_post";
    // Rev3.11: 5150-inspired input jack (0 = Normal 6 dB pad, 1 = High; default High).
    inline constexpr const char* m5150Input       = "m5150_input";
    // Appended after the 5150 slot set. 0 = Full Amp (default), 1 = Preamp Out.
    inline constexpr const char* preampOut        = "preamp_out";
    // Rev3.2 (appended): tuner pedal, shared by both amps. On = output muted.
    inline constexpr const char* tunerOn          = "tuner_on";
    inline constexpr const char* tunerRef         = "tuner_ref";   // A4 reference, 436..445 Hz
    // Rev3.2.2 (appended, after the tuner): cab HPF / LPF, one pair per amp.
    // Amp 0 uses the bare IDs; amp 1 uses the m5150_ prefix. Not in AmpSlot, so
    // addAmpSlots (and every earlier host index) stays unchanged.
    inline constexpr const char* cabHpf           = "cab_hpf";
    inline constexpr const char* cabLpf           = "cab_lpf";
    // Rev3.3 (appended, after the cab filters): PITCH pedal, one set per amp
    // (amp 1 = m5150_ prefix). Defaults: pedal off = true bypass, so older
    // sessions load unchanged. docs/pitch-shift.md
    inline constexpr const char* pitchOn        = "pitch_on";
    inline constexpr const char* pitchShift     = "pitch_shift";     // semitones -24..+24
    inline constexpr const char* pitchDetune    = "pitch_detune";    // cents -50..+50
    inline constexpr const char* pitchMix       = "pitch_mix";       // Harmony blend, % shifted
    inline constexpr const char* pitchSweep     = "pitch_sweep";     // Whammy heel 0 .. toe 1
    inline constexpr const char* pitchWhammy    = "pitch_whammy";    // mode toggles
    inline constexpr const char* pitchTranspose = "pitch_transpose";
    inline constexpr const char* pitchHarmony   = "pitch_harmony";
    inline constexpr const char* pitchPoly      = "pitch_poly";
    // Rev3.5 (appended, after the PITCH sets): Rectifier power section (amp 0
    // only; the 5150 keeps its own power stand-in). docs/rectifier-power.md
    // Fresh instances default to ON / 6L6 / Silicon Diode; sessions saved
    // before Rev3.5 (no rect_power in the state) load with it OFF, so they stay
    // bit-identical to Rev3.4.1.
    inline constexpr const char* rectPower      = "rect_power";       // POWER on/off
    inline constexpr const char* rectPowerTubes = "rect_power_tubes"; // 0 = 6L6, 1 = EL34
    inline constexpr const char* rectRectifier  = "rect_rectifier";   // legacy (Rev3.5.0), ignored: the rectifier is the Silicon Diode
    inline constexpr const char* rectMode       = "rect_mode";        // Rev3.5.1: 0 = Modern (no NFB), 1 = Vintage (NFB)
    // Rev3.13 (appended, after rect_mode): Rectifier Red-channel voicing.
    // 0 = Red v2 (default; every legacy session loads unchanged), 1 = Rev F Circuit
    // (full component-level RF-1F solved 12AX7 cascade).
    inline constexpr const char* rectVoicing    = "rect_voicing";
    // Rev3.14 (appended, after rect_voicing): 5150-inspired preamp voicing.
    // 0 = Standard (default; every legacy session loads unchanged), 1 = 5150 Circuit
    // (full component-level Peavey EVH 5150 drawing 81501510 solved 12AX7 cascade).
    inline constexpr const char* m5150Voicing   = "m5150_voicing";
}

/** Parameter ID of the cab HPF or LPF for amp 0 (Rectifier) or 1 (5150). */
const char* ampCabHpfId (int amp);
const char* ampCabLpfId (int amp);

/** Rev3.3 PITCH pedal parameters (per amp, appended after the cab filters). */
enum class PitchSlot { on, shift, detune, mix, sweep, whammy, transpose, harmony, poly, count };
inline constexpr int numPitchSlots = (int) PitchSlot::count;
/** Parameter ID of a PITCH setting for amp 0 (Rectifier) or 1 (5150). */
const char* ampPitchId (int amp, PitchSlot slot);

/** Rev2.4 per-amp settings. Amp 0 = Rectifier (Red v1 / Red v2 / Orange share
    ONE set: they are channels/voicings of one amp; its legacy IDs are its set),
    amp 1 = 5150. Each slot below exists once per amp: amp 0 uses the legacy ID,
    amp 1 the same ID with the "m5150_" prefix. Amp knobs are per amp by
    construction (Rectifier: pre_gain..pre_presence, channel, red_voice, master;
    5150: the m5150_* knobs above plus lead_presence / lead_resonance).
    Global (not per amp): preamp_model, bypass, input_trim (shared input
    calibration for both amps; no longer a per-amp head knob), and preamp_out
    (Full Amp vs Preamp Out).
    AmpSlot::inputTrim stays in this list so m5150_input_trim keeps its host
    index, but that 5150 slot parameter is unused and hidden. See docs/per-amp-state.md. */
enum class AmpSlot
{
    inputTrim, odEnable, odType, odDrive, odTone, odLevel,
    eqEnable, eq100, eq200, eq400, eq800, eq1k6, eq3k2, eq6k4, eqLevel,
    cabEnable, cabMicBlend, cabLevel,
    gateEnable, gateThreshold, gateHold, gateRelease,
    count
};
inline constexpr int numAmps = 2;
inline constexpr int numAmpSlots = (int) AmpSlot::count;
inline constexpr const char* amp5150Prefix = "m5150_";

/** Parameter ID of a per-amp slot for amp 0 (Rectifier) or 1 (5150). */
const char* ampId (int amp, AmpSlot slot);
inline const char* ampEqBandId (int amp, int band) { return ampId (amp, (AmpSlot) ((int) AmpSlot::eq100 + band)); }
/** Root-state property keys of the cab IR file paths per amp. */
const char* ampIrKey (int amp, int slot);

inline constexpr int versionHint = 1;

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
} // namespace jb::params
