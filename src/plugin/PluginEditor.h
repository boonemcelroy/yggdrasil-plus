// Yggdrasil+ emulation
// PluginEditor.h - the plugin's window: the whole unit, rendered in Blender (faceplate/).
//
// Three pictures of the same view: at rest, with every lamp lit, and with
// every button pressed. A lit lamp or a pressed button is drawn by copying its
// place, and its reflection's, from the second or third picture. The buttons
// are the real unit's:
//
//   left     LIM or Singular, shown by the two lamps beside it
//   centre   bypass; the input and rate lamps go out
//   right    steps through NOS and phase invert, shown by the two lamps
//
// The same four lamps can be clicked directly. Four of the input lamps, which
// have no use in a plugin, are this project's additions:
//
//   square          HD
//   ring            soft filter
//   ring with line  Body
//   three dots      Master
//
// The rate lamps show the host's
// sample rate. The line under the unit says all of it in words.

#pragma once

#include <functional>
#include <memory>
#include <vector>

#include <juce_audio_utils/juce_audio_utils.h>

#include "PluginProcessor.h"

// An invisible, clickable place on the picture.
class HotSpot final : public juce::Button {
public:
    HotSpot(const juce::String& name, juce::String help, bool isRound)
        : juce::Button(name), helpText(std::move(help)), round_(isRound) {
        setTitle(name);
        setHelpText(helpText);
        setMouseClickGrabsKeyboardFocus(false); // Tab still reaches it
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    }
    bool hitTest(int x, int y) override {
        if (!round_) return true;
        const auto c = getLocalBounds().toFloat().getCentre();
        return c.getDistanceFrom({(float)x, (float)y}) <= (float)getWidth() * 0.5f;
    }
    void paintButton(juce::Graphics&, bool, bool) override {}

    const juce::String helpText;

private:
    bool round_;
};

class YggdrasilEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit YggdrasilEditor(YggdrasilProcessor&);
    ~YggdrasilEditor() override = default;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void rescale(int pixelWidth);
    void drawPlace(juce::Graphics&, const juce::Image& strip, juce::Rectangle<float> place, bool round) const;
    juce::StringArray litLamps() const;
    juce::String status() const;
    HotSpot& addSpot(const juce::String& name, const juce::String& help, bool round, std::function<void()> action);

    YggdrasilProcessor& processor_;
    juce::Image off_, on_, down_, offScaled_, onScaled_, downScaled_;
    juce::Rectangle<float> strip_;                       // part of the picture covered by on_ and down_, in picture pixels

    struct Part {
        juce::String name;
        juce::Rectangle<float> places[2];                // itself and its reflection
    };
    std::vector<Part> lamps_, buttons_;
    std::vector<std::unique_ptr<HotSpot>> spots_;
    std::vector<juce::Rectangle<float>> spotPlaces_;

    int model_ = 0;
    bool nosOn_ = false, invertOn_ = false, bypassOn_ = false;
    bool hdOn_ = false, softOn_ = false, bodyOn_ = false, masterOn_ = false;
    juce::ParameterAttachment modelAttachment_, nosAttachment_, invertAttachment_, bypassAttachment_;
    juce::ParameterAttachment hdAttachment_, softAttachment_, bodyAttachment_, masterAttachment_;
    double rate_ = 0.0;
    int bits_ = 32;
    juce::String shown_;                                 // everything visible, to repaint only on change

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(YggdrasilEditor)
};
