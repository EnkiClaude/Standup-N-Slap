// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/Performer.h"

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

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getState() noexcept { return state; }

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
    int monoCapacity = 0;

    std::atomic<float>* pEngine     = nullptr;
    std::atomic<float>* pMaterial   = nullptr;
    std::atomic<float>* pPluckPos   = nullptr;
    std::atomic<float>* pFinger     = nullptr;
    std::atomic<float>* pSoftness   = nullptr;
    std::atomic<float>* pAngle      = nullptr;
    std::atomic<float>* pAction     = nullptr;
    std::atomic<float>* pStopDamp   = nullptr;
    std::atomic<float>* pGlide      = nullptr;
    std::atomic<float>* pReleaseT60 = nullptr;
    std::atomic<float>* pNeck       = nullptr;
    std::atomic<float>* pTechnique  = nullptr;
    std::atomic<float>* pPull       = nullptr;
    std::atomic<float>* pClickBright= nullptr;
    std::atomic<float>* pHsLevel    = nullptr;
    std::atomic<float>* pHsMute     = nullptr;
    std::atomic<float>* pGhost      = nullptr;
    std::atomic<float>* pFloor      = nullptr;
    std::atomic<float>* pSympathetic= nullptr;
    std::atomic<float>* pMic        = nullptr;
    std::atomic<float>* pPiezo      = nullptr;
    std::atomic<float>* pPiezoType  = nullptr;
    std::atomic<float>* pMagnetic   = nullptr;
    std::atomic<float>* pFingerboard= nullptr;
    std::atomic<float>* pEqLow      = nullptr;
    std::atomic<float>* pEqMid      = nullptr;
    std::atomic<float>* pEqMidFreq  = nullptr;
    std::atomic<float>* pEqHigh     = nullptr;
    std::atomic<float>* pCompression= nullptr;
    // Phase 5: performance
    std::atomic<float>* pAllocation = nullptr;
    std::atomic<float>* pStringSel  = nullptr;
    std::atomic<float>* pLegato     = nullptr;
    std::atomic<float>* pVibRate    = nullptr;
    std::atomic<float>* pVibDepth   = nullptr;
    std::atomic<float>* pVibDelay   = nullptr;
    std::atomic<float>* pScoop      = nullptr;
    std::atomic<float>* pScoopTime  = nullptr;
    std::atomic<float>* pFall       = nullptr;
    std::atomic<float>* pFallTime   = nullptr;
    std::atomic<float>* pSlideNoise = nullptr;
    std::atomic<float>* pHammerNoise= nullptr;
    std::atomic<float>* pReleaseNoise = nullptr;
    std::atomic<float>* pFollow     = nullptr;
    std::atomic<float>* pGroove     = nullptr;
    std::atomic<float>* pGrooveRate = nullptr;
    std::atomic<float>* pSwing      = nullptr;
    std::atomic<float>* pGrooveVel  = nullptr;
    std::atomic<float>* pGrooveTime = nullptr;
    std::atomic<float>* pAccent     = nullptr;
    std::atomic<float>* pAlternate  = nullptr;
    std::atomic<float>* pHumanise   = nullptr;
    std::atomic<float>* pBendRange  = nullptr;
    std::atomic<float>* pMpe        = nullptr;
    std::atomic<float>* pMpeRange   = nullptr;
    std::atomic<float>* pSustain    = nullptr;
    std::atomic<float>* pBrightness = nullptr;
    std::atomic<float>* pTuning     = nullptr;
    std::atomic<float>* pOutput     = nullptr;

    juce::SmoothedValue<float> outputGain;
    static constexpr int kMaxEventsPerBatch = 1024;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StandupNSlapProcessor)
};
