#pragma once

// Thin wrapper around juce::dsp::Oversampling so the nonlinear stages
// (OD + preamp cascade) run at a higher internal rate to keep aliasing from
// the waveshapers down. FIR equiripple half-band filters + integer latency
// so the dry/bypass path can be delay-compensated exactly.
//
// TODO: expose the factor (2x/4x/8x) as a "quality" setting; consider IIR
// polyphase for a low-latency live mode.

#include <juce_dsp/juce_dsp.h>

namespace jb::dsp
{
class OversampledNonlinear
{
public:
    /** Rev3.3.4: the factor follows the host rate so the internal rate stays
        ~176-192 kHz: 4x at <= 50 kHz (44.1/48: unchanged), 2x at <= 100 kHz
        (88.2/96), 1x above (176.4/192). At 96/192 kHz the old fixed 4x ran
        the whole nonlinear section at 384/768 kHz: 2-4x the CPU of 48 kHz
        for no audible benefit (docs/5150-clicks.md). */
    static size_t factorLog2For (double sampleRate) noexcept
    {
        return sampleRate <= 50000.0 ? 2 : (sampleRate <= 100000.0 ? 1 : 0);
    }

    void prepare (int numChannels, int maxBlockSize, double sampleRate = 48000.0)
    {
        factorLog2 = factorLog2For (sampleRate);
        os = std::make_unique<juce::dsp::Oversampling<float>> (
            (size_t) numChannels, factorLog2,
            juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple,
            true,   // max quality
            true);  // integer latency
        os->initProcessing ((size_t) maxBlockSize);
        os->reset();
    }

    void reset() { if (os) os->reset(); }

    int getFactor() const noexcept { return 1 << (int) factorLog2; }
    int getLatencySamples() const { return os ? (int) os->getLatencyInSamples() : 0; }

    /** Upsamples, calls fn(oversampledBlock), downsamples back in place. */
    template <typename Fn>
    void process (juce::dsp::AudioBlock<float>& block, Fn&& fn)
    {
        auto up = os->processSamplesUp (block);
        fn (up);
        os->processSamplesDown (block);
    }

    /** Two same-latency output paths from one nonlinear callback. The second
        upsampled block is scratch (overwritten by fn); its independent downsampler
        keeps both model outputs warm without touching the legacy filter state. */
    template <typename Fn>
    void processParallel (juce::dsp::AudioBlock<float>& block,
                          juce::dsp::AudioBlock<float>& otherBlock,
                          OversampledNonlinear& other, Fn&& fn)
    {
        processParallel (block, otherBlock, other, true, true, fn);
    }

    /** Rev3.3.4: an inaudible path is neither up- nor down-sampled (its block
        is left untouched and fn receives an empty block for it). A path that
        wakes up starts from cleared filter memory (caller resets it). */
    template <typename Fn>
    void processParallel (juce::dsp::AudioBlock<float>& block,
                          juce::dsp::AudioBlock<float>& otherBlock,
                          OversampledNonlinear& other, bool runThis, bool runOther, Fn&& fn)
    {
        juce::dsp::AudioBlock<float> up, otherUp;
        if (runThis)  up = os->processSamplesUp (block);
        if (runOther) otherUp = other.os->processSamplesUp (otherBlock);
        fn (up, otherUp);
        if (runThis)  os->processSamplesDown (block);
        if (runOther) other.os->processSamplesDown (otherBlock);
    }

private:
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    size_t factorLog2 = 2;
};
} // namespace jb::dsp
