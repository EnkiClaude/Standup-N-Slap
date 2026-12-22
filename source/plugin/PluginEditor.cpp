// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginEditor.h"

using namespace ssnui;

StandupNSlapEditor::StandupNSlapEditor (StandupNSlapProcessor& p)
    : AudioProcessorEditor (p), processor (p)
{
    setLookAndFeel (&lookAndFeel);
    auto& st = p.getState();

    // Header
    presetBox.setTextWhenNothingSelected ("Presets");
    presetBox.onChange = [this] {
        const int index = presetBox.getSelectedItemIndex();
        if (index >= 0 && index != processor.getCurrentProgram())
            processor.setCurrentProgram (index);
    };
    prevPreset.onClick = [this] {
        const int n = processor.getNumPrograms();
        processor.setCurrentProgram ((processor.getCurrentProgram() + n - 1) % n);
    };
    nextPreset.onClick = [this] { processor.setCurrentProgram ((processor.getCurrentProgram() + 1) % processor.getNumPrograms()); };
    for (auto* c : std::initializer_list<juce::Component*> { &presetBox, &prevPreset, &nextPreset })
        content.addAndMakeVisible (c);
    for (int i = 0; i < (int) tabs.size(); ++i)
    {
        tabs[(size_t) i].setClickingTogglesState (false);
        tabs[(size_t) i].onClick = [this, i] { showPage (i); };
        content.addAndMakeVisible (tabs[(size_t) i]);
    }
    engineSwitch = std::make_unique<ParamControl> (st, "engine");
    content.addAndMakeVisible (*engineSwitch);
    cpuLabel.setJustificationType (juce::Justification::centred);
    cpuLabel.setFont (fonts::label (13.0f));
    cpuLabel.setColour (juce::Label::textColourId, colours::lcdText);
    content.addAndMakeVisible (cpuLabel);

    // Pages
    auto add = [&st] (std::vector<std::unique_ptr<Section>>& list, juce::Component& pageComp, const char* title,
                      std::initializer_list<const char*> ids) {
        list.push_back (std::make_unique<Section> (st, title, ids));
        pageComp.addAndMakeVisible (*list.back());
    };
    bassView = std::make_unique<BassView> (p, BassView::Mode::play);
    pages[0].addAndMakeVisible (*bassView);
    add (playSections, pages[0], "Right hand", { "technique", "pluckPositionM", "pluckAngle", "attackSoftness", "fingerWidthM", "followThrough" });
    add (playSections, pages[0], "Slap", { "pullHeight", "clickBrightness", "clickLevel", "handSlapLevel", "handSlapMute", "ghostThreshold" });
    add (playSections, pages[0], "Slap groove", { "slapGroove", "grooveRate", "grooveSwing", "grooveVelocity", "grooveTiming",
                                                  "grooveAccent", "grooveAlternate", "humanise" });
    add (playSections, pages[0], "Vibrato", { "vibratoRate", "vibratoDepth", "vibratoDelay" });
    add (playSections, pages[0], "Bow", { "bowPositionM", "bowPressure", "bowAttack", "rosinNoise", "tremoloRate", "ricochet" });

    add (instrumentSections, pages[1], "Instrument", { "strings", "stringAge", "body", "action", "stoppedDamping", "releaseDecay",
                                                       "sympathetic", "floorCoupling", "tuningA4", "lowExtension", "fiveString" });
    add (instrumentSections, pages[1], "Left hand", { "legatoStyle", "glideTime", "scoopAmount", "scoopTime", "fallAmount",
                                                      "fallTime", "slideNoise", "hammerNoise", "releaseNoise", "harmonics" });
    add (instrumentSections, pages[1], "MIDI", { "stringAllocation", "stringByChannel", "bendRange", "mpe", "mpeBendRange" });
    add (instrumentSections, pages[1], "Eco engine", { "sustain", "brightness" });

    micView = std::make_unique<BassView> (p, BassView::Mode::mic);
    pages[2].addAndMakeVisible (*micView);
    add (mixSections, pages[2], "Microphone", { "micLevel", "micPosition", "micDistance" });
    add (mixSections, pages[2], "Pickups", { "piezoLevel", "piezoType", "magneticLevel", "fingerboardLevel" });
    add (mixSections, pages[2], "Preamp", { "eqLow", "eqMid", "eqMidFreq", "eqHigh", "compression", "outputGain" });

    for (auto& pg : pages)
        content.addChildComponent (pg);

    addAndMakeVisible (content);
    tooltips.setLookAndFeel (&lookAndFeel);
    refreshPresets();
    // SSN_UI_PAGE (0-2) picks the first page: used for automated screenshots.
    const auto envPage = juce::SystemStats::getEnvironmentVariable ("SSN_UI_PAGE", {});
    if (envPage.isNotEmpty())
        showPage (juce::jlimit (0, 2, envPage.getIntValue()), false); // not saved with the session
    else
        showPage (p.getLastEditorPage());

    setResizable (true, true);
    getConstrainer()->setFixedAspectRatio ((double) kDesignWidth / kDesignHeight);
    setResizeLimits (700, juce::roundToInt (700.0 * kDesignHeight / kDesignWidth), 2000,
                     juce::roundToInt (2000.0 * kDesignHeight / kDesignWidth));
    setSize (kDesignWidth, kDesignHeight);
    startTimerHz (10);
}

