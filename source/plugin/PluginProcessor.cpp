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
    // Phase 5: performance layer (version hint 5)
    static const juce::ParameterID allocation { "stringAllocation", 5 };
    static const juce::ParameterID stringSel  { "stringByChannel", 5 };
    static const juce::ParameterID legato     { "legatoStyle", 5 };
    static const juce::ParameterID vibRate    { "vibratoRate", 5 };
    static const juce::ParameterID vibDepth   { "vibratoDepth", 5 };
    static const juce::ParameterID vibDelay   { "vibratoDelay", 5 };
    static const juce::ParameterID scoop      { "scoopAmount", 5 };
    static const juce::ParameterID scoopTime  { "scoopTime", 5 };
    static const juce::ParameterID fall       { "fallAmount", 5 };
    static const juce::ParameterID fallTime   { "fallTime", 5 };
    static const juce::ParameterID slideNoise { "slideNoise", 5 };
    static const juce::ParameterID hammerNoise{ "hammerNoise", 5 };
    static const juce::ParameterID releaseNoise { "releaseNoise", 5 };
    static const juce::ParameterID follow     { "followThrough", 5 };
    static const juce::ParameterID groove     { "slapGroove", 5 };
    static const juce::ParameterID grooveRate { "grooveRate", 5 };
    static const juce::ParameterID swing      { "grooveSwing", 5 };
    static const juce::ParameterID grooveVel  { "grooveVelocity", 5 };
    static const juce::ParameterID grooveTime { "grooveTiming", 5 };
    static const juce::ParameterID accent     { "grooveAccent", 5 };
    static const juce::ParameterID alternate  { "grooveAlternate", 5 };
    static const juce::ParameterID humanise   { "humanise", 5 };
    static const juce::ParameterID bendRange  { "bendRange", 5 };
    static const juce::ParameterID mpe        { "mpe", 5 };
    static const juce::ParameterID mpeRange   { "mpeBendRange", 5 };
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
    pAllocation = raw (ids::allocation);
    pStringSel  = raw (ids::stringSel);
    pLegato     = raw (ids::legato);
    pVibRate    = raw (ids::vibRate);
    pVibDepth   = raw (ids::vibDepth);
    pVibDelay   = raw (ids::vibDelay);
    pScoop      = raw (ids::scoop);
    pScoopTime  = raw (ids::scoopTime);
    pFall       = raw (ids::fall);
    pFallTime   = raw (ids::fallTime);
    pSlideNoise = raw (ids::slideNoise);
    pHammerNoise= raw (ids::hammerNoise);
    pReleaseNoise = raw (ids::releaseNoise);
    pFollow     = raw (ids::follow);
    pGroove     = raw (ids::groove);
    pGrooveRate = raw (ids::grooveRate);
    pSwing      = raw (ids::swing);
    pGrooveVel  = raw (ids::grooveVel);
    pGrooveTime = raw (ids::grooveTime);
    pAccent     = raw (ids::accent);
    pAlternate  = raw (ids::alternate);
    pHumanise   = raw (ids::humanise);
    pBendRange  = raw (ids::bendRange);
    pMpe        = raw (ids::mpe);
    pMpeRange   = raw (ids::mpeRange);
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
    // Performance (Phase 5)
    auto noiseDb = AudioParameterFloatAttributes().withStringFromValueFunction (
        [] (float v, int) { return v <= -39.9f ? String ("Off") : String (v, 1) + " dB"; });
    auto st = AudioParameterFloatAttributes().withLabel ("st");
    layout.add (std::make_unique<AudioParameterChoice> (ids::allocation, "String Allocation",
                                                        StringArray { "Lowest Position", "Prefer Open", "Stay in Position" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ids::stringSel, "String by MIDI Channel", false));
    layout.add (std::make_unique<AudioParameterChoice> (ids::legato, "Legato Style",
                                                        StringArray { "Slide", "Hammer / Pull", "Auto" }, 2));
    layout.add (std::make_unique<AudioParameterFloat> (ids::vibRate, "Vibrato Rate",
                                                       NormalisableRange<float> (3.5f, 7.0f), 5.0f,
                                                       AudioParameterFloatAttributes().withLabel ("Hz")));
    layout.add (std::make_unique<AudioParameterFloat> (ids::vibDepth, "Vibrato Depth",
                                                       NormalisableRange<float> (0.0f, 50.0f), 20.0f,
                                                       AudioParameterFloatAttributes().withLabel ("ct")));
    layout.add (std::make_unique<AudioParameterFloat> (ids::vibDelay, "Vibrato Delay",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.25f, ms));
    layout.add (std::make_unique<AudioParameterFloat> (ids::scoop, "Scoop Amount", NormalisableRange<float> (0.5f, 5.0f), 2.0f, st));
    layout.add (std::make_unique<AudioParameterFloat> (ids::scoopTime, "Scoop Time",
                                                       NormalisableRange<float> (0.03f, 0.3f), 0.1f, ms));
    layout.add (std::make_unique<AudioParameterFloat> (ids::fall, "Fall-Off Amount", NormalisableRange<float> (1.0f, 12.0f), 5.0f, st));
    layout.add (std::make_unique<AudioParameterFloat> (ids::fallTime, "Fall-Off Time",
                                                       NormalisableRange<float> (0.1f, 1.0f), 0.3f, ms));
    layout.add (std::make_unique<AudioParameterFloat> (ids::slideNoise, "Slide Noise",
                                                       NormalisableRange<float> (-40.0f, 12.0f, 0.1f), 0.0f, noiseDb));
    layout.add (std::make_unique<AudioParameterFloat> (ids::hammerNoise, "Hammer Noise",
                                                       NormalisableRange<float> (-40.0f, 12.0f, 0.1f), 0.0f, noiseDb));
    layout.add (std::make_unique<AudioParameterFloat> (ids::releaseNoise, "Release Noise",
                                                       NormalisableRange<float> (-40.0f, 12.0f, 0.1f), 0.0f, noiseDb));
    layout.add (std::make_unique<AudioParameterFloat> (ids::follow, "Follow-Through",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.5f, percent));
    layout.add (std::make_unique<AudioParameterChoice> (ids::groove, "Slap Groove",
                                                        StringArray { "Off", "Single", "Double", "Triplet", "Swing" }, 0));
    layout.add (std::make_unique<AudioParameterChoice> (ids::grooveRate, "Groove Rate",
                                                        StringArray { "1/2", "1/4", "1/8" }, 1));
    layout.add (std::make_unique<AudioParameterFloat> (ids::swing, "Groove Swing",
                                                       NormalisableRange<float> (0.5f, 0.75f), 0.5f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ids::grooveVel, "Groove Slap Velocity",
                                                       NormalisableRange<float> (0.0f, 1.5f), 0.8f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ids::grooveTime, "Groove Timing Spread",
                                                       NormalisableRange<float> (0.0f, 0.015f), 0.004f, ms));
    layout.add (std::make_unique<AudioParameterBool> (ids::accent, "Groove Accent 2 & 4", true));
    layout.add (std::make_unique<AudioParameterBool> (ids::alternate, "Groove Palm/Fingers", true));
    layout.add (std::make_unique<AudioParameterFloat> (ids::humanise, "Humanise",
                                                       NormalisableRange<float> (0.0f, 1.0f), 0.3f, percent));
    layout.add (std::make_unique<AudioParameterFloat> (ids::bendRange, "Pitch-Bend Range",
                                                       NormalisableRange<float> (0.0f, 12.0f, 1.0f), 2.0f, st));
    layout.add (std::make_unique<AudioParameterBool> (ids::mpe, "MPE", false));
    layout.add (std::make_unique<AudioParameterFloat> (ids::mpeRange, "MPE Bend Range",
                                                       NormalisableRange<float> (1.0f, 96.0f, 1.0f), 48.0f, st));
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
    performer.prepare (sampleRate);
    events.clear();
    events.reserve (kMaxEventsPerBatch);
    numExpressions = 0;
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

    auto noise = [] (std::atomic<float>* v) {
        const float d = v->load();
        return d <= -39.9f ? 0.0f : juce::Decibels::decibelsToGain (d);
    };
    p.allocation     = (ssn::AllocationPolicy) juce::jlimit (0, (int) ssn::AllocationPolicy::count - 1, (int) pAllocation->load());
    p.legatoStyle    = (ssn::LegatoStyle) juce::jlimit (0, (int) ssn::LegatoStyle::count - 1, (int) pLegato->load());
    p.vibratoRate    = pVibRate->load();
    p.vibratoDepth   = pVibDepth->load();
    p.vibratoDelay   = pVibDelay->load();
    p.scoopSemitones = pScoop->load();
    p.scoopTime      = pScoopTime->load();
    p.fallSemitones  = pFall->load();
    p.fallTime       = pFallTime->load();
    p.slideNoise     = noise (pSlideNoise);
    p.hammerNoise    = noise (pHammerNoise);
    p.releaseNoise   = noise (pReleaseNoise);
    p.followThrough  = pFollow->load();

    ssn::PerformerParams pp;
    pp.groove        = (ssn::GrooveMode) juce::jlimit (0, (int) ssn::GrooveMode::count - 1, (int) pGroove->load());
    static constexpr float rates[] = { 2.0f, 1.0f, 0.5f };
    pp.grooveRate    = rates[juce::jlimit (0, 2, (int) pGrooveRate->load())];
    pp.grooveSwing   = pSwing->load();
    pp.grooveVelocity= pGrooveVel->load();
    pp.grooveTiming  = pGrooveTime->load();
    pp.grooveAccent  = pAccent->load() > 0.5f;
    pp.grooveAlternate = pAlternate->load() > 0.5f;
    pp.humanise      = pHumanise->load();
    pp.bendRange     = pBendRange->load();
    pp.mpe           = pMpe->load() > 0.5f;
    pp.mpeBendRange  = pMpeRange->load();
    pp.stringSelect  = pStringSel->load() > 0.5f ? ssn::StringSelect::channel : ssn::StringSelect::allocator;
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
    outputGain.setTargetValue (juce::Decibels::decibelsToGain (pOutput->load()));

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
