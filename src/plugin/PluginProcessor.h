// Yggdrasil+ emulation
// PluginProcessor.h - host-facing wrapper. The parameters are the unit's own
// choices (which converter is fitted, NOS, phase invert), a bypass, and four
// additions of this project (HD, Soft Filter, Body, Master), all off at first.
//
// The buffer that comes in is the buffer that goes out: same sample rate, same
// number of samples, same precision (32-bit or 64-bit float, whichever the
// host uses). Bypass returns the input bit for bit, delayed by the reported
// latency so that it stays in time.

#pragma once

#include <atomic>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "YggdrasilDAC.h"

class YggdrasilProcessor final : public juce::AudioProcessor {
public:
    YggdrasilProcessor();
    ~YggdrasilProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    bool supportsDoublePrecisionProcessing() const override { return true; }
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock(juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    juce::AudioProcessorParameter* getBypassParameter() const override { return parameters.getParameter("bypass"); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    double currentRate() const { return rate_.load(std::memory_order_relaxed); }

    int currentBits() const { return bits_.load(std::memory_order_relaxed); }

    juce::AudioProcessorValueTreeState parameters;

private:
    void applySwitches();
    template <typename Sample>
    void run(juce::AudioBuffer<Sample>& buffer, bool bypassed);

    yggdrasil::YggdrasilDAC dac_;
    std::atomic<float>* model_ = nullptr;
    std::atomic<float>* nos_ = nullptr;
    std::atomic<float>* phase_ = nullptr;
    std::atomic<float>* bypass_ = nullptr;
    std::atomic<float>* hd_ = nullptr;
    std::atomic<float>* soft_ = nullptr;
    std::atomic<float>* body_ = nullptr;
    std::atomic<float>* master_ = nullptr;
    std::atomic<double> rate_ {0.0};
    std::atomic<int> bits_ {32};

    // The untouched input, held for the length of the latency.
    std::vector<double> dry_[2];
    size_t dryPos_ = 0;
    double bypassMix_ = 0.0, bypassStep_ = 1.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(YggdrasilProcessor)
};
