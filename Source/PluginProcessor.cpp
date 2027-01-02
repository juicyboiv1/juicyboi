#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "LevelTaper.h"

using namespace jb;


JuicyboiAudioProcessor::JuicyboiAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::mono(),   true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "juicyboi", params::createLayout())
{
    // Fresh state is already in the 0–10 Input/Master format (copyState() carries it).
    apvts.state.setProperty (stateVersionKey, taper::stateVersion, nullptr);

    pInputTrim = apvts.getRawParameterValue (params::id::inputTrim);
    pOdEnable  = apvts.getRawParameterValue (params::id::odEnable);
    pOdType    = apvts.getRawParameterValue (params::id::odType);
    pOdDrive   = apvts.getRawParameterValue (params::id::odDrive);
    pOdTone    = apvts.getRawParameterValue (params::id::odTone);
    pOdLevel   = apvts.getRawParameterValue (params::id::odLevel);
    pLeadPresence = apvts.getRawParameterValue (params::id::leadPresence);
    pLeadResonance = apvts.getRawParameterValue (params::id::leadResonance);
    pPreampModel = apvts.getRawParameterValue (params::id::preampModel);
    pChannel   = apvts.getRawParameterValue (params::id::channel);
    pRedVoice  = apvts.getRawParameterValue (params::id::redVoice);
    pGain      = apvts.getRawParameterValue (params::id::gain);
    pBass      = apvts.getRawParameterValue (params::id::bass);
    pMid       = apvts.getRawParameterValue (params::id::mid);
    pTreble    = apvts.getRawParameterValue (params::id::treble);
    pPresence  = apvts.getRawParameterValue (params::id::presence);
    pMaster    = apvts.getRawParameterValue (params::id::master);
    pBypass    = apvts.getRawParameterValue (params::id::bypass);
    pEqEnable  = apvts.getRawParameterValue (params::id::eqEnable);
    for (size_t b = 0; b < pEqBands.size(); ++b)
        pEqBands[b] = apvts.getRawParameterValue (params::id::eqBands[b]);
    pEqLevel   = apvts.getRawParameterValue (params::id::eqLevel);
    pCabEnable  = apvts.getRawParameterValue (params::id::cabEnable);
    pCabBlend   = apvts.getRawParameterValue (params::id::cabMicBlend);
    pCabLevel   = apvts.getRawParameterValue (params::id::cabLevel);
    pCabHpf     = apvts.getRawParameterValue (params::id::cabHpf);
    pCabLpf     = apvts.getRawParameterValue (params::id::cabLpf);
    p5CabHpf    = apvts.getRawParameterValue (params::ampCabHpfId (1));
    p5CabLpf    = apvts.getRawParameterValue (params::ampCabLpfId (1));
    pGateEnable  = apvts.getRawParameterValue (params::id::gateEnable);
    pGateThresh  = apvts.getRawParameterValue (params::id::gateThreshold);
    pGateHold    = apvts.getRawParameterValue (params::id::gateHold);
    pGateRelease = apvts.getRawParameterValue (params::id::gateRelease);
    bypassParam = dynamic_cast<juce::AudioParameterBool*> (apvts.getParameter (params::id::bypass));

    for (int s = 0; s < params::numAmpSlots; ++s)
        p5150[(size_t) s] = apvts.getRawParameterValue (params::ampId (1, (params::AmpSlot) s));
    p5Channel    = apvts.getRawParameterValue (params::id::m5150Channel);
    p5Bright     = apvts.getRawParameterValue (params::id::m5150Bright);
    p5Crunch     = apvts.getRawParameterValue (params::id::m5150Crunch);
    p5RhythmPre  = apvts.getRawParameterValue (params::id::m5150RhythmPre);
    p5LeadPre    = apvts.getRawParameterValue (params::id::m5150LeadPre);
    p5Low        = apvts.getRawParameterValue (params::id::m5150Low);
    p5Mid        = apvts.getRawParameterValue (params::id::m5150Mid);
    p5High       = apvts.getRawParameterValue (params::id::m5150High);
    p5RhythmPost = apvts.getRawParameterValue (params::id::m5150RhythmPost);
    p5LeadPost   = apvts.getRawParameterValue (params::id::m5150LeadPost);
    p5Input      = apvts.getRawParameterValue (params::id::m5150Input);
    pPreampOut   = apvts.getRawParameterValue (params::id::preampOut);
    pTunerOn     = apvts.getRawParameterValue (params::id::tunerOn);
    pTunerRef    = apvts.getRawParameterValue (params::id::tunerRef);
    for (int a = 0; a < 2; ++a)
        for (int s = 0; s < params::numPitchSlots; ++s)
            pPitch[(size_t) a][(size_t) s] = apvts.getRawParameterValue (params::ampPitchId (a, (params::PitchSlot) s));
    pRectPower     = apvts.getRawParameterValue (params::id::rectPower);
    pRectTubes     = apvts.getRawParameterValue (params::id::rectPowerTubes);
    pRectMode      = apvts.getRawParameterValue (params::id::rectMode);
    pRectVoicing   = apvts.getRawParameterValue (params::id::rectVoicing);
    p5Voicing      = apvts.getRawParameterValue (params::id::m5150Voicing);

    voicingA   = dsp::voicings::riffA();   // Red v2
    voicingAv1 = dsp::voicings::riffAv1(); // Red v1
    voicingB = dsp::voicings::riffB();

    tuner.setEnabled (pTunerOn->load() > 0.5f);
    tuner.setReference (pTunerRef->load());
    tunerThread = std::make_unique<TunerThread> (tuner);
    tunerThread->startThread (juce::Thread::Priority::low);
}

JuicyboiAudioProcessor::~JuicyboiAudioProcessor()
{
    stopTunerThread();
}

void JuicyboiAudioProcessor::stopTunerThread()
{
    if (tunerThread != nullptr)
        tunerThread->stopThread (2000);
}

void JuicyboiAudioProcessor::TunerThread::run()
{
    // ~40 detections per second while the tuner is on; idle otherwise.
    auto last = juce::Time::getMillisecondCounterHiRes();
    bool wasOn = false;
    while (! threadShouldExit())
    {
        const auto now = juce::Time::getMillisecondCounterHiRes();
        const auto on = tuner.isEnabled();
        if (on)
            tuner.analyse ((now - last) * 0.001);
        else if (wasOn)
            tuner.resetDisplay();
        wasOn = on;
        last = now;
        wait (on ? 25 : 100);
    }
}

