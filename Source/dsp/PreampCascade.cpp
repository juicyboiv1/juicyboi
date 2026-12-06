#include "PreampCascade.h"

namespace jb::dsp
{
void PreampCascade::prepare (double sampleRate, const ChannelVoicing& voicing)
{
    fs = sampleRate;
    v = voicing;

    inputTight.setup (OnePole::Type::highPass, v.inputTightHpHz, fs);
    postLP    .setup (OnePole::Type::lowPass,  v.postLpHz, fs);
    dcBlock   .setup (OnePole::Type::highPass, 10.0, fs);

    for (int i = 0; i < ChannelVoicing::maxStages; ++i)
    {
        stageHP[(size_t) i].setup (OnePole::Type::highPass, v.stages[(size_t) i].couplingHpHz, fs);
        stageLP[(size_t) i].setup (OnePole::Type::lowPass,  v.stages[(size_t) i].plateLpHz,    fs);
        const auto& st = v.stages[(size_t) i];
        tube[(size_t) i].prepare (fs, v.tubes[(size_t) i]);
        // Rev3.7: a stage solved through solvedStageMask uses its own give-back fraction
        const bool masked = ! v.solvedTriodes && (v.solvedStageMask & (1u << i)) != 0;
        const auto sh = masked ? tube[(size_t) i].cathodeShelf (v.stageShelfCompensation[(size_t) i]) : tube[(size_t) i].cathodeShelf();
        shelfEq[(size_t) i].setup (sh.wz, sh.wp, fs);
        { const auto k = tube[(size_t) i].cathodeShelf (1.0); kShelf[(size_t) i].setup (k.wz, k.wp, fs); }
        map[(size_t) i] = triode::mapStage (v.tubes[(size_t) i], st.gain, st.bias, st.posHardness, st.negHardness,
                                            (double) (masked ? v.solvedMaskDrive[(size_t) i] : v.triodeDrive[(size_t) i]));
    }

    // Rev3.8 hybrid V1A envelopes (one-pole coefficients from the part time constants)
    {
        const auto& h = v.hybridV1A;
        hybridOn = h.amount > 0.0f && v.numStages > 0;
        auto coef = [this] (double tau) { return tau > 0.0 ? (float) (1.0 - std::exp (-1.0 / (tau * fs))) : 1.0f; };
        kA = coef (h.cathAttackS); kR = coef (h.cathReleaseS);
        gA = coef (h.gridAttackS); gR = coef (h.gridReleaseS);
        knee = 1.0f / std::max (0.1f, v.stages[0].posHardness);
    }

    // ~20 ms smoothing for the Gain pot
    potSmoothCoef = (float) (1.0 - std::exp (-1.0 / (0.02 * fs)));
    potGain = potTarget;
    reset();
}

void PreampCascade::reset()
{
    inputTight.reset(); postLP.reset(); dcBlock.reset();
    for (auto& f : stageHP) f.reset();
    for (auto& f : stageLP) f.reset();
    for (auto& t : tube) t.reset();
    for (auto& e : shelfEq) e.reset();
    for (auto& e : kShelf) e.reset();
    envK = {}; envG = {}; hyOff = {};
}

void PreampCascade::setGain (float gain01) noexcept
{
    gain01 = std::clamp (gain01, 0.0f, 1.0f);
    // Exponential (audio-taper-like) pot law between min and max attenuation
    potTarget = v.gainPotMin * std::pow (v.gainPotMax / v.gainPotMin, gain01);
}
} // namespace jb::dsp
