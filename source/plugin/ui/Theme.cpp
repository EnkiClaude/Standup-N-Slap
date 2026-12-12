// SPDX-License-Identifier: AGPL-3.0-only
#include "Theme.h"

namespace ssnui
{
LookAndFeel::LookAndFeel()
{
    using namespace juce;
    setColour (ResizableWindow::backgroundColourId, colours::background);
    setColour (Label::textColourId, colours::text);
    setColour (ComboBox::backgroundColourId, colours::track);
    setColour (ComboBox::textColourId, colours::text);
    setColour (ComboBox::outlineColourId, colours::panelEdge);
    setColour (ComboBox::arrowColourId, colours::accent);
    setColour (PopupMenu::backgroundColourId, colours::panel);
    setColour (PopupMenu::textColourId, colours::text);
    setColour (PopupMenu::highlightedBackgroundColourId, colours::accentDim);
    setColour (PopupMenu::highlightedTextColourId, colours::text);
    setColour (TextButton::buttonColourId, colours::track);
    setColour (TextButton::buttonOnColourId, colours::accent);
    setColour (TextButton::textColourOffId, colours::text);
    setColour (TextButton::textColourOnId, colours::background);
    setColour (Slider::textBoxTextColourId, colours::text);
    setColour (TooltipWindow::backgroundColourId, colours::panel);
    setColour (TooltipWindow::textColourId, colours::text);
}

void LookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height, float pos,
                                    float start, float end, juce::Slider& s)
{
    using namespace juce;
    const auto bounds = Rectangle<int> (x, y, width, height).toFloat().reduced (3.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto centre = bounds.getCentre();
    const float line = jmax (2.5f, radius * 0.14f);
    const float arcRadius = radius - line * 0.5f;
    const float angle = start + pos * (end - start);
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? (start + end) * 0.5f : start;

    Path track;
    track.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, start, end, true);
    g.setColour (colours::track);
    g.strokePath (track, PathStrokeType (line, PathStrokeType::curved, PathStrokeType::rounded));

    Path value;
    value.addCentredArc (centre.x, centre.y, arcRadius, arcRadius, 0.0f, jmin (from, angle), jmax (from, angle), true);
    g.setColour (s.isEnabled() ? colours::accent : colours::textDim);
    g.strokePath (value, PathStrokeType (line, PathStrokeType::curved, PathStrokeType::rounded));

    // Knob cap with a pointer
    const float cap = arcRadius - line * 1.1f;
    g.setGradientFill (ColourGradient (colours::panelEdge.brighter (0.25f), centre.x, centre.y - cap,
                                       colours::panel, centre.x, centre.y + cap, false));
    g.fillEllipse (Rectangle<float> (cap * 2.0f, cap * 2.0f).withCentre (centre));
    g.setColour (colours::background.withAlpha (0.6f));
    g.drawEllipse (Rectangle<float> (cap * 2.0f, cap * 2.0f).withCentre (centre), 1.0f);
    const auto tip = centre.getPointOnCircumference (cap * 0.85f, angle);
    const auto base = centre.getPointOnCircumference (cap * 0.25f, angle);
    g.setColour (colours::text);
    g.drawLine ({ base, tip }, jmax (1.5f, line * 0.6f));
}

void LookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    using namespace juce;
    const auto r = Rectangle<int> (0, 0, width, height).toFloat().reduced (0.5f);
    g.setColour (box.findColour (ComboBox::backgroundColourId));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (box.hasKeyboardFocus (true) ? colours::accent : colours::panelEdge);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    Path arrow;
    const float ax = (float) width - 14.0f, ay = (float) height * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (colours::accent);
    g.fillPath (arrow);
}

void LookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (6, 1, box.getWidth() - 26, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
}

void LookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    using namespace juce;
    const auto r = b.getLocalBounds().toFloat();
    const float h = jmin (18.0f, r.getHeight()), w = h * 1.9f;
    const auto pill = Rectangle<float> (w, h).withCentre ({ r.getCentreX(), r.getY() + h * 0.5f + 2.0f });
    const bool on = b.getToggleState();
    g.setColour (on ? colours::accent : colours::track);
    g.fillRoundedRectangle (pill, h * 0.5f);
    g.setColour (highlighted ? colours::text : colours::panelEdge);
    g.drawRoundedRectangle (pill, h * 0.5f, 1.0f);
    const float d = h - 4.0f;
    const auto knob = Rectangle<float> (d, d).withCentre ({ on ? pill.getRight() - h * 0.5f : pill.getX() + h * 0.5f, pill.getCentreY() });
    g.setColour (on ? colours::background : colours::textDim);
    g.fillEllipse (knob);
    g.setColour (colours::text);
    g.setFont (FontOptions (11.0f));
    g.drawFittedText (b.getButtonText(), r.withTrimmedTop (h + 6.0f).toNearestInt(), Justification::centredTop, 2);
}

void LookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool highlighted, bool down)
{
    using namespace juce;
    const auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    const bool on = b.getToggleState();
    auto c = on ? colours::accent : colours::track;
    if (highlighted && ! on)
        c = c.brighter (0.15f);
    if (down)
        c = c.darker (0.1f);
    g.setColour (c);
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (on ? colours::accent.brighter (0.2f) : colours::panelEdge);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
}

void LookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont (getTextButtonFont (b, b.getHeight()));
    g.setColour (b.getToggleState() ? colours::background : colours::text);
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4, 2), juce::Justification::centred, 1);
}
} // namespace ssnui