//==============================================================================
void JuicyboiAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    maxChunk = juce::jmax (1, samplesPerBlock);
    const auto numCh = dsp::kMaxChannels;

    oversampler.prepare (numCh, maxChunk, sampleRate);
    leadOversampler.prepare (numCh, maxChunk, sampleRate);
    const auto osRate = sampleRate * oversampler.getFactor();

    if (rev36RedVoicing.load()) voicingA = dsp::voicings::redV2Rev36(); // Rev3.7 test hook
    else if (rev372RedVoicing.load()) voicingA = dsp::voicings::redV2Rev372(); // Rev3.9 test hook
    else if (rev39RedVoicing.load()) voicingA = dsp::voicings::redV2Rev39(); // Rev3.10 test hook
    else if (rev310RedVoicing.load()) voicingA = dsp::voicings::redV2Rev310(); // Rev3.12 test hook
    const auto v5 = rev3105150Voicing.load() ? dsp::voicing5150Rev310()
                  : (rev3115150Voicing.load() ? dsp::voicing5150Rev311() : voicing5150);
    lead5.configure (v5, false);
    rhythm5.configure (v5, true);
    const bool hi5 = p5Input->load() > 0.5f;
    lead5.setHighInput (hi5);
    rhythm5.setHighInput (hi5);
    lead5.setPreGain (p5LeadPre->load());
    rhythm5.setPreGain (p5RhythmPre->load());
    rhythm5.setSwitches (p5Bright->load() > 0.5f, p5Crunch->load() > 0.5f);
    lead5.prepare (osRate);
    rhythm5.prepare (osRate);
    lead5Circuit.configure (false);
    rhythm5Circuit.configure (true);
    lead5Circuit.prepare (osRate);
    rhythm5Circuit.prepare (osRate);
    leadTone.setKnobs (p5Low->load(), p5Mid->load(), p5High->load());
    leadTone.prepare (osRate); // Rev2.2: TMB + recovery run inside the 4x region
    power5.prepare (osRate, v5);
    speaker5.prepare (sampleRate, v5);
    leadPresence.setPosition (pLeadPresence->load());
    leadPresence.prepare (sampleRate);
    leadResonance.setPosition (pLeadResonance->load());
    leadResonance.prepare (sampleRate, leadPresence.resistance());
    leadBuffer.setSize (numCh, maxChunk, false, true, false);
    preampBuffer.setSize (numCh, maxChunk, false, true, false);
    preampBuffer5.setSize (numCh, maxChunk, false, true, false);

    od.prepare (osRate);
    sd1.prepare (osRate);
    od5.prepare (osRate);
    sd15.prepare (osRate);
    riffA.prepare (osRate, voicingA);
    riffAv1.prepare (osRate, voicingAv1);
    riffB.prepare (osRate, voicingB);
    revFCascade.prepare (osRate);
    tone.prepare (osRate);     // Rev2.2: TMB + recovery run inside the 4x region
    {
        dsp::RecoveryStage::Settings rs;
        rs.drive = voicingA.recoveryDrive;
        rs.bias  = voicingA.recoveryBias;
        rs.positive = voicingA.recoveryPos;
        rs.negative = voicingA.recoveryNeg;
        rs.outGain = voicingA.recoveryOutGain;
        rs.outDcHz = voicingA.recoveryOutDcHz;
        rectRecovery.prepare (osRate, rs);
        rectSpeaker.prepare (osRate, voicingA.speakerLoad); // Rev2.3, Red v2 only
        rectPostHpOn = voicingA.postRecoveryHpHz > 0.0;      // Rev3.7, Red only (docs/rect-tight.md)
        rectPostGain = voicingA.postRecoveryGain;
        rectPostHp.setup (dsp::OnePole::Type::highPass, rectPostHpOn ? voicingA.postRecoveryHpHz : 10.0, osRate);
        rectPostHp.reset();
        rectV3B.prepare (osRate, voicingA.v3bVoltsPerUnit);   // Rev3.9, Red v2 only
        rectIron.prepare (osRate, voicingA.ironSatLevel, voicingA.ironFrohlichB, voicingA.ironHfHz, voicingA.ironAmount);
        // Rev3.5: power section; builds its shared tube tables on first use (message thread)
        rectPower.prepare (osRate, rectPowerVoicing, dsp::voicings::rectoSpeakerLoad());
        rectPowerRunning = false;
        recoveryRed = voicingA.recoveryDrive;
        recoveryRedPreamp = voicingA.preampOutRecoveryDrive >= 0.0f ? voicingA.preampOutRecoveryDrive : voicingA.recoveryDrive;
        recoveryOrange = voicingB.recoveryDrive;
    }
    cab.prepare (sampleRate, maxChunk, numCh);
    cab5.prepare (sampleRate, maxChunk, numCh);
    gate.prepare (sampleRate);
    gate5.prepare (sampleRate);
    cabIdle[0] = cabIdle[1] = false;
    keyBuffer.setSize (1, maxChunk, false, true, false);
    keyBuffer5.setSize (1, maxChunk, false, true, false);

    // Cab uses zero-latency convolution; its latency (if any) is added anyway.
    baseLatency = oversampler.getLatencySamples();
    const auto latency = baseLatency + juce::jmax (cab.getLatencySamples(), cab5.getLatencySamples());
    setLatencySamples (latency);

    dryDelay.prepare ({ sampleRate, (juce::uint32) maxChunk, (juce::uint32) numCh });
    dryDelay.setMaximumDelayInSamples (latency + 1);
    dryDelay.setDelay ((float) latency);
    dryDelay.reset();
    dryBuffer.setSize (numCh, maxChunk, false, true, false);

    modelMix.reset (sampleRate, 0.030);
    modelMix.setCurrentAndTargetValue (pPreampModel->load() > 0.5f ? 1.0f : 0.0f);
    inputGain .reset (sampleRate, 0.02);
    masterGain.reset (sampleRate, 0.02);
    bypassMix .reset (sampleRate, 0.03);
    odMix     .reset (osRate, 0.015);
    odTypeMix .reset (osRate, 0.02);
    channelMix.reset (osRate, 0.02);
    redVoiceMix.reset (osRate, 0.03);
    rectRevFMix.reset (osRate, 0.025);
    odMix5    .reset (osRate, 0.015);
    odTypeMix5.reset (osRate, 0.02);
    chMix5    .reset (osRate, 0.02);
    postLead5 .reset (osRate, 0.02);
    postRhythm5.reset (osRate, 0.02);
    m5150CircuitMix.reset (osRate, 0.025);
    preampOutMix  .reset (sampleRate, preampOutFadeSeconds);
    preampOutMixOs.reset (osRate, preampOutFadeSeconds);
    rectPowerMixOs.reset (osRate, rectPowerFadeSeconds);
    rectPowerMix.reset (sampleRate, rectPowerFadeSeconds);
    rectEl34Mix.reset (osRate, rectPowerFadeSeconds);
    rectVintageMix.reset (osRate, rectPowerFadeSeconds);

    // Snap smoothers to current values so there is no fade-in on load
    inputGain .setCurrentAndTargetValue (taper::inputKnobToGain (pInputTrim->load()));
    masterGain.setCurrentAndTargetValue (taper::masterKnobToGain (pMaster->load()));
    bypassMix .setCurrentAndTargetValue (pBypass->load() > 0.5f ? 1.0f : 0.0f);
    odMix     .setCurrentAndTargetValue (pOdEnable->load() > 0.5f ? 1.0f : 0.0f);
    odTypeMix .setCurrentAndTargetValue (pOdType->load() > 0.5f ? 1.0f : 0.0f); // 1 = SD-1
    channelMix.setCurrentAndTargetValue (pChannel->load() > 0.5f ? 1.0f : 0.0f);
    redVoiceMix.setCurrentAndTargetValue (redVoiceTarget());
    rectRevFMix.setCurrentAndTargetValue (pRectVoicing->load() > 0.5f ? 1.0f : 0.0f);
    {
        using S = params::AmpSlot;
        odMix5    .setCurrentAndTargetValue (p5 (S::odEnable) > 0.5f ? 1.0f : 0.0f);
        odTypeMix5.setCurrentAndTargetValue (p5 (S::odType) > 0.5f ? 1.0f : 0.0f);
        chMix5    .setCurrentAndTargetValue (p5Channel->load() > 0.5f ? 1.0f : 0.0f);
        postLead5 .setCurrentAndTargetValue (dsp::Power5150::postGain (p5LeadPost->load()));
        postRhythm5.setCurrentAndTargetValue (dsp::Power5150::postGain (p5RhythmPost->load()));
        m5150CircuitMix.setCurrentAndTargetValue (p5Voicing->load() > 0.5f ? 1.0f : 0.0f);
    }
    {
        const auto po = pPreampOut->load() > 0.5f ? 1.0f : 0.0f;
        preampOutMix  .setCurrentAndTargetValue (po);
        preampOutMixOs.setCurrentAndTargetValue (po);
        const auto pw = pRectPower->load() > 0.5f ? 1.0f : 0.0f;
        rectPowerMixOs.setCurrentAndTargetValue (pw);
        rectPowerMix.setCurrentAndTargetValue (pw);
        rectEl34Mix.setCurrentAndTargetValue (pRectTubes->load() > 0.5f ? 1.0f : 0.0f);
        rectVintageMix.setCurrentAndTargetValue (pRectMode->load() > 0.5f ? 1.0f : 0.0f);
    }

    lastChannel = -1;
    riffARunning = riffAv1Running = riffBRunning = lead5Running = rhythm5Running = false; // Rev3: re-wake from rest
    lead5CircuitRunning = rhythm5CircuitRunning = false;
    rectPathRunning = amp5PathRunning = false; // Rev3.3.4: inaudible amp paths are skipped
    updateParameters();
    tone.snap();     // passive TMBs: start on the session's knobs/channel, no fade-in
    leadTone.snap();
    od.snap();       // Boost clippers: start on the session's Drive/Tone/Level
    sd1.snap();
    od5.snap();
    sd15.snap();
    lead5.snap();    // 5150 Pre Gain networks / Rhythm switches: no fade-in on load
    rhythm5.snap();
    lead5Circuit.snap();
    rhythm5Circuit.snap();
    // Rev3.2: the GEQ-7 circuit runs inside the 4x region (bilinear error < 0.1 dB).
    leadGraphicEq.prepare (osRate, maxChunk * oversampler.getFactor());
    graphicEq.prepare (osRate, maxChunk * oversampler.getFactor()); // after params: snaps EQ to current settings (no fade-in on load)
    rectEqRunning = leadEqRunning = false;
    tuner.prepare (sampleRate, maxChunk);
    // Rev3.3 PITCH: after updateParameters(), so it starts on the session's
    // settings (no fade-in). Its latency is deliberately NOT added to
    // setLatencySamples (docs/pitch-shift.md).
    for (auto& pp : pitchPedals)
        pp.prepare (sampleRate, maxChunk, numCh);
}

