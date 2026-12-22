// SPDX-License-Identifier: AGPL-3.0-only
#include "BassView.h"

#include "Textures.h"
#include "../PluginProcessor.h"

namespace ssnui
{
namespace
{
    const char* techniqueName (int t)
    {
        static constexpr const char* names[] { "PIZZ", "THUMB", "SLAP", "SNAP", "GHOST", "ARCO", "SPICCATO", "TREMOLO", "COL LEGNO" };
        return names[juce::jlimit (0, 8, t)];
    }
    // Dimensions in metres along the string from the nut (y) and from the centre line (x).
    constexpr float kScale = 1.05f;          // nut to bridge
    constexpr float kFingerboardEnd = 0.83f;
    constexpr float kAboveNut = 0.25f;       // pegbox and scroll
    constexpr float kBodyEnd = 1.50f;        // bottom of the lower bout
    constexpr float kBelowBridge = kBodyEnd - kScale + 0.03f;
    constexpr float kSpacingScale = 1.4f;    // string spacing exaggerated for visibility
    const char* const kNames[] = { "E", "A", "D", "G", "B" };

    struct Seg { float c1x, c1y, c2x, c2y, x, y; };
    // Right half of the outline, from the neck heel at the shoulder down to the bottom centre:
    // sloping (viol) shoulders, upper bout, C-bouts at the bridge, wide lower bout.
    constexpr float kStartX = 0.055f, kStartY = 0.44f;
    constexpr Seg kOutline[] = {
        { 0.11f, 0.47f, 0.235f, 0.585f, 0.255f, 0.72f }, // sloping shoulder to upper bout
        { 0.262f, 0.80f, 0.252f, 0.86f, 0.236f, 0.89f }, // upper corner
        { 0.200f, 0.91f, 0.184f, 0.96f, 0.184f, 1.00f }, // C-bout to the waist
        { 0.184f, 1.05f, 0.205f, 1.10f, 0.247f, 1.12f }, // lower corner
        { 0.320f, 1.15f, 0.336f, 1.22f, 0.336f, 1.30f }, // lower bout
        { 0.336f, 1.43f, 0.200f, kBodyEnd, 0.0f, kBodyEnd },
    };

    juce::Colour stringColour (int material)
    {
        return material == 2 ? colours::gut : material == 1 ? colours::synthetic : colours::steel;
    }

    juce::Path ellipse (juce::Rectangle<float> r)
    {
        juce::Path p;
        p.addEllipse (r);
        return p;
    }

    void fillWithShadow (juce::Graphics& g, const juce::Path& p, float radius, juce::Point<int> offset, float alpha)
    {
        juce::DropShadow (juce::Colours::black.withAlpha (alpha), juce::roundToInt (radius), offset).drawForPath (g, p);
    }
} // namespace

BassView::BassView (StandupNSlapProcessor& p, Mode m) : processor (p), mode (m)
{
    auto& s = p.getState();
    pluckPosition = s.getRawParameterValue ("pluckPositionM");
    strings = s.getRawParameterValue ("strings");
    body = s.getRawParameterValue ("body");
    micPosition = s.getRawParameterValue ("micPosition");
    micDistance = s.getRawParameterValue ("micDistance");
    bowPosition = s.getRawParameterValue ("bowPositionM");
    technique = s.getRawParameterValue ("technique");
    fiveString = s.getRawParameterValue ("fiveString");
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
            bowSpeed[s] = v.bowSpeed[s].load (std::memory_order_relaxed);
            touch[s] = v.touch[s].load (std::memory_order_relaxed);
        }
        // The bow follows the fastest bowed string: it travels along its length (a stroke of
        // up to ±0.3 m) and fades in and out as it touches and leaves the strings.
        int fastest = -1;
        for (int s = 0; s < (int) bowSpeed.size(); ++s)
            if (std::abs (bowSpeed[(size_t) s]) > 1.0e-6f && (fastest < 0 || std::abs (bowSpeed[(size_t) s]) > std::abs (bowSpeed[(size_t) fastest])))
                fastest = s;
        if (fastest >= 0)
        {
            bowString = fastest;
            bowTravel = juce::jlimit (-0.3f, 0.3f, bowTravel + bowSpeed[(size_t) fastest] / 30.0f);
            bowShown = std::min (1.0f, bowShown + 0.34f);
        }
        else
            bowShown = std::max (0.0f, bowShown - 0.2f);
        liveArticulation = v.articulation.load (std::memory_order_relaxed);
        const auto slaps = v.handSlaps.load (std::memory_order_relaxed);
        if (slaps != lastSlaps)
        {
            slapFlash = 1.0f;
            lastSlaps = slaps;
        }
        else
            slapFlash *= 0.72f;
        phase += 2.1f;
    }
    repaint();
}

