// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
juce::AudioParameterFloatAttributes attributesFor (const ssn::params::Info& info)
{
    using juce::String;
    using U = ssn::params::Unit;
    const float step = info.step;
    // Value → text (hosts and the editor) and text → value (typed entry; units understood).
    std::function<String (float, int)> toText;
    std::function<float (const String&)> fromText;
    auto number = [] (const String& t) { return t.retainCharacters ("0123456789.-+eE").getFloatValue(); };
    auto lower = [] (const String& t) { return t.toLowerCase(); };
    switch (info.unit)
    {
        case U::seconds:
            toText = [] (float v, int) { return v < 1.0f ? String (juce::roundToInt (v * 1000.0f)) + " ms" : String (v, 2) + " s"; };
            // A bare number above the range is read in ms (as shown for values under 1 s).
            fromText = [=] (const String& t) {
                const float n = number (t);
                return lower (t).contains ("ms") || (! lower (t).contains ("s") && n > info.max) ? n / 1000.0f : n;
            };
            break;
        case U::milliseconds:
            toText = [] (float v, int) { return v >= 0.1f ? String (juce::roundToInt (v * 1000.0f)) + " ms" : String (v * 1000.0f, 1) + " ms"; };
            fromText = [=] (const String& t) { return lower (t).contains ("ms") || ! lower (t).contains ("s") ? number (t) / 1000.0f : number (t); };
            break;
        case U::centimetres:
            toText = [] (float v, int) { return String (v * 100.0f, 1) + " cm"; };
            fromText = [=] (const String& t) { return lower (t).contains ("m") && ! lower (t).contains ("cm") ? number (t) : number (t) / 100.0f; };
            break;
        case U::metres:
            toText = [] (float v, int) { return String (juce::roundToInt (v * 100.0f)) + " cm"; };
            fromText = [=] (const String& t) { return lower (t).contains ("cm") || ! lower (t).contains ("m") ? number (t) / 100.0f : number (t); };
            break;
        case U::percent:
            toText = [] (float v, int) { return String (juce::roundToInt (v * 100.0f)) + " %"; };
            fromText = [=] (const String& t) { return number (t) / 100.0f; };
            break;
        case U::db:
            toText = [] (float v, int) { return String (v, 1) + " dB"; };
            fromText = number;
            break;
        case U::pickupDb:
            toText = [] (float v, int) { return v <= ssn::params::kPickupOffDb ? String ("Off") : String (v, 1) + " dB"; };
            fromText = [=] (const String& t) { return lower (t).contains ("off") ? -60.0f : number (t); };
            break;
        case U::noiseDb:
            toText = [] (float v, int) { return v <= ssn::params::kNoiseOffDb ? String ("Off") : String (v, 1) + " dB"; };
            fromText = [=] (const String& t) { return lower (t).contains ("off") ? -40.0f : number (t); };
            break;
        case U::hertz:
            toText = [step] (float v, int) {
                if (v >= 1000.0f)
                    return String (v / 1000.0f, 2) + " kHz";
                return String (v, step > 0.0f && step < 1.0f ? 1 : (v < 20.0f ? 2 : 0)) + " Hz";
            };
            // A bare number below the range is read in kHz (as shown from 1 kHz up).
            fromText = [=] (const String& t) {
                const float n = number (t);
                return lower (t).contains ("k") || (! lower (t).contains ("h") && n < info.min && n * 1000.0f <= info.max) ? n * 1000.0f : n;
            };
            break;
        case U::cents:
            toText = [] (float v, int) { return String (juce::roundToInt (v)) + " ct"; };
            fromText = number;
            break;
        case U::semitones:
            toText = [step] (float v, int) { return String (v, step >= 1.0f ? 0 : 1) + " st"; };
            fromText = number;
            break;
        case U::perSecond:
            toText = [] (float v, int) { return String (v, 1) + " /s"; };
            fromText = number;
            break;
        case U::bipolar:
            toText = [] (float v, int) {
                if (std::abs (v) < 0.02f)
                    return String ("Bridge");
                return String (juce::roundToInt (std::abs (v) * 100.0f)) + (v < 0.0f ? " % F-hole" : " % Neck");
            };
            fromText = [=] (const String& t) {
                const auto l = lower (t);
                if (l.contains ("bridge"))
                    return 0.0f;
                // A side named wins; otherwise the sign typed (negative = F-hole, as shown).
                const float n = number (t) / 100.0f;
                if (l.contains ("f"))
                    return -std::abs (n);
                if (l.contains ("n"))
                    return std::abs (n);
                return n;
            };
            break;
        case U::none:
            return {};
    }
    return juce::AudioParameterFloatAttributes().withStringFromValueFunction (toText).withValueFromStringFunction (fromText);
}
} // namespace

