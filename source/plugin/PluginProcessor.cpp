// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
juce::AudioParameterFloatAttributes attributesFor (ssn::params::Unit unit)
{
    using juce::String;
    using U = ssn::params::Unit;
    auto fmt = [] (auto f) { return juce::AudioParameterFloatAttributes().withStringFromValueFunction (f); };
    switch (unit)
    {
        case U::seconds:      return juce::AudioParameterFloatAttributes().withLabel ("s");
        case U::milliseconds: return fmt ([] (float v, int) { return String (v * 1000.0f, 1) + " ms"; });
        case U::centimetres:  return fmt ([] (float v, int) { return String (v * 100.0f, 1) + " cm"; });
        case U::metres:       return fmt ([] (float v, int) { return String (v * 100.0f, 0) + " cm"; });
        case U::percent:      return fmt ([] (float v, int) { return String (juce::roundToInt (v * 100.0f)) + " %"; });
        case U::db:           return juce::AudioParameterFloatAttributes().withLabel ("dB");
        case U::pickupDb:
            return fmt ([] (float v, int) { return v <= ssn::params::kPickupOffDb ? String ("Off") : String (v, 1) + " dB"; });
        case U::noiseDb:
            return fmt ([] (float v, int) { return v <= ssn::params::kNoiseOffDb ? String ("Off") : String (v, 1) + " dB"; });
        case U::hertz:        return juce::AudioParameterFloatAttributes().withLabel ("Hz");
        case U::cents:        return juce::AudioParameterFloatAttributes().withLabel ("ct");
        case U::semitones:    return juce::AudioParameterFloatAttributes().withLabel ("st");
        case U::perSecond:    return juce::AudioParameterFloatAttributes().withLabel ("1/s");
        case U::bipolar:
            return fmt ([] (float v, int) {
                if (std::abs (v) < 0.02f)
                    return String ("Bridge");
                return String (juce::roundToInt (std::abs (v) * 100.0f)) + (v < 0.0f ? " % F-hole" : " % Neck");
            });
        case U::none: break;
    }
    return {};
}
} // namespace

StandupNSlapProcessor::StandupNSlapProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "StandupNSlap", createLayout())
{
    const auto& table = ssn::params::table();
    for (size_t i = 0; i < table.size(); ++i)
    {
        raw[i] = state.getRawParameterValue (juce::String (table[i].id.data(), table[i].id.size()));
        jassert (raw[i] != nullptr);
    }
    values = ssn::params::defaults();
}

juce::AudioProcessorValueTreeState::ParameterLayout StandupNSlapProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    // The table (ssn/Parameters.h) keeps the IDs, version hints, ranges and defaults of every
    // earlier version, so saved sessions and automation still load.
    for (const auto& p : ssn::params::table())
    {
        const ParameterID id { String (p.id.data(), p.id.size()), p.version };
        const String name (p.name.data(), p.name.size());
        switch (p.kind)
        {
            case ssn::params::Kind::choice:
            {
                StringArray choices;
                for (int c = 0; c < p.numChoices; ++c)
                    choices.add (String (p.choices[(size_t) c].data(), p.choices[(size_t) c].size()));
                layout.add (std::make_unique<AudioParameterChoice> (id, name, choices, (int) p.def));
                break;
            }
            case ssn::params::Kind::toggle:
                // A two-entry choice, not AudioParameterBool: same plain values (0/1), one step
                // and normalised mapping for hosts, but it restores correctly through VST3
                // state loads (pluginval "Plugin state restoration").
                layout.add (std::make_unique<AudioParameterChoice> (id, name, StringArray { "Off", "On" }, p.def > 0.5f ? 1 : 0));
                break;
            case ssn::params::Kind::real:
                layout.add (std::make_unique<AudioParameterFloat> (id, name, NormalisableRange<float> (p.min, p.max, p.step, p.skew),
                                                                   p.def, attributesFor (p.unit)));
                break;
        }
    }
    return layout;
}

int StandupNSlapProcessor::getNumPrograms()
{
    return 1 + (int) ssn::presets::factory().size();
}

const juce::String StandupNSlapProcessor::getProgramName (int index)
{
    const auto presets = ssn::presets::factory();
    if (index <= 0 || index > (int) presets.size())
        return "Init";
    const auto n = presets[(size_t) index - 1].name;
    return juce::String::fromUTF8 (n.data(), (int) n.size());
}

void StandupNSlapProcessor::setCurrentProgram (int index)
{
    const auto presets = ssn::presets::factory();
    index = juce::jlimit (0, (int) presets.size(), index);
    currentProgram = index;
    loadValues (index == 0 ? ssn::params::defaults() : ssn::presets::values (presets[(size_t) index - 1]));
}

void StandupNSlapProcessor::loadValues (const ssn::params::Values& v)
{
    const auto& table = ssn::params::table();
    for (size_t i = 0; i < table.size(); ++i)
    {
        auto* param = state.getParameter (juce::String (table[i].id.data(), table[i].id.size()));
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (ranged->convertTo0to1 (v[i]));
            param->endChangeGesture();
        }
    }
}

bool StandupNSlapProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo();
}

void StandupNSlapProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    performer.prepare (sampleRate);
    events.clear();
    events.reserve (kMaxEventsPerBatch);
    numExpressions = 0;
    monoCapacity = juce::jmax (samplesPerBlock, 32);
    mono.allocate ((size_t) monoCapacity, true);
    outputGain.reset (sampleRate, 0.02);
    outputGain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (raw[ssn::params::outputGain]->load()));
    updateEngineParams();
}