BassView::Geometry BassView::geometry() const
{
    Geometry g;
    g.area = getLocalBounds().toFloat().reduced (8.0f, 10.0f);
    const float total = kAboveNut + kScale + kBelowBridge;
    g.unit = g.area.getHeight() / total; // px per metre
    g.top = g.area.getY();
    g.nut = g.top + kAboveNut * g.unit;
    g.bridge = g.nut + kScale * g.unit;
    g.bottom = g.area.getBottom();
    g.cx = g.area.getCentreX();
    g.count = fiveString != nullptr && fiveString->load() > 0.5f ? 5 : 4;
    return g;
}

float BassView::Geometry::stringX (int s, float yy) const noexcept
{
    // Real spacing 2.0 cm at the nut, 2.6 cm at the bridge (exaggerated).
    const float t = juce::jlimit (0.0f, 1.0f, (yy - nut) / (bridge - nut));
    const float spacing = (0.020f + 0.006f * t) * kSpacingScale * unit;
    return cx + offset (s) * spacing;
}

juce::Path BassView::bodyOutline (const Geometry& geo) const
{
    const float u = geo.unit, cx = geo.cx;
    auto X = [&] (float x) { return cx + x * u; };
    auto Y = [&] (float y) { return geo.y (y); };
    juce::Path p;
    p.startNewSubPath (X (kStartX), Y (kStartY));
    for (const auto& s : kOutline)
        p.cubicTo (X (s.c1x), Y (s.c1y), X (s.c2x), Y (s.c2y), X (s.x), Y (s.y));
    // Mirror back up the left side.
    for (int i = (int) std::size (kOutline) - 1; i >= 0; --i)
    {
        const auto& s = kOutline[(size_t) i];
        const float ex = i > 0 ? kOutline[(size_t) i - 1].x : kStartX, ey = i > 0 ? kOutline[(size_t) i - 1].y : kStartY;
        p.cubicTo (X (-s.c2x), Y (s.c2y), X (-s.c1x), Y (s.c1y), X (-ex), Y (ey));
    }
    p.closeSubPath();
    return p;
}

void BassView::drawBody (juce::Graphics& g, const Geometry& geo, const juce::Path& outline) const
{
    using namespace juce;
    const float u = geo.unit, cx = geo.cx;
    const int construction = body != nullptr ? roundToInt (body->load()) : 0; // carved, hybrid, plywood
    const auto bounds = outline.getBounds();

    fillWithShadow (g, outline, 0.06f * u, { 4, 9 }, 0.75f);
    g.setColour (colours::varnishEdge);
    g.fillPath (outline);

    {
        Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (outline);
        // Spruce top: tight vertical grain. Plywood shows a blonder, flatter face.
        const auto light = construction == 2 ? Colour (0xffdcb174) : construction == 1 ? Colour (0xffe3b36c) : colours::spruceLight;
        const auto dark = construction == 2 ? Colour (0xffb98445) : construction == 1 ? Colour (0xffab6c31) : colours::spruceDark;
        // Grain lines per texture pixel; spruce runs nearly straight, the plywood face wanders more.
        const float pixelScale = jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        const float lines = (construction == 2 ? 0.05f : 0.09f) / pixelScale;
        const float waviness = construction == 2 ? 0.25f : 0.06f;
        const int w = jmax (8, roundToInt (bounds.getWidth() * pixelScale)), h = jmax (8, roundToInt (bounds.getHeight() * pixelScale));
        const auto grain = textures::wood (w, h, light, dark, lines, true, 5u + (juce::uint32) construction, waviness);
        g.drawImage (grain, bounds);
        // Amber varnish over the bare wood.
        g.setColour (Colour (0xff7a3410).withAlpha (construction == 2 ? 0.22f : 0.30f));
        g.fillPath (outline);

        // Sunburst varnish: clear amber in the middle, dark brown at the edges.
        ColourGradient burst (Colours::transparentBlack, cx, geo.y (1.10f), colours::varnishEdge, cx + 0.62f * u, geo.y (1.10f), true);
        burst.addColour (0.38, Colours::transparentBlack);
        burst.addColour (0.70, colours::varnishEdge.withAlpha (0.45f));
        burst.addColour (0.88, colours::varnishEdge.withAlpha (0.85f));
        g.setGradientFill (burst);
        g.fillPath (outline);
        ColourGradient upper (Colours::transparentBlack, cx, geo.y (0.70f), colours::varnishEdge.withAlpha (0.6f), cx + 0.36f * u,
                              geo.y (0.70f), true);
        upper.addColour (0.55, Colours::transparentBlack);
        g.setGradientFill (upper);
        g.fillRect (bounds.withBottom (geo.y (0.90f)));

        // Arching: the edges fall away from the light.
        g.setColour (colours::varnishEdge.withAlpha (0.35f));
        g.strokePath (outline, PathStrokeType (0.07f * u));
        g.setColour (Colours::black.withAlpha (0.25f));
        g.strokePath (outline, PathStrokeType (0.025f * u));

        // Gloss highlights on the upper and lower bouts.
        for (auto [hx, hy, hr, a] : { std::tuple { -0.10f, 0.64f, 0.10f, 0.16f }, std::tuple { -0.13f, 1.22f, 0.15f, 0.14f } })
        {
            ColourGradient gloss (Colours::white.withAlpha (a), cx + hx * u, geo.y (hy), Colours::transparentWhite, cx + (hx + hr) * u,
                                  geo.y (hy), true);
            g.setGradientFill (gloss);
            g.fillEllipse (Rectangle<float> (2.0f * hr * u, 2.4f * hr * u).withCentre ({ cx + hx * u, geo.y (hy) }));
        }
    }

    // Purfling: a black-white-black inlay just inside the edge.
    const auto inlay = AffineTransform::scale (0.955f, 0.975f, cx, geo.y (1.0f));
    g.setColour (Colour (0xff160b05).withAlpha (0.85f));
    g.strokePath (outline, PathStrokeType (1.6f), inlay);
    g.setColour (Colour (0xffd9b886).withAlpha (0.35f));
    g.strokePath (outline, PathStrokeType (0.5f), inlay);
    // Edge highlight
    g.setColour (Colours::white.withAlpha (0.10f));
    g.strokePath (outline, PathStrokeType (1.0f), AffineTransform::translation (-0.6f, -0.6f));

    // f-holes, level with the bridge notches.
    for (float side : { -1.0f, 1.0f })
    {
        auto X = [&] (float x) { return cx + side * x * u; };
        Path stem;
        stem.startNewSubPath (X (0.108f), geo.y (0.905f));
        stem.cubicTo (X (0.165f), geo.y (0.975f), X (0.092f), geo.y (1.085f), X (0.150f), geo.y (1.160f));
        const float w = 0.011f * u;
        Path f;
        PathStrokeType (w, PathStrokeType::curved, PathStrokeType::rounded).createStrokedPath (f, stem);
        f.addEllipse (Rectangle<float> (0.026f * u, 0.026f * u).withCentre ({ X (0.104f), geo.y (0.900f) }));
        f.addEllipse (Rectangle<float> (0.032f * u, 0.032f * u).withCentre ({ X (0.155f), geo.y (1.166f) }));
        g.setColour (Colour (0xffe0b27a).withAlpha (0.45f)); // cut edge of the top
        g.fillPath (f, AffineTransform::translation (side * 0.8f, 1.0f));
        g.setColour (Colour (0xff0b0603));
        g.fillPath (f);
        // Notches
        const float ny = geo.y (1.03f), nx = X (0.127f);
        g.drawLine (nx - 0.016f * u, ny, nx + 0.016f * u, ny, 1.6f);
    }
}

