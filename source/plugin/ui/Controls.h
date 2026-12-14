// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "Textures.h"
#include "Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

namespace ssnui
{
/** One host parameter as a control: knob (continuous), menu (choice) or switch (two-entry
    toggle), with its name above and its value below. The kind comes from the parameter table
    (ssn/Parameters.h), so a page is just a list of IDs. */
class ParamControl final : public juce::Component, public juce::SettableTooltipClient, private juce::AudioProcessorParameter::Listener, private juce::AsyncUpdater
{
public:
    ParamControl (juce::AudioProcessorValueTreeState& state, const juce::String& paramId);
    ~ParamControl() override;

    void resized() override;
    void paint (juce::Graphics&) override;

    /** Width in layout units: knob 1, menu 1.6 or 2, switch 1. */
    float widthUnits() const noexcept { return units; }

private:
    void parameterValueChanged (int, float) override { triggerAsyncUpdate(); }
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override;

    juce::RangedAudioParameter* param = nullptr;
    juce::String nameText, valueText;
    std::unique_ptr<juce::Slider> knob;
    std::unique_ptr<juce::ComboBox> menu;
    std::unique_ptr<juce::ToggleButton> toggle;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> knobAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> menuAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> toggleAttachment;
    float units = 1.0f;
    bool hasValue = true;
    juce::Rectangle<int> valueArea;
};

/** A titled panel that flows its controls left to right and wraps. */
class Section final : public juce::Component
{
public:
    Section (juce::AudioProcessorValueTreeState& state, const juce::String& title, std::initializer_list<const char*> ids);

    void paint (juce::Graphics&) override;
    void resized() override;
    /** Height needed to fit all controls at this width. */
    int heightFor (int width) const;

private:
    template <typename Fn> int layout (int width, Fn&& place) const;

    juce::String title;
    std::vector<std::unique_ptr<ParamControl>> controls;
    juce::SharedResourcePointer<textures::Shared> textures;
    static constexpr int kTitle = 26, kCellW = 74, kCellH = 86, kPad = 10;
};
} // namespace ssnui