void JuicyboiAudioProcessor::releaseResources()
{
    oversampler.reset();
    leadOversampler.reset();
    leadStereoLinked = true;
    revFStereoLinked = true;
    revFRunning = false;
    lead5CircuitRunning = rhythm5CircuitRunning = false;
}

bool JuicyboiAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    // mono->mono, mono->stereo (typical guitar DI), stereo->stereo
    if (in == juce::AudioChannelSet::mono())
        return true;

    // Standalone: the audio device hands us however many interface inputs are
    // ticked in Audio/MIDI Settings (e.g. Scarlett 4i4 inputs 1..4). Accept any
    // count; processBlock folds them down to one mono guitar signal, so the
    // guitar is heard whichever input it is plugged into.
    if (wrapperType == wrapperType_Standalone)
        return ! in.isDisabled();

    return in == out;
}

//==============================================================================
void JuicyboiAudioProcessor::updateParameters()
{
    modelMix.setTargetValue (pPreampModel->load() > 0.5f ? 1.0f : 0.0f);
    inputGain .setTargetValue (taper::inputKnobToGain (pInputTrim->load()));
    masterGain.setTargetValue (taper::masterKnobToGain (pMaster->load()));
    bypassMix .setTargetValue (pBypass->load() > 0.5f ? 1.0f : 0.0f);
    odMix     .setTargetValue (pOdEnable->load() > 0.5f ? 1.0f : 0.0f);
    odTypeMix .setTargetValue (pOdType->load() > 0.5f ? 1.0f : 0.0f); // 1 = SD-1

    const auto ch = pChannel->load() > 0.5f ? 1 : 0;
    channelMix.setTargetValue ((float) ch);
    redVoiceMix.setTargetValue (redVoiceTarget()); // 1 = v2 (always, Rev3.5.1)

    // Boost Drive/Tone/Level are targets; the stages smooth them per sample.
    const auto odDrive01 = pOdDrive->load() / 10.0f;
    const auto odTone01  = pOdTone->load() / 10.0f;
    const auto odLvl     = taper::boostLevelKnobToGain (pOdLevel->load());
    od.setParameters (odDrive01, odTone01, odLvl);
    sd1.setParameters (odDrive01, odTone01, odLvl);

    const auto gain01 = pGain->load() / 10.0f;
    riffA.setGain (gain01);
    riffAv1.setGain (gain01);
    riffB.setGain (gain01);
    revFCascade.setGain (gain01);

    if (ch != lastChannel)
    {
        lastChannel = ch;
        tone.setVoicing (ch == 0 ? voicingA : voicingB);
    }

    tone.setKnobs (pBass->load(), pMid->load(), pTreble->load(), pPresence->load());

    {
        std::array<float, dsp::GraphicEq::numBands> eqDb {};
        for (size_t b = 0; b < eqDb.size(); ++b)
            eqDb[b] = pEqBands[b]->load();
        graphicEq.setParameters (pEqEnable->load() > 0.5f, eqDb, pEqLevel->load());
    }

    cab.setParameters (pCabEnable->load() > 0.5f, pCabBlend->load(), taper::cabLevelKnobToGain (pCabLevel->load()),
                       pCabHpf->load(), pCabLpf->load());

    gate.setParameters (pGateEnable->load() > 0.5f, pGateThresh->load(), pGateHold->load(), pGateRelease->load());

    // Rev2.4: the 5150's own set (docs/per-amp-state.md)
    {
        using S = params::AmpSlot;
        odMix5    .setTargetValue (p5 (S::odEnable) > 0.5f ? 1.0f : 0.0f);
        odTypeMix5.setTargetValue (p5 (S::odType) > 0.5f ? 1.0f : 0.0f);
        const auto d5 = p5 (S::odDrive) / 10.0f, t5 = p5 (S::odTone) / 10.0f;
        const auto l5 = taper::boostLevelKnobToGain (p5 (S::odLevel));
        od5.setParameters (d5, t5, l5);
        sd15.setParameters (d5, t5, l5);

        lead5.setPreGain (p5LeadPre->load());
        rhythm5.setPreGain (p5RhythmPre->load());
        lead5Circuit.setPreGain (p5LeadPre->load());
        rhythm5Circuit.setPreGain (p5RhythmPre->load());
        const bool hi5 = p5Input->load() > 0.5f;
        lead5.setHighInput (hi5);
        rhythm5.setHighInput (hi5);
        lead5Circuit.setHighInput (hi5);
        rhythm5Circuit.setHighInput (hi5);
        const bool brt5 = p5Bright->load() > 0.5f, crn5 = p5Crunch->load() > 0.5f;
        rhythm5.setSwitches (brt5, crn5);
        rhythm5Circuit.setSwitches (brt5, crn5);
        chMix5.setTargetValue (p5Channel->load() > 0.5f ? 1.0f : 0.0f);
        m5150CircuitMix.setTargetValue (p5Voicing->load() > 0.5f ? 1.0f : 0.0f);
        postLead5.setTargetValue (dsp::Power5150::postGain (p5LeadPost->load()));
        postRhythm5.setTargetValue (dsp::Power5150::postGain (p5RhythmPost->load()));
        leadTone.setKnobs (p5Low->load(), p5Mid->load(), p5High->load());
        leadPresence.setPosition (pLeadPresence->load());
        leadResonance.setPosition (pLeadResonance->load());

        std::array<float, dsp::GraphicEq::numBands> eqDb {};
        for (size_t b = 0; b < eqDb.size(); ++b)
            eqDb[b] = p5 ((S) ((int) S::eq100 + (int) b));
        leadGraphicEq.setParameters (p5 (S::eqEnable) > 0.5f, eqDb, p5 (S::eqLevel));
        cab5.setParameters (p5 (S::cabEnable) > 0.5f, p5 (S::cabMicBlend), taper::cabLevelKnobToGain (p5 (S::cabLevel)),
                            p5CabHpf->load(), p5CabLpf->load());
        gate5.setParameters (p5 (S::gateEnable) > 0.5f, p5 (S::gateThreshold), p5 (S::gateHold), p5 (S::gateRelease));
    }

    const auto po = pPreampOut->load() > 0.5f ? 1.0f : 0.0f;
    preampOutMix  .setTargetValue (po);
    preampOutMixOs.setTargetValue (po);

    // Rev3.5 Rectifier power section
    {
        const auto pw = pRectPower->load() > 0.5f ? 1.0f : 0.0f;
        rectPowerMixOs.setTargetValue (pw);
        rectPowerMix.setTargetValue (pw);
        rectEl34Mix.setTargetValue (pRectTubes->load() > 0.5f ? 1.0f : 0.0f);
        rectVintageMix.setTargetValue (pRectMode->load() > 0.5f ? 1.0f : 0.0f);
        rectRevFMix.setTargetValue (pRectVoicing->load() > 0.5f ? 1.0f : 0.0f);
    }

    tuner.setEnabled (pTunerOn->load() > 0.5f);
    tuner.setReference (pTunerRef->load());

    // Rev3.3 PITCH pedal (per amp)
    for (size_t a = 0; a < 2; ++a)
    {
        using PS = params::PitchSlot;
        auto v = [this, a] (PS s) { return pPitch[a][(size_t) s]->load(); };
        dsp::PitchPedal::Settings ps;
        ps.on = v (PS::on) > 0.5f;
        ps.shift = v (PS::shift);
        ps.detuneCents = v (PS::detune);
        ps.mix = v (PS::mix);
        ps.sweep = v (PS::sweep);
        ps.whammy = v (PS::whammy) > 0.5f;
        ps.transpose = v (PS::transpose) > 0.5f;
        ps.harmony = v (PS::harmony) > 0.5f;
        ps.poly = v (PS::poly) > 0.5f;
        pitchPedals[a].setParameters (ps);
    }
}

void JuicyboiAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const auto numIn  = getTotalNumInputChannels();
    const auto numOut = getTotalNumOutputChannels();
    const auto numSamples = buffer.getNumSamples();

    const auto mono = foldStandaloneInputsToMono (buffer);

    for (auto ch = (mono ? 1 : numIn); ch < numOut; ++ch)
        buffer.clear (ch, 0, numSamples);

    const auto numProc = mono ? 1 : juce::jmin (numIn, dsp::kMaxChannels, buffer.getNumChannels());
    if (numProc <= 0 || numSamples == 0)
        return;

    updateParameters();

    // Rev3.2 tuner: listens to the raw (folded) input, first in the chain.
    if (tuner.wantsInput())
    {
        if (numProc == 1)
            tuner.push (buffer.getReadPointer (0), numSamples);
        else
        {
            float tmp[256];
            for (int s0 = 0; s0 < numSamples; s0 += 256)
            {
                const auto n = juce::jmin (256, numSamples - s0);
                for (int i = 0; i < n; ++i)
                {
                    float sum = 0.0f;
                    for (int ch = 0; ch < numProc; ++ch) sum += buffer.getReadPointer (ch)[s0 + i];
                    tmp[i] = sum / (float) numProc;
                }
                tuner.push (tmp, n);
            }
        }
    }

    // Hosts may exceed the prepared block size: process in safe chunks.
    for (int start = 0; start < numSamples; start += maxChunk)
        processChunk (buffer, start, juce::jmin (maxChunk, numSamples - start), numProc);

    finaliseOutputs (buffer, mono);

    // TU-3-style mute while the tuner is on (no-op, untouched buffer, when off).
    tuner.applyMute (buffer.getArrayOfWritePointers(), juce::jmin (numOut, buffer.getNumChannels()), numSamples);
}

bool JuicyboiAudioProcessor::foldStandaloneInputsToMono (juce::AudioBuffer<float>& buffer) const
{
    const auto numIn = juce::jmin (getTotalNumInputChannels(), buffer.getNumChannels());

    if (numIn <= 1)
        return numIn == 1;

    if (wrapperType != wrapperType_Standalone)
        return false; // plugin hosts: keep true stereo-in -> stereo-out

    // Standalone: sum every active interface input into channel 0, so a mono
    // guitar on Scarlett input 1 (or 2/3/4) always reaches the preamp even when
    // several input checkboxes are ticked or the device opens as stereo.
    const auto n = buffer.getNumSamples();
    for (int ch = 1; ch < numIn; ++ch)
        buffer.addFrom (0, 0, buffer, ch, 0, n);

    return true;
}