void BassView::drawNeck (juce::Graphics& g, const Geometry& geo) const
{
    using namespace juce;
    const float u = geo.unit, cx = geo.cx;
    const float nutHalf = geo.stringX (3, geo.nut) - cx + 0.011f * u;
    const float endY = geo.y (kFingerboardEnd);
    const float endHalf = geo.stringX (3, endY) - cx + 0.012f * u;

    // Pegbox with its scroll, and the tuning machines on its cheeks.
    const float boxTop = geo.y (-0.19f), boxHalf = nutHalf + 0.004f * u;
    Path pegbox;
    pegbox.addRoundedRectangle (cx - boxHalf, boxTop, 2.0f * boxHalf, geo.nut - boxTop + 0.02f * u, 0.012f * u);
    fillWithShadow (g, pegbox, 0.04f * u, { 3, 6 }, 0.6f);
    for (float side : { -1.0f, 1.0f })
        for (int k = 0; k < 3; ++k)
        {
            // Two machines a side; a five-string has a third on the bass side for the low B.
            const bool three = geo.count == 5 && side < 0.0f;
            if (k == 2 && ! three)
                continue;
            const float ky = three ? -0.035f - 0.066f * (float) k : (k == 0 ? -0.045f : -0.125f);
            const float yy = geo.y (ky);
            // Shaft, gear housing and the "butterfly" key
            g.setColour (Colour (0xff8a6a2c));
            g.fillRect (Rectangle<float> (0.085f * u, 0.008f * u).withCentre ({ cx + side * (boxHalf + 0.040f * u), yy }));
            const auto key = Rectangle<float> (0.055f * u, 0.036f * u).withCentre ({ cx + side * (boxHalf + 0.095f * u), yy });
            g.setColour (Colours::black.withAlpha (0.45f));
            g.fillEllipse (key.translated (1.5f, 2.5f));
            g.setGradientFill (ColourGradient (Colour (0xfff3e7c8), key.getX(), key.getY(), Colour (0xffa78f63), key.getRight(),
                                               key.getBottom(), false));
            g.fillEllipse (key);
            g.setColour (Colours::black.withAlpha (0.3f));
            g.drawEllipse (key, 0.8f);
        }
    for (float side : { -1.0f, 1.0f }) // brass plates
    {
        const auto plate = Rectangle<float> (0.014f * u, 0.17f * u).withPosition (side < 0 ? cx - boxHalf - 0.012f * u : cx + boxHalf - 0.002f * u,
                                                                                    geo.y (-0.17f));
        g.setGradientFill (ColourGradient (colours::brass.brighter (0.4f), plate.getX(), plate.getY(), colours::brass.darker (0.5f),
                                           plate.getRight(), plate.getBottom(), false));
        g.fillRoundedRectangle (plate, 0.004f * u);
    }
    g.setGradientFill (ColourGradient (colours::woodDark.brighter (0.35f), cx - boxHalf, 0.0f, colours::varnishEdge, cx + boxHalf, 0.0f, false));
    g.fillPath (pegbox);
    // The open pegbox with its rollers
    const auto hole = Rectangle<float> (cx - boxHalf + 0.012f * u, boxTop + 0.02f * u, 2.0f * boxHalf - 0.024f * u, geo.nut - boxTop - 0.03f * u);
    g.setColour (Colour (0xff120905));
    g.fillRoundedRectangle (hole, 0.008f * u);
    for (int i = 0; i < 4; ++i)
    {
        const float ry = geo.y (-0.035f - 0.036f * (float) i);
        g.setGradientFill (ColourGradient (Colour (0xffc9c4bb), cx, ry - 0.004f * u, Colour (0xff4b4741), cx, ry + 0.005f * u, false));
        g.fillRect (Rectangle<float> (hole.getWidth(), 0.008f * u).withCentre ({ cx, ry }));
    }
    // Scroll (volute), seen from the front: stacked turns.
    const auto scrollC = Point<float> (cx, geo.y (-0.205f));
    for (int i = 0; i < 4; ++i)
    {
        const float r = (0.045f - 0.009f * (float) i) * u;
        const auto e = Rectangle<float> (2.0f * r * 0.95f, 2.0f * r * 0.85f).withCentre (scrollC.translated (0.0f, -0.003f * u * (float) i));
        if (i == 0)
            fillWithShadow (g, ellipse (e), 0.03f * u, { 3, 5 }, 0.5f);
        g.setGradientFill (ColourGradient (colours::woodDark.brighter (0.5f - 0.1f * (float) i), e.getX(), e.getY(),
                                           colours::varnishEdge, e.getRight(), e.getBottom(), false));
        g.fillEllipse (e);
        g.setColour (Colours::black.withAlpha (0.35f));
        g.drawEllipse (e, 0.8f);
    }

    // Fingerboard: ebony, with a soft sheen along its crown.
    Path fb;
    fb.startNewSubPath (cx - nutHalf, geo.nut);
    fb.lineTo (cx + nutHalf, geo.nut);
    fb.lineTo (cx + endHalf, endY - 0.01f * u);
    fb.quadraticTo (cx, endY + 0.012f * u, cx - endHalf, endY - 0.01f * u);
    fb.closeSubPath();
    fillWithShadow (g, fb, 0.03f * u, { 2, 6 }, 0.7f);
    ColourGradient eb (Colour (0xff0a0908), cx - endHalf, 0.0f, Colour (0xff0a0908), cx + endHalf, 0.0f, false);
    eb.addColour (0.42, Colour (0xff2b2724));
    eb.addColour (0.5, Colour (0xff35302c));
    eb.addColour (0.58, Colour (0xff2b2724));
    g.setGradientFill (eb);
    g.fillPath (fb);
    g.setColour (Colours::white.withAlpha (0.05f));
    g.strokePath (fb, PathStrokeType (0.8f));
    // Nut
    const auto nut = Rectangle<float> (2.0f * nutHalf, 0.012f * u).withCentre ({ cx, geo.nut });
    g.setGradientFill (ColourGradient (Colour (0xfff6eedb), nut.getX(), nut.getY(), Colour (0xffbfae8e), nut.getX(), nut.getBottom(), false));
    g.fillRoundedRectangle (nut, 1.5f);
}

