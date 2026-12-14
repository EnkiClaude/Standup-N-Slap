// SPDX-License-Identifier: AGPL-3.0-only
#include "Theme.h"

#include "SSNFonts.h"

namespace ssnui
{
namespace
{
    struct Typefaces
    {
        juce::Typeface::Ptr regular = juce::Typeface::createSystemTypefaceFor (SSNFonts::OswaldRegular_ttf,
                                                                              (size_t) SSNFonts::OswaldRegular_ttfSize);
        juce::Typeface::Ptr semiBold = juce::Typeface::createSystemTypefaceFor (SSNFonts::OswaldSemiBold_ttf,
                                                                               (size_t) SSNFonts::OswaldSemiBold_ttfSize);
        juce::Typeface::Ptr logo = juce::Typeface::createSystemTypefaceFor (SSNFonts::PlayfairDisplayBlack_ttf,
                                                                           (size_t) SSNFonts::PlayfairDisplayBlack_ttfSize);
    };

    const Typefaces& typefaces()
    {
        static const Typefaces t;
        return t;
    }
} // namespace

namespace fonts
{
    juce::Font label (float height, bool semiBold)
    {
        return juce::Font (juce::FontOptions (semiBold ? typefaces().semiBold : typefaces().regular).withHeight (height));
    }

    juce::Font logo (float height)
    {
        return juce::Font (juce::FontOptions (typefaces().logo).withHeight (height));
    }
} // namespace fonts

namespace draw
{
    void textureRegion (juce::Graphics& g, const juce::Image& image, juce::Rectangle<float> area)
    {
        if (! image.isValid())
            return;
        const auto src = (area * 2.0f).getSmallestIntegerContainer().getIntersection (image.getBounds());
        g.drawImage (image, area.getX(), area.getY(), area.getWidth(), area.getHeight(), src.getX(), src.getY(),
                     src.getWidth(), src.getHeight());
    }

    void screw (juce::Graphics& g, juce::Point<float> c, float r, float slotAngle)
    {
        using namespace juce;
        const auto disc = Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c);
        g.setColour (Colours::black.withAlpha (0.55f));
        g.fillEllipse (disc.translated (0.0f, 0.8f).expanded (0.6f));
        g.setGradientFill (ColourGradient (Colour (0xffd9d6d0), c.x - r * 0.6f, c.y - r * 0.8f, Colour (0xff5b5752), c.x + r * 0.6f,
                                           c.y + r, false));
        g.fillEllipse (disc);
        const auto a = c.getPointOnCircumference (r * 0.78f, slotAngle), b = c.getPointOnCircumference (r * 0.78f, slotAngle + MathConstants<float>::pi);
        g.setColour (Colour (0xff2a2724));
        g.drawLine ({ a, b }, r * 0.38f);
        g.setColour (Colours::white.withAlpha (0.25f));
        const Line<float> slot (a.translated (0.0f, r * 0.22f), b.translated (0.0f, r * 0.22f));
        g.drawLine (slot.withShortenedStart (0.5f).withShortenedEnd (0.5f), 0.6f);
    }