void JuicyboiAudioProcessor::processChunk (juce::AudioBuffer<float>& buffer, int start, int len, int numProc)
{
    // 0) Latency-aligned dry copy for the bypass crossfade
    for (int ch = 0; ch < numProc; ++ch)
    {
        const auto* src = buffer.getReadPointer (ch, start);
        auto* dst = dryBuffer.getWritePointer (ch);
        for (int i = 0; i < len; ++i)
        {
            dryDelay.pushSample (ch, src[i]);
            dst[i] = dryDelay.popSample (ch);
        }
    }

    // 1) Shared input calibration (input_trim). The Rectifier's in-place
    //    multiply is unchanged from Rev2.4; the 5150 then hears the same
    //    trimmed guitar (m5150_input_trim is unused / hidden).
    for (int i = 0; i < len; ++i)
    {
        const auto g = inputGain.getNextValue();
        for (int ch = 0; ch < numProc; ++ch)
            buffer.getWritePointer (ch, start)[i] *= g;
    }
    for (int ch = 0; ch < numProc; ++ch)
        leadBuffer.copyFrom (ch, 0, buffer, ch, start, len);

    // 1a) Rev3.3 PITCH pedal: first stomp after the tuner, before each amp's
    //     Boost, at the base rate. Off (and faded) = the buffers are not touched.
    //     Like the solved cascades, an amp that cannot be heard skips its pedal
    //     (its shifter history restarts when it becomes audible again).
    {
        const bool warmAll = keepAllCascadesWarm;
        const bool audible[2] { warmAll || modelMix.getCurrentValue() < 1.0f || modelMix.isSmoothing(),
                                warmAll || modelMix.getCurrentValue() > 0.0f || modelMix.isSmoothing() };
        for (int a = 0; a < 2; ++a)
        {
            auto& pp = pitchPedals[(size_t) a];
            if (! audible[a]) { pp.resetEngines(); continue; }
            float* chans[dsp::kMaxChannels] {};
            for (int ch = 0; ch < numProc; ++ch)
                chans[ch] = a == 0 ? buffer.getWritePointer (ch, start) : leadBuffer.getWritePointer (ch);
            pp.process (chans, numProc, len);
        }
    }

    // 1b) Gate keys: clean post-trim guitar (mono sum), captured before any
    //     gain stage so the detector follows picking, not preamp hiss.
    {
        auto* k = keyBuffer.getWritePointer (0);
        auto* k5 = keyBuffer5.getWritePointer (0);
        const auto norm = 1.0f / (float) numProc;
        for (int i = 0; i < len; ++i)
        {
            float sum = 0.0f, sum5 = 0.0f;
            for (int ch = 0; ch < numProc; ++ch)
            {
                sum += buffer.getReadPointer (ch, start)[i];
                sum5 += leadBuffer.getReadPointer (ch)[i];
            }
            k[i] = sum * norm;
            k5[i] = sum5 * norm;
        }
    }

    // 2) Nonlinear section at 4x: per-amp boost -> preamp -> TMB -> recovery
    auto block = juce::dsp::AudioBlock<float> (buffer)
                     .getSubsetChannelBlock (0, (size_t) numProc)
                     .getSubBlock ((size_t) start, (size_t) len);

    auto leadBlock = juce::dsp::AudioBlock<float> (leadBuffer)
                         .getSubsetChannelBlock (0, (size_t) numProc).getSubBlock (0, (size_t) len);
    // Rev3: the solved triode cascades only run while they can be heard (the
    // selected amp / channel / voice, and both sides of any crossfade). A
    // cascade that wakes up restarts from its quiescent point; its crossfade
    // weight starts at 0, so this is click-free.
    const bool warm = keepAllCascadesWarm;
    const bool rectAudible = warm || modelMix.getCurrentValue() < 1.0f || modelMix.isSmoothing();
    const bool amp5Audible = warm || modelMix.getCurrentValue() > 0.0f || modelMix.isSmoothing();
    // Rev3.3.4: an amp that cannot be heard is skipped entirely (no
    // oversampling, no TMB / recovery / power stage on silence). A path that
    // wakes up restarts from rest; its crossfade weight starts at 0.
    if (rectAudible && ! rectPathRunning)
    {
        oversampler.reset(); tone.reset(); rectRecovery.reset(); rectSpeaker.reset(); rectPostHp.reset();
        rectV3B.reset(); rectIron.reset();
    }
    if (amp5Audible && ! amp5PathRunning)
    {
        leadOversampler.reset(); leadTone.reset(); power5.reset();
        leadPresence.reset(); leadResonance.reset(); speaker5.reset();
    }
    rectPathRunning = rectAudible;
    amp5PathRunning = amp5Audible;
    // Rev3.12.1: a stereo host input whose two channels carry the same guitar
    // (duplicated mono DI) does not need the 5150 cascade twice. Only collapse
    // while channel 1's 5150 memory is known to match channel 0, so a later
    // true-stereo block continues from the correct state. Rectifier / Orange
    // still run every channel.
    bool dupRevF = false;
    if (numProc == 2 && rectAudible
        && rectRevFMix.getCurrentValue() >= 1.0f && ! rectRevFMix.isSmoothing()
        && channelMix.getCurrentValue() <= 0.0f && ! channelMix.isSmoothing())
    {
        const auto* a = buffer.getReadPointer (0, start);
        const auto* b = buffer.getReadPointer (1, start);
        bool same = true;
        for (int i = 0; i < len; ++i)
            if (a[i] != b[i]) { same = false; break; }
        if (! same)
            revFStereoLinked = false;
        else if (revFStereoLinked)
            dupRevF = true;
    }
    else if (numProc == 2 && rectAudible)
    {
        revFStereoLinked = false;
    }

    bool dupLead = false;
    if (numProc == 2 && amp5Audible)
    {
        const auto* a = leadBuffer.getReadPointer (0);
        const auto* b = leadBuffer.getReadPointer (1);
        bool same = true;
        for (int i = 0; i < len; ++i)
            if (a[i] != b[i]) { same = false; break; }
        if (! same)
            leadStereoLinked = false;
        else if (leadStereoLinked)
            dupLead = true;
    }

    oversampler.processParallel (block, leadBlock, leadOversampler, rectAudible, amp5Audible,
        [this, numProc, rectAudible, amp5Audible, warm, dupLead, dupRevF] (juce::dsp::AudioBlock<float>& up, juce::dsp::AudioBlock<float>& leadUp)
    {
        const auto n = (int) juce::jmax (up.getNumSamples(), leadUp.getNumSamples());
        for (int i = 0; i < n; ++i)
        {
            od.beginFrame();
            sd1.beginFrame();
            const auto odAmt   = odMix.getNextValue();
            const auto typeAmt = odTypeMix.getNextValue(); // 0 = OD-808, 1 = SD-1
            const auto chAmt   = channelMix.getNextValue();
            const auto rvAmt   = redVoiceMix.getNextValue(); // 0 = Red v1, 1 = Red v2
            const auto revFAmt = rectRevFMix.getNextValue(); // 0 = Red v2, 1 = Rev F Circuit
            const auto spkAmt  = rvAmt * (1.0f - chAmt); // Red v2 share of the Rect output (Rev2.3)
            const auto poOs    = preampOutMixOs.getNextValue(); // 0 = Full Amp, 1 = skip SpeakerLoad
            const auto redRecDrive = recoveryRed + poOs * (recoveryRedPreamp - recoveryRed);
            const auto recDrive = redRecDrive + chAmt * (recoveryOrange - redRecDrive);
            // Rev3.5 power section: weight wP; Preamp Out auto-bypasses it (the
            // real amp's own power section follows the FX return).
            const auto pwOs    = rectPowerMixOs.getNextValue();
            const auto el34Amt = rectEl34Mix.getNextValue();
            const auto vintageAmt = rectVintageMix.getNextValue();
            const auto wP      = pwOs * (1.0f - poOs);
            const bool runPower = rectAudible && (pwOs > 0.0f || rectPowerMixOs.isSmoothing())
                                  && (poOs < 1.0f || preampOutMixOs.isSmoothing());
            if (runPower && ! rectPowerRunning) rectPower.reset (el34Amt, vintageAmt);
            rectPowerRunning = runPower;
            if (runPower) rectPower.beginFrame (el34Amt, vintageAmt);

            // Boost stages needed this frame (both while a crossfade is running)
            const bool boostAudible = odAmt > 0.0f || odMix.isSmoothing();
            const bool runOd  = boostAudible && (typeAmt < 1.0f || odTypeMix.isSmoothing());
            const bool runSd1 = boostAudible && (typeAmt > 0.0f || odTypeMix.isSmoothing());
            if (runOd && ! odRunning)   od.reset();
            if (runSd1 && ! sd1Running) sd1.reset();
            odRunning = runOd;
            sd1Running = runSd1;
            tone.beginFrame();

            // 5150 set: its own boost (same logic), channel relay and Post pots
            od5.beginFrame();
            sd15.beginFrame();
            lead5.beginFrame();
            rhythm5.beginFrame();
            leadTone.beginFrame();
            const auto odAmt5  = odMix5.getNextValue();
            const auto typeAmt5 = odTypeMix5.getNextValue();
            const auto leadAmt = chMix5.getNextValue();       // 0 = Rhythm, 1 = Lead
            const auto circ5Amt = m5150CircuitMix.getNextValue(); // 0 = Standard, 1 = 5150 Circuit
            const auto gLead   = postLead5.getNextValue();
            const auto gRhythm = postRhythm5.getNextValue();
            const bool boostAudible5 = odAmt5 > 0.0f || odMix5.isSmoothing();
            const bool runOd5  = boostAudible5 && (typeAmt5 < 1.0f || odTypeMix5.isSmoothing());
            const bool runSd15 = boostAudible5 && (typeAmt5 > 0.0f || odTypeMix5.isSmoothing());
            if (runOd5 && ! od5Running)   od5.reset();
            if (runSd15 && ! sd15Running) sd15.reset();
            od5Running = runOd5;
            sd15Running = runSd15;

            // Rev3 cascade gating (see above)
            const bool rectMorph = warm || channelMix.isSmoothing() || redVoiceMix.isSmoothing() || rectRevFMix.isSmoothing();
            const bool runA    = rectAudible && (rectMorph || ((1.0f - chAmt) * rvAmt * (1.0f - revFAmt) > 0.0f));
            const bool runRevF = rectAudible && (rectMorph || ((1.0f - chAmt) * rvAmt * revFAmt > 0.0f));
            const bool runAv1  = rectAudible && (rectMorph || ((1.0f - chAmt) * (1.0f - rvAmt) > 0.0f));
            const bool runB    = rectAudible && (rectMorph || chAmt > 0.0f);
            const bool m5Morph    = warm || chMix5.isSmoothing() || m5150CircuitMix.isSmoothing();
            const bool runLead5   = amp5Audible && (m5Morph || (leadAmt > 0.0f && circ5Amt < 1.0f));
            const bool runRhythm5 = amp5Audible && (m5Morph || (leadAmt < 1.0f && circ5Amt < 1.0f));
            const bool runLead5C  = amp5Audible && (m5Morph || (leadAmt > 0.0f && circ5Amt > 0.0f));
            const bool runRhythm5C = amp5Audible && (m5Morph || (leadAmt < 1.0f && circ5Amt > 0.0f));
            if (runA && ! riffARunning)          riffA.reset();
            if (runRevF && ! revFRunning)        revFCascade.reset();
            if (runAv1 && ! riffAv1Running)      riffAv1.reset();
            if (runB && ! riffBRunning)          riffB.reset();
            if (runLead5 && ! lead5Running)      lead5.reset();
            if (runRhythm5 && ! rhythm5Running)  rhythm5.reset();
            if (runLead5C && ! lead5CircuitRunning)     lead5Circuit.reset();
            if (runRhythm5C && ! rhythm5CircuitRunning) rhythm5Circuit.reset();
            riffARunning = runA; revFRunning = runRevF; riffAv1Running = runAv1; riffBRunning = runB;
            lead5Running = runLead5; rhythm5Running = runRhythm5;
            lead5CircuitRunning = runLead5C; rhythm5CircuitRunning = runRhythm5C;
            if (runRevF) revFCascade.beginFrame();
            if (runLead5C) lead5Circuit.beginFrame();
            if (runRhythm5C) rhythm5Circuit.beginFrame();
            float revFCh0 = 0.0f, boostedCh0 = 0.0f;

            for (int ch = 0; ch < numProc; ++ch)
            {
              if (rectAudible)
              {
                auto* d = up.getChannelPointer ((size_t) ch);
                const auto x = d[i];

                // Type and on/off are short equal-gain crossfades so switching
                // never clicks. Rev2.2: the solved clippers only run while they
                // are audible (a stage restarts from rest when it is needed).
                float boosted;
                if (dupRevF && ch == 1)
                    boosted = boostedCh0;
                else
                {
                    const auto odOut  = runOd  ? od.process (x, ch)  : x;
                    const auto sd1Out = runSd1 ? sd1.process (x, ch) : x;
                    const auto wet    = odOut + typeAmt * (sd1Out - odOut);
                    boosted = x + odAmt * (wet - x);
                    if (ch == 0) boostedCh0 = boosted;
                }

                // All cascades run (state stays warm); Red v1/v2, Rev F Circuit and
                // Red/Orange switching are short equal-gain crossfades.
                // Rev3.9: Red v2 only, the V3B cathode follower between V3A and the TMB
                float a2;
                if (revFAmt <= 0.0f)
                    a2 = runA ? rectV3B.process (riffA.process (boosted, ch), ch) : 0.0f;
                else if (revFAmt >= 1.0f)
                {
                    if (dupRevF && ch == 1)
                        a2 = revFCh0;
                    else
                    {
                        a2 = runRevF ? revFCascade.process (boosted, ch) : 0.0f;
                        if (ch == 0) revFCh0 = a2;
                    }
                }
                else
                {
                    const auto a2Red  = runA    ? rectV3B.process (riffA.process (boosted, ch), ch) : 0.0f;
                    const auto a2RevF = runRevF ? revFCascade.process (boosted, ch) : 0.0f;
                    a2 = a2Red + revFAmt * (a2RevF - a2Red);
                }
                const auto a1 = runAv1 ? riffAv1.process (boosted, ch) : 0.0f;
                // exact endpoints when settled (a gated-off cascade contributes nothing)
                const auto a  = rvAmt >= 1.0f ? a2 : (rvAmt <= 0.0f ? a1 : a1 + rvAmt * (a2 - a1));
                const auto b  = runB   ? riffB.process (boosted, ch)   : 0.0f;

                // Passive TMB, then the post-stack recovery gain (both at 4x)
                const auto rect = tone.process (chAmt >= 1.0f ? b : (chAmt <= 0.0f ? a : a + chAmt * (b - a)), ch);
                // Rev3.5: with the power section on, the recovery / PI headroom
                // follows supply node C (sag reaches the phase inverter).
                float rec;
                if (wP > 0.0f)
                {
                    const auto sc = 1.0f + wP * (rectPower.piHeadroom (ch) - 1.0f);
                    rec = sc * rectRecovery.process (rect / sc, recDrive, ch);
                }
                else
                    rec = rectRecovery.process (rect, recDrive, ch);
                // Rev2.3: Red v2 power-amp / 4x12 low-end interaction. Linear,
                // always running (warm state); weight 0 (Red v1, Orange) passes
                // `rec` through untouched, so those voices stay bit-identical.
                // Rev3.7 (docs/rect-tight.md): the real amp's PI -> power-grid coupling
                // (C31/C32 .047uF -> R223/R222 220K, 15.4 Hz) strips the DC / sub-bass the
                // asymmetric recovery stage makes. Red share only, POWER-off path (RectPower
                // has its own), faded out by Preamp Out (the external amp has that coupling).
                // Off (Rev3.6 voicing): `rec` untouched.
                auto recP = rec;
                if (rectPostHpOn)
                {
                    const auto h = rectPostHp.process (rec, ch) * rectPostGain;
                    const auto wh = spkAmt * (1.0f - poOs);
                    recP = wh >= 1.0f ? h : rec + wh * (h - rec);
                }
                // Rev3.9: 562105 OT iron (core saturation + leakage roll-off), Red v2 share,
                // POWER-off path, faded out by Preamp Out like the PI coupling above.
                if (rectIron.enabled())
                {
                    const auto h = rectIron.process (recP, ch);
                    const auto wh = spkAmt * (1.0f - poOs);
                    recP = wh >= 1.0f ? h : recP + wh * (h - recP);
                }
                const auto spk  = rectSpeaker.process (recP, ch);
                // Full Amp (poOs == 0): exact previous blend, so Red v2 fixtures stay
                // bit-identical. Preamp Out fades the 4x12 load out (Red v1 / Orange
                // already pass `rec` through, so they are unaffected).
                auto out = poOs <= 0.0f
                               ? (spkAmt > 0.0f ? recP + spkAmt * (spk - recP) : recP)
                               : recP + (spkAmt * (1.0f - poOs)) * (spk - recP);
                // Rev3.5: power section + its own 4x12 load (replaces the Red v2
                // bump, so the low end is not counted twice). POWER off and
                // settled: never entered, bit-identical to Rev3.4.1.
                if (runPower)
                {
                    const auto pw = rectPower.process (rec, ch, el34Amt, vintageAmt);
                    if (wP > 0.0f) out += wP * (pw - out);
                }
                d[i] = out;
              }
              if (amp5Audible && dupLead && ch == 1)
              {
                // Duplicate of channel 0: reuse that cascade result.
                auto* l = leadUp.getChannelPointer (1);
                l[i] = leadUp.getChannelPointer (0)[i];
              }
              else if (amp5Audible)
              {

                // 5150: both channels run (warm); the relay is a short crossfade
                // after each channel's Post pot (the TMB between is linear and
                // shared, so Post-before-TMB is the same signal as on the amp).
                auto* l = leadUp.getChannelPointer ((size_t) ch);
                const auto x5 = l[i];
                const auto od5Out  = runOd5  ? od5.process (x5, ch)  : x5;
                const auto sd15Out = runSd15 ? sd15.process (x5, ch) : x5;
                const auto boosted5 = x5 + odAmt5 * ((od5Out + typeAmt5 * (sd15Out - od5Out)) - x5);
                float rhy, ld;
                if (circ5Amt <= 0.0f)
                {
                    rhy = runRhythm5 ? rhythm5.process (boosted5, ch) * gRhythm : 0.0f;
                    ld  = runLead5   ? lead5.process (boosted5, ch) * gLead     : 0.0f;
                }
                else if (circ5Amt >= 1.0f)
                {
                    rhy = runRhythm5C ? rhythm5Circuit.process (boosted5, ch) * gRhythm : 0.0f;
                    ld  = runLead5C   ? lead5Circuit.process (boosted5, ch) * gLead     : 0.0f;
                }
                else
                {
                    const auto rhyS = runRhythm5  ? rhythm5.process (boosted5, ch) * gRhythm        : 0.0f;
                    const auto rhyC = runRhythm5C ? rhythm5Circuit.process (boosted5, ch) * gRhythm : 0.0f;
                    const auto ldS  = runLead5    ? lead5.process (boosted5, ch) * gLead            : 0.0f;
                    const auto ldC  = runLead5C   ? lead5Circuit.process (boosted5, ch) * gLead     : 0.0f;
                    rhy = rhyS + circ5Amt * (rhyC - rhyS);
                    ld  = ldS  + circ5Amt * (ldC  - ldS);
                }
                l[i] = power5.process (leadTone.process (leadAmt >= 1.0f ? ld : (leadAmt <= 0.0f ? rhy : rhy + leadAmt * (ld - rhy)), ch), ch);
              }
            }
        }

        // 3b) GEQ-7 pedal, one per amp with its own settings (Rev2.4), at 4x
        //     (Rev3.2 circuit model). An inaudible amp skips its EQ and restarts
        //     it from rest when needed (its crossfade weight starts at 0).
        {
            float* rect[dsp::kMaxChannels] {}, *alt[dsp::kMaxChannels] {};
            if (rectAudible)
            {
                for (int ch = 0; ch < numProc; ++ch) rect[ch] = up.getChannelPointer ((size_t) ch);
                if (! rectEqRunning) graphicEq.reset();
                graphicEq.process (rect, numProc, n);
            }
            if (amp5Audible)
            {
                for (int ch = 0; ch < numProc; ++ch) alt[ch] = leadUp.getChannelPointer ((size_t) ch);
                if (! leadEqRunning) leadGraphicEq.reset();
                leadGraphicEq.process (alt, numProc, n);
            }
            rectEqRunning = rectAudible;
            leadEqRunning = amp5Audible;
        }
    });

    if (dupRevF)
    {
        od.copyChannelState (0, 1);
        sd1.copyChannelState (0, 1);
        revFCascade.copyChannelState (0, 1);
    }
    if (dupLead)
    {
        od5.copyChannelState (0, 1);
        sd15.copyChannelState (0, 1);
        lead5.copyChannelState (0, 1);
        rhythm5.copyChannelState (0, 1);
        lead5Circuit.copyChannelState (0, 1);
        rhythm5Circuit.copyChannelState (0, 1);
        leadTone.copyChannelState (0, 1);
        power5.copyChannelState (0, 1);
    }

    // 3) Tone stacks, recovery and the GEQ-7 run inside the oversampled region (step 2).

    // Preamp Out copies the post-EQ (pre-cab, and for the 5150 pre-Presence /
    // Resonance / speaker-load) signal so the fade can mix it back in. When
    // the mode is settled Full Amp this is skipped and the path below is
    // byte-for-byte the previous build.
    const bool preampOutActive = preampOutMix.isSmoothing() || preampOutMix.getCurrentValue() > 0.0f;
    if (preampOutActive)
    {
        for (int ch = 0; ch < numProc; ++ch)
        {
            preampBuffer.copyFrom (ch, 0, buffer, ch, start, len);
            preampBuffer5.copyFrom (ch, 0, leadBuffer, ch, 0, len);
        }
    }

    // 3c) 5150 Presence + Resonance (one NFB loop) and the 4x12 load, whose
    //     output impedance follows the same loop (Resonance acts at the cab peak).
    speaker5.setLoop (leadResonance.resistance(), leadPresence.resistance());
    for (int i = 0; i < (amp5Audible ? len : 0); ++i)
    {
        leadPresence.beginFrame();
        leadResonance.beginFrame (leadPresence.resistance());
        if ((i & 31) == 0) speaker5.setLoop (leadResonance.resistance(), leadPresence.resistance());
        speaker5.beginFrame();
        for (int ch = 0; ch < numProc; ++ch)
        {
            auto& v = leadBuffer.getWritePointer (ch)[i];
            v = speaker5.process (leadResonance.process (leadPresence.process (v, ch), ch), ch);
        }
    }

    // 4) Cab IR sims (post-IR HPF/LPF on the wet path), one per amp (no-op when
    //    that Cab is off). An amp that is
    //    fully faded out, or fully in Preamp Out, skips its convolution; it
    //    restarts clean when needed.
    {
        const auto m = modelMix.getCurrentValue();
        const auto poNow = preampOutMix.getCurrentValue();
        const bool cabWanted = poNow < 1.0f || preampOutMix.isSmoothing();
        const bool audible[2] { cabWanted && (m < 1.0f || modelMix.isSmoothing()),
                                cabWanted && (m > 0.0f || modelMix.isSmoothing()) };
        for (int a = 0; a < 2; ++a)
        {
            if (! audible[a]) { cabIdle[a] = true; continue; }
            auto& c = cabFor (a);
            if (cabIdle[a]) { c.reset(); cabIdle[a] = false; }
            auto& src = a == 0 ? buffer : leadBuffer;
            c.process (juce::dsp::AudioBlock<float> (src)
                           .getSubsetChannelBlock (0, (size_t) numProc)
                           .getSubBlock ((size_t) (a == 0 ? start : 0), (size_t) len));
        }
    }

    // 4b) Preamp Out crossfade: mix the post-EQ preamp signal (no cab, and for
    //     the 5150 no Presence/Resonance/speaker load) with the Full Amp path.
    //     Settled Full Amp never enters this block (bit-identical).
    if (preampOutActive)
    {
        for (int i = 0; i < len; ++i)
        {
            const auto po = preampOutMix.getNextValue();
            for (int ch = 0; ch < numProc; ++ch)
            {
                auto& r = buffer.getWritePointer (ch, start)[i];
                auto& l = leadBuffer.getWritePointer (ch)[i];
                const auto rPre = preampBuffer.getReadPointer (ch)[i] * preampOutGain;
                const auto lPre = preampBuffer5.getReadPointer (ch)[i] * preampOutGain;
                // Exact assign at the endpoints: r += 1*(pre-r) is not bit-identical
                // to r = pre (rounding), and would leak Presence/cab by 1 ULP.
                if (po >= 1.0f)      { r = rPre; l = lPre; }
                else if (po > 0.0f)  { r += po * (rPre - r); l += po * (lPre - l); }
            }
        }
    }

    // 4c) Gate VCAs after the cabs / Preamp Out mix (true bypass when off), each
    //     keyed from its own post-trim input. The key runs ~oversampler-latency
    //     ahead of the wet path: a tiny look-ahead so pick attacks are never clipped.
    {
        float* chans[dsp::kMaxChannels] {}, *chans5[dsp::kMaxChannels] {};
        for (int ch = 0; ch < numProc; ++ch)
        {
            chans[ch] = buffer.getWritePointer (ch, start);
            chans5[ch] = leadBuffer.getWritePointer (ch);
        }
        gate.process (keyBuffer.getReadPointer (0), chans, numProc, len);
        gate5.process (keyBuffer5.getReadPointer (0), chans5, numProc, len);
    }

    // 4d) Rev3.3.4: 5150 output ceiling (no Master; Presence/Resonance can push
    //     riffs past 0 dBFS -> interface clipping). Transparent below -3.1 dBFS.
    if (amp5Audible)
        for (int ch = 0; ch < numProc; ++ch)
        {
            auto* l = leadBuffer.getWritePointer (ch);
            for (int i = 0; i < len; ++i)
                l[i] = dsp::OutputCeiling::process (l[i]);
        }

    // 5) Rectifier master, model crossfade (the 5150 has no Master: its Post
    //    pots set its level), 6) bypass crossfade
    for (int i = 0; i < len; ++i)
    {
        const auto m  = masterGain.getNextValue();
        const auto bp = bypassMix.getNextValue();
        const auto mix = modelMix.getNextValue();
        // Rev3.5: while the Rectifier power section is on, its output (after
        // Master) gets the same ceiling as the 5150. Weight 0 = untouched.
        const auto cw = rectPowerMix.getNextValue() * (1.0f - preampOutMix.getCurrentValue());

        for (int ch = 0; ch < numProc; ++ch)
        {
            auto* d = buffer.getWritePointer (ch, start);
            auto wet = d[i] * m;
            if (cw > 0.0f) wet += cw * (dsp::OutputCeiling::process (wet) - wet);
            if (mix > 0.0f)
            {
                const auto alt = leadBuffer.getReadPointer (ch)[i];
                wet = mix >= 1.0f ? alt : wet + mix * (alt - wet);
            }
            const auto dry = dryBuffer.getReadPointer (ch)[i];
            d[i] = wet + bp * (dry - wet);
        }
    }
}

