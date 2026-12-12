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
            { "stoppedDamping", "Stop Damping" }, { "sympathetic", "Sympathetic" }, { "stringByChannel", "String by Ch." },
            { "bendRange", "Bend Range" }, { "mpeBendRange", "MPE Range" }, { "grooveVelocity", "Slap Velocity" },
            { "grooveTiming", "Spread" }, { "grooveAccent", "Accent 2 & 4" }, { "grooveAlternate", "Alternate" },
            { "fingerboardLevel", "Fingerboard" }, { "magneticLevel", "Magnetic" }, { "piezoLevel", "Piezo" }, { "micLevel", "Level" },
            { "micPosition", "Position" }, { "micDistance", "Distance" }, { "eqMidFreq", "Mid Freq" }, { "eqLow", "Low" },
            { "eqMid", "Mid" }, { "eqHigh", "High" }, { "handSlapLevel", "Hand Slap" }, { "handSlapMute", "Slap Mute" },
            { "sustain", "Sustain" }, { "brightness", "Brightness" }, { "pullHeight", "Pull Height" }, { "clickBrightness", "Click Tone" },
            { "ghostThreshold", "Ghost Below" }, { "pluckPositionM", "Pluck Pos." }, { "pluckAngle", "Off Board" },
            { "attackSoftness", "Softness" }, { "followThrough", "Rest Stroke" }, { "releaseDecay", "Release" },
            { "glideTime", "Slide Time" }, { "scoopAmount", "Scoop" }, { "fallAmount", "Fall-Off" }, { "fallTime", "Fall Time" },
            { "tuningA4", "Tuning A4" }, { "floorCoupling", "Floor" }, { "slideNoise", "Slide Noise" }, { "hammerNoise", "Hammer Noise" },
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

    name.setText (shortName (paramId, param->getName (40)), dontSendNotification);
    name.setJustificationType (Justification::centred);
    name.setFont (FontOptions (12.0f, Font::bold));
    name.setColour (Label::textColourId, colours::text);
    name.setMinimumHorizontalScale (0.9f);
    setTooltip (param->getName (80));
    addAndMakeVisible (name);

    value.setJustificationType (Justification::centred);
    value.setFont (FontOptions (11.5f));
    value.setColour (Label::textColourId, colours::textDim);
    value.setMinimumHorizontalScale (0.7f);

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
            addAndMakeVisible (value);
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
            addAndMakeVisible (value);
            break;
        }
    }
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
    value.setText (param->getCurrentValueAsText(), juce::dontSendNotification);
}

void ParamControl::paint (juce::Graphics&) {}

void ParamControl::resized()
{
    auto r = getLocalBounds();
    name.setBounds (r.removeFromTop (16));
    if (knob != nullptr)
    {
        value.setBounds (r.removeFromBottom (15));
        knob->setBounds (r.reduced (4, 1));
    }
    else if (menu != nullptr)
    {
        r.removeFromTop (8);
        menu->setBounds (r.removeFromTop (24).reduced (3, 0));
    }
    else if (toggle != nullptr)
    {
        value.setBounds (r.removeFromBottom (15));
        r.removeFromTop (8);
        toggle->setBounds (r.removeFromTop (26));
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
    using namespace juce;
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (colours::panel);
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (colours::panelEdge);
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
    g.setColour (colours::accent);
    g.setFont (FontOptions (12.5f, Font::bold));
    g.drawText (title.toUpperCase(), getLocalBounds().removeFromTop (kTitle).reduced (kPad + 2, 0), Justification::centredLeft);
}
} // namespace ssnui
