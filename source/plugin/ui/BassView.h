// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "Theme.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>

class StandupNSlapProcessor;

namespace ssnui
{
/** The instrument, drawn to scale along the string (nut → bridge = 1.05 m):
    - **play mode:** the strings vibrate with their level, a dot marks the stopping finger,
      an amber line the right hand (Pluck Position), and the palm flashes on hand slaps;
    - **mic mode:** the strings are still and a microphone marks Mic Position / Mic Distance. */
class BassView final : public juce::Component, private juce::Timer
{
public:
    enum class Mode { play, mic };
    BassView (StandupNSlapProcessor& processor, Mode mode);
    ~BassView() override;

    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;

    struct Geometry
    {
        juce::Rectangle<float> area;
        float top = 0, nut = 0, bridge = 0, bottom = 0, cx = 0, unit = 1;
        float y (float metresFromNut) const noexcept { return nut + (bridge - nut) * metresFromNut / 1.05f; }
        float stringX (int s, float yy) const noexcept;
    };
    Geometry geometry() const;
    void drawBody (juce::Graphics&, const Geometry&) const;
    void drawNeck (juce::Graphics&, const Geometry&) const;
    void drawStrings (juce::Graphics&, const Geometry&);
    void drawMic (juce::Graphics&, const Geometry&) const;

    StandupNSlapProcessor& processor;
    Mode mode;
    std::atomic<float>* pluckPosition = nullptr;
    std::atomic<float>* strings = nullptr;
    std::atomic<float>* body = nullptr;
    std::atomic<float>* micPosition = nullptr;
    std::atomic<float>* micDistance = nullptr;
    std::array<float, 4> level {}, semis {};
    float phase = 0.0f, slapFlash = 0.0f;
    uint32_t lastSlaps = 0;
};
} // namespace ssnui
