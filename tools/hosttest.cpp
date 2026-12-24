// Yggdrasil+ emulation
// hosttest.cpp - loads the built VST3 the way a DAW does, runs audio through
// it in 32 and 64 bits, checks that bypass changes nothing, saves and restores its state, and photographs its
// window.
//
//   hosttest <plugin.vst3> <screenshot.png> [singular]

#include <JuceHeader.h>

#include <cmath>
#include <iostream>
#include <vector>

static int failures = 0;

static void check(bool ok, const juce::String& what) {
    std::cout << (ok ? "ok   " : "FAIL ") << what << "\n";
    failures += ok ? 0 : 1;
}

static juce::AudioProcessorParameter* find(juce::AudioPluginInstance& p, const juce::String& name) {
    for (auto* q : p.getParameters())
        if (q->getName(50) == name) return q;
    return nullptr;
}

// The model, then the bypass, at one rate, block size and precision.
template <typename Sample>
static void audio(juce::VST3PluginFormat& format, const juce::PluginDescription& d, double rate, int block, bool singular) {
    constexpr bool wide = sizeof(Sample) == 8;
    juce::String error;
    const auto p = format.createInstanceFromDescription(d, rate, block, error);
    if (p == nullptr) { check(false, error); return; }
    p->enableAllBuses();
    check(p->supportsDoublePrecisionProcessing(), "accepts 64-bit audio");
    p->setProcessingPrecision(wide ? juce::AudioProcessor::doublePrecision : juce::AudioProcessor::singlePrecision);
    find(*p, "Model")->setValue(singular ? 1.0f : 0.0f);
    p->prepareToPlay(rate, block);
    const int latency = p->getLatencySamples();
    juce::Random random(5);
    std::vector<Sample> sent;
    juce::MidiBuffer midi;
    juce::AudioBuffer<Sample> b(2, block);
    const double w = juce::MathConstants<double>::twoPi * 1000.0 / rate;
    const int total = std::max((int)(rate * 0.15), 4 * block) / block * block;

    double worst = 0.0;
    bool sameSize = true;
    for (int n = 0; n < total; n += block) {
        for (int i = 0; i < block; ++i)
            for (int c = 0; c < 2; ++c) b.setSample(c, i, (Sample)(0.5 * std::sin(w * (n + i))));
        p->processBlock(b, midi);
        sameSize = sameSize && b.getNumSamples() == block && b.getNumChannels() == 2;
        for (int i = 0; i < block; ++i)
            if (n + i > latency + rate * 0.06)
                for (int c = 0; c < 2; ++c)
                    worst = std::max(worst, std::abs((double)b.getSample(c, i) - 0.5 * std::sin(w * (n + i - latency))));
    }

    // Bypassed, full-precision noise has to come back bit for bit.
    find(*p, "Bypass")->setValue(1.0f);
    int wrong = 0, compared = 0;
    for (int n = 0; n < total; n += block) {
        for (int i = 0; i < block; ++i) {
            const auto v = (Sample)(2.0 * random.nextDouble() - 1.0);
            sent.push_back(v);
            b.setSample(0, i, v);
            b.setSample(1, i, -v);
        }
        p->processBlock(b, midi);
        for (int i = 0; i < block; ++i)
            if (n + i > latency + rate * 0.02 + block) {
                const Sample v = sent[(size_t)(n + i - latency)];
                wrong += (b.getSample(0, i) == v && b.getSample(1, i) == -v) ? 0 : 1;
                ++compared;
            }
    }
    check(sameSize && worst < 0.005 && worst > 0.0 && wrong == 0 && compared > 0,
          juce::String(rate) + " Hz, " + (wide ? "64" : "32") + "-bit, block " + juce::String(block)
              + (singular ? ", Singular" : ", LIM") + ": model within " + juce::String(worst, 5) + " of the input, bypass "
              + juce::String(wrong) + " of " + juce::String(compared) + " samples changed");
    p->releaseResources();
}

// A mono track with a stereo output must be heard on both sides.
static void monoToStereo(juce::VST3PluginFormat& format, const juce::PluginDescription& d) {
    juce::String error;
    const auto p = format.createInstanceFromDescription(d, 48000.0, 512, error);
    if (p == nullptr) { check(false, error); return; }
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add(juce::AudioChannelSet::mono());
    layout.outputBuses.add(juce::AudioChannelSet::stereo());
    const bool accepted = p->setBusesLayout(layout);
    check(accepted, "accepts mono in, stereo out");
    if (!accepted) return;
    p->prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> b(2, 512);
    juce::MidiBuffer midi;
    for (int n = 0; n < 20; ++n) {
        b.clear();
        for (int i = 0; i < 512; ++i) b.setSample(0, i, (float)(0.5 * std::sin(0.1 * (n * 512 + i))));
        p->processBlock(b, midi);
    }
    check(b.getMagnitude(0, 0, 512) > 0.45f && b.getMagnitude(1, 0, 512) > 0.45f, "mono reaches both sides");
}