void BassView::drawBridgeAndTailpiece (juce::Graphics& g, const Geometry& geo) const
{
    using namespace juce;
    const float u = geo.unit, cx = geo.cx;
    // Tailpiece: ebony, wide at the top, held by the tail gut over the saddle.
    const float tTop = geo.y (1.13f), tBottom = geo.y (1.40f);
    Path tail;
    tail.startNewSubPath (cx - 0.052f * u, tTop);
    tail.quadraticTo (cx, tTop - 0.012f * u, cx + 0.052f * u, tTop);
    tail.cubicTo (cx + 0.050f * u, tTop + 0.10f * u, cx + 0.026f * u, tBottom - 0.03f * u, cx + 0.022f * u, tBottom);
    tail.quadraticTo (cx, tBottom + 0.014f * u, cx - 0.022f * u, tBottom);
    tail.cubicTo (cx - 0.026f * u, tBottom - 0.03f * u, cx - 0.050f * u, tTop + 0.10f * u, cx - 0.052f * u, tTop);
    tail.closeSubPath();
    g.setColour (Colour (0xff1c1410));
    g.drawLine (cx, tBottom, cx, geo.y (kBodyEnd), 0.008f * u); // tail gut
    g.setColour (Colour (0xff0d0a08)); // saddle
    g.fillRoundedRectangle (Rectangle<float> (0.06f * u, 0.016f * u).withCentre ({ cx, geo.y (kBodyEnd) - 0.006f * u }), 2.0f);
    fillWithShadow (g, tail, 0.03f * u, { 3, 7 }, 0.7f);
    ColourGradient eb (Colour (0xff0b0908), cx - 0.05f * u, 0.0f, Colour (0xff0b0908), cx + 0.05f * u, 0.0f, false);
    eb.addColour (0.45, Colour (0xff36302b));
    g.setGradientFill (eb);
    g.fillPath (tail);

    // Bridge seen from above: an arched maple edge, with its shadow on the top.
    Path br;
    const float by = geo.bridge, half = geo.stringX (3, by) - cx + 0.022f * u, th = 0.011f * u;
    br.startNewSubPath (cx - half, by + th * 0.6f);
    br.quadraticTo (cx, by - th * 0.9f, cx + half, by + th * 0.6f);
    br.lineTo (cx + half, by + th * 1.6f);
    br.quadraticTo (cx, by + th * 0.1f, cx - half, by + th * 1.6f);
    br.closeSubPath();
    fillWithShadow (g, br, 0.025f * u, { 2, 10 }, 0.8f);
    g.setGradientFill (ColourGradient (colours::maple.brighter (0.2f), cx, by - th, colours::maple.darker (0.35f), cx, by + th * 1.6f, false));
    g.fillPath (br);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.strokePath (br, PathStrokeType (0.6f));
    // Feet
    for (float side : { -1.0f, 1.0f })
    {
        g.setColour (colours::maple.darker (0.5f));
        g.fillRoundedRectangle (Rectangle<float> (0.045f * u, 0.010f * u).withCentre ({ cx + side * (half - 0.03f * u), by + th * 2.0f }), 2.0f);
    }
}

