// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "PluginProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

/** Phase-0 editor: the generic parameter view in a branded frame.
    The real UI (Play / Instrument / Mix pages) arrives in Phase 6. */
class StandupNSlapEditor final : public juce::AudioProcessorEditor
{
public:
    explicit StandupNSlapEditor (StandupNSlapProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::GenericAudioProcessorEditor generic;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StandupNSlapEditor)
};
