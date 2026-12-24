// Yggdrasil+ emulation
// PluginProcessor.cpp

#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>

static juce::AudioProcessorValueTreeState::ParameterLayout createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID {"model", 1}, "Model",
                                                            juce::StringArray {"LIM", "Singular"}, 0));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID {"nos", 1}, "NOS", false));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID {"phase", 1}, "Phase Invert", false));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID {"bypass", 2}, "Bypass", false));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID {"hd", 3}, "HD", false));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID {"soft", 3}, "Soft Filter", false));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID {"body", 3}, "Body", false));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID {"master", 3}, "Master", false));
    return layout;
}

YggdrasilProcessor::YggdrasilProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      parameters(*this, nullptr, "YggdrasilPlus", createLayout()),
      model_(parameters.getRawParameterValue("model")),
      nos_(parameters.getRawParameterValue("nos")),
      phase_(parameters.getRawParameterValue("phase")),
      bypass_(parameters.getRawParameterValue("bypass")),
      hd_(parameters.getRawParameterValue("hd")),
      soft_(parameters.getRawParameterValue("soft")),
      body_(parameters.getRawParameterValue("body")),
      master_(parameters.getRawParameterValue("master")) {}

void YggdrasilProcessor::applySwitches() {
    dac_.setModel(model_->load(std::memory_order_relaxed) < 0.5f ? yggdrasil::Model::Lim : yggdrasil::Model::Singular);
    dac_.setNos(nos_->load(std::memory_order_relaxed) > 0.5f);
    dac_.setPhaseInvert(phase_->load(std::memory_order_relaxed) > 0.5f);
    dac_.setHd(hd_->load(std::memory_order_relaxed) > 0.5f);
    dac_.setSoftFilter(soft_->load(std::memory_order_relaxed) > 0.5f);
    dac_.setBody(body_->load(std::memory_order_relaxed) > 0.5f);
    dac_.setMaster(master_->load(std::memory_order_relaxed) > 0.5f);
}

void YggdrasilProcessor::prepareToPlay(double sampleRate, int) {
    applySwitches();
    dac_.prepare(sampleRate);
    setLatencySamples(dac_.latencySamples());
    for (auto& d : dry_) d.assign((size_t)dac_.latencySamples(), 0.0);
    dryPos_ = 0;
    bypassStep_ = 1.0 / (0.005 * sampleRate);
    bypassMix_ = bypass_->load(std::memory_order_relaxed) > 0.5f ? 1.0 : 0.0;
    rate_.store(sampleRate);
    bits_.store(isUsingDoublePrecision() ? 64 : 32);
}

void YggdrasilProcessor::reset() {
    dac_.reset();
    for (auto& d : dry_) std::fill(d.begin(), d.end(), 0.0);
}

bool YggdrasilProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    return (in == mono && out == mono) || (in == mono && out == stereo) || (in == stereo && out == stereo);
}

template <typename Sample>
void YggdrasilProcessor::run(juce::AudioBuffer<Sample>& buffer, bool bypassed) {
    juce::ScopedNoDenormals noDenormals;
    const int samples = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    const int channels = juce::jmin(2, getTotalNumOutputChannels(), buffer.getNumChannels());
    if (channels == 0 || samples == 0 || dry_[0].empty()) return; // not prepared: the input stays as it is

    // A mono track into a stereo output feeds both channels.
    if (numIn == 1 && channels == 2) buffer.copyFrom(1, 0, buffer, 0, 0, samples);
    applySwitches();

    // The model works in place, in small pieces, so the input is kept first.
    constexpr int kChunk = 256;
    double held[2][kChunk];
    const double target = bypassed ? 1.0 : 0.0;
    auto* const* data = buffer.getArrayOfWritePointers();
    for (int start = 0; start < samples; start += kChunk) {
        const int n = juce::jmin(kChunk, samples - start);
        Sample* part[2] = {data[0] + start, channels > 1 ? data[1] + start : nullptr};
        size_t pos = dryPos_;
        for (int c = 0; c < channels; ++c) {
            pos = dryPos_;
            for (int i = 0; i < n; ++i) {
                held[c][i] = dry_[c][pos];
                dry_[c][pos] = (double)part[c][i];
                if (++pos == dry_[c].size()) pos = 0;
            }
        }
        dryPos_ = pos;

        dac_.process(part, channels, n);

        if (bypassMix_ > 0.0 || target > 0.0)
            for (int i = 0; i < n; ++i) {
                bypassMix_ = juce::jlimit(0.0, 1.0, bypassMix_ + juce::jlimit(-bypassStep_, bypassStep_, target - bypassMix_));
                for (int c = 0; c < channels; ++c)
                    part[c][i] = bypassMix_ >= 1.0 ? (Sample)held[c][i]
                                                   : (Sample)((double)part[c][i] + bypassMix_ * (held[c][i] - (double)part[c][i]));
            }
    }
}

void YggdrasilProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    run(buffer, bypass_->load(std::memory_order_relaxed) > 0.5f);
}

void YggdrasilProcessor::processBlock(juce::AudioBuffer<double>& buffer, juce::MidiBuffer&) {
    run(buffer, bypass_->load(std::memory_order_relaxed) > 0.5f);
}

void YggdrasilProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    run(buffer, true);
}

void YggdrasilProcessor::processBlockBypassed(juce::AudioBuffer<double>& buffer, juce::MidiBuffer&) {
    run(buffer, true);
}

double YggdrasilProcessor::getTailLengthSeconds() const {
    const double sr = getSampleRate();
    return sr > 0.0 ? (double)dac_.latencySamples() / sr : 0.0;
}

void YggdrasilProcessor::getStateInformation(juce::MemoryBlock& data) {
    if (const auto xml = parameters.copyState().createXml()) copyXmlToBinary(*xml, data);
}

void YggdrasilProcessor::setStateInformation(const void* data, int size) {
    const auto xml = getXmlFromBinary(data, size);
    if (xml != nullptr && xml->hasTagName(parameters.state.getType()))
        parameters.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessorEditor* YggdrasilProcessor::createEditor() {
    return new YggdrasilEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new YggdrasilProcessor();
}