void BassView::drawInstrument (juce::Graphics& g, const Geometry& geo) const
{
    using namespace juce;
    // Backdrop: a recess in the case, lit by a warm spot from above.
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillRoundedRectangle (r, 6.0f);
    ColourGradient spot (Colour (0xff3a2a1e), geo.cx, geo.y (0.9f), Colour (0xff0e0b09), geo.cx + r.getWidth() * 0.75f, geo.y (0.9f), true);
    g.setGradientFill (spot);
    g.fillRoundedRectangle (r.reduced (1.0f), 5.0f);
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.6f), 0.0f, r.getY(), Colours::transparentBlack, 0.0f, r.getY() + 14.0f, false));
    g.fillRoundedRectangle (r.reduced (1.0f), 5.0f);
    g.setColour (Colours::white.withAlpha (0.07f));
    g.drawRoundedRectangle (r.translated (0.0f, 1.0f), 6.0f, 1.0f);

    const auto outline = bodyOutline (geo);
    drawBody (g, geo, outline);
    drawBridgeAndTailpiece (g, geo);
    drawNeck (g, geo);

    // The still parts of the strings: in the pegbox and between the bridge and the tailpiece.
    const auto colour = stringColour (strings != nullptr ? roundToInt (strings->load()) : 0);
    for (int s = 0; s < geo.count; ++s)
    {
        const float thickness = (3.0f - 0.45f * Geometry::pitchRank (s)) * geo.unit / 330.0f;
        const float rollerY = geo.y (-0.035f - 0.036f * (3.0f - Geometry::pitchRank (s)));
        const float tx = geo.cx + geo.offset (s) * 0.022f * geo.unit, ty = geo.y (1.145f);
        for (auto [x0, y0, x1, y1] : { std::tuple { geo.stringX (s, geo.nut), geo.nut, geo.cx + geo.offset (s) * 0.006f * geo.unit, rollerY },
                                       std::tuple { geo.stringX (s, geo.bridge), geo.bridge, tx, ty } })
        {
            g.setColour (Colours::black.withAlpha (0.4f));
            g.drawLine (x0 + 1.0f, y0 + 2.0f, x1 + 1.0f, y1 + 2.0f, thickness);
            g.setColour (colour.darker (0.25f));
            g.drawLine (x0, y0, x1, y1, thickness);
        }
        g.setColour (Colour (0xff050403));
        g.fillEllipse (Rectangle<float> (thickness * 1.6f, thickness * 1.6f).withCentre ({ tx, ty }));
    }
}

