#pragma once

// Dual-channel high-gain preamp voicings derived from Dual Rectifier Rev E–era
// preamp circuit *principles* (shared cascaded 12AX7 path + per-channel passive
// tone stacks). Original coefficients — not a product clone.
//
// Channel 1 = Red path. Channel 2 = Orange path.
// Schematic cues used (RF-1F / Rev E family style):
//   - Shared cascade: V1A → A250k gain → V2A → V2B → V3A → V3B cathode follower
//   - Separate Red / Orange passive TMB stacks after the CF (LDR-switched)
//   - TMB parts (Rev2 solves the real network; values read off the RF-1F
//     preamp sheet, see redTmb / orangeTmb below and docs/tonestack.md):
//       Red:    Treble 250K, C4 680pF, R273 47K, C23 .02uF bass, C24 .02uF mid,
//               Bass 1M, Mid 25K
//       Orange: Treble 250K, C5 500pF, R274 47K, C25 .02uF, C26 .02uF, 1M, 25K
//   - Presence (Red path): 25k + ~22k + 3n ≈ 2.4 kHz NFB-shelf corner
//   - Gain pot: audio taper, 250k (always)

#include "TriodeParts.h"

#include <array>
#include <algorithm>
#include <cmath>

namespace jb::dsp
{
/** Passive Treble/Bass/Mid stack parts (ohms / farads) + fixed makeup gain.
    Solved by jb::dsp::tmb (ToneStack.h). Defaults = Red set (RF-1F sheet). */
struct TmbComponents
{
    double rt = 250e3;    // treble pot
    double rb = 1e6;      // bass pot (rheostat)
    double rm = 25e3;     // mid pot
    double rs = 47e3;     // slope resistor
    double ct = 680e-12;  // treble cap
    double cb = 20e-9;    // bass cap
    double cm = 20e-9;    // mid cap
    double makeupDb = 5.0; // after the stack: brings default-knob level back to Rev1
    // Rev3.9: pot laws (resistance fraction at mid-rotation). 0.15 = the audio taper
    // every stack used up to Rev3.7.2; 0.5 = linear. Only Red v2 changes bassTaper.
    double bassTaper = 0.15;
    double midTaper  = 0.5;
};

/** Speaker-load interaction parts (SpeakerLoad.h, Rev2.3). res = 0 -> bypass. */
struct SpeakerLoadParams
{
    double re   = 6.4;   // speaker DC (voice-coil) resistance, ohms
    double res  = 0.0;   // motional resistance at resonance (|Z|max - Re), ohms
    double f0   = 106.0; // in-cabinet impedance resonance, Hz
    double q    = 3.0;   // resonance (mechanical) Q of the impedance peak
    double zout = 3.7;   // amplifier output impedance at the speaker tap, ohms
};

struct TriodeStageVoicing
{
    double couplingHpHz;  // coupling / cathode-bypass style low cut
    double plateLpHz;     // Miller / plate-load HF rolloff
    float  gain;          // drive into nonlinearity
    float  bias;          // operating-point offset (even harmonics)
    float  posHardness;   // +half flattening (grid conduction)
    float  negHardness;   // -half flattening (cutoff)
};

struct ChannelVoicing
{
    static constexpr int maxStages = 4;

    int numStages = 4;
    std::array<TriodeStageVoicing, maxStages> stages {};

