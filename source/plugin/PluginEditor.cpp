// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginEditor.h"

StandupNSlapEditor::StandupNSlapEditor (StandupNSlapProcessor& p)
    : AudioProcessorEditor (p), generic (p)
{
    addAndMakeVisible (generic);
    setResizable (true, true);
    setResizeLimits (420, 300, 1200, 900);
    setSize (520, 380);
}

void StandupNSlapEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff2b1d14));
    g.setColour (juce::Colour (0xffe8d5b5));
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("STANDUP-N-SLAP", getLocalBounds().removeFromTop (44).reduced (14, 0),
                juce::Justification::centredLeft);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("phase 0 - waveguide core", getLocalBounds().removeFromTop (44).reduced (14, 0),
                juce::Justification::centredRight);
}

void StandupNSlapEditor::resized()
{
    generic.setBounds (getLocalBounds().withTrimmedTop (44));
}
