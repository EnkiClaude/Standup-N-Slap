// SPDX-License-Identifier: AGPL-3.0-only
#include "BassView.h"

#include "../PluginProcessor.h"

namespace ssnui
{
namespace
{
    constexpr float kScale = 1.05f;           // m, nut to bridge
    constexpr float kFingerboardEnd = 0.83f;  // m from the nut
    constexpr float kBodyTop = 0.42f;         // m from the nut: where the shoulders start
    constexpr float kBelowBridge = 0.34f;     // m of lower bout shown below the bridge
    constexpr float kAboveNut = 0.10f;        // m of pegbox shown above the nut
    const char* const kNames[] = { "E", "A", "D", "G" };
}

BassView::BassView (StandupNSlapProcessor& p, Mode m) : processor (p), mode (m)
{
    auto& s = p.getState();
    pluckPosition = s.getRawParameterValue ("pluckPositionM");
    strings = s.getRawParameterValue ("strings");
    body = s.getRawParameterValue ("body");
    micPosition = s.getRawParameterValue ("micPosition");
    micDistance = s.getRawParameterValue ("micDistance");
    setInterceptsMouseClicks (false, false);
    startTimerHz (mode == Mode::play ? 30 : 10);
}

BassView::~BassView() { stopTimer(); }

void BassView::timerCallback()
{
    if (mode == Mode::play)
    {
        const auto& v = processor.getVisuals();
        for (size_t s = 0; s < level.size(); ++s)
        {
            level[s] = v.level[s].load (std::memory_order_relaxed);
            semis[s] = v.semitones[s].load (std::memory_order_relaxed);
        }
        const auto slaps = v.handSlaps.load (std::memory_order_relaxed);
        if (slaps != lastSlaps)
        {
            slapFlash = 1.0f;
            lastSlaps = slaps;
        }
        else
            slapFlash *= 0.75f;
        phase += 2.1f;
    }
    repaint();
}

BassView::Geometry BassView::geometry() const
{
    Geometry g;
    g.area = getLocalBounds().toFloat().reduced (6.0f);
    const float total = kAboveNut + kScale + kBelowBridge;
    g.unit = g.area.getHeight() / total; // px per metre along the string
    g.top = g.area.getY();
    g.nut = g.top + kAboveNut * g.unit;
    g.bridge = g.nut + kScale * g.unit;
    g.bottom = g.area.getBottom();
    g.cx = g.area.getCentreX();
    return g;
}

float BassView::Geometry::stringX (int s, float yy) const noexcept
{
    // Spacing (exaggerated ×1.6 for visibility): 2.0 cm at the nut, 2.6 cm at the bridge.
    const float t = juce::jlimit (0.0f, 1.0f, (yy - nut) / (bridge - nut));
    const float spacing = (0.020f + 0.006f * t) * 1.6f * unit;
    return cx + ((float) s - 1.5f) * spacing;
}

void BassView::drawBody (juce::Graphics& g, const Geometry& geo) const
{
    using namespace juce;
    // Outline in metres (half widths), symmetric about cx: sloping viol shoulders, C-bouts
    // around the bridge, wide lower bout. Plywood is drawn a shade lighter and flatter.
    const float u = geo.unit, cx = geo.cx;
    const float shoulderY = geo.y (kBodyTop), upperY = geo.y (0.66f), waistY = geo.y (0.90f);
    const float lowerY = geo.y (kScale + 0.20f), endY = geo.bottom + 0.2f * u;
    const float wUpper = 0.26f * u, wWaist = 0.19f * u, wLower = 0.34f * u, wNeck = 0.05f * u;
    Path p;
    p.startNewSubPath (cx - wNeck, shoulderY);
    p.cubicTo (cx - wNeck - 0.08f * u, shoulderY + 0.02f * u, cx - wUpper, upperY - 0.14f * u, cx - wUpper, upperY);
    p.cubicTo (cx - wUpper, upperY + 0.10f * u, cx - wWaist, waistY - 0.10f * u, cx - wWaist, waistY);
    p.cubicTo (cx - wWaist, waistY + 0.10f * u, cx - wLower, lowerY - 0.18f * u, cx - wLower, lowerY);
    p.lineTo (cx - wLower, endY);
    p.lineTo (cx + wLower, endY);
    p.lineTo (cx + wLower, lowerY);
    p.cubicTo (cx + wLower, lowerY - 0.18f * u, cx + wWaist, waistY + 0.10f * u, cx + wWaist, waistY);
    p.cubicTo (cx + wWaist, waistY - 0.10f * u, cx + wUpper, upperY + 0.10f * u, cx + wUpper, upperY);
    p.cubicTo (cx + wUpper, upperY - 0.14f * u, cx + wNeck + 0.08f * u, shoulderY + 0.02f * u, cx + wNeck, shoulderY);
    p.closeSubPath();

    const bool plywood = body != nullptr && body->load() > 1.5f;
    const auto top = plywood ? colours::wood.brighter (0.12f) : colours::wood;
    g.setGradientFill (ColourGradient (top.brighter (0.25f), cx, geo.y (0.95f), colours::woodDark, cx - wLower, endY, true));
    g.fillPath (p);
    g.setColour (colours::woodDark.darker (0.4f));
    g.strokePath (p, PathStrokeType (2.0f));
    // Purfling
    g.setColour (colours::woodDark.withAlpha (0.6f));
    g.strokePath (p, PathStrokeType (1.0f), AffineTransform::scale (0.94f, 1.0f, cx, geo.y (0.95f)));

    // f-holes beside the bridge
    for (float side : { -1.0f, 1.0f })
    {
        const float fx = cx + side * 0.13f * u;
        Path f;
        f.startNewSubPath (fx + side * 0.015f * u, geo.y (0.82f));
        f.cubicTo (fx - side * 0.03f * u, geo.y (0.92f), fx + side * 0.03f * u, geo.y (1.02f), fx - side * 0.01f * u, geo.y (1.12f));
        g.setColour (colours::background);
        g.strokePath (f, PathStrokeType (0.012f * u, PathStrokeType::curved, PathStrokeType::rounded));
        g.fillEllipse (Rectangle<float> (0.022f * u, 0.022f * u).withCentre ({ fx + side * 0.015f * u, geo.y (0.82f) }));
        g.fillEllipse (Rectangle<float> (0.022f * u, 0.022f * u).withCentre ({ fx - side * 0.01f * u, geo.y (1.12f) }));
    }

    // Bridge and tailpiece
    const float bw = 0.10f * u;
    g.setColour (colours::gut.darker (0.1f));
    g.fillRoundedRectangle (Rectangle<float> (bw * 2.0f, 0.018f * u).withCentre ({ cx, geo.bridge }), 2.0f);
    Path tail;
    tail.addRoundedRectangle (cx - 0.05f * u, geo.bridge + 0.08f * u, 0.10f * u, 0.30f * u, 0.02f * u);
    g.setColour (colours::ebony);
    g.fillPath (tail);
}

void BassView::drawNeck (juce::Graphics& g, const Geometry& geo) const
{
    using namespace juce;
    const float u = geo.unit, cx = geo.cx;
    // Pegbox and scroll
    g.setColour (colours::woodDark);
    g.fillRoundedRectangle (cx - 0.035f * u, geo.top, 0.07f * u, geo.nut - geo.top + 2.0f, 0.02f * u);
    g.setColour (colours::wood.darker (0.3f));
    g.fillEllipse (Rectangle<float> (0.06f * u, 0.06f * u).withCentre ({ cx, geo.top + 0.03f * u }));
    // Fingerboard (trapezoid)
    Path fb;
    const float yEnd = geo.y (kFingerboardEnd);
    const float wTop = 0.036f * u, wEnd = 0.062f * u;
    fb.addQuadrilateral (cx - wTop, geo.nut, cx + wTop, geo.nut, cx + wEnd, yEnd, cx - wEnd, yEnd);
    g.setColour (colours::ebony);
    g.fillPath (fb);
    g.setColour (colours::gut);
    g.fillRect (cx - wTop, geo.nut - 2.0f, wTop * 2.0f, 3.0f); // nut
    // Position dots (no frets on a bass: a few side marks at the octave and the fifth)
    g.setColour (colours::textDim.withAlpha (0.5f));
    for (float mark : { 5.0f, 7.0f, 12.0f })
    {
        const float yy = geo.y (kScale * (1.0f - std::pow (2.0f, -mark / 12.0f)));
        g.fillEllipse (Rectangle<float> (4.0f, 4.0f).withCentre ({ cx - wEnd - 6.0f, yy }));
    }
}

void BassView::drawStrings (juce::Graphics& g, const Geometry& geo)
{
    using namespace juce;
    const int material = strings != nullptr ? roundToInt (strings->load()) : 0;
    const Colour colour = material == 2 ? colours::gut : material == 1 ? colours::synthetic : colours::steel;

    // Right hand: the pluck position (metres from the bridge)
    if (mode == Mode::play && pluckPosition != nullptr)
    {
        const float yy = geo.bridge - pluckPosition->load() * geo.unit;
        g.setColour (colours::accent.withAlpha (0.6f));
        const float x0 = geo.stringX (0, yy) - 10.0f, x1 = geo.stringX (3, yy) + 10.0f;
        const float dashes[] = { 4.0f, 3.0f };
        g.drawDashedLine ({ x0, yy, x1, yy }, dashes, 2, 1.5f);
        g.setFont (FontOptions (10.0f));
        g.drawText ("right hand", Rectangle<float> (x1 + 4.0f, yy - 7.0f, 70.0f, 14.0f), Justification::centredLeft);
        if (slapFlash > 0.02f) // palm on the strings
        {
            g.setColour (colours::text.withAlpha (0.45f * slapFlash));
            g.fillRoundedRectangle (Rectangle<float> (x1 - x0 + 30.0f, 0.10f * geo.unit).withCentre ({ geo.cx, yy - 0.04f * geo.unit }), 10.0f);
        }
    }

    for (int s = 0; s < 4; ++s)
    {
        const float stopY = geo.y (kScale * (1.0f - std::pow (2.0f, -jmax (0.0f, semis[(size_t) s]) / 12.0f)));
        const float thickness = 3.2f - 0.5f * (float) s;
        // Dead part between the nut and the stopping finger
        g.setColour (colour.withAlpha (0.45f));
        g.drawLine (geo.stringX (s, geo.nut), geo.nut, geo.stringX (s, stopY), stopY, thickness);

        // Vibrating part: a sine bump, blurred like a fast-moving string
        const float lv = level[(size_t) s];
        const float amp = mode == Mode::play && lv > 1.0e-4f ? jlimit (0.0f, 9.0f, 2.2f * (float) std::log10 (lv / 1.0e-4f)) : 0.0f;
        if (amp > 0.3f)
        {
            Path lens;
            const int n = 24;
            for (int k = 0; k <= n; ++k)
            {
                const float t = (float) k / (float) n, yy = stopY + t * (geo.bridge - stopY);
                const float xx = geo.stringX (s, yy) + amp * std::sin (MathConstants<float>::pi * t);
                k == 0 ? lens.startNewSubPath (xx, yy) : lens.lineTo (xx, yy);
            }
            for (int k = n; k >= 0; --k)
            {
                const float t = (float) k / (float) n, yy = stopY + t * (geo.bridge - stopY);
                lens.lineTo (geo.stringX (s, yy) - amp * std::sin (MathConstants<float>::pi * t), yy);
            }
            lens.closeSubPath();
            g.setColour (colour.withAlpha (0.22f));
            g.fillPath (lens);
        }
        Path line;
        const int n = 24;
        const float swing = amp * std::cos (phase + 1.3f * (float) s);
        for (int k = 0; k <= n; ++k)
        {
            const float t = (float) k / (float) n, yy = stopY + t * (geo.bridge - stopY);
            const float xx = geo.stringX (s, yy) + swing * std::sin (MathConstants<float>::pi * t);
            k == 0 ? line.startNewSubPath (xx, yy) : line.lineTo (xx, yy);
        }
        g.setColour (colour);
        g.strokePath (line, PathStrokeType (thickness));

        // Stopping finger
        if (mode == Mode::play && semis[(size_t) s] > 0.05f && lv > 3.0e-4f)
        {
            g.setColour (colours::accent);
            g.fillEllipse (Rectangle<float> (11.0f, 11.0f).withCentre ({ geo.stringX (s, stopY), stopY }));
        }
        // String name below the bridge
        g.setColour (colours::text.withAlpha (0.8f));
        g.setFont (FontOptions (11.0f, Font::bold));
        g.drawText (kNames[s], Rectangle<float> (14.0f, 14.0f).withCentre ({ geo.stringX (s, geo.bridge), geo.bridge + 0.045f * geo.unit }),
                    Justification::centred);
    }
}

void BassView::drawMic (juce::Graphics& g, const Geometry& geo) const
{
    using namespace juce;
    // −1 f-hole (treble side, upper eye) … 0 bridge … +1 end of the fingerboard.
    const float pos = micPosition != nullptr ? micPosition->load() : 0.0f;
    const float dist = micDistance != nullptr ? micDistance->load() : 0.3f;
    const Point<float> fhole { geo.cx + 0.14f * geo.unit, geo.y (0.90f) }, bridge { geo.cx, geo.y (1.0f) },
        neck { geo.cx, geo.y (kFingerboardEnd) + 0.02f * geo.unit };
    const auto at = pos < 0.0f ? bridge + (fhole - bridge) * (-pos) : bridge + (neck - bridge) * pos;
    // Closer = drawn larger (as seen from the front).
    const float r = jlimit (7.0f, 26.0f, 9.0f / std::sqrt (dist));
    g.setColour (colours::accent.withAlpha (0.25f));
    g.fillEllipse (Rectangle<float> (r * 3.0f, r * 3.0f).withCentre (at));
    g.setColour (colours::accent);
    g.fillEllipse (Rectangle<float> (r, r).withCentre (at));
    g.setColour (colours::background);
    g.drawEllipse (Rectangle<float> (r, r).withCentre (at), 1.5f);
    g.setColour (colours::text);
    g.setFont (FontOptions (12.0f, Font::bold));
    const auto label = Rectangle<float> (70.0f, 18.0f).withPosition (at.x + r * 1.5f + 6.0f, at.y - 9.0f);
    g.setColour (colours::background.withAlpha (0.75f));
    g.fillRoundedRectangle (label, 4.0f);
    g.setColour (colours::text);
    g.drawText ("mic " + String (roundToInt (dist * 100.0f)) + " cm", label, Justification::centred);
}

void BassView::paint (juce::Graphics& g)
{
    const auto geo = geometry();
    drawBody (g, geo);
    drawNeck (g, geo);
    drawStrings (g, geo);
    if (mode == Mode::mic)
        drawMic (g, geo);
}
} // namespace ssnui