    void readout (juce::Graphics& g, juce::Rectangle<float> r, float corner)
    {
        using namespace juce;
        // Bevel: dark above, light below, as a window cut into the plate.
        g.setColour (Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (r.translated (0.0f, -0.8f), corner);
        g.setColour (Colours::white.withAlpha (0.10f));
        g.fillRoundedRectangle (r.translated (0.0f, 0.9f), corner);
        g.setGradientFill (ColourGradient (colours::lcd, r.getX(), r.getY(), colours::lcd.brighter (0.08f), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, corner);
        // Inner shadow at the top edge and a faint glass reflection.
        g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.55f), r.getX(), r.getY(), Colours::transparentBlack, r.getX(),
                                           r.getY() + jmin (6.0f, r.getHeight() * 0.5f), false));
        g.fillRoundedRectangle (r, corner);
        g.setColour (Colours::white.withAlpha (0.035f));
        g.fillRoundedRectangle (r.withHeight (r.getHeight() * 0.45f).reduced (1.5f, 1.0f), corner);
    }

    void engravedText (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r, juce::Justification j,
                       juce::Colour colour, const juce::Font& font)
    {
        g.setFont (font);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawText (text, r.translated (0.0f, 1.0f), j, false);
        g.setColour (colour);
        g.drawText (text, r, j, false);
    }

    void panel (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, const juce::Image& texture, float titleHeight)
    {
        using namespace juce;
        constexpr float corner = 5.0f;
        // Shadow on the case
        for (int i = 4; i >= 1; --i)
        {
            g.setColour (Colours::black.withAlpha (0.10f));
            g.fillRoundedRectangle (r.translated (0.0f, (float) i * 0.8f).expanded ((float) i * 0.6f), corner + (float) i);
        }
        Path plate;
        plate.addRoundedRectangle (r, corner);
        {
            Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (plate);
            textureRegion (g, texture, r);
            // Soft light from above
            g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.06f), r.getX(), r.getY(), Colours::black.withAlpha (0.18f),
                                               r.getX(), r.getBottom(), false));
            g.fillRect (r);
        }
        // Machined edge: a highlight on the top-left, a dark line below.
        g.setColour (Colours::white.withAlpha (0.13f));
        g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
        g.setColour (Colours::black.withAlpha (0.55f));
        g.drawRoundedRectangle (r.reduced (-0.5f), corner + 0.5f, 1.0f);

        const float sr = 3.2f, inset = 7.5f;
        int k = title.hashCode();
        for (auto c : { r.getTopLeft() + Point<float> (inset, inset), r.getTopRight() + Point<float> (-inset, inset),
                        r.getBottomLeft() + Point<float> (inset, -inset), r.getBottomRight() + Point<float> (-inset, -inset) })
        {
            screw (g, c, sr, (float) ((k & 7) * 0.4f));
            k = k * 31 + 7;
        }

        if (title.isNotEmpty())
        {
            auto bar = r.withHeight (titleHeight).reduced (18.0f, 0.0f).withTrimmedTop (2.0f);
            const auto font = fonts::label (13.0f, true).withExtraKerningFactor (0.12f);
            const String text = title.toUpperCase();
            engravedText (g, text, bar, Justification::centredLeft, colours::engraving, font);
            const float tw = GlyphArrangement::getStringWidth (font, text) + 10.0f;
            const float ly = bar.getCentreY() + 0.5f;
            g.setColour (Colours::black.withAlpha (0.5f));
            g.drawHorizontalLine ((int) ly, bar.getX() + tw, bar.getRight());
            g.setColour (Colours::white.withAlpha (0.08f));
            g.drawHorizontalLine ((int) ly + 1, bar.getX() + tw, bar.getRight());
        }
    }
} // namespace draw

LookAndFeel::LookAndFeel()
{
    using namespace juce;
    setColour (ResizableWindow::backgroundColourId, colours::background);
    setColour (Label::textColourId, colours::text);
    setColour (ComboBox::backgroundColourId, colours::lcd);
    setColour (ComboBox::textColourId, colours::lcdText);
    setColour (ComboBox::outlineColourId, colours::panelEdge);
    setColour (ComboBox::arrowColourId, colours::accent);
    setColour (PopupMenu::backgroundColourId, colours::lcd);
    setColour (PopupMenu::textColourId, colours::text);
    setColour (PopupMenu::highlightedBackgroundColourId, colours::accentDim);
    setColour (PopupMenu::highlightedTextColourId, colours::text);
    setColour (TextButton::buttonColourId, colours::panel);
    setColour (TextButton::buttonOnColourId, colours::accent);
    setColour (TextButton::textColourOffId, colours::text);
    setColour (TextButton::textColourOnId, colours::background);
    setColour (TooltipWindow::backgroundColourId, colours::lcd);
    setColour (TooltipWindow::textColourId, colours::text);
}