StandupNSlapEditor::~StandupNSlapEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void StandupNSlapEditor::refreshPresets()
{
    presetBox.clear (juce::dontSendNotification);
    for (int i = 0; i < processor.getNumPrograms(); ++i)
        presetBox.addItem (processor.getProgramName (i), i + 1);
    shownProgram = processor.getCurrentProgram();
    presetBox.setSelectedItemIndex (shownProgram, juce::dontSendNotification);
}

void StandupNSlapEditor::showPage (int index, bool remember)
{
    page = index;
    if (remember)
        processor.setLastEditorPage (index);
    for (size_t i = 0; i < pages.size(); ++i)
    {
        pages[i].setVisible ((int) i == index);
        tabs[i].setToggleState ((int) i == index, juce::dontSendNotification);
    }
}

void StandupNSlapEditor::timerCallback()
{
    if (processor.getCurrentProgram() != shownProgram)
    {
        shownProgram = processor.getCurrentProgram();
        presetBox.setSelectedItemIndex (shownProgram, juce::dontSendNotification);
    }
    const float load = processor.getVisuals().cpuLoad.load (std::memory_order_relaxed);
    cpuSmoothed += 0.3f * (load - cpuSmoothed);
    cpuLabel.setText ("CPU " + juce::String (cpuSmoothed * 100.0f, 1) + " %", juce::dontSendNotification);
}

void StandupNSlapEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colours::black);
}

void StandupNSlapEditor::resized()
{
    const float scale = (float) getWidth() / (float) kDesignWidth;
    content.setBounds (0, 0, kDesignWidth, kDesignHeight);
    content.setTransform (juce::AffineTransform::scale (scale));
}

void StandupNSlapEditor::Content::paint (juce::Graphics& g)
{
    using namespace juce;
    const auto all = getLocalBounds().toFloat();
    // Leather case, darker towards the corners.
    draw::textureRegion (g, editor.textures->background, all);
    ColourGradient vignette (Colours::transparentBlack, all.getCentreX(), all.getCentreY(), Colours::black.withAlpha (0.55f), 0.0f, 0.0f, true);
    vignette.addColour (0.6, Colours::transparentBlack);
    g.setGradientFill (vignette);
    g.fillRect (all);

    // Walnut header with a brass trim.
    const auto header = all.withHeight ((float) kHeaderHeight);
    draw::textureRegion (g, editor.textures->header, header);
    g.setGradientFill (ColourGradient (Colours::white.withAlpha (0.10f), 0.0f, 0.0f, Colours::black.withAlpha (0.35f), 0.0f, header.getBottom(), false));
    g.fillRect (header);
    const auto trim = header.withTop (header.getBottom() - 3.0f);
    g.setGradientFill (ColourGradient (colours::brass.brighter (0.5f), 0.0f, trim.getY(), colours::brass.darker (0.6f), 0.0f, trim.getBottom(), false));
    g.fillRect (trim);
    g.setColour (Colours::black.withAlpha (0.6f));
    g.fillRect (all.withTop (trim.getBottom()).withHeight (2.0f));

    // Name plate: gold leaf on the walnut.
    const auto nameArea = header.withX (20.0f).withWidth (240.0f).withTrimmedBottom (14.0f);
    const auto logo = fonts::logo (30.0f);
    g.setFont (logo);
    g.setColour (Colours::black.withAlpha (0.75f));
    g.drawText ("Standup-N-Slap", nameArea.translated (0.0f, 1.5f), Justification::bottomLeft, false);
    g.setGradientFill (ColourGradient (Colour (0xfffff0c0), 0.0f, nameArea.getY() + 8.0f, Colour (0xffb8862f), 0.0f, nameArea.getBottom(), false));
    g.drawText ("Standup-N-Slap", nameArea, Justification::bottomLeft, false);
    draw::engravedText (g, "PHYSICALLY MODELLED DOUBLE BASS", header.withX (22.0f).withWidth (260.0f).withTop (header.getBottom() - 17.0f).withHeight (12.0f),
                        Justification::centredLeft, colours::brass.withAlpha (0.9f), fonts::label (9.5f).withExtraKerningFactor (0.22f));

    // Screws in the header's corners and the CPU display.
    draw::screw (g, { 8.0f, 10.0f }, 3.0f, 0.6f);
    draw::screw (g, { 8.0f, header.getBottom() - 11.0f }, 3.0f, 1.9f);
    draw::screw (g, { all.getRight() - 8.0f, 10.0f }, 3.0f, 1.2f);
    draw::screw (g, { all.getRight() - 8.0f, header.getBottom() - 11.0f }, 3.0f, 0.3f);
    draw::readout (g, editor.cpuLabel.getBounds().toFloat().reduced (0.0f, 10.0f), 3.0f);
}

