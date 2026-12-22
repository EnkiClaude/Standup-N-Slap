// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "PluginProcessor.h"
#include "ui/BassView.h"
#include "ui/Controls.h"
#include "ui/Textures.h"
#include "ui/Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <memory>

/** Phase 6 editor: a vector UI drawn at 1000 × 620 and scaled as a whole (fixed aspect ratio).
    Header: presets, pages, engine, CPU. Pages: Play (visual bass, right hand, slap, groove,
    vibrato), Instrument (strings, body, setup, left hand, MIDI), Mix (mic placement, pickups,
    preamp). */
class StandupNSlapEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit StandupNSlapEditor (StandupNSlapProcessor&);
    ~StandupNSlapEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    /** The design-size content; the editor scales it. */
    class Content final : public juce::Component
    {
    public:
        explicit Content (StandupNSlapEditor& e) : editor (e) {}
        void paint (juce::Graphics&) override;
        void resized() override;
        StandupNSlapEditor& editor;
    };

    void timerCallback() override;
    void showPage (int index, bool remember = true);
    void refreshPresets();
    void layoutPages();

    StandupNSlapProcessor& processor;
    ssnui::LookAndFeel lookAndFeel;
    juce::SharedResourcePointer<ssnui::textures::Shared> textures;
    Content content { *this };

    juce::ComboBox presetBox;
    juce::TextButton prevPreset { "<" }, nextPreset { ">" };
    std::array<juce::TextButton, 3> tabs { juce::TextButton ("Play"), juce::TextButton ("Instrument"), juce::TextButton ("Mix") };
    std::unique_ptr<ssnui::ParamControl> engineSwitch;
    juce::Label cpuLabel;
    juce::TooltipWindow tooltips { this, 600 };

    std::array<juce::Component, 3> pages;
    std::unique_ptr<ssnui::BassView> bassView, micView;
    std::vector<std::unique_ptr<ssnui::Section>> playSections, instrumentSections, mixSections;
    int page = 0, shownProgram = -1;
    float cpuSmoothed = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StandupNSlapEditor)
};
