// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace ids
{
    // Phase 2 parameter set (version hint 2). Eco-only parameters keep their Phase 0 IDs.
    static const juce::ParameterID engine     { "engine", 2 };
    static const juce::ParameterID material   { "strings", 2 };
    static const juce::ParameterID pluckPos   { "pluckPositionM", 2 };
    static const juce::ParameterID finger     { "fingerWidthM", 2 };
    static const juce::ParameterID softness   { "attackSoftness", 2 };
    static const juce::ParameterID angle      { "pluckAngle", 2 };
    static const juce::ParameterID action     { "action", 2 };
    static const juce::ParameterID stopDamp   { "stoppedDamping", 2 };
    static const juce::ParameterID glide      { "glideTime", 2 };
    static const juce::ParameterID releaseT60 { "releaseDecay", 2 };
    static const juce::ParameterID neck       { "clickLevel", 2 };
    static const juce::ParameterID technique  { "technique", 3 };
    static const juce::ParameterID pull       { "pullHeight", 3 };
    static const juce::ParameterID brightness3{ "clickBrightness", 3 };
    static const juce::ParameterID hsLevel    { "handSlapLevel", 3 };
    static const juce::ParameterID hsMute     { "handSlapMute", 3 };
    static const juce::ParameterID ghost      { "ghostThreshold", 3 };
    // Phase 4: body, pickups, preamp (version hint 4)
    static const juce::ParameterID floorDb    { "floorCoupling", 4 };
    static const juce::ParameterID sympathetic{ "sympathetic", 4 };
    static const juce::ParameterID micLevel   { "micLevel", 4 };
    static const juce::ParameterID piezoLevel { "piezoLevel", 4 };
    static const juce::ParameterID piezoType  { "piezoType", 4 };
    static const juce::ParameterID magLevel   { "magneticLevel", 4 };
    static const juce::ParameterID fbLevel    { "fingerboardLevel", 4 };
    static const juce::ParameterID eqLow      { "eqLow", 4 };
    static const juce::ParameterID eqMid      { "eqMid", 4 };
    static const juce::ParameterID eqMidFreq  { "eqMidFreq", 4 };
    static const juce::ParameterID eqHigh     { "eqHigh", 4 };
    static const juce::ParameterID compression{ "compression", 4 };
    static const juce::ParameterID sustain    { "sustain", 1 };
    static const juce::ParameterID brightness { "brightness", 1 };
    static const juce::ParameterID tuning     { "tuningA4", 1 };
    static const juce::ParameterID output     { "outputGain", 1 };
}

StandupNSlapProcessor::StandupNSlapProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      state (*this, nullptr, "StandupNSlap", createLayout())
{
    auto raw = [this] (const juce::ParameterID& id) { return state.getRawParameterValue (id.getParamID()); };
    pEngine     = raw (ids::engine);
    pMaterial   = raw (ids::material);
    pPluckPos   = raw (ids::pluckPos);
    pFinger     = raw (ids::finger);
    pSoftness   = raw (ids::softness);
    pAngle      = raw (ids::angle);
    pAction     = raw (ids::action);
    pStopDamp   = raw (ids::stopDamp);
    pGlide      = raw (ids::glide);
    pReleaseT60 = raw (ids::releaseT60);
    pNeck       = raw (ids::neck);
    pTechnique  = raw (ids::technique);
    pPull       = raw (ids::pull);
    pClickBright= raw (ids::brightness3);
    pHsLevel    = raw (ids::hsLevel);
    pHsMute     = raw (ids::hsMute);
    pGhost      = raw (ids::ghost);
    pFloor      = raw (ids::floorDb);
    pSympathetic= raw (ids::sympathetic);
    pMic        = raw (ids::micLevel);
    pPiezo      = raw (ids::piezoLevel);
    pPiezoType  = raw (ids::piezoType);
    pMagnetic   = raw (ids::magLevel);
    pFingerboard= raw (ids::fbLevel);
    pEqLow      = raw (ids::eqLow);
    pEqMid      = raw (ids::eqMid);
    pEqMidFreq  = raw (ids::eqMidFreq);
    pEqHigh     = raw (ids::eqHigh);
    pCompression= raw (ids::compression);
    pSustain    = raw (ids::sustain);
    pBrightness = raw (ids::brightness);
    pTuning     = raw (ids::tuning);
    pOutput     = raw (ids::output);
}