    // Rev3.6 (docs/rev3.6-back-to-rev2.md): the gain/bias/hardness curves above
    // ARE the amp again (the Rev2.4 tone). The Rev3-Rev3.5.1 solved 12AX7 stages
    // (TriodeStage, these parts, drive levels from TriodeCalibration.h) are kept
    // only as an A/B reference for tests and tools (solvedTriodes = true).
    std::array<triode::StageParts, maxStages> tubes { triodeparts::rectoV1A(), triodeparts::rectoV2A(),
                                                      triodeparts::rectoV2B(), triodeparts::rectoV3A() };
    std::array<float, maxStages> triodeDrive { 1.0f, 1.0f, 1.0f, 1.0f }; // per-stage drive trim (TriodeCalibration::mapStage)
    float triodeMakeup = 1.0f;  // Rev3 level trim on top of makeup (solved stages only)
    bool solvedTriodes = false; // Rev3.6: false = Rev2.4 curves (shipped); true = Rev3.x solved stages (tests/tools only)
    // Rev3.7 (docs/rect-tight.md): per-stage solved 12AX7 (bit i = stage i) on top of the
    // Rev2.4 curves; 0 = every stage on the Rev2.4 curve (Rev3.6). solvedTriodes = true
    // still means all four (Rev3.x reference). The per-stage cathode give-back
    // (ShelfEq fraction, Triode.h cathodeShelf: 0 = bare schematic, 0.8 = Rev3) and
    // the level trim only act on stages solved through the mask.
    unsigned solvedStageMask = 0;
    std::array<double, maxStages> stageShelfCompensation { 0.8, 0.8, 0.8, 0.8 };
    float solvedMaskLevel = 1.0f;
    std::array<float, maxStages> solvedMaskDrive { 1.0f, 1.0f, 1.0f, 1.0f }; // TriodeCalibration::mapStage drive (1 = Rev2.4 half-clip point)
    // Rev3.7: bit i = stage i (on the Rev2.4 curve) gets its real cathode-bypass
    // shelf as a linear CathodeShelfCut in front of the curve (parts from `tubes`).
    unsigned cathodeShelfMask = 0;

    int    gainPotAfterStage = 0;
    float  gainPotMin = 0.02f;
    float  gainPotMax = 1.0f;

    double inputTightHpHz = 60.0;
    double postLpHz = 7000.0;
    float  makeup = 0.6f;

    // Passive TMB parts (sourced schematic values) + level makeup
    TmbComponents tmb {};

    // Presence shelf corner (NFB-loop principle)
    double presenceHz = 2400.0;

    // Post-TMB recovery stage (RecoveryStage, Rev2.2): drive (0 = clean) and
    // operating-point bias of the asymmetric curve. Tuned with
    // juicyboi_harmonics so Red reaches at least Rev1's THD / harmonic count
    // at matched knobs (docs/diode-clippers.md, "Rev2.2 gain recovery").
    float recoveryDrive = 0.0f;
    float recoveryBias  = 0.40f;
    float recoveryPos   = 1.30f; // Rev3.10: exposed for Red v2 symmetric recovery (default = Rev2.2..3.9)
    float recoveryNeg   = 1.00f;
    float recoveryOutGain = 1.07f; // +0.6 dB: undoes the stage's compression at default knobs
    double recoveryOutDcHz = 0.0;        // Rev3.10: output DC blocker Hz (0 = off, keeps pre-3.10 bit-identical)
    float  preampOutRecoveryDrive = -1.0f; // Rev3.10: recovery drive in Preamp Out (< 0 = same as recoveryDrive)

    // Power-amp / 4x12 load interaction after the recovery stage (Rev2.3).
    // Default = bypass; only Red v2 sets it (rectoSpeakerLoad()).
    SpeakerLoadParams speakerLoad {};

    // Rev3.7 (docs/rect-tight.md): the PI -> power-grid coupling (C31/C32 .047uF into
    // R223/R222 220K, 15.4 Hz) after the recovery stage on the POWER-off path; the
    // RectPower section already has it. 0 = off (Rev3.6). Only voicingA (Red) uses it.
    double postRecoveryHpHz = 0.0;
    float  postRecoveryGain = 1.0f; // level trim with that coupling (POWER-off path only)

