// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace ids
{
    static const juce::ParameterID sustain    { "sustain", 1 };
    static const juce::ParameterID brightness { "brightness", 1 };
    static const juce::ParameterID pluckPos   { "pluckPosition", 1 };
    static const juce::ParameterID finger     { "fingerWidth", 1 };
    static const juce::ParameterID tuning     { "tuningA4", 1 };
    static const juce::ParameterID output     { "outputGain", 1 };
}

StandupNSlapProcessor::StandupNSlapProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "StandupNSlap", createLayout())
{
    pSustain    = state.getRawParameterValue (ids::sustain.getParamID());
    pBrightness = state.getRawParameterValue (ids::brightness.getParamID());
    pPluckPos   = state.getRawParameterValue (ids::pluckPos.getParamID());
    pFinger     = state.getRawParameterValue (ids::finger.getParamID());
    pTuning     = state.getRawParameterValue (ids::tuning.getParamID());
    pOutput     = state.getRawParameterValue (ids::output.getParamID());
}

juce::AudioProcessorValueTreeState::ParameterLayout StandupNSlapProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto seconds = AudioParameterFloatAttributes().withLabel ("s");
    auto percent = AudioParameterFloatAttributes()
                       .withStringFromValueFunction ([] (float v, int) { return String (juce::roundToInt (v * 100.0f)) + " %"; });

    layout.add (std::make_unique<AudioParameterFloat> (ids::sustain, "Sustain (T60)",
                                                       NormalisableRange<float> (0.3f, 10.0f, 0.0f, 0.5f), 3.0f, seconds));
    layout.add (std::make_unique<AudioParameterFloat> (ids::brightness, "String Brightness",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.6f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ids::pluckPos, "Pluck Position",
                                                       NormalisableRange<float> (0.1f, 0.5f), 0.28f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ids::finger, "Finger Width",
                                                       NormalisableRange<float> (0.0f, 0.15f), 0.04f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ids::tuning, "Tuning (A4)",
                                                       NormalisableRange<float> (415.0f, 466.0f, 0.1f), 440.0f,
                                                       AudioParameterFloatAttributes().withLabel ("Hz")));
    layout.add (std::make_unique<AudioParameterFloat> (ids::output, "Output",
                                                       NormalisableRange<float> (-48.0f, 12.0f, 0.1f), 0.0f,
                                                       AudioParameterFloatAttributes().withLabel ("dB")));
    return layout;
}

bool StandupNSlapProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void StandupNSlapProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    monoCapacity = juce::jmax (samplesPerBlock, 32);
    mono.allocate ((size_t) monoCapacity, true);
    outputGain.reset (sampleRate, 0.02);
    outputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));
    updateEngineParams();
}

void StandupNSlapProcessor::updateEngineParams() noexcept
{
    ssn::EngineParams p;
    p.string.t60Seconds    = pSustain->load();
    p.string.brightness    = pBrightness->load();
    p.string.pluckPosition = pPluckPos->load();
    p.string.fingerWidth   = pFinger->load();
    p.a4Hz                 = pTuning->load();
    p.outputGain           = 1.0f; // applied with smoothing in processBlock
    engine.setParams (p);
}

void StandupNSlapProcessor::handleMidi (const juce::MidiMessage& m) noexcept
{
    if (m.isNoteOn())
        engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())
        engine.noteOff (m.getNoteNumber());
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        engine.allNotesOff();
}

void StandupNSlapProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    buffer.clear();

    if (numSamples > monoCapacity) // host broke its maximum block size promise
    {
        for (const auto meta : midi)
            handleMidi (meta.getMessage());
        return;
    }

    updateEngineParams();
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));

    // Sample-accurate MIDI: render up to each event, then apply it.
    int pos = 0;
    for (const auto meta : midi)
    {
        const int eventPos = juce::jlimit (0, numSamples, meta.samplePosition);
        if (eventPos > pos)
        {
            engine.render (mono.get() + pos, eventPos - pos);
            pos = eventPos;
        }
        handleMidi (meta.getMessage());
    }
    if (pos < numSamples)
        engine.render (mono.get() + pos, numSamples - pos);

    for (int i = 0; i < numSamples; ++i)
        mono[i] *= outputGain.getNextValue();

    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom (ch, 0, mono.get(), numSamples);
}

juce::AudioProcessorEditor* StandupNSlapProcessor::createEditor()
{
    return new StandupNSlapEditor (*this);
}

void StandupNSlapProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = state.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void StandupNSlapProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
            state.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new StandupNSlapProcessor();
}
