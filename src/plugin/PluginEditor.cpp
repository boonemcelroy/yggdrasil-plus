// Yggdrasil+ emulation
// PluginEditor.cpp - drawing of the unit and controls.

#include "PluginEditor.h"

#include <BinaryData.h>

#include <cmath>

namespace {

juce::Font textFont(float height) {
#if JUCE_MAJOR_VERSION >= 8
    return juce::Font(juce::FontOptions(height));
#else
    return juce::Font(height);
#endif
}

juce::Rectangle<float> rectangleFrom(const juce::var& v) {
    if (const auto* a = v.getArray(); a != nullptr && a->size() == 4)
        return {(float)(*a)[0], (float)(*a)[1], (float)(*a)[2], (float)(*a)[3]};
    return {};
}

} // namespace

YggdrasilEditor::YggdrasilEditor(YggdrasilProcessor& p)
    : AudioProcessorEditor(&p),
      processor_(p),
      off_(juce::ImageFileFormat::loadFrom(Assets::panel_off_png, (size_t)Assets::panel_off_pngSize)),
      on_(juce::ImageFileFormat::loadFrom(Assets::panel_on_png, (size_t)Assets::panel_on_pngSize)),
      down_(juce::ImageFileFormat::loadFrom(Assets::panel_down_png, (size_t)Assets::panel_down_pngSize)),
      modelAttachment_(*p.parameters.getParameter("model"), [this](float v) { model_ = (int)std::lround(v); }),
      nosAttachment_(*p.parameters.getParameter("nos"), [this](float v) { nosOn_ = v > 0.5f; }),
      invertAttachment_(*p.parameters.getParameter("phase"), [this](float v) { invertOn_ = v > 0.5f; }),
      bypassAttachment_(*p.parameters.getParameter("bypass"), [this](float v) { bypassOn_ = v > 0.5f; }),
      hdAttachment_(*p.parameters.getParameter("hd"), [this](float v) { hdOn_ = v > 0.5f; }),
      softAttachment_(*p.parameters.getParameter("soft"), [this](float v) { softOn_ = v > 0.5f; }),
      bodyAttachment_(*p.parameters.getParameter("body"), [this](float v) { bodyOn_ = v > 0.5f; }),
      masterAttachment_(*p.parameters.getParameter("master"), [this](float v) { masterOn_ = v > 0.5f; }) {
    const auto layout = juce::JSON::parse(juce::String::fromUTF8(Assets::layout_json, Assets::layout_jsonSize));
    strip_ = rectangleFrom(layout["strip"]);
    if (const auto* lamps = layout["lamps"].getDynamicObject())
        for (const auto& lamp : lamps->getProperties())
            lamps_.push_back({lamp.name.toString(), {rectangleFrom(lamp.value[0]), rectangleFrom(lamp.value[1])}});
    for (const char* name : {"left", "centre", "right"}) {
        const auto b = layout["buttons"][name];
        buttons_.push_back({name, {rectangleFrom(b[0]), rectangleFrom(b[1])}});
    }

    auto button = [this](size_t i) { return buttons_[i].places[0]; };
    // A lamp together with the symbol above it
    auto lamp = [this, &layout](const char* name) {
        for (const auto& l : lamps_)
            if (l.name == name) return l.places[0].getUnion(rectangleFrom(layout["symbols"][name]));
        return juce::Rectangle<float>();
    };
    auto place = [this](HotSpot&, juce::Rectangle<float> r) { spotPlaces_.push_back(r); };

    place(addSpot("Model", "Switch between LIM and Singular", true,
                  [this] { modelAttachment_.setValueAsCompleteGesture(model_ == 0 ? 1.0f : 0.0f); }), button(0));
    place(addSpot("Bypass", "Bypass: pass the input through untouched", true,
                  [this] { bypassAttachment_.setValueAsCompleteGesture(bypassOn_ ? 0.0f : 1.0f); }), button(1));
    place(addSpot("NOS and phase", "Step through NOS, phase invert, both, neither", true, [this] {
              const int next = ((nosOn_ ? 1 : 0) + (invertOn_ ? 2 : 0) + 1) % 4;
              nosAttachment_.setValueAsCompleteGesture((next & 1) != 0 ? 1.0f : 0.0f);
              invertAttachment_.setValueAsCompleteGesture((next & 2) != 0 ? 1.0f : 0.0f);
          }), button(2));
    place(addSpot("LIM", "LIM: four DAC8812 converters, op-amp output stage", false,
                  [this] { modelAttachment_.setValueAsCompleteGesture(0.0f); }), lamp("lim"));
    place(addSpot("Singular", "Singular: 7-bit, 6 MHz modulator, resistor ladder, discrete output stage", false,
                  [this] { modelAttachment_.setValueAsCompleteGesture(1.0f); }), lamp("singular"));
    place(addSpot("NOS", "NOS: hold each sample instead of using the digital filter", false,
                  [this] { nosAttachment_.setValueAsCompleteGesture(nosOn_ ? 0.0f : 1.0f); }), lamp("nos"));
    place(addSpot("Phase invert", "Invert absolute phase", false,
                  [this] { invertAttachment_.setValueAsCompleteGesture(invertOn_ ? 0.0f : 1.0f); }), lamp("invert"));
    place(addSpot("HD", "HD: nothing lost to the converter's rounding, 12 dB less noise. Master replaces it", false,
                  [this] { hdAttachment_.setValueAsCompleteGesture(hdOn_ ? 0.0f : 1.0f); }), lamp("in2"));
    place(addSpot("Soft filter", "Soft filter: gentler digital filter, like the PMD-200's. No effect in NOS", false,
                  [this] { softAttachment_.setValueAsCompleteGesture(softOn_ ? 0.0f : 1.0f); }), lamp("in3"));
    place(addSpot("Body", "Body: added warmth, mostly second harmonic, and slightly fuller lows", false,
                  [this] { bodyAttachment_.setValueAsCompleteGesture(bodyOn_ ? 0.0f : 1.0f); }), lamp("in4"));
    place(addSpot("Master", "Master: the unit's tone in 64-bit float, with no rounding, noise or clipping", false,
                  [this] { masterAttachment_.setValueAsCompleteGesture(masterOn_ ? 0.0f : 1.0f); }), lamp("in5"));

    for (auto* a : {&modelAttachment_, &nosAttachment_, &invertAttachment_, &bypassAttachment_, &hdAttachment_, &softAttachment_,
                    &bodyAttachment_, &masterAttachment_})
        a->sendInitialUpdate();
    rate_ = processor_.currentRate();
    bits_ = processor_.currentBits();

    // Resizable, always in the panel's own proportions
    setOpaque(true);
    const double aspect = (double)off_.getWidth() / off_.getHeight();
    setResizable(true, false);
    setResizeLimits(720, juce::roundToInt(720 / aspect), 2400, juce::roundToInt(2400 / aspect));
    getConstrainer()->setFixedAspectRatio(aspect);
    setSize(1200, juce::roundToInt(1200 / aspect));
    startTimerHz(30);
}

