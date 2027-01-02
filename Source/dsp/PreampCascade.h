#pragma once

#include "Filters.h"
#include "SoftClip.h"
#include "ChannelVoice.h"
#include "Triode.h"
#include "TriodeCalibration.h"

namespace jb::dsp
{
/** Cascaded triode-style preamp: N x [coupling HP -> gain -> asymmetric
    soft saturation (inverting, the Rev2.4 curve; Rev3.6 default) -> plate/Miller LP],
    with a Gain pot attenuator between stages. Voiced by a ChannelVoicing.

    Intended to run at the oversampled rate. */
class PreampCascade
{
public:
    void prepare (double sampleRate, const ChannelVoicing& voicing);
    void reset();

    /** Diagnostics: the solved stage i (bias shift, iterations). */
    const TriodeStage& stage (int i) const noexcept { return tube[(size_t) i]; }

    /** gain01 in 0..1 (the "Gain" knob). Smoothed internally per sample. */
    void setGain (float gain01) noexcept;

    inline float process (float x, int ch) noexcept
    {
        potGain += potSmoothCoef * (potTarget - potGain);

        auto s = inputTight.process (x, ch);

        for (int i = 0; i < v.numStages; ++i)
        {
            const auto& st = v.stages[(size_t) i];
            s = stageHP[(size_t) i].process (s, ch);
            const bool curve = ! v.solvedTriodes && (v.solvedStageMask & (1u << i)) == 0;
            // Rev3.7: the real cathode-bypass shelf in front of a Rev2.4-curve stage
            // (a solved stage has its own cathode network, so it never gets this)
            if (curve && (v.cathodeShelfMask & (1u << i)) != 0)
                s = (float) kShelf[(size_t) i].process ((double) s, ch);
            // Common-cathode stages invert polarity; alternating polarity
            // changes how each stage's asymmetry stacks with the next.
            // Rev3.6: the Rev2.4 curve is the shipped stage again; the Rev3.x
            // solved stage (volts inside; TriodeCalibration maps levels) is an
            // A/B reference for tests / tools only.
            if (curve && i == 0 && hybridOn)
                s = hybridV1A (s * st.gain, st, ch);
            else if (curve)
                s = -shape::triode (s * st.gain, st.bias, st.posHardness, st.negHardness);
            else
                s = (float) (tube[(size_t) i].process (shelfEq[(size_t) i].process ((double) s, ch) * map[(size_t) i].inScale, ch) * map[(size_t) i].outScale);
            s = stageLP[(size_t) i].process (s, ch);

            if (i == v.gainPotAfterStage)
                s *= potGain;
        }

        s = postLP.process (s, ch);
        return dcBlock.process (s * (v.solvedTriodes ? v.makeup * v.triodeMakeup
                                                     : (v.solvedStageMask != 0 ? v.makeup * v.solvedMaskLevel : v.makeup)), ch);
    }

    /** Diagnostics: the hybrid V1A bias offset on channel ch (curve-input units). */
    float hybridOffset (int ch) const noexcept { return hyOff[(size_t) ch]; }

private:
    // Rev3.8 hybrid V1A (ChannelVoice.h HybridBias): Rev2.4 curve, slow bias offset
    inline float hybridV1A (float a, const TriodeStageVoicing& st, int ch) noexcept
    {
        const auto c = (size_t) ch;
        const float b = st.bias + hyOff[c];
        const float yp = shape::triode (a, b, st.posHardness, st.negHardness);
        // even part of the current deviation (DC + 2f only: no linear LF term)
        const float even = 0.5f * (yp + shape::triode (-a, b, st.posHardness, st.negHardness));
        const float ek = even - envK[c];
        envK[c] += (ek > 0.0f ? kA : kR) * ek; // current up: Ck*(Rk||Rin_k); down: Ck*Rk
        const float over = std::max (0.0f, a + b - knee);
        envG[c] += (over > envG[c] ? gA : gR) * (over - envG[c]);
        hyOff[c] = - v.hybridV1A.amount * (v.hybridV1A.kCath * envK[c] + v.hybridV1A.kGrid * envG[c]);
        return -yp;
    }

    ChannelVoicing v;
    bool hybridOn = false;
    float kA = 0, kR = 0, gA = 0, gR = 0, knee = 1.0f;
    std::array<float, 2> envK {}, envG {}, hyOff {};
    double fs = 44100.0;

    OnePole inputTight, postLP, dcBlock;
    std::array<TriodeStage, ChannelVoicing::maxStages> tube;
    std::array<triode::StageMap, ChannelVoicing::maxStages> map {};
    std::array<ShelfEq, ChannelVoicing::maxStages> shelfEq {};
    std::array<CathodeShelfCut, ChannelVoicing::maxStages> kShelf {};
    std::array<OnePole, ChannelVoicing::maxStages> stageHP, stageLP;

    float potTarget = 0.5f, potGain = 0.5f, potSmoothCoef = 0.001f;
};
} // namespace jb::dsp