void BassView::drawStrings (juce::Graphics& g, const Geometry& geo)
{
    using namespace juce;
    const auto colour = stringColour (strings != nullptr ? roundToInt (strings->load()) : 0);
    for (int s = 0; s < geo.count; ++s)
    {
        const float stopY = geo.y (kScale * (1.0f - std::pow (2.0f, -jmax (0.0f, semis[(size_t) s]) / 12.0f)));
        const float thickness = (3.0f - 0.45f * Geometry::pitchRank (s)) * geo.unit / 330.0f;
        const float lv = level[(size_t) s];
        const float amp = mode == Mode::play && lv > 1.0e-4f ? jlimit (0.0f, 9.0f, 2.2f * (float) std::log10 (lv / 1.0e-4f)) : 0.0f;

        // Shadow on the fingerboard and top, then the string with a highlight along it.
        auto stroke = [&] (const Path& p) {
            g.setColour (Colours::black.withAlpha (0.45f));
            g.strokePath (p, PathStrokeType (thickness), AffineTransform::translation (1.2f, 2.4f));
            g.setColour (colour.darker (0.35f));
            g.strokePath (p, PathStrokeType (thickness));
            g.setColour (colour.brighter (0.3f).withAlpha (0.85f));
            g.strokePath (p, PathStrokeType (jmax (0.6f, thickness * 0.35f)), AffineTransform::translation (-thickness * 0.18f, 0.0f));
        };
        Path still;
        still.startNewSubPath (geo.stringX (s, geo.nut), geo.nut);
        still.lineTo (geo.stringX (s, stopY), stopY);
        stroke (still);

        if (amp > 0.3f) // the blur of a fast-moving string
        {
            Path lens;
            const int n = 28;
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
            g.setColour (colour.withAlpha (0.20f));
            g.fillPath (lens);
        }
        Path line;
        const int n = 28;
        const float swing = amp * std::cos (phase + 1.3f * (float) s);
        for (int k = 0; k <= n; ++k)
        {
            const float t = (float) k / (float) n, yy = stopY + t * (geo.bridge - stopY);
            const float xx = geo.stringX (s, yy) + swing * std::sin (MathConstants<float>::pi * t);
            k == 0 ? line.startNewSubPath (xx, yy) : line.lineTo (xx, yy);
        }
        stroke (line);

        // String name, printed on the tailpiece.
        g.setColour (colours::text.withAlpha (0.55f));
        g.setFont (fonts::label (10.0f, true));
        g.drawText (kNames[s], Rectangle<float> (14.0f, 12.0f).withCentre ({ geo.cx + geo.offset (s) * 0.022f * geo.unit, geo.y (1.18f) }),
                    Justification::centred);
    }
}

int BassView::currentTechnique() const noexcept
{
    // In play mode the engine says what is in use (a keyswitch overrides the Technique
    // parameter until the parameter changes again); elsewhere the parameter.
    if (mode == Mode::play && liveArticulation >= 0)
        return liveArticulation;
    return technique != nullptr ? juce::roundToInt (technique->load()) : 0;
}

void BassView::drawHands (juce::Graphics& g, const Geometry& geo)
{
    using namespace juce;
    if (mode != Mode::play)
        return;
    const float u = geo.unit;
    // Left hand: a fingertip on each stopped, sounding string.
    for (int s = 0; s < geo.count; ++s)
        if (semis[(size_t) s] > 0.05f && level[(size_t) s] > 3.0e-4f)
        {
            const float yy = geo.y (kScale * (1.0f - std::pow (2.0f, -semis[(size_t) s] / 12.0f)));
            const auto tip = Rectangle<float> (0.030f * u, 0.046f * u).withCentre ({ geo.stringX (s, yy), yy - 0.008f * u });
            g.setColour (Colours::black.withAlpha (0.35f));
            g.fillEllipse (tip.translated (1.5f, 3.0f));
            g.setGradientFill (ColourGradient (colours::skin.brighter (0.2f), tip.getX(), tip.getY(), colours::skin.darker (0.35f),
                                               tip.getRight(), tip.getBottom(), false));
            g.fillEllipse (tip);
            g.setColour (Colour (0xfff3e3d3).withAlpha (0.8f)); // nail
            g.fillEllipse (tip.reduced (tip.getWidth() * 0.28f, tip.getHeight() * 0.22f).translated (0.0f, -tip.getHeight() * 0.18f));
        }
    // Harmonics: a lighter fingertip barely touching the string at the node, with a halo.
    for (int s = 0; s < geo.count; ++s)
        if (touch[(size_t) s] > 0.0f && level[(size_t) s] > 3.0e-4f)
        {
            const float yy = geo.y (kScale * touch[(size_t) s]);
            const Point<float> c (geo.stringX (s, yy), yy - 0.008f * u);
            const auto tip = Rectangle<float> (0.026f * u, 0.040f * u).withCentre (c);
            g.setColour (colours::accent.withAlpha (0.35f));
            g.drawEllipse (tip.expanded (0.010f * u), 1.5f);
            g.setColour (colours::skin.withAlpha (0.6f));
            g.fillEllipse (tip);
            g.setColour (Colour (0xfff3e3d3).withAlpha (0.5f));
            g.fillEllipse (tip.reduced (tip.getWidth() * 0.28f, tip.getHeight() * 0.22f).translated (0.0f, -tip.getHeight() * 0.18f));
        }

    drawBow (g, geo);

    // Right hand: where the strings are plucked, and the palm on hand slaps.
    const bool arco = currentTechnique() >= 5; // arco, spiccato, tremolo, col legno
    if (pluckPosition != nullptr && ! arco)
    {
        const float yy = geo.bridge - pluckPosition->load() * u;
        const float x0 = geo.stringX (geo.lowest(), yy) - 0.03f * u, x1 = geo.stringX (3, yy) + 0.03f * u;
        const float dashes[] = { 3.0f, 3.0f };
        g.setColour (colours::accent.withAlpha (0.55f));
        g.drawDashedLine ({ x0, yy, x1, yy }, dashes, 2, 1.2f);
        g.setFont (fonts::label (11.0f));
        g.drawText (techniqueName (currentTechnique()), Rectangle<float> (x1 + 4.0f, yy - 7.0f, 80.0f, 14.0f), Justification::centredLeft);
        if (slapFlash > 0.02f)
        {
            const auto palm = Rectangle<float> (x1 - x0 + 0.05f * u, 0.11f * u).withCentre ({ geo.cx, yy - 0.03f * u });
            g.setColour (Colours::black.withAlpha (0.3f * slapFlash));
            g.fillRoundedRectangle (palm.translated (3.0f, 6.0f), 0.04f * u);
            g.setColour (colours::skin.withAlpha (0.75f * slapFlash));
            g.fillRoundedRectangle (palm, 0.04f * u);
        }
    }
}