int main(int argc, char** argv) {
    if (argc < 3) return 1;
    juce::ScopedJuceInitialiser_GUI gui;
    juce::VST3PluginFormat format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile(found, argv[1]);
    if (found.isEmpty()) { std::cout << "FAIL no plugin found\n"; return 1; }
    juce::String error;

    for (double rate : {44100.0, 48000.0, 96000.0, 192000.0, 384000.0})
        for (int block : {1, 333, 4096}) {
            audio<float>(format, *found[0], rate, block, block == 333);
            audio<double>(format, *found[0], rate, block, block == 333);
        }
    monoToStereo(format, *found[0]);

    auto p = format.createInstanceFromDescription(*found[0], 48000.0, 512, error);
    p->enableAllBuses();
    p->prepareToPlay(48000.0, 512);
    for (const char* name : {"Model", "NOS", "Phase Invert", "Bypass", "HD", "Soft Filter", "Body", "Master"}) check(find(*p, name) != nullptr, juce::String("parameter ") + name);

    // State: set, save, change, restore. The host's edits reach the plugin
    // with the next audio block.
    juce::AudioBuffer<float> b(2, 512);
    juce::MidiBuffer midi;
    auto settle = [&] {
        for (int i = 0; i < 5; ++i) {
            b.clear();
            p->processBlock(b, midi);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
        }
    };
    find(*p, "Model")->setValue(1.0f);
    find(*p, "NOS")->setValue(1.0f);
    const auto additions = {"HD", "Soft Filter", "Body", "Master"};
    for (const char* name : additions) {
        check(find(*p, name)->getValue() < 0.5f, juce::String(name) + " is off at first");
        find(*p, name)->setValue(1.0f);
    }
    settle();
    juce::MemoryBlock state;
    p->getStateInformation(state);
    find(*p, "Model")->setValue(0.0f);
    find(*p, "NOS")->setValue(0.0f);
    for (const char* name : additions) find(*p, name)->setValue(0.0f);
    settle();
    p->setStateInformation(state.getData(), (int)state.getSize());
    settle();
    bool back = find(*p, "Model")->getValue() > 0.5f && find(*p, "NOS")->getValue() > 0.5f;
    for (const char* name : additions) back = back && find(*p, name)->getValue() > 0.5f;
    check(back, "a saved session comes back");

    // Master, still on, lets peaks far above full scale through.
    find(*p, "Body")->setValue(0.0f);
    find(*p, "NOS")->setValue(0.0f);
    double peak = 0.0;
    for (int n = 0; n < 100; ++n) {
        for (int i = 0; i < 512; ++i)
            for (int c = 0; c < 2; ++c) b.setSample(c, i, (float)(8.0 * std::sin(0.1 * (n * 512 + i))));
        p->processBlock(b, midi);
        if (n > 50) peak = std::max(peak, (double)b.getMagnitude(0, 512));
    }
    check(std::abs(peak - 8.0) < 0.02, "Master passes +18 dBFS, peak " + juce::String(peak, 3) + " for 8");
    if (argc <= 3)
        for (const char* name : additions) find(*p, name)->setValue(0.0f);
    find(*p, "NOS")->setValue(0.0f);
    find(*p, "Model")->setValue(argc > 3 ? 1.0f : 0.0f);
    settle();

    {
        const std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditorIfNeeded());
        check(editor != nullptr, "editor opens");
        if (editor == nullptr) return 1;
        editor->setOpaque(true);
        editor->addToDesktop(juce::ComponentPeer::windowAppearsOnTaskbar);
        editor->setTopLeftPosition(0, 0);
        editor->setVisible(true);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(1200);
        std::cout << "editor " << editor->getWidth() << " x " << editor->getHeight() << "\n";
        juce::ChildProcess shot;
        if (shot.start(juce::StringArray {"import", "-window", "root", argv[2]})) shot.waitForProcessToFinish(8000);
    }
    p.reset();
    std::cout << (failures == 0 ? "all passed\n" : "FAILURES\n");
    return failures == 0 ? 0 : 1;
}