    // Rev3.9 (docs/rev3.9-revf-real.md), Red v2 only; 0 = off (Rev3.7.2):
    double v3bVoltsPerUnit = 0.0;  // V3B cathode follower (RevFStages.h CathodeFollowerV3B)
    double ironSatLevel = 0.0;     // 562105 OT iron on the POWER-off path (RevFStages.h OtIron)
    double ironFrohlichB = 0.5;
    double ironHfHz = 20000.0;
    double ironAmount = 0.0;
};

namespace voicings
{
/** Rectifier passive TMB component sets, read off the Mesa/Boogie Dual
    Rectifier preamp sheet "RF-1F" (6-93), Red and Orange stacks:
      Red:    TRBL 250K, C4 680pF (treble), R273 47K (slope), C23 .02uF (bass),
              C24 .02uF (mid), BASS 1M, MID 25K
      Orange: TRBL 250K, C5 500pF, R274 47K, C25 .02uF, C26 .02uF, BASS 1M, MID 25K
    The sheet prints the bass/mid caps as ".02" (20 nF); earlier juicyboi notes
    said 22n. Pot tapers are NOT printed on that sheet: Bass = audio and
    Treble/Mid = linear are assumptions (matching the tapers printed on the
    5150 sheet). The LDR8/LDR9 channel switching, R215 1M bridge and the 1M
    master load on the wiper are not modelled (ideal source, unloaded output).
    makeupDb only restores the Rev1 level at default knobs (Bass 5, Mid 4,
    Treble 5.5); it does not change the network. */
inline TmbComponents redTmb()
{
    return { 250e3, 1e6, 25e3, 47e3, 680e-12, 20e-9, 20e-9, 5.00 };
}

inline TmbComponents orangeTmb()
{
    return { 250e3, 1e6, 25e3, 47e3, 500e-12, 20e-9, 20e-9, 6.00 };
}

/** Rev2.3 Red v2 low end: tube power amp into a closed-back V30 4x12.
    Values (nominal; the amp's own output impedance was not measured):
      f0 = 106 Hz  impedance resonance of a Rectifier Oversized 4x12 with
                   Vintage 30s (Redwirez impedance sweep, Fractal Audio forum
                   thread "LF Resonant Frequency"; Recto 4x12s measure ~106-111 Hz)
      Re = 6.4 ohm, |Z|max ~31 ohm (Res = 25), Q = 3: typical 8-ohm V30 4x12
                   closed-box impedance peak (nominal, not a measured curve)
      Zo = 3.7 ohm closed-loop output impedance (damping factor ~2.2 at the
                   8-ohm tap) for Red VINTAGE, which has power-amp NFB: the
                   switching matrix turns LDR19 ON in "RD VINT" (OFF in "RD
                   MDRN"), closing FB -> .1uF -> R275 47K into R372 4.7K at the
                   phase-inverter tail (Dual Rectifier power-amp sheet).
                   Chosen as a moderate damping factor: +3.0 dB at f0.
    Result: +0.8 dB at 40 Hz, +2.6 dB at 80 Hz, +3.0 dB at 100-106 Hz,
    +1.5 dB at 200 Hz, +0.07 dB at 1 kHz. See docs/red-v2-bass.md. */
inline SpeakerLoadParams rectoSpeakerLoad()
{
    return { 6.4, 25.0, 106.0, 3.0, 3.7 };
}

/** Channel 1 — Red, voicing v1 (original juicyboi v1.x Red).
    Red TMB (680pF treble cap), tight cascade (input tight 95 Hz,
    steep interstage high-passes), moderate stage gain. Kept verbatim so the
    Red v1/v2 switch is a true A/B against the pre-ef9fd35 sound. */
inline ChannelVoicing redV1()
{
    ChannelVoicing v;
    v.numStages = 4;
    // Shared skeleton inspired by V1A → V2A → V2B (cold) → V3A (+ CF after)
    v.stages = {{
        //  HP     LP        gain   bias    pos    neg
        {   35.0, 13000.0,  2.8f,  0.14f,  1.6f,  0.9f }, // V1A-ish
        {  120.0, 10000.0,  7.5f,  0.28f,  1.9f,  1.0f }, // V2A-ish (after gain pot)
        {  220.0,  8500.0,  6.5f,  0.32f,  2.0f,  1.1f }, // V2B cold-cathode bite
        {   25.0,  7500.0,  2.2f,  0.08f,  1.3f,  1.0f }, // V3A → toward CF
    }};
    v.gainPotAfterStage = 0;
    v.gainPotMin = 0.025f;
    v.gainPotMax = 1.15f;
    v.inputTightHpHz = 95.0;
    v.postLpHz = 7800.0;
    v.makeup = 0.58f;
    v.triodeMakeup = 1.553f; // Rev3: +3.8 dB restores the Rev2.4 cascade level (mean over Gain 3-10, +0.5 dB for the boosted defaults)
    v.triodeDrive = { 0.997f, 0.42f, 1.419f, 2.0f }; // Rev3 drive staging (juicyboi_triode_tune red1 search)
    v.recoveryDrive = 2.0f; // Red: Rectifier FX-loop recovery / PI stand-in (Rev2.2)

    v.tmb = redTmb();
    v.presenceHz = 2400.0;
    return v;
}

/** Channel 1 — Red, voicing v2 (default): max-gain / fat-bottom Red.
    Same TMB set as v1. Builds on ef9fd35 (eased high-passes, more drive) and
    pushes the cascade further: ~12-17% more stage drive, a hotter Gain pot
    ceiling, harder grid-conduction knees and a touch more cold-cathode bias
    on V2A/V2B for denser saturation. To stay musical rather than fuzzy, the
    V2B coupling HP is nudged *up* (palm-mute tightness) and the plate / post
    low-passes come down a little to keep the extra drive from fizzing.
    Rev2.3: the cascade is unchanged. The real amp's V2A->V2B coupling is
    5.4 Hz (C22 .02u, R242 470K + R212 1M) with an unbypassed V2B cathode, but
    restoring it here adds only +0.6 dB of output bass and costs palm-mute
    tightness (no blocking dynamics in this static model). The 150 Hz corner
    is therefore a deliberate deviation; see docs/red-v2-bass.md. The extra low
    end comes from speakerLoad, applied after the recovery stage. */
inline ChannelVoicing redV2Rev36()
{
    ChannelVoicing v;
    v.numStages = 4;
    v.stages = {{
        //  HP     LP        gain    bias    pos    neg
        {   30.0, 13000.0,  3.8f,  0.14f,  1.6f,  0.9f }, // V1A-ish
        {   80.0,  9500.0, 10.5f,  0.30f,  2.1f,  1.0f }, // V2A-ish (after gain pot)
        {  150.0,  7800.0,  8.6f,  0.35f,  2.2f,  1.1f }, // V2B cold-cathode bite (tight)
        {   22.0,  7200.0,  2.6f,  0.08f,  1.3f,  1.0f }, // V3A → toward CF
    }};
    v.gainPotAfterStage = 0;
    v.gainPotMin = 0.025f;
    v.gainPotMax = 1.6f;
    v.inputTightHpHz = 65.0;
    v.postLpHz = 7400.0;
    v.makeup = 0.49f; // ~-1.5 dB vs v1: rough level-match so the A/B is about tone, not loudness
    v.triodeMakeup = 1.520f; // Rev3: +3.6 dB restores the Rev2.4 cascade level (mean over Gain 3-10)
    v.triodeDrive = { 2.82f, 0.42f, 0.916f, 1.539f }; // Rev3 drive staging (juicyboi_triode_tune red2 search)
    v.recoveryDrive = 2.0f; // Red: Rectifier FX-loop recovery / PI stand-in (Rev2.2)
    v.speakerLoad = rectoSpeakerLoad(); // Rev2.3: power-amp / 4x12 low-end interaction

    v.tmb = redTmb();
    v.presenceHz = 2400.0;
    return v;
}

/** Rev3.7.1 Red v2 (default; = tag rev3.7.0-v3a-pi, bdf76c4): the Rev3.6 / Rev2.4 Red v2 above
    plus two schematic parts it was missing, each kept only after the A/B gate (tighter: shorter
    LF tail, higher crest, less pre-bump 60-150 Hz; no more than 0.5 dB lost above
    1.5 kHz; centroid not lower). Mesa/Boogie Dual Rectifier schematic
    (Boogie_dualrectifier.pdf: preamp sheet RF-1F, power-amp sheet, LDR table):
      1. V3A cathode R293 1.8K || C33 1uF (LDR10 ON in RD VINT and RD MDRN), the shelf
         the Rev2.4 cascade omitted: 88.4 Hz zero, 142 Hz pole, -4.1 dB floor (12AX7
         at the V3A operating point, TriodeParts rectoV3A). It sits after the V2B
         clipper, so it trims the low-end mush feeding V3A without starving the
         clipping stages. This is the audible tightener (through a cab: crest +0.4..0.5
         dB, LF tail and palm-mute decay shorter, cleaner palm gaps).
      2. PI -> power-grid coupling C31/C32 .047uF into R223/R222 220K = 15.4 Hz, after
         the recovery stage (POWER-off path; RectPower already has it). The asymmetric
         recovery curve rectifies the chugs into DC / sub-45 Hz thump that nothing
         after it removed (-17 dB sub-45 Hz, -13 dB palm-mute sub re total). A cab
         removes most of that anyway; it mainly frees headroom (peaks -0.9 dB).
    postRecoveryGain restores the Rev3.6 riff level (the two parts take ~1.0 dB,
    mostly low end), so the A/B is not a loudness change.
    redV2SolvedV1A() below adds solved V1A on top (the Rev3.7.0 default; Cory heard it as
    flubby / neck-pickup on Dec 6 2026, so Rev3.7.1 went back to this voicing). */
inline ChannelVoicing redV2()
{
    auto v = redV2Rev36();
    v.cathodeShelfMask = 1u << 3; // 1: V3A R293 1.8K || C33 1uF
    v.postRecoveryHpHz = 15.4;    // 2: C31/C32 .047uF -> R223/R222 220K
    v.postRecoveryGain = 1.120f;  // +0.98 dB: Rev3.6 riff level (Gain 7 / 9 mean)
    return v;
}

/** Rev3.7.0 Red v2 (tag rev3.7.0; A/B reference only since Rev3.7.1): redV2() plus V1A as a solved 12AX7 stage
    (R221 220K plate, R291 1.8K / C31 1uF cathode, R211 1M grid, grid current; TriodeParts
    rectoV1A, preamp sheet RF-1F) mapped onto the Rev2.4 V1A curve's small-signal gain and
    half-clip point (drive 1), with NO cathode give-back EQ (0 = the bare schematic cathode;
    neither Rev3's 0.8 nor Rev3.4's 0.2). It passes the gate (no darkening: centroid +30..40 Hz,
    >1.5 kHz bands up, LF tail -0.5..-0.7 ms, palm gap -0.6 dB) and costs another ~0.8 dB
    of 60-150 Hz (-1.1 dB with the cab stand-in); set stageShelfCompensation[0] to 0.5 to give
    about a third of that back (measured in docs/rect-tight.md). */
inline ChannelVoicing redV2SolvedV1A()
{
    auto v = redV2();
    v.solvedStageMask = 1u << 0;
    v.stageShelfCompensation[0] = 0.0;
    v.solvedMaskDrive[0] = 1.0f;
    v.postRecoveryGain = 1.161f;  // +1.30 dB: Rev3.6 riff level
    return v;
}

/** Rev3.7.2 Red v2 (= redV2() up to Rev3.7.2): A/B reference and fixture hook. */
inline ChannelVoicing redV2Rev372() { return redV2(); }

/** Rev3.9.0 Red v2 (default; docs/rev3.9-revf-real.md): Rev3.7.2 (V1A untouched) plus
      1. V3B cathode follower in front of the TMB (RF-1F: R203 100K cathode, 216 V,
         R224 220K V3A plate, R273 47K slope, C23/C24 .02u).
      2. 562105 OT iron touch after the recovery stage (POWER-off path, Red share).
      3. +1.0 dB stage gain at V2A and V2B (after the Gain pot and the 80 / 150 Hz
         interstage high-passes; V1A unchanged), for denser saturation / sustain.
      4. Bass pot law 10 % at mid-rotation instead of 15 % (calibration, see docs): the
         1M bass rheostat only acts over its first ~20 % of resistance, so the old law
         spent knob 5-10 on +1 dB. Network values unchanged (RF-1F). */
inline ChannelVoicing redV2Rev39()
{
    auto v = redV2Rev372();
    v.stages[1].gain = 11.781f;    // V2A 10.5 -> +1.0 dB
    v.stages[2].gain = 9.649f;     // V2B 8.6 -> +1.0 dB
    v.v3bVoltsPerUnit = 150.0;     // calibration: 1 unit of cascade output = 150 V of V3A plate swing
    v.ironSatLevel = 0.5;          // calibration (no 562105 core data)
    v.ironFrohlichB = 0.5;
    v.ironHfHz = 14000.0;          // leakage / winding-C roll-off, calibration
    v.ironAmount = 0.5;
    v.tmb.bassTaper = 0.10;        // calibration (taper not printed on RF-1F)
    v.postRecoveryGain = 1.120f;
    return v;
}

/** Rev3.10.0 Red v2 (default; docs/rev3.10-rect-real-clip.md): calibrated against
    a real Multi-Watt Triple Rectifier preamp out (CH 3 Modern, Boost OFF & ON).
      1. V1A (stages[0]) and low-end HPs (inputTight 65 Hz, V2B 150 Hz) untouched.
      2. Re-stage V2A (11.781 -> 7.5) and V2B (9.649 -> 3.2) with moderated bias /
         grid-conduction hardness and cascade makeup (0.49 -> 0.62) so V2B stops
         turning into a 61%-rail-pinned square wave and 20 ms dynamic spread opens
         from 1.9 dB toward ~4.8 dB while keeping high-gain bite and tight palm mutes.
      3. RecoveryStage: clean FX-send buffer in Preamp Out (drive 0.0), soft near-
         symmetric Full-Amp recovery (drive 1.2, bias 0.04, pos 1.03, neg 1.00,
         asymmetry within ±1 dB), and an unconditional 12 Hz output DC blocker. */
inline ChannelVoicing redV2Rev310()
{
    auto v = redV2Rev39();
    v.stages[1].gain = 7.5f;  v.stages[1].bias = 0.24f; v.stages[1].posHardness = 1.8f; v.stages[1].negHardness = 1.0f;
    v.stages[2].gain = 3.2f;  v.stages[2].bias = 0.26f; v.stages[2].posHardness = 1.7f; v.stages[2].negHardness = 1.1f;
    v.makeup = 0.62f;
    v.recoveryDrive = 1.2f;
    v.recoveryBias  = 0.04f;
    v.recoveryPos   = 1.03f;
    v.recoveryNeg   = 1.00f;
    v.recoveryOutGain = 1.0f;
    v.recoveryOutDcHz = 12.0;
    v.preampOutRecoveryDrive = 0.0f;
    return v;
}

/** Rev3.12.0 Red v2 (default; docs/rev3.12-gain-restore.md): restores the
    Rev3.7.2/3.9 V2A (11.781), V2B (9.649), cascade makeup (0.49), and Full-Amp
    recovery drive (2.0) aggression while keeping Rev3.10's unconditional 12 Hz
    output DC blocker, clean Preamp Out FX-send buffer (drive 0.0), and soft
    Full-Amp recovery symmetry (bias 0.10, pos 1.12, neg 1.00).
    V1A (stages[0]) and all low-end HPs remain untouched. */
inline ChannelVoicing redV2Rev312()
{
    auto v = redV2Rev39();
    v.ironHfHz      = 20000.0; // restore upper-harmonic air above 5 kHz
    v.recoveryDrive = 3.0f;
    v.recoveryBias  = 0.26f;
    v.recoveryPos   = 1.25f;
    v.recoveryNeg   = 1.00f;
    v.recoveryOutGain = 1.30f; // level-matched to Rev3.7.2/3.11
    v.recoveryOutDcHz = 12.0;
    v.preampOutRecoveryDrive = 0.0f;
    return v;
}

/** Channel 1 — Red (default voicing = v2, Rev3.12). */
inline ChannelVoicing red() { return redV2Rev312(); }

/** Channel 2 — Orange: vintage / looser Dual Rec–style path.
    Softer TMB (500pF treble cap), fatter low-mids, slightly less gain. */
inline ChannelVoicing orange()
{
    ChannelVoicing v;
    v.numStages = 4;
    v.stages = {{
        {   28.0, 12000.0,  2.4f,  0.14f,  1.55f, 0.9f },
        {   85.0,  9200.0,  6.2f,  0.24f,  1.75f, 1.0f },
        {  160.0,  7200.0,  5.2f,  0.22f,  1.7f,  1.0f },
        {   20.0,  6500.0,  1.8f,  0.06f,  1.25f, 1.0f },
    }};
    v.gainPotAfterStage = 0;
    v.gainPotMin = 0.02f;
    v.gainPotMax = 1.0f;
    v.inputTightHpHz = 55.0;
    v.postLpHz = 6400.0;
    v.makeup = 0.68f;
    v.triodeMakeup = 1.380f; // Rev3: +2.8 dB restores the Rev2.4 cascade level (mean over Gain 3-10)
    v.triodeDrive = { 0.708f, 0.499f, 1.688f, 2.003f }; // Rev3 drive staging (juicyboi_triode_tune orange search)

    v.tmb = orangeTmb();
    v.presenceHz = 2200.0;
    return v;
}

// Compatibility aliases used by the processor (A = ch1 Red, B = ch2 Orange)
inline ChannelVoicing riffA() { return red(); }
inline ChannelVoicing riffAv1() { return redV1(); }
inline ChannelVoicing riffB() { return orange(); }
} // namespace voicings
} // namespace jb::dsp