HotSpot& YggdrasilEditor::addSpot(const juce::String& name, const juce::String& help, bool round, std::function<void()> action) {
    auto spot = std::make_unique<HotSpot>(name, help, round);
    spot->onClick = std::move(action);
    addAndMakeVisible(*spot);
    spots_.push_back(std::move(spot));
    return *spots_.back();
}

juce::StringArray YggdrasilEditor::litLamps() const {
    juce::StringArray lit {model_ == 0 ? "lim" : "singular"};
    if (nosOn_) lit.add("nos");
    if (invertOn_) lit.add("invert");
    if (hdOn_) lit.add("in2");
    if (softOn_) lit.add("in3");
    if (bodyOn_) lit.add("in4");
    if (masterOn_) lit.add("in5");
    if (bypassOn_ || rate_ <= 0.0) return lit;

    lit.add("in1"); // the host stands in for the USB input
    for (const auto& [name, base] : {std::pair<const char*, double> {"44", 44100.0}, {"48", 48000.0}})
        for (const auto& [times, factor] : {std::pair<const char*, int> {"x1", 1}, {"x2", 2}, {"x4", 4}, {"x8", 8}})
            if (std::abs(rate_ - base * factor) < 1.0) {
                lit.add(name);
                lit.add(times);
            }
    return lit;
}