juce::Typeface::Ptr LookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    // Text without an explicit typeface (labels, menus, tooltips) uses Oswald.
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return f.isBold() ? typefaces().semiBold : typefaces().regular;
    return LookAndFeel_V4::getTypefaceForFont (f);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                                    float start, float end, juce::Slider& s)
{
    using namespace juce;
    const auto bounds = Rectangle<int> (x, y, width, height).toFloat();
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f - 1.0f;
    const auto c = bounds.getCentre();
    const float angle = start + pos * (end - start);
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? (start + end) * 0.5f : start;
    const bool enabled = s.isEnabled();

    // Printed scale: 11 ticks, the ends and the centre a little longer.
    for (int i = 0; i <= 10; ++i)
    {
        const float a = start + (end - start) * (float) i / 10.0f;
        const bool major = i == 0 || i == 10 || i == 5;
        const auto p0 = c.getPointOnCircumference (radius * (major ? 0.80f : 0.84f), a);
        const auto p1 = c.getPointOnCircumference (radius * 0.97f, a);
        g.setColour (colours::engraving.withAlpha (major ? 0.55f : 0.3f));
        g.drawLine ({ p0, p1 }, major ? 1.2f : 0.9f);
    }

    // Backlit value ring just inside the scale.
    const float ringR = radius * 0.80f;
    {
        Path track;
        track.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, start, end, true);
        g.setColour (Colours::black.withAlpha (0.55f));
        g.strokePath (track, PathStrokeType (2.6f, PathStrokeType::curved, PathStrokeType::rounded));
        if (enabled && std::abs (angle - from) > 0.01f)
        {
            Path value;
            value.addCentredArc (c.x, c.y, ringR, ringR, 0.0f, jmin (from, angle), jmax (from, angle), true);
            g.setColour (colours::accent.withAlpha (0.22f));
            g.strokePath (value, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
            g.setColour (colours::accent);
            g.strokePath (value, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
        }
    }

    // Knob: shadow, bakelite skirt with a knurled rim, machined aluminium cap.
    const float kb = radius * 0.66f;
    const auto knob = Rectangle<float> (2.0f * kb, 2.0f * kb).withCentre (c);
    for (int i = 5; i >= 1; --i)
    {
        g.setColour (Colours::black.withAlpha (0.09f));
        g.fillEllipse (knob.translated (0.0f, (float) i * 0.7f + 0.8f).expanded ((float) i * 0.45f));
    }
    g.setGradientFill (ColourGradient (Colour (0xff3a3532), c.x, c.y - kb, Colour (0xff0c0a09), c.x, c.y + kb, false));
    g.fillEllipse (knob);
    const int teeth = 36;
    for (int i = 0; i < teeth; ++i)
    {
        const float a = (float) i * MathConstants<float>::twoPi / (float) teeth;
        const float lit = 0.5f + 0.5f * std::cos (a + 0.8f); // light from the top-left
        g.setColour (Colours::white.withAlpha (0.04f + 0.10f * lit));
        g.drawLine ({ c.getPointOnCircumference (kb * 0.86f, a), c.getPointOnCircumference (kb * 0.99f, a) }, 0.8f);
    }
    g.setColour (Colours::black.withAlpha (0.8f));
    g.drawEllipse (knob, 0.8f);

    const float kc = kb * 0.70f;
    const auto cap = Rectangle<float> (2.0f * kc, 2.0f * kc).withCentre (c);
    g.setGradientFill (ColourGradient (Colour (0xffeeece7), c.x - kc * 0.7f, c.y - kc * 0.8f, Colour (0xff77736d), c.x + kc * 0.6f,
                                       c.y + kc, false));
    g.fillEllipse (cap);
    // Spun-metal rings
    for (float rr = kc * 0.25f; rr < kc; rr += kc * 0.16f)
    {
        g.setColour (Colours::black.withAlpha (0.06f));
        g.drawEllipse (Rectangle<float> (2.0f * rr, 2.0f * rr).withCentre (c), 0.6f);
    }
    g.setColour (Colours::white.withAlpha (0.35f));
    g.fillEllipse (Rectangle<float> (kc * 0.9f, kc * 0.55f).withCentre (c.translated (-kc * 0.25f, -kc * 0.42f)));
    g.setColour (Colours::black.withAlpha (0.45f));
    g.drawEllipse (cap, 0.7f);

    // Pointer: an engraved line on the cap continued by an ivory mark on the skirt.
    const auto p0 = c.getPointOnCircumference (kc * 0.15f, angle), p1 = c.getPointOnCircumference (kc * 0.92f, angle);
    g.setColour (Colour (0xff1a1715));
    g.drawLine ({ p0, p1 }, 1.8f);
    const auto m0 = c.getPointOnCircumference (kc * 1.02f, angle), m1 = c.getPointOnCircumference (kb * 0.95f, angle);
    g.setColour (enabled ? colours::text : colours::textDim);
    g.drawLine ({ m0, m1 }, 2.2f);
}

void LookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    using namespace juce;
    const auto r = Rectangle<int> (0, 0, width, height).toFloat().reduced (1.0f, 1.5f);
    draw::readout (g, r, 3.0f);
    if (box.isMouseOver (true))
    {
        g.setColour (colours::accent.withAlpha (0.35f));
        g.drawRoundedRectangle (r, 3.0f, 1.0f);
    }
    Path arrow;
    const float ax = (float) width - 12.0f, ay = (float) height * 0.5f;
    arrow.addTriangle (ax - 3.5f, ay - 1.8f, ax + 3.5f, ay - 1.8f, ax, ay + 2.6f);
    g.setColour (colours::accent.withAlpha (0.25f));
    g.strokePath (arrow, PathStrokeType (2.5f));
    g.setColour (colours::accent);
    g.fillPath (arrow);
}

void LookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (7, 1, box.getWidth() - 24, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setColour (juce::Label::textColourId, colours::lcdText);
}

void LookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    using namespace juce;
    // A bat-handle toggle switch in a chrome nut, with an indicator lamp beside it.
    const auto r = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();
    const auto c = Point<float> (r.getCentreX() - 6.0f, r.getCentreY());
    const float nut = 8.0f;

    // Hex nut (drawn as a polygon) and the bushing
    Path hex;
    for (int i = 0; i < 6; ++i)
    {
        const auto p = c.getPointOnCircumference (nut, (float) i * MathConstants<float>::pi / 3.0f + MathConstants<float>::pi / 6.0f);
        i == 0 ? hex.startNewSubPath (p) : hex.lineTo (p);
    }
    hex.closeSubPath();
    g.setColour (Colours::black.withAlpha (0.5f));
    g.fillPath (hex, AffineTransform::translation (0.0f, 1.2f));
    g.setGradientFill (ColourGradient (Colour (0xffdcd9d3), c.x - nut, c.y - nut, Colour (0xff605c57), c.x + nut, c.y + nut, false));
    g.fillPath (hex);
    g.setColour (Colour (0xff1c1a18));
    g.fillEllipse (Rectangle<float> (7.0f, 7.0f).withCentre (c));

    // Lever: up when on, down when off (foreshortened towards the viewer).
    const float dir = on ? -1.0f : 1.0f;
    const auto tip = c.translated (0.0f, dir * 11.0f);
    Path lever;
    lever.startNewSubPath (c.x - 2.2f, c.y);
    lever.lineTo (tip.x - 3.0f, tip.y);
    lever.lineTo (tip.x + 3.0f, tip.y);
    lever.lineTo (c.x + 2.2f, c.y);
    lever.closeSubPath();
    g.setColour (Colours::black.withAlpha (0.4f));
    g.fillPath (lever, AffineTransform::translation (1.0f, 1.5f));
    g.setGradientFill (ColourGradient (Colour (0xff8d8984), c.x - 3.0f, c.y, Colour (0xfff4f2ee), c.x + 1.0f, c.y, false));
    g.fillPath (lever);
    g.setGradientFill (ColourGradient (Colour (0xfffaf8f4), tip.x - 2.0f, tip.y - 2.0f, Colour (0xff7c7873), tip.x + 3.0f, tip.y + 3.0f, true));
    g.fillEllipse (Rectangle<float> (7.0f, 7.0f).withCentre (tip));

    // Lamp
    const auto lamp = Rectangle<float> (7.0f, 7.0f).withCentre ({ c.x + 17.0f, c.y });
    g.setColour (Colours::black.withAlpha (0.6f));
    g.fillEllipse (lamp.expanded (1.5f));
    if (on)
    {
        g.setColour (colours::accent.withAlpha (0.25f));
        g.fillEllipse (lamp.expanded (4.0f));
        g.setGradientFill (ColourGradient (Colour (0xfffff1c9), lamp.getCentreX() - 1.0f, lamp.getCentreY() - 1.0f, colours::accent,
                                           lamp.getRight(), lamp.getBottom(), true));
    }
    else
        g.setColour (Colour (0xff3b2a17));
    g.fillEllipse (lamp);
    if (highlighted)
    {
        g.setColour (colours::accent.withAlpha (0.3f));
        g.drawEllipse (Rectangle<float> (2.0f * nut + 4.0f, 2.0f * nut + 4.0f).withCentre (c), 1.0f);
    }
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    using namespace juce;
    // Hardware push button; the selected one is backlit.
    auto r = b.getLocalBounds().toFloat().reduced (1.5f);
    const bool on = b.getToggleState();
    g.setColour (Colours::black.withAlpha (0.7f));
    g.fillRoundedRectangle (r.expanded (1.5f).translated (0.0f, 0.5f), 4.5f);
    if (down)
        r = r.translated (0.0f, 0.8f);
    if (on)
    {
        g.setColour (colours::accent.withAlpha (0.18f));
        g.fillRoundedRectangle (r.expanded (3.0f), 6.0f);
        g.setGradientFill (ColourGradient (Colour (0xffffd795), r.getX(), r.getY(), Colour (0xffe4902e), r.getX(), r.getBottom(), false));
    }
    else
    {
        const auto top = highlighted ? Colour (0xff4d4641) : Colour (0xff3e3834);
        g.setGradientFill (ColourGradient (top, r.getX(), r.getY(), Colour (0xff1f1b19), r.getX(), r.getBottom(), false));
    }
    g.fillRoundedRectangle (r, 3.5f);
    g.setColour (Colours::white.withAlpha (on ? 0.45f : 0.12f));
    g.drawLine (r.getX() + 3.0f, r.getY() + 1.0f, r.getRight() - 3.0f, r.getY() + 1.0f, 1.0f);
}

