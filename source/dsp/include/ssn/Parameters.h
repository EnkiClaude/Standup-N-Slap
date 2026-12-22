// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "ssn/BassEngine.h"
#include "ssn/Performer.h"

#include <array>
#include <string_view>

/** The plugin's parameter set, independent of the plugin framework: IDs, ranges, defaults and
    the mapping to EngineParams / PerformerParams. The plugin builds its host parameters from
    this table, and the tests and tools apply presets through the same mapping, so a factory
    preset sounds the same in a DAW as in its golden-render test.

    IDs and version hints must never change once released (saved sessions and automation refer
    to them). New parameters get the next version hint. */
namespace ssn::params
{
enum class Kind { real, choice, toggle };

/** How the plugin displays a value. */
enum class Unit { none, seconds, milliseconds, centimetres, metres, percent, db, pickupDb, noiseDb, hertz, cents,
                  semitones, perSecond, bipolar };

struct Info
{
    std::string_view id;
    int version;
    std::string_view name;
    Kind kind;
    float min, max, def;
    float step = 0.0f;  ///< 0 = continuous
    float skew = 1.0f;  ///< as JUCE's NormalisableRange skew
    Unit unit = Unit::none;
    std::array<std::string_view, 10> choices {};
    int numChoices = 0;
};

enum Index : int
{
    engine, strings, pluckPosition, fingerWidth, attackSoftness, pluckAngle, technique, action, pullHeight,
    clickBrightness, handSlapLevel, handSlapMute, ghostThreshold, stoppedDamping, glideTime, releaseDecay,
    clickLevel, floorCoupling, body, sympathetic, micLevel, micPosition, micDistance, piezoLevel, piezoType,
    magneticLevel, fingerboardLevel, eqLow, eqMid, eqMidFreq, eqHigh, compression, stringAllocation,
    stringByChannel, legatoStyle, vibratoRate, vibratoDepth, vibratoDelay, scoopAmount, scoopTime, fallAmount,
    fallTime, slideNoise, hammerNoise, releaseNoise, followThrough, bowPosition, bowPressure, bowAttack,
    rosinNoise, tremoloRate, ricochet, harmonics, lowExtension, fiveString, stringAge, slapGroove, grooveRate, grooveSwing,
    grooveVelocity, grooveTiming, grooveAccent, grooveAlternate, humanise, bendRange, mpe, mpeBendRange,
    ecoSustain, ecoBrightness, tuningA4, outputGain,
    count
};

using Values = std::array<float, count>; ///< plain (not normalised) values, indexed by Index

const std::array<Info, count>& table() noexcept;
/** Index of a parameter ID, or -1. */
int indexOf (std::string_view id) noexcept;
Values defaults() noexcept;
/** Clamps to the range and snaps choices, toggles and stepped values. */
float sanitise (int index, float value) noexcept;

/** Plain value ↔ 0…1, as the host sees it (same skew law as JUCE's NormalisableRange). */
float toNormalised (int index, float value) noexcept;
float fromNormalised (int index, float normalised) noexcept;

/** Pickup levels at the bottom of their range (−60 dB) switch the pickup off. */
constexpr float kPickupOffDb = -59.9f;
/** Noise levels and the click / hand-slap levels at −40 dB are off. */
constexpr float kNoiseOffDb = -39.9f;

/** Maps the values onto the engine and performer settings (the output gain is left at 1:
    the plugin applies it with smoothing; see outputGainLinear). */
void apply (const Values& v, EngineParams& engine, PerformerParams& performer) noexcept;
float outputGainLinear (const Values& v) noexcept;
} // namespace ssn::params
