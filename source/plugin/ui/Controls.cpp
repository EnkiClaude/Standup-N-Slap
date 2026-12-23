// SPDX-License-Identifier: AGPL-3.0-only
#include "Controls.h"

#include "ssn/Parameters.h"

#include <utility>

namespace ssnui
{
namespace
{
    /** Shorter labels where the host name does not fit a knob cell. */
    juce::String shortName (const juce::String& id, const juce::String& hostName)
    {
        static const std::pair<const char*, const char*> names[] {
            { "stoppedDamping", "Damping" }, { "sympathetic", "Sympathetic" }, { "stringByChannel", "String by Ch." },
            { "bendRange", "Bend Range" }, { "mpeBendRange", "MPE Range" }, { "grooveVelocity", "Slap Velocity" },
            { "grooveTiming", "Spread" }, { "grooveAccent", "Accent 2 & 4" }, { "grooveAlternate", "Alternate" },
            { "fingerboardLevel", "Fingerboard" }, { "magneticLevel", "Magnetic" }, { "piezoLevel", "Piezo" }, { "micLevel", "Level" },
            { "micPosition", "Position" }, { "micDistance", "Distance" }, { "eqMidFreq", "Mid Freq" }, { "eqLow", "Low" },
            { "eqMid", "Mid" }, { "eqHigh", "High" }, { "handSlapLevel", "Hand Slap" }, { "handSlapMute", "Slap Mute" },
            { "sustain", "Sustain" }, { "brightness", "Brightness" }, { "pullHeight", "Pull Height" }, { "clickBrightness", "Click Tone" },
            { "ghostThreshold", "Ghost Below" }, { "pluckPositionM", "Pluck Pos." }, { "pluckAngle", "Off Board" },
            { "attackSoftness", "Softness" }, { "followThrough", "Rest Stroke" }, { "releaseDecay", "Release" },
            { "glideTime", "Slide Time" }, { "scoopAmount", "Scoop" }, { "fallAmount", "Fall-Off" }, { "fallTime", "Fall Time" },
            { "tuningA4", "Tuning A4" }, { "floorCoupling", "Floor" }, { "slideNoise", "Slide Noise" }, { "hammerNoise", "Tap Noise" },
            { "releaseNoise", "Lift Noise" }, { "vibratoRate", "Rate" }, { "vibratoDepth", "Depth" }, { "vibratoDelay", "Delay" },
            { "grooveSwing", "Swing" }, { "grooveRate", "Rate" }, { "slapGroove", "Groove" }, { "stringAllocation", "String Allocation" },
            { "compression", "Compression" }, { "outputGain", "Output" },
        };
        for (const auto& [key, label] : names)
            if (id == key)
                return label;
        return hostName;
    }
} // namespace

ParamControl::ParamControl (juce::AudioProcessorValueTreeState& state, const juce::String& paramId)
{
    using namespace juce;
    param = state.getParameter (paramId);
    jassert (param != nullptr);
    const int index = ssn::params::indexOf (paramId.toStdString());
    jassert (index >= 0);
    const auto& info = ssn::params::table()[(size_t) index];

    nameText = shortName (paramId, param->getName (40));
    setTooltip (param->getName (80));
    hasValue = info.kind != ssn::params::Kind::choice;

    switch (info.kind)
    {
        case ssn::params::Kind::real:
        {
            knob = std::make_unique<Slider> (Slider::RotaryHorizontalVerticalDrag, Slider::NoTextBox);
            knob->setRotaryParameters (MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
            knob->setDoubleClickReturnValue (true, (double) info.def);
            knob->setPopupDisplayEnabled (false, false, nullptr);
            addAndMakeVisible (*knob);
            knobAttachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (state, paramId, *knob);
            break;
        }
        case ssn::params::Kind::choice:
        {
            menu = std::make_unique<ComboBox>();
            menu->addItemList (param->getAllValueStrings(), 1);
            addAndMakeVisible (*menu);
            menuAttachment = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (state, paramId, *menu);
            int longest = 0;
            for (int c = 0; c < info.numChoices; ++c)
                longest = jmax (longest, (int) info.choices[(size_t) c].size());
            units = longest > 9 ? 2.0f : 1.6f;
            break;
        }
        case ssn::params::Kind::toggle:
        {
            toggle = std::make_unique<ToggleButton>();
            addAndMakeVisible (*toggle);
            toggleAttachment = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (state, paramId, *toggle);
            break;
        }
    }
    // The tooltip (the full parameter name) on the control itself too: the tooltip window
    // asks the component under the mouse, which is usually the knob, menu or switch.
    const auto tip = param->getName (80);
    if (knob != nullptr)
        knob->setTooltip (tip);
    if (menu != nullptr)
        menu->setTooltip (tip);
    if (toggle != nullptr)
        toggle->setTooltip (tip);
    param->addListener (this);
    handleAsyncUpdate();
}

ParamControl::~ParamControl()
{
    param->removeListener (this);
    cancelPendingUpdate();
}

void ParamControl::handleAsyncUpdate()
{
    valueText = param->getCurrentValueAsText();
    repaint (valueArea);
}

void ParamControl::paint (juce::Graphics& g)
{
    using namespace juce;
    draw::engravedText (g, nameText.toUpperCase(), getLocalBounds().removeFromTop (16).toFloat(), Justification::centred,
                        colours::engraving, fonts::label (12.0f, true).withExtraKerningFactor (0.05f));
    if (hasValue && ! valueArea.isEmpty())
    {
        const auto r = valueArea.toFloat();
        draw::readout (g, r, 2.5f);
        g.setColour (colours::lcdText.withAlpha (0.9f));
        g.setFont (fonts::label (12.0f));
        g.drawFittedText (valueText, valueArea.reduced (3, 0), Justification::centred, 1, 0.75f);
    }
}

void ParamControl::resized()
{
    auto r = getLocalBounds();
    r.removeFromTop (16);
    valueArea = {};
    if (knob != nullptr)
    {
        valueArea = r.removeFromBottom (17).withSizeKeepingCentre (juce::jmin (62, r.getWidth() - 6), 15);
        knob->setBounds (r.reduced (2, 0));
    }
    else if (menu != nullptr)
    {
        r.removeFromTop (9);
        menu->setBounds (r.removeFromTop (26).reduced (4, 0));
    }
    else if (toggle != nullptr)
    {
        valueArea = r.removeFromBottom (17).withSizeKeepingCentre (juce::jmin (50, r.getWidth() - 6), 15);
        toggle->setBounds (r.withSizeKeepingCentre (r.getWidth(), 34));
    }
}

Section::Section (juce::AudioProcessorValueTreeState& state, const juce::String& t, std::initializer_list<const char*> ids)
    : title (t)
{
    for (const char* id : ids)
    {
        controls.push_back (std::make_unique<ParamControl> (state, id));
        addAndMakeVisible (*controls.back());
    }
}

template <typename Fn>
int Section::layout (int width, Fn&& place) const
{
    const int inner = width - 2 * kPad;
    int x = 0, y = 0;
    for (const auto& c : controls)
    {
        const int w = juce::roundToInt (c->widthUnits() * (float) kCellW);
        if (x > 0 && x + w > inner)
        {
            x = 0;
            y += kCellH;
        }
        place (*c, juce::Rectangle<int> (kPad + x, kTitle + y, w, kCellH));
        x += w;
    }
    return kTitle + y + kCellH + kPad / 2;
}

int Section::heightFor (int width) const
{
    return layout (width, [] (auto&, auto) {});
}

void Section::resized()
{
    layout (getWidth(), [] (ParamControl& c, juce::Rectangle<int> r) { c.setBounds (r); });
}

void Section::paint (juce::Graphics& g)
{
    // The texture is sampled where this plate sits on the page, so neighbouring plates differ.
    const auto offset = getPosition() + (getParentComponent() != nullptr ? getParentComponent()->getPosition() : juce::Point<int>());
    juce::Graphics::ScopedSaveState s (g);
    g.setOrigin (-offset);
    draw::panel (g, getLocalBounds().toFloat().reduced (2.0f).translated ((float) offset.x, (float) offset.y), title,
                 textures->panel, (float) kTitle);
}
} // namespace ssnui