void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool down)
{
    using namespace juce;
    const bool on = b.getToggleState();
    auto r = b.getLocalBounds().toFloat();
    if (down)
        r = r.translated (0.0f, 0.8f);
    const auto text = b.getButtonText();
    // "<" and ">" are drawn as arrow heads.
    if (text == "<" || text == ">")
    {
        const float s = text == "<" ? -1.0f : 1.0f;
        const auto c = r.getCentre();
        Path tri;
        tri.addTriangle (c.x + s * 4.0f, c.y, c.x - s * 3.0f, c.y - 5.0f, c.x - s * 3.0f, c.y + 5.0f);
        g.setColour (colours::text.withAlpha (0.85f));
        g.fillPath (tri);
        return;
    }
    const auto font = getTextButtonFont (b, b.getHeight()).withExtraKerningFactor (0.06f);
    if (on)
    {
        g.setFont (font);
        g.setColour (Colour (0xff2a1a08));
        g.drawText (text.toUpperCase(), r, Justification::centred, false);
    }
    else
        draw::engravedText (g, text.toUpperCase(), r, Justification::centred, colours::text.withAlpha (0.8f), font);
}

void LookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int width, int height)
{
    using namespace juce;
    g.fillAll (Colour (0xff15110e));
    g.setColour (colours::accentDim);
    g.drawRect (0, 0, width, height, 1);
}

void LookAndFeel::drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                                     bool isHighlighted, bool isTicked, bool, const juce::String& text, const juce::String&,
                                     const juce::Drawable*, const juce::Colour*)
{
    using namespace juce;
    if (isSeparator)
    {
        g.setColour (colours::panelEdge);
        g.fillRect (area.reduced (8, 0).withHeight (1).withY (area.getCentreY()));
        return;
    }
    auto r = area.reduced (2, 1);
    if (isHighlighted && isActive)
    {
        g.setColour (colours::accent.withAlpha (0.2f));
        g.fillRoundedRectangle (r.toFloat(), 3.0f);
    }
    if (isTicked)
    {
        g.setColour (colours::accent);
        g.fillEllipse (Rectangle<float> (6.0f, 6.0f).withCentre ({ (float) r.getX() + 10.0f, (float) r.getCentreY() }));
    }
    g.setColour (isTicked ? colours::lcdText : isActive ? colours::text : colours::textDim);
    g.setFont (getPopupMenuFont());
    g.drawText (text, r.withTrimmedLeft (22), Justification::centredLeft, true);
}

void LookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& text, int width, int height)
{
    using namespace juce;
    const auto r = Rectangle<int> (0, 0, width, height).toFloat();
    g.setColour (Colour (0xf015110e));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (colours::accentDim);
    g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);
    g.setColour (colours::text);
    g.setFont (fonts::label (14.0f));
    g.drawText (text, r.reduced (8.0f, 2.0f), Justification::centredLeft, true);
}

juce::Rectangle<int> LookAndFeel::getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                                    juce::Rectangle<int> parentArea)
{
    const int w = juce::roundToInt (juce::GlyphArrangement::getStringWidth (fonts::label (14.0f), tipText)) + 18;
    const int h = 24;
    return juce::Rectangle<int> (screenPos.x > parentArea.getCentreX() ? screenPos.x - (w + 12) : screenPos.x + 24,
                                 screenPos.y > parentArea.getCentreY() ? screenPos.y - (h + 6) : screenPos.y + 6, w, h)
        .constrainedWithin (parentArea);
}

void LookAndFeel::drawCornerResizer (juce::Graphics& g, int w, int h, bool isMouseOver, bool)
{
    for (int i = 0; i < 3; ++i)
    {
        const float d = 4.0f + 4.0f * (float) i;
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawLine ((float) w - d, (float) h - 1.0f, (float) w - 1.0f, (float) h - d, 1.5f);
        g.setColour (colours::textDim.withAlpha (isMouseOver ? 0.7f : 0.35f));
        g.drawLine ((float) w - d + 1.0f, (float) h - 1.0f, (float) w - 1.0f, (float) h - d + 1.0f, 0.8f);
    }
}
} // namespace ssnui