void BassView::drawBow (juce::Graphics& g, const Geometry& geo)
{
    using namespace juce;
    const float u = geo.unit;
    const bool arco = currentTechnique() >= 5; // arco, spiccato, tremolo, col legno
    if (bowPosition == nullptr || (bowShown <= 0.0f && ! arco))
        return;
    // Contact point as the engine places it (BassEngine::kBowFollow: nearer the bridge in
    // high positions).
    const float semitones = bowString >= 0 ? semis[(size_t) bowString] : 0.0f;
    const float contact = std::max (0.015f, bowPosition->load() * std::pow (std::exp2 (-semitones / 12.0f), 0.75f));
    const float yy = geo.bridge - contact * u;
    const float x0 = geo.stringX (geo.lowest(), yy) - 0.03f * u, x1 = geo.stringX (3, yy) + 0.03f * u;
    if (bowShown <= 0.0f)
    {
        // Arco selected, nothing bowed: mark where the bow will play.
        const float dashes[] = { 3.0f, 3.0f };
        g.setColour (colours::accent.withAlpha (0.55f));
        g.drawDashedLine ({ x0, yy, x1, yy }, dashes, 2, 1.2f);
        g.setFont (fonts::label (11.0f));
        g.drawText (techniqueName (currentTechnique()), Rectangle<float> (x1 + 4.0f, yy - 7.0f, 80.0f, 14.0f), Justification::centredLeft);
        return;
    }

    // The bow seen from the front: a stick over a pale hair ribbon, slightly tilted towards
    // the string it plays, with the frog (ebony, mother-of-pearl eye) at the right.
    const float length = 0.72f * u, hair = std::max (2.0f, 0.009f * u);
    const float tilt = bowString >= 0 ? -0.05f * geo.offset (bowString) : 0.0f;
    const float cx = geo.stringX (std::max (bowString, 0), yy) + bowTravel * u;
    Graphics::ScopedSaveState state (g);
    g.addTransform (AffineTransform::rotation (tilt, geo.stringX (std::max (bowString, 0), yy), yy));
    const float a = bowShown;
    const auto ribbon = Rectangle<float> (cx - 0.5f * length, yy - 0.5f * hair, length, hair);
    g.setColour (Colours::black.withAlpha (0.35f * a));
    g.fillRoundedRectangle (ribbon.translated (2.0f, 5.0f).expanded (0.0f, 1.5f), hair);
    g.setGradientFill (ColourGradient (Colour (0xfff4eee0).withAlpha (a), 0.0f, ribbon.getY(), Colour (0xffcfc6b2).withAlpha (a), 0.0f,
                                       ribbon.getBottom(), false));
    g.fillRect (ribbon);
    // Stick: pernambuco brown, a little above the hair and thinner towards the tip (left).
    Path stick;
    const float sy = ribbon.getY() - 0.006f * u;
    stick.startNewSubPath (ribbon.getX() - 0.012f * u, ribbon.getCentreY());
    stick.quadraticTo (cx - 0.1f * length, sy - 0.006f * u, ribbon.getRight() - 0.04f * u, sy);
    g.setColour (Colour (0xff5a2a12).withAlpha (a));
    g.strokePath (stick, PathStrokeType (std::max (1.6f, 0.007f * u), PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (Colour (0xffb06a3a).withAlpha (0.6f * a));
    g.strokePath (stick, PathStrokeType (0.8f), AffineTransform::translation (0.0f, -0.6f));
    // Frog
    const auto frog = Rectangle<float> (0.07f * u, 0.028f * u).withPosition (ribbon.getRight() - 0.065f * u, ribbon.getY() - 0.012f * u);
    g.setColour (colours::ebony.withAlpha (a));
    g.fillRoundedRectangle (frog, 0.006f * u);
    g.setColour (colours::brass.withAlpha (a));
    g.fillRect (frog.withWidth (0.008f * u).withX (frog.getRight() - 0.008f * u));
    g.setColour (Colour (0xffe8f0f0).withAlpha (0.9f * a));
    g.fillEllipse (Rectangle<float> (0.008f * u, 0.008f * u).withCentre (frog.getCentre()));
    // Tip
    g.setColour (Colour (0xfff0ead8).withAlpha (a));
    g.fillRoundedRectangle (Rectangle<float> (0.018f * u, 0.016f * u).withCentre ({ ribbon.getX(), ribbon.getCentreY() - 0.004f * u }), 2.0f);
}

void BassView::drawMic (juce::Graphics& g, const Geometry& geo) const
{
    using namespace juce;
    const float u = geo.unit;
    // −1 f-hole (treble side) … 0 bridge … +1 end of the fingerboard.
    const float pos = micPosition != nullptr ? micPosition->load() : 0.0f;
    const float dist = micDistance != nullptr ? micDistance->load() : 0.3f;
    const Point<float> fhole { geo.cx + 0.13f * u, geo.y (1.02f) }, bridge { geo.cx, geo.y (0.98f) },
        neck { geo.cx, geo.y (kFingerboardEnd) + 0.02f * u };
    const auto at = pos < 0.0f ? bridge + (fhole - bridge) * (-pos) : bridge + (neck - bridge) * pos;
    // Seen from the front: a small-diaphragm condenser pointing at the bass, closer = larger,
    // with its shadow further from it the further it is from the top.
    const float r = jlimit (8.0f, 26.0f, 9.5f / std::sqrt (dist));
    const auto disc = Rectangle<float> (2.0f * r, 2.0f * r).withCentre (at);
    const float off = 4.0f + 16.0f * jmin (1.0f, dist);
    g.setColour (Colours::black.withAlpha (0.45f));
    g.fillEllipse (disc.translated (off * 0.6f, off).expanded (2.0f));
    // Stand arm from the right
    const auto armEnd = Point<float> ((float) getWidth() + 10.0f, at.y - 0.25f * u);
    g.setColour (Colours::black.withAlpha (0.35f));
    g.drawLine ({ at.translated (off * 0.6f, off), armEnd.translated (off * 0.6f, off) }, 4.0f);
    g.setGradientFill (ColourGradient (Colour (0xff5a5651), at.x, at.y - 3.0f, Colour (0xff1b1917), at.x, at.y + 3.0f, false));
    g.drawLine ({ at, armEnd }, 4.0f);
    // Body ring and grille
    g.setGradientFill (ColourGradient (Colour (0xfff1efea), disc.getX(), disc.getY(), Colour (0xff57534e), disc.getRight(), disc.getBottom(), false));
    g.fillEllipse (disc);
    const auto grille = disc.reduced (r * 0.16f);
    g.setGradientFill (ColourGradient (Colour (0xff4a4744), grille.getCentreX(), grille.getY(), Colour (0xff121110), grille.getCentreX(),
                                       grille.getBottom(), false));
    g.fillEllipse (grille);
    {
        Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (ellipse (grille));
        g.setColour (Colours::white.withAlpha (0.16f));
        const float step = jmax (2.0f, r * 0.16f);
        for (float yy = grille.getY(); yy < grille.getBottom(); yy += step)
            for (float xx = grille.getX() + (std::fmod (yy, 2.0f * step) < step ? 0.0f : step * 0.5f); xx < grille.getRight(); xx += step)
                g.fillEllipse (xx, yy, 1.0f, 1.0f);
        g.setColour (Colours::white.withAlpha (0.18f));
        g.fillEllipse (grille.withHeight (grille.getHeight() * 0.45f).reduced (grille.getWidth() * 0.15f, 0.0f));
    }
    // Distance readout under the mic
    const auto label = Rectangle<float> (64.0f, 18.0f).withCentre ({ at.x, disc.getBottom() + 16.0f });
    draw::readout (g, label, 3.0f);
    g.setColour (colours::lcdText);
    g.setFont (fonts::label (12.0f));
    g.drawText ("MIC " + String (roundToInt (dist * 100.0f)) + " cm", label, Justification::centred);
}

void BassView::paint (juce::Graphics& g)
{
    const auto geo = geometry();
    const float scale = std::round (g.getInternalContext().getPhysicalPixelScaleFactor() * 100.0f) / 100.0f;
    const int bodyKey = ((body != nullptr ? juce::roundToInt (body->load()) : 0) * 4 + (strings != nullptr ? juce::roundToInt (strings->load()) : 0)) * 2
                        + (geo.count == 5 ? 1 : 0);
    if (! cache.isValid() || std::abs (scale - cacheScale) > 0.001f || bodyKey != cacheBody)
    {
        cacheScale = scale;
        cacheBody = bodyKey;
        cache = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt ((float) getWidth() * scale)),
                             juce::jmax (1, juce::roundToInt ((float) getHeight() * scale)), true);
        juce::Graphics cg (cache);
        cg.addTransform (juce::AffineTransform::scale (scale));
        drawInstrument (cg, geo);
    }
    g.drawImage (cache, getLocalBounds().toFloat());
    drawStrings (g, geo);
    drawHands (g, geo);
    if (mode == Mode::mic)
        drawMic (g, geo);
}
} // namespace ssnui