void StandupNSlapProcessor::updateEngineParams() noexcept
{
    for (size_t i = 0; i < values.size(); ++i)
        values[i] = raw[i]->load();
    ssn::EngineParams p;
    ssn::PerformerParams pp;
    ssn::params::apply (values, p, pp);
    performer.setParams (p, pp);
}

void StandupNSlapProcessor::updateTransport() noexcept
{
    ssn::Transport t;
    if (auto* ph = getPlayHead())
    {
        if (const auto pos = ph->getPosition())
        {
            if (const auto bpm = pos->getBpm())
            {
                t.bpm = *bpm;
                t.tempoKnown = true;
                if (const auto ppq = pos->getPpqPosition())
                {
                    t.ppq = *ppq;
                    t.valid = pos->getIsPlaying();
                }
            }
            if (const auto sig = pos->getTimeSignature())
            {
                t.timeSigNumerator = sig->numerator;
                t.timeSigDenominator = sig->denominator;
            }
        }
    }
    // Stopped but with a tempo: slaps follow the host tempo, positioned by the plugin's own clock.
    performer.setTransport (t);
}

bool StandupNSlapProcessor::supportsDirectEvent (uint16_t spaceId, uint16_t type)
{
    return spaceId == CLAP_CORE_EVENT_SPACE_ID && type == CLAP_EVENT_NOTE_EXPRESSION;
}

void StandupNSlapProcessor::handleDirectEvent (const clap_event_header_t* event, int sampleOffset)
{
    if (event->space_id != CLAP_CORE_EVENT_SPACE_ID || event->type != CLAP_EVENT_NOTE_EXPRESSION
        || numExpressions >= (int) expressions.size())
        return;
    const auto* ne = reinterpret_cast<const clap_event_note_expression*> (event);
    ssn::PerformanceEvent e;
    switch (ne->expression_id)
    {
        case CLAP_NOTE_EXPRESSION_TUNING:     e.expression = ssn::PerformanceEvent::Expression::tuning; break;
        case CLAP_NOTE_EXPRESSION_VIBRATO:    e.expression = ssn::PerformanceEvent::Expression::vibrato; break;
        case CLAP_NOTE_EXPRESSION_PRESSURE:   e.expression = ssn::PerformanceEvent::Expression::pressure; break;
        case CLAP_NOTE_EXPRESSION_BRIGHTNESS: e.expression = ssn::PerformanceEvent::Expression::brightness; break;
        default: return;
    }
    e.kind = ssn::PerformanceEvent::Kind::expression;
    e.time = juce::jmax (0, (int) event->time - sampleOffset);
    e.key = (int16_t) ne->key;
    e.channel = (int16_t) ne->channel;
    e.value = (float) ne->value;
    expressions[(size_t) numExpressions++] = e;
}

void StandupNSlapProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int numSamples = buffer.getNumSamples();
    buffer.clear();

    if (numSamples > monoCapacity) // host broke its maximum block size promise: keep MIDI state only
    {
        numExpressions = 0;
        for (const auto meta : midi)
            if (meta.getMessage().isNoteOff() || meta.getMessage().isAllNotesOff())
            {
                const auto& m = meta.getMessage();
                const auto ev = ssn::PerformanceEvent::midi (0, (uint8_t) m.getRawData()[0], (uint8_t) m.getRawData()[1],
                                                             m.getRawDataSize() > 2 ? (uint8_t) m.getRawData()[2] : 0);
                performer.render (mono.get(), 0, &ev, 1);
            }
        return;
    }

    updateEngineParams();
    updateTransport();
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (raw[ssn::params::outputGain]->load()));

    // Merge MIDI and CLAP note expressions in time order and let the performer apply them
    // sample-accurately. Batches keep the event list bounded (no allocation here).
    auto it = midi.begin();
    int ei = 0, pos = 0;
    while (pos < numSamples)
    {
        events.clear();
        int end = numSamples;
        for (;;)
        {
            const int mt = it != midi.end() ? juce::jlimit (0, numSamples - 1, (*it).samplePosition) : numSamples;
            const int xt = ei < numExpressions ? juce::jlimit (0, numSamples - 1, expressions[(size_t) ei].time) : numSamples;
            const int t = juce::jmin (mt, xt);
            if (t >= numSamples)
                break;
            if ((int) events.size() >= kMaxEventsPerBatch)
            {
                end = juce::jmax (t, pos + 1);
                break;
            }
            if (mt <= xt)
            {
                const auto m = (*it).getMessage();
                ++it;
                if (m.getRawDataSize() > 3 || m.isSysEx())
                    continue;
                auto e = ssn::PerformanceEvent::midi (t - pos, (uint8_t) m.getRawData()[0],
                                                      m.getRawDataSize() > 1 ? (uint8_t) m.getRawData()[1] : 0,
                                                      m.getRawDataSize() > 2 ? (uint8_t) m.getRawData()[2] : 0);
                events.push_back (e);
            }
            else
            {
                auto e = expressions[(size_t) ei++];
                e.time = t - pos;
                events.push_back (e);
            }
        }
        performer.render (mono.get() + pos, end - pos, events.data(), (int) events.size());
        pos = end;
    }
    numExpressions = 0;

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