juce::AudioProcessorValueTreeState::ParameterLayout StandupNSlapProcessor::createLayout()
{
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto seconds = AudioParameterFloatAttributes().withLabel ("s");
    auto percent = AudioParameterFloatAttributes()
                       .withStringFromValueFunction ([] (float v, int) { return String (roundToInt (v * 100.0f)) + " %"; });
    auto cm = AudioParameterFloatAttributes()
                  .withStringFromValueFunction ([] (float v, int) { return String (v * 100.0f, 1) + " cm"; });
    auto ms = AudioParameterFloatAttributes()
                  .withStringFromValueFunction ([] (float v, int) { return String (v * 1000.0f, 1) + " ms"; });
    auto db = AudioParameterFloatAttributes().withLabel ("dB");

    layout.add (std::make_unique<AudioParameterChoice> (ids::engine, "Engine", StringArray { "Eco", "Standard" }, 1));
    layout.add (std::make_unique<AudioParameterChoice> (ids::material, "Strings", StringArray { "Steel", "Synthetic", "Gut" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ids::pluckPos, "Pluck Position",
                                                       NormalisableRange<float> (0.15f, 0.60f), 0.40f, cm));
    layout.add (std::make_unique<AudioParameterFloat> (ids::finger, "Finger Width",
                                                       NormalisableRange<float> (0.005f, 0.12f), 0.04f, cm));
    layout.add (std::make_unique<AudioParameterFloat> (ids::softness, "Attack Softness",
                                                       NormalisableRange<float> (0.0005f, 0.012f, 0.0f, 0.5f), 0.0012f, ms));
    layout.add (std::make_unique<AudioParameterFloat> (ids::angle, "Pull Off Board",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.15f, percent));
    layout.add (std::make_unique<AudioParameterChoice> (ids::technique, "Technique",
                                                        StringArray { "Pizz", "Thumb", "Slap", "Snap", "Ghost" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ids::action, "Action",
                                                       NormalisableRange<float> (0.0f, 1.5f), 0.8f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ids::pull, "Slap Pull Height",
                                                       NormalisableRange<float> (0.4f, 1.6f), 1.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ids::brightness3, "Click Brightness",
                                                       NormalisableRange<float> (0.25f, 4.0f, 0.0f, 0.5f), 1.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ids::hsLevel, "Hand-Slap Level",
                                                       NormalisableRange<float> (-40.0f, 12.0f, 0.1f), 0.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ids::hsMute, "Hand-Slap Mute",
                                                       NormalisableRange<float> (0.0f, 1.0f), 1.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ids::ghost, "Ghost Velocity",
                                                       NormalisableRange<float> (0.0f, 0.5f), 0.1f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ids::stopDamp, "Stopped-Note Damping",
                                                       NormalisableRange<float> (0.0f, 20.0f, 0.0f, 0.6f), 5.0f,
                                                       AudioParameterFloatAttributes().withLabel ("1/s")));
    layout.add (std::make_unique<AudioParameterFloat> (ids::glide, "Legato Slide",
                                                       NormalisableRange<float> (0.0f, 0.3f, 0.0f, 0.6f), 0.06f, ms));
    layout.add (std::make_unique<AudioParameterFloat> (ids::releaseT60, "Release Decay",
                                                       NormalisableRange<float> (0.03f, 2.0f, 0.0f, 0.4f), 0.15f, seconds));
    layout.add (std::make_unique<AudioParameterFloat> (ids::neck, "Click Level",
                                                       NormalisableRange<float> (-40.0f, 12.0f, 0.1f), 0.0f, db));
    // Body and pickups. Pickup levels at the bottom of their range (−60 dB) switch the pickup off.
    auto pickupDb = AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return v <= -59.9f ? String ("Off") : String (v, 1) + " dB"; });
    layout.add (std::make_unique<AudioParameterFloat> (ids::floorDb, "Floor Coupling",
                                                       NormalisableRange<float> (-6.0f, 9.0f, 0.1f), 0.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ids::sympathetic, "Sympathetic Strings",
                                                       NormalisableRange<float> (0.0f, 4.0f, 0.0f, 0.5f), 1.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ids::micLevel, "Mic Level",
                                                       NormalisableRange<float> (-60.0f, 12.0f, 0.1f), 0.0f, pickupDb));
    layout.add (std::make_unique<AudioParameterFloat> (ids::piezoLevel, "Piezo Level",
                                                       NormalisableRange<float> (-60.0f, 12.0f, 0.1f), -60.0f, pickupDb));
    layout.add (std::make_unique<AudioParameterChoice> (ids::piezoType, "Piezo Type",
                                                        StringArray { "Bridge Foot", "Bridge Wing", "Adjuster" }, 0));
    layout.add (std::make_unique<AudioParameterFloat> (ids::magLevel, "Magnetic Level",
                                                       NormalisableRange<float> (-60.0f, 12.0f, 0.1f), -60.0f, pickupDb));
    layout.add (std::make_unique<AudioParameterFloat> (ids::fbLevel, "Fingerboard Pickup Level",
                                                       NormalisableRange<float> (-60.0f, 12.0f, 0.1f), -60.0f, pickupDb));
    // Preamp
    layout.add (std::make_unique<AudioParameterFloat> (ids::eqLow, "EQ Low", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ids::eqMid, "EQ Mid", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ids::eqMidFreq, "EQ Mid Frequency",
                                                       NormalisableRange<float> (100.0f, 3000.0f, 0.0f, 0.3f), 700.0f,
                                                       AudioParameterFloatAttributes().withLabel ("Hz")));
    layout.add (std::make_unique<AudioParameterFloat> (ids::eqHigh, "EQ High", NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, db));
    layout.add (std::make_unique<AudioParameterFloat> (ids::compression, "Compression",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.0f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ids::sustain, "Eco Sustain (T60)",
                                                       NormalisableRange<float> (0.3f, 10.0f, 0.0f, 0.5f), 3.0f, seconds));
    layout.add (std::make_unique<AudioParameterFloat> (ids::brightness, "Eco Brightness",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.6f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ids::tuning, "Tuning (A4)",
                                                       NormalisableRange<float> (415.0f, 466.0f, 0.1f), 440.0f,
                                                       AudioParameterFloatAttributes().withLabel ("Hz")));
    layout.add (std::make_unique<AudioParameterFloat> (ids::output, "Output",
                                                       NormalisableRange<float> (-48.0f, 12.0f, 0.1f), 0.0f, db));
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
    p.mode           = pEngine->load() > 0.5f ? ssn::EngineMode::standard : ssn::EngineMode::eco;
    p.material       = (ssn::MaterialId) juce::jlimit (0, 2, (int) pMaterial->load());
    p.articulation   = (ssn::Articulation) juce::jlimit (0, (int) ssn::Articulation::count - 1, (int) pTechnique->load());
    p.exciter.pluckPosition = pPluckPos->load();
    p.exciter.fingerWidth   = pFinger->load();
    p.exciter.releaseTime   = pSoftness->load();
    p.exciter.pluckAngle    = pAngle->load();
    p.exciter.pullHeight    = pPull->load();
    p.actionScale    = pAction->load();
    p.clickBrightness = pClickBright->load();
    p.handSlapLevel  = pHsLevel->load() <= -39.9f ? 0.0f : juce::Decibels::decibelsToGain (pHsLevel->load());
    p.handSlapMute   = pHsMute->load();
    p.ghostThreshold = pGhost->load();
    p.fingerDamping  = pStopDamp->load();
    p.glideTime      = pGlide->load();
    p.releaseMuteT60 = pReleaseT60->load();
    p.neckLevel      = pNeck->load() <= -39.9f ? 0.0f : juce::Decibels::decibelsToGain (pNeck->load());
    auto level = [] (std::atomic<float>* v) {
        const float d = v->load();
        return d <= -59.9f ? 0.0f : juce::Decibels::decibelsToGain (d);
    };
    p.floorDb        = pFloor->load();
    p.sympathetic    = pSympathetic->load();
    p.pickups.mic    = level (pMic);
    p.pickups.piezo  = level (pPiezo);
    p.pickups.piezoType = (ssn::PiezoType) juce::jlimit (0, (int) ssn::PiezoType::count - 1, (int) pPiezoType->load());
    p.pickups.magnetic    = level (pMagnetic);
    p.pickups.fingerboard = level (pFingerboard);
    p.preamp.lowDb   = pEqLow->load();
    p.preamp.midDb   = pEqMid->load();
    p.preamp.midHz   = pEqMidFreq->load();
    p.preamp.highDb  = pEqHigh->load();
    p.preamp.compression = pCompression->load();
    p.string.t60Seconds    = pSustain->load();
    p.string.brightness    = pBrightness->load();
    p.string.pluckPosition = juce::jlimit (0.1f, 0.5f, p.exciter.pluckPosition / ssn::kScaleLength);
    p.string.fingerWidth   = juce::jlimit (0.0f, 0.15f, p.exciter.fingerWidth / ssn::kScaleLength);
    p.a4Hz           = pTuning->load();
    p.outputGain     = 1.0f; // applied with smoothing in processBlock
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