juce::String YggdrasilEditor::status() const {
    juce::String text;
    if (bypassOn_) {
        text << "Bypassed";
    } else {
        text << (model_ == 0 ? "LIM" : "Singular");
        if (nosOn_) text << ", NOS";
        if (invertOn_) text << ", phase inverted";
        // Only what has an effect: Master replaces HD, and NOS has no filter
        if (masterOn_) text << ", Master";
        else if (hdOn_) text << ", HD";
        if (softOn_ && !nosOn_) text << ", soft filter";
        if (bodyOn_) text << ", Body";
    }
    for (const auto& s : spots_)
        if (s->isOver() || s->hasKeyboardFocus(false)) return text + "   |   " + s->helpText;
    if (rate_ > 0.0) text << "   |   In and out: " << juce::String(rate_ / 1000.0) << " kHz, " << bits_ << "-bit float";
    return text;
}

void YggdrasilEditor::timerCallback() {
    rate_ = processor_.currentRate();
    bits_ = processor_.currentBits();
    juce::String now = status() + litLamps().joinIntoString(" ");
    for (size_t i = 0; i < 3; ++i) now << (spots_[i]->isDown() ? "1" : "0");
    if (now != shown_) {
        shown_ = now;
        repaint();
    }
}

void YggdrasilEditor::resized() {
    const float scale = (float)getWidth() / (float)off_.getWidth();
    for (size_t i = 0; i < spots_.size(); ++i) spots_[i]->setBounds((spotPlaces_[i] * scale).toNearestInt());
}

void YggdrasilEditor::rescale(int width) {
    if (offScaled_.getWidth() == width) return;
    // Halve in steps before the final resize, so that the small lettering stays clean
    auto shrink = [&](juce::Image image) {
        const double ratio = (double)width / off_.getWidth();
        const int w = juce::jmax(1, juce::roundToInt(image.getWidth() * ratio)), h = juce::jmax(1, juce::roundToInt(image.getHeight() * ratio));
        while (image.getWidth() >= w * 2)
            image = image.rescaled(image.getWidth() / 2, juce::jmax(1, image.getHeight() / 2), juce::Graphics::highResamplingQuality);
        return image.rescaled(w, h, juce::Graphics::highResamplingQuality);
    };
    offScaled_ = shrink(off_);
    onScaled_ = shrink(on_);
    downScaled_ = shrink(down_);
}

void YggdrasilEditor::drawPlace(juce::Graphics& g, const juce::Image& strip, juce::Rectangle<float> place, bool round) const {
    const float scale = (float)getWidth() / (float)off_.getWidth();
    const auto target = strip_ * scale;
    juce::Graphics::ScopedSaveState state(g);
    juce::Path shape;
    if (round) shape.addEllipse(place * scale);
    else shape.addRectangle(place * scale);
    g.reduceClipRegion(shape);
    g.drawImage(strip, target, juce::RectanglePlacement::stretchToFit);
}

void YggdrasilEditor::paint(juce::Graphics& g) {
    // Work in physical pixels, so that the panel is sharp on high-density displays
    const float density = g.getInternalContext().getPhysicalPixelScaleFactor();
    rescale(juce::jlimit(1, off_.getWidth(), juce::roundToInt((float)getWidth() * density)));

    g.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
    g.drawImage(offScaled_, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
    const auto lit = litLamps();
    for (const auto& lamp : lamps_)
        if (lit.contains(lamp.name))
            for (const auto& place : lamp.places) drawPlace(g, onScaled_, place, false);
    for (size_t i = 0; i < 3; ++i)
        if (spots_[i]->isDown())
            for (const auto& place : buttons_[i].places) drawPlace(g, downScaled_, place, true);

    // In the dark under the reflection
    const float height = (float)getHeight();
    g.setColour(juce::Colour(0xff8d8f94));
    g.setFont(textFont(juce::jmax(11.0f, 0.020f * height)));
    g.drawText(status(), getLocalBounds().toFloat().withTop(height * 0.945f).withBottom(height * 0.985f), juce::Justification::centred);
}