void JuicyboiAudioProcessor::finaliseOutputs (juce::AudioBuffer<float>& buffer, bool monoIn)
{
    // Mono guitar in -> copy processed mono to remaining outputs
    if (monoIn)
        for (int ch = 1; ch < juce::jmin (getTotalNumOutputChannels(), buffer.getNumChannels()); ++ch)
            buffer.copyFrom (ch, 0, buffer, 0, 0, buffer.getNumSamples());
}

void JuicyboiAudioProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    // Host-side bypass: pass dry audio delayed by our reported latency.
    juce::ScopedNoDenormals noDenormals;
    const auto numIn  = getTotalNumInputChannels();
    const auto numOut = getTotalNumOutputChannels();
    const auto mono = foldStandaloneInputsToMono (buffer);
    const auto numProc = mono ? 1 : juce::jmin (numIn, dsp::kMaxChannels, buffer.getNumChannels());

    for (auto ch = (mono ? 1 : numIn); ch < numOut; ++ch)
        buffer.clear (ch, 0, buffer.getNumSamples());

    for (int ch = 0; ch < numProc; ++ch)
    {
        auto* d = buffer.getWritePointer (ch);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            dryDelay.pushSample (ch, d[i]);
            d[i] = dryDelay.popSample (ch);
        }
    }

    finaliseOutputs (buffer, mono);
}

