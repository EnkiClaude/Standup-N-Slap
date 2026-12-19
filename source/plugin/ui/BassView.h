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
    - **play mode:** the strings vibrate with their level, a fingertip marks the stop, a line
      the right hand (Pluck Position), and the palm shows on hand slaps;
    - **mic mode:** the strings are still and a microphone marks Mic Position / Mic Distance.
    The instrument itself (body, neck, scroll, bridge, tailpiece) is rendered once per size,
    body type and screen scale into an image; each frame only draws strings and hands. */
class BassView final : public juce::Component, private juce::Timer
{
public:
    enum class Mode { play, mic };
    BassView (StandupNSlapProcessor& processor, Mode mode);
    ~BassView() override;

    void paint (juce::Graphics&) override;
    void resized() override { cache = {}; }

private:
    void timerCallback() override;

    struct Geometry
    {
        juce::Rectangle<float> area;
        float top = 0, nut = 0, bridge = 0, bottom = 0, cx = 0, unit = 1;
        /** y of a point `metres` below the nut along the string. */
        float y (float metresFromNut) const noexcept { return nut + unit * metresFromNut; }
        float stringX (int s, float yy) const noexcept;
    };
    Geometry geometry() const;
    juce::Path bodyOutline (const Geometry&) const;
    void drawInstrument (juce::Graphics&, const Geometry&) const;
    void drawBody (juce::Graphics&, const Geometry&, const juce::Path& outline) const;
    void drawNeck (juce::Graphics&, const Geometry&) const;
    void drawBridgeAndTailpiece (juce::Graphics&, const Geometry&) const;
    void drawStrings (juce::Graphics&, const Geometry&);
    void drawHands (juce::Graphics&, const Geometry&);
    void drawBow (juce::Graphics&, const Geometry&);
    void drawMic (juce::Graphics&, const Geometry&) const;

    StandupNSlapProcessor& processor;
    Mode mode;
    std::atomic<float>* pluckPosition = nullptr;
    std::atomic<float>* strings = nullptr;
    std::atomic<float>* body = nullptr;
    std::atomic<float>* micPosition = nullptr;
    std::atomic<float>* micDistance = nullptr;
    std::atomic<float>* bowPosition = nullptr;
    std::atomic<float>* technique = nullptr;
    std::array<float, 4> level {}, semis {}, bowSpeed {};
    float bowTravel = 0.0f, bowShown = 0.0f; ///< bow position along its length (m), fade 0..1
    int bowString = -1;
    float phase = 0.0f, slapFlash = 0.0f;
    uint32_t lastSlaps = 0;

    juce::Image cache;
    float cacheScale = 0.0f;
    int cacheBody = -1;
};
} // namespace ssnui
