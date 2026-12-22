// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/Parameters.h"
#include "ssn/Performer.h"
#include "ssn/Presets.h"

#include <clap-juce-extensions/clap-juce-extensions.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <vector>

class StandupNSlapProcessor final : public juce::AudioProcessor,
                                    public clap_juce_extensions::clap_juce_audio_processor_capabilities
{
public:
    StandupNSlapProcessor();
    ~StandupNSlapProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlockBypassed;
    /** Bypassed: CLAP note expressions collected for the block are dropped, not kept for later. */
    void processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        numExpressions = 0;
        juce::AudioProcessor::processBlockBypassed (buffer, midi);
    }
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    bool supportsMPE() const override { return true; }

    // CLAP note expressions (tuning, vibrato, pressure, brightness), sample-accurate.
    bool supportsNoteExpressions() override { return true; }
    bool supportsDirectEvent (uint16_t spaceId, uint16_t type) override;
    void handleDirectEvent (const clap_event_header_t* event, int sampleOffset) override;
    double getTailLengthSeconds() const override { return 8.0; }

    // Programs: 0 = Init (all defaults), then the factory presets (ssn/Presets.h).
    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}
    /** Sets every parameter (notifying the host) to the given plain values. */
    void loadValues (const ssn::params::Values& v);

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

    /** Published by the audio thread after each block, read by the editor's timers. */
    struct Visuals
    {
        std::array<std::atomic<float>, ssn::kNumStrings> level {};     ///< bridge-drive peak hold, N
        std::array<std::atomic<float>, ssn::kNumStrings> semitones {}; ///< sounding position above the open string
        std::array<std::atomic<float>, ssn::kNumStrings> bowSpeed {};  ///< signed bow speed (m/s), 0 = no bow
        std::array<std::atomic<float>, ssn::kNumStrings> touch {};     ///< harmonic touch, share of the scale from the nut (−1 = none)
        std::atomic<uint32_t> handSlaps { 0 };
        std::atomic<int> articulation { -1 }; ///< the technique in use (a keyswitch may override the parameter)
        std::atomic<float> cpuLoad { 0.0f };                           ///< processBlock time / block duration
    };
    const Visuals& getVisuals() const noexcept { return visuals; }

    /** The editor page shown last (saved with the session). */
    int getLastEditorPage() const;
    void setLastEditorPage (int page);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void updateEngineParams() noexcept;
    void updateTransport() noexcept;

    juce::AudioProcessorValueTreeState state;
    ssn::Performer performer;
    std::vector<ssn::PerformanceEvent> events;      ///< reserved in prepareToPlay
    std::array<ssn::PerformanceEvent, 256> expressions {}; ///< CLAP note expressions of this block
    int numExpressions = 0;
    juce::HeapBlock<float> mono;
    /** Separate pickup outputs (buses 1–4): Mic, Piezo, Magnetic, Fingerboard. */
    static constexpr int kNumStemBuses = 4;
    std::array<juce::HeapBlock<float>, kNumStemBuses> stems;
    int monoCapacity = 0;

    /** Raw parameter values, indexed by ssn::params::Index. */
    std::array<std::atomic<float>*, ssn::params::count> raw {};
    ssn::params::Values values {};
    std::atomic<int> currentProgram { 0 }; ///< saved with the session
    std::atomic<int> uiPage { 0 };         ///< the editor's last page, saved with the session

    Visuals visuals;
    juce::AudioProcessLoadMeasurer loadMeasurer;
    juce::SmoothedValue<float> outputGain;
    static constexpr int kMaxEventsPerBatch = 1024;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StandupNSlapProcessor)
};
