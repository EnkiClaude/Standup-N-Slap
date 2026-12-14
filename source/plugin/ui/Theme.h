// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** Colours, fonts, sizes and the look-and-feel of the editor. Everything is drawn with paths
    and procedural textures at the editor's design size and scaled as a whole, so it stays sharp
    at any size. The style is studio hardware: brushed graphite panels with screws on a black
    leather case, a walnut header, bakelite knobs with machined caps, backlit displays. */
namespace ssnui
{
namespace colours
{
    const juce::Colour background  { 0xff1b1715 };  // black leather case
    const juce::Colour panel       { 0xff302b27 };  // graphite plate
    const juce::Colour panelEdge   { 0xff4f4842 };
    const juce::Colour text        { 0xffefe5d0 };  // ivory
    const juce::Colour textDim     { 0xffa89c8a };
    const juce::Colour engraving   { 0xffd8ccb2 };
    const juce::Colour accent      { 0xffffb54d };  // warm backlight
    const juce::Colour accentDim   { 0xff7a5522 };
    const juce::Colour track       { 0xff15110f };
    const juce::Colour lcd         { 0xff100c09 };
    const juce::Colour lcdText     { 0xffffc46e };
    const juce::Colour walnutLight { 0xff74482a };
    const juce::Colour walnutDark  { 0xff2c180c };
    const juce::Colour brass       { 0xffc9a35a };
    const juce::Colour spruceLight { 0xffd99a4e };  // varnished top
    const juce::Colour spruceDark  { 0xff8a4a1e };
    const juce::Colour varnishEdge { 0xff3a1a0a };
    const juce::Colour wood        { 0xff8a4b22 };
    const juce::Colour woodDark    { 0xff4e2812 };
    const juce::Colour maple       { 0xffe6cc9a };
    const juce::Colour ebony       { 0xff141110 };
    const juce::Colour steel       { 0xffd4d8db };
    const juce::Colour gut         { 0xffe6d09a };
    const juce::Colour synthetic   { 0xffa49aa6 };
    const juce::Colour skin        { 0xffe2b48e };
}

constexpr int kDesignWidth = 1000, kDesignHeight = 620;
constexpr int kHeaderHeight = 58;

/** The embedded typefaces (SIL OFL, resources/fonts): Oswald for labels, Playfair Display
    for the name plate. */
namespace fonts
{
    juce::Font label (float height, bool semiBold = false);
    juce::Font logo (float height);
}

/** Shared drawing used by several components. */
namespace draw
{
    /** A recessed, screwed-down graphite plate with an engraved title (empty: no title). */
    void panel (juce::Graphics&, juce::Rectangle<float> bounds, const juce::String& title, const juce::Image& texture,
                float titleHeight);
    void screw (juce::Graphics&, juce::Point<float> centre, float radius, float slotAngle);
    /** A dark, recessed display window (backlit text is drawn on top by the caller). */
    void readout (juce::Graphics&, juce::Rectangle<float> bounds, float corner = 3.0f);
    /** Text with a 1-px shadow below it, as if engraved or printed on the surface. */
    void engravedText (juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Justification,
                       juce::Colour, const juce::Font&);
    /** Draws `image`'s region for `area` (both at design scale; the image is 2 × that size). */
    void textureRegion (juce::Graphics&, const juce::Image&, juce::Rectangle<float> area);
}

class LookAndFeel final : public juce::LookAndFeel_V4
{
public:
    LookAndFeel();

    juce::Typeface::Ptr getTypefaceForFont (const juce::Font&) override;
    void drawRotarySlider (juce::Graphics&, int x, int y, int width, int height, float sliderPos,
                           float startAngle, float endAngle, juce::Slider&) override;
    void drawComboBox (juce::Graphics&, int width, int height, bool isButtonDown, int buttonX, int buttonY,
                       int buttonW, int buttonH, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override { return fonts::label (14.0f); }
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour& background,
                               bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int) override { return fonts::label (15.0f, true); }
    void drawPopupMenuBackground (juce::Graphics&, int width, int height) override;
    void drawPopupMenuItem (juce::Graphics&, const juce::Rectangle<int>& area, bool isSeparator, bool isActive,
                            bool isHighlighted, bool isTicked, bool hasSubMenu, const juce::String& text,
                            const juce::String& shortcutKeyText, const juce::Drawable* icon,
                            const juce::Colour* textColour) override;
    juce::Font getPopupMenuFont() override { return fonts::label (15.0f); }
    void drawTooltip (juce::Graphics&, const juce::String& text, int width, int height) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String& tipText, juce::Point<int> screenPos,
                                           juce::Rectangle<int> parentArea) override;
    void drawCornerResizer (juce::Graphics&, int w, int h, bool isMouseOver, bool isMouseDragging) override;
};
} // namespace ssnui