//==============================================================================
bool JuicyboiAudioProcessor::loadCabIR (int amp, int slot, const juce::File& file)
{
    if (amp < 0 || amp > 1 || slot < 0 || slot >= dsp::CabSim::numSlots || ! cabFor (amp).loadImpulseResponse (slot, file))
        return false;
    cabFiles[(size_t) amp][(size_t) slot] = file;
    return true;
}

void JuicyboiAudioProcessor::clearCabIR (int amp, int slot)
{
    if (amp < 0 || amp > 1 || slot < 0 || slot >= dsp::CabSim::numSlots) return;
    cabFor (amp).clearSlot (slot);
    cabFiles[(size_t) amp][(size_t) slot] = juce::File();
}

juce::File JuicyboiAudioProcessor::getCabIRFile (int amp, int slot) const
{
    return (amp >= 0 && amp <= 1 && slot >= 0 && slot < dsp::CabSim::numSlots) ? cabFiles[(size_t) amp][(size_t) slot] : juce::File();
}

void JuicyboiAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty (stateVersionKey, taper::stateVersion, nullptr);
    state.setProperty (toneRevisionKey, toneRevision, nullptr);
    for (int a = 0; a < 2; ++a)
        for (int s = 0; s < dsp::CabSim::numSlots; ++s)
            state.setProperty (params::ampIrKey (a, s), cabFiles[(size_t) a][(size_t) s].getFullPathName(), nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

float JuicyboiAudioProcessor::leadPostForMaster (float masterKnob)
{
    // Same small-signal level change as the old Master move from its default
    // (Master 6.5 <-> Post 5): Post gain = audio taper, Master = LevelTaper.
    const auto ratio = taper::masterKnobToGain (masterKnob) / taper::masterKnobToGain (taper::masterDefaultKnob);
    if (ratio <= 0.0f) return 0.0f;
    const auto g = (double) ratio * dsp::audioTaper (5.0);
    return (float) juce::jlimit (0.0, 10.0, 10.0 * std::log10 (99.0 * g + 1.0) / 2.0);
}

void JuicyboiAudioProcessor::migrateToPerAmp (juce::ValueTree& tree)
{
    auto valueOf = [this, &tree] (const char* pid) -> float
    {
        const auto child = tree.getChildWithProperty ("id", pid);
        if (child.isValid() && child.hasProperty ("value"))
            return (float) child.getProperty ("value");
        auto* p = apvts.getParameter (pid);
        return p != nullptr ? p->convertFrom0to1 (p->getDefaultValue()) : 0.0f;
    };
    auto setValue = [&tree] (const char* pid, float v)
    {
        auto child = tree.getChildWithProperty ("id", pid);
        if (! child.isValid())
        {
            child = juce::ValueTree ("PARAM");
            child.setProperty ("id", pid, nullptr);
            tree.addChild (child, -1, nullptr);
        }
        child.setProperty ("value", v, nullptr);
    };

    // Every per-amp slot (boost, post EQ, cab, gate, and unused m5150_input_trim):
    // the old value goes into the 5150's set too; the legacy IDs remain the
    // Rectifier's set. input_trim is the shared calibration and already holds
    // the Rectifier / legacy input level, so old sessions keep that level.
    for (int s = 0; s < params::numAmpSlots; ++s)
        setValue (params::ampId (1, (params::AmpSlot) s), valueOf (params::ampId (0, (params::AmpSlot) s)));

    // The old 5150 was the Lead channel on the shared Gain/Bass/Mid/Treble.
    setValue (params::id::m5150Channel, 1.0f);
    setValue (params::id::m5150LeadPre, valueOf (params::id::gain));
    setValue (params::id::m5150Low,     valueOf (params::id::bass));
    setValue (params::id::m5150Mid,     valueOf (params::id::mid));
    setValue (params::id::m5150High,    valueOf (params::id::treble));
    // No Master on the 5150: its level moves to the Post pots.
    const auto post = leadPostForMaster (valueOf (params::id::master));
    setValue (params::id::m5150LeadPost, post);
    setValue (params::id::m5150RhythmPost, post);
    // New Rhythm controls start at their defaults (not selected by old sessions).
    for (auto* pid : { params::id::m5150RhythmPre, params::id::m5150Bright, params::id::m5150Crunch })
    {
        auto* p = apvts.getParameter (pid);
        setValue (pid, p->convertFrom0to1 (p->getDefaultValue()));
    }

    for (int s = 0; s < dsp::CabSim::numSlots; ++s)
        tree.setProperty (params::ampIrKey (1, s), tree.getProperty (params::ampIrKey (0, s), juce::String()), nullptr);
}

void JuicyboiAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            // Older states store some level knobs in dB; convert them to the 0–10
            // knobs so the session plays at exactly the same level.
            //   v1 (no property): Input, Master, Boost Level, Cab Level in dB
            //   v2:               Boost Level, Cab Level in dB
            const int loadedVersion = (int) tree.getProperty (stateVersionKey, 1);
            auto convert = [&tree] (const char* pid, auto&& dbToKnob)
            {
                auto child = tree.getChildWithProperty ("id", pid);
                if (child.isValid() && child.hasProperty ("value"))
                    child.setProperty ("value", (float) dbToKnob ((double) child.getProperty ("value")), nullptr);
            };
            if (loadedVersion < 2)
            {
                convert (params::id::inputTrim, taper::inputDbToKnob);
                convert (params::id::master,    taper::masterDbToKnob);
            }
            if (loadedVersion < 3)
            {
                convert (params::id::odLevel,  taper::boostLevelDbToKnob);
                convert (params::id::cabLevel, taper::cabLevelDbToKnob);
            }
            // v4 (Rev2.4): per-amp settings. Old values go into every amp's set.
            if (loadedVersion < 4)
                migrateToPerAmp (tree);

            // Rev3.5: sessions saved before the Rectifier power section load with
            // it OFF (bit-identical to Rev3.4.1); fresh instances default to ON.
            const bool rectPowerWasInState = tree.getChildWithProperty ("id", params::id::rectPower).isValid();
            if (! rectPowerWasInState)
            {
                juce::ValueTree child ("PARAM");
                child.setProperty ("id", params::id::rectPower, nullptr);
                child.setProperty ("value", 0.0f, nullptr);
                tree.addChild (child, -1, nullptr);
            }

            // Rev3.5.1: Rev3.5.0 sessions (power section present, no rect_mode) were
            // saved with the global NFB, so they load as Vintage and sound as saved
            // (Tube rect_rectifier is ignored: the rectifier is the Silicon Diode).
            // Sessions before Rev3.5 have POWER off, where the mode is inaudible.
            if (! tree.getChildWithProperty ("id", params::id::rectMode).isValid())
            {
                juce::ValueTree child ("PARAM");
                child.setProperty ("id", params::id::rectMode, nullptr);
                child.setProperty ("value", rectPowerWasInState ? 1.0f : 0.0f, nullptr);
                tree.addChild (child, -1, nullptr);
            }

            // Rev3.6 (docs/rev3.6-back-to-rev2.md): the amp is the Rev2.4 tone again and
            // the power section defaults to OFF. Sessions saved before Rev3.6 (Rev3.5.x
            // states have it ON by default, including the Standalone's own saved state)
            // load with POWER off so they open on the restored tone; the tube choice
            // and VINT/MDRN stay as saved for when PWR is turned back on.
            if ((int) tree.getProperty (toneRevisionKey, 0) < toneRevision)
            {
                auto child = tree.getChildWithProperty ("id", params::id::rectPower);
                if (child.isValid())
                    child.setProperty ("value", 0.0f, nullptr);
            }

            // Any parameter the state does not mention gets its default, even
            // when loading over a processor that was changed (pre-model sessions
            // -> Rectifier; pre-Presence/Resonance sessions -> 0 = their sound).
            for (auto* p : getParameters())
                if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
                    if (! tree.getChildWithProperty ("id", rp->getParameterID()).isValid())
                    {
                        juce::ValueTree child ("PARAM");
                        child.setProperty ("id", rp->getParameterID(), nullptr);
                        child.setProperty ("value", rp->convertFrom0to1 (rp->getDefaultValue()), nullptr);
                        tree.addChild (child, -1, nullptr);
                    }

            tree.setProperty (stateVersionKey, taper::stateVersion, nullptr);
            tree.setProperty (toneRevisionKey, toneRevision, nullptr);
            apvts.replaceState (tree);

            for (int a = 0; a < 2; ++a)
                for (int s = 0; s < dsp::CabSim::numSlots; ++s)
                {
                    const auto path = tree.getProperty (params::ampIrKey (a, s)).toString();
                    if (path.isNotEmpty() && juce::File::isAbsolutePath (path) && juce::File (path).existsAsFile())
                        loadCabIR (a, s, juce::File (path));
                    else
                        clearCabIR (a, s);
                }
        }
}

juce::AudioProcessorEditor* JuicyboiAudioProcessor::createEditor()
{
    return new JuicyboiAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new JuicyboiAudioProcessor();
}