StandupNSlapProcessor::StandupNSlapProcessor()
    : AudioProcessor (BusesProperties()
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          // Separate pickup outputs: off until the host enables them.
                          .withOutput ("Mic", juce::AudioChannelSet::stereo(), false)
                          .withOutput ("Piezo", juce::AudioChannelSet::stereo(), false)
                          .withOutput ("Magnetic", juce::AudioChannelSet::stereo(), false)
                          .withOutput ("Fingerboard", juce::AudioChannelSet::stereo(), false)),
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
                                                                   p.def, attributesFor (p)));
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
    if (index == currentProgram)
        return; // e.g. a host pushing back the restored program: keep the session's values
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
    if (! layouts.inputBuses.isEmpty() && ! layouts.getMainInputChannelSet().isDisabled())
        return false;
    const auto out = layouts.getMainOutputChannelSet();
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    for (int b = 1; b < layouts.outputBuses.size(); ++b)
    {
        const auto& set = layouts.outputBuses.getReference (b);
        if (! set.isDisabled() && set != juce::AudioChannelSet::mono() && set != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

int StandupNSlapProcessor::getLastEditorPage() const
{
    return juce::jlimit (0, 2, uiPage.load());
}

void StandupNSlapProcessor::setLastEditorPage (int page)
{
    uiPage = juce::jlimit (0, 2, page); // written into the state when it is saved (any thread)
}

void StandupNSlapProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    loadMeasurer.reset (sampleRate, samplesPerBlock);
    performer.prepare (sampleRate);
    events.clear();
    events.reserve (kMaxEventsPerBatch);
    numExpressions = 0;
    monoCapacity = juce::jmax (samplesPerBlock, 32);
    mono.allocate ((size_t) monoCapacity, true);
    for (auto& s : stems)
        s.allocate ((size_t) monoCapacity, true);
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
    p.softCeiling = false; // applied once, after the Output gain (processBlock)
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
                    if (const auto bar = pos->getPpqPositionOfLastBarStart())
                    {
                        t.barStartPpq = *bar;
                        t.barKnown = true;
                    }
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
            if (! meta.getMessage().isNoteOn()) // releases, the pedal, all-off: everything but new notes
            {
                const auto& m = meta.getMessage();
                const auto ev = ssn::PerformanceEvent::midi (0, (uint8_t) m.getRawData()[0], (uint8_t) m.getRawData()[1],
                                                             m.getRawDataSize() > 2 ? (uint8_t) m.getRawData()[2] : 0);
                performer.render (mono.get(), 0, &ev, 1);
            }
        return;
    }

    juce::AudioProcessLoadMeasurer::ScopedTimer loadTimer (loadMeasurer, numSamples);

    // Separate outputs: render only the stems of the buses the host has enabled.
    std::array<bool, kNumStemBuses> stemOn {};
    ssn::BassEngine::StemOutputs stemOut;
    for (int b = 0; b < kNumStemBuses; ++b)
    {
        const auto* bus = getBus (false, b + 1);
        stemOn[(size_t) b] = bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0;
    }
    if (stemOn[0]) stemOut.mic = stems[0].get();
    if (stemOn[1]) stemOut.piezo = stems[1].get();
    if (stemOn[2]) stemOut.magnetic = stems[2].get();
    if (stemOn[3]) stemOut.fingerboard = stems[3].get();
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
        performer.render (mono.get() + pos, end - pos, events.data(), (int) events.size(), stemOut.advanced (pos));
        pos = end;
    }
    numExpressions = 0;

    // Output applies to the main mix and to every separate output alike.
    for (int i = 0; i < numSamples; ++i)
    {
        // The soft ceiling after the gain, so a boost cannot go over full scale.
        const float g = outputGain.getNextValue();
        mono[i] = ssn::Preamp::ceiling (mono[i] * g);
        for (int b = 0; b < kNumStemBuses; ++b)
            if (stemOn[(size_t) b])
                stems[(size_t) b][i] = ssn::Preamp::ceiling (stems[(size_t) b][i] * g);
    }

    auto main = getBusBuffer (buffer, false, 0);
    for (int ch = 0; ch < main.getNumChannels(); ++ch)
        main.copyFrom (ch, 0, mono.get(), numSamples);
    for (int b = 0; b < kNumStemBuses; ++b)
        if (stemOn[(size_t) b])
        {
            auto out = getBusBuffer (buffer, false, b + 1);
            for (int ch = 0; ch < out.getNumChannels(); ++ch)
                out.copyFrom (ch, 0, stems[(size_t) b].get(), numSamples);
        }

    auto& engine = performer.getEngine();
    for (int s = 0; s < ssn::kNumStrings; ++s)
    {
        visuals.level[(size_t) s].store (engine.stringLevel (s), std::memory_order_relaxed);
        visuals.semitones[(size_t) s].store (engine.stringSemitones (s), std::memory_order_relaxed);
        visuals.bowSpeed[(size_t) s].store (engine.isStringBowed (s) ? engine.bowSpeed (s) : 0.0f, std::memory_order_relaxed);
        visuals.touch[(size_t) s].store (engine.touchFromNut (s), std::memory_order_relaxed);
    }
    visuals.handSlaps.store (engine.handSlapCount(), std::memory_order_relaxed);
    visuals.articulation.store ((int) engine.currentArticulation(), std::memory_order_relaxed);
    visuals.cpuLoad.store ((float) loadMeasurer.getLoadAsProportion(), std::memory_order_relaxed);
}

juce::AudioProcessorEditor* StandupNSlapProcessor::createEditor()
{
    return new StandupNSlapEditor (*this);
}

void StandupNSlapProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto tree = state.copyState();
    tree.setProperty ("uiPage", uiPage.load(), nullptr);
    tree.setProperty ("program", currentProgram.load(), nullptr);
    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, destData);
}

void StandupNSlapProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (state.state.getType()))
        {
            auto tree = juce::ValueTree::fromXml (*xml);
            uiPage = juce::jlimit (0, 2, (int) tree.getProperty ("uiPage", 0));
            currentProgram = juce::jlimit (0, (int) ssn::presets::factory().size(), (int) tree.getProperty ("program", 0));
            state.replaceState (tree);
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new StandupNSlapProcessor();
}