void StandupNSlapEditor::Content::resized()
{
    auto& e = editor;
    auto r = getLocalBounds();
    auto header = r.removeFromTop (kHeaderHeight).withTrimmedBottom (3).reduced (18, 0);
    header.removeFromLeft (236);
    auto presets = header.removeFromLeft (250).withSizeKeepingCentre (250, 30);
    e.prevPreset.setBounds (presets.removeFromLeft (28));
    e.nextPreset.setBounds (presets.removeFromRight (28));
    e.presetBox.setBounds (presets.reduced (4, 0));
    header.removeFromLeft (12);
    for (auto& t : e.tabs)
        t.setBounds (header.removeFromLeft (88).withSizeKeepingCentre (84, 30));
    e.cpuLabel.setBounds (header.removeFromRight (70));
    header.removeFromRight (8);
    e.engineSwitch->setBounds (header.removeFromRight (116).withSizeKeepingCentre (116, 54));

    for (auto& pg : e.pages)
        pg.setBounds (r);
    e.layoutPages();
}

void StandupNSlapEditor::layoutPages()
{
    const auto area = pages[0].getLocalBounds().reduced (12, 10);
    auto stack = [] (std::vector<std::unique_ptr<Section>>& list, juce::Rectangle<int> column) {
        for (auto& s : list)
        {
            const int h = s->heightFor (column.getWidth());
            s->setBounds (column.removeFromTop (h));
            column.removeFromTop (8);
        }
    };

    // Play: visual bass on the left, two columns of sections on the right.
    {
        auto r = area;
        bassView->setBounds (r.removeFromLeft (300));
        r.removeFromLeft (10);
        auto left = r.removeFromLeft (r.getWidth() / 2 - 4);
        r.removeFromLeft (8);
        // Right hand + vibrato | slap + groove
        auto place = [] (Section& s, juce::Rectangle<int>& col) {
            s.setBounds (col.removeFromTop (s.heightFor (col.getWidth())));
            col.removeFromTop (8);
        };
        place (*playSections[0], left);
        place (*playSections[3], left);
        place (*playSections[4], left);
        place (*playSections[1], r);
        place (*playSections[2], r);
    }
    // Instrument: two columns.
    {
        auto r = area;
        auto left = r.removeFromLeft (r.getWidth() / 2 - 4);
        r.removeFromLeft (8);
        auto place = [] (Section& s, juce::Rectangle<int>& col) {
            s.setBounds (col.removeFromTop (s.heightFor (col.getWidth())));
            col.removeFromTop (8);
        };
        place (*instrumentSections[0], left);
        place (*instrumentSections[3], left);
        place (*instrumentSections[1], r);
        place (*instrumentSections[2], r);
    }
    // Mix: mic placement view on the left, sections on the right.
    {
        auto r = area;
        micView->setBounds (r.removeFromLeft (300));
        r.removeFromLeft (10);
        stack (mixSections, r);
    }
}
