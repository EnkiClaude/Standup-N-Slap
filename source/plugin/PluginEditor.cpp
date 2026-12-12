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
    cpuLabel.setJustificationType (juce::Justification::centredRight);
    cpuLabel.setFont (juce::FontOptions (12.0f));
    cpuLabel.setColour (juce::Label::textColourId, colours::textDim);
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

    add (instrumentSections, pages[1], "Instrument", { "strings", "body", "action", "stoppedDamping", "releaseDecay",
                                                       "sympathetic", "floorCoupling", "tuningA4" });
    add (instrumentSections, pages[1], "Left hand", { "legatoStyle", "glideTime", "scoopAmount", "scoopTime", "fallAmount",
                                                      "fallTime", "slideNoise", "hammerNoise", "releaseNoise" });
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
    showPage (envPage.isNotEmpty() ? juce::jlimit (0, 2, envPage.getIntValue()) : p.getLastEditorPage());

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

void StandupNSlapEditor::showPage (int index)
{
    page = index;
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
    g.fillAll (colours::background);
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
    g.fillAll (colours::background);
    auto header = getLocalBounds().removeFromTop (kHeaderHeight).toFloat();
    g.setGradientFill (ColourGradient (colours::panel.brighter (0.06f), 0.0f, 0.0f, colours::panel, 0.0f, header.getBottom(), false));
    g.fillRect (header);
    g.setColour (colours::panelEdge);
    g.drawHorizontalLine ((int) header.getBottom() - 1, 0.0f, header.getRight());
    g.setColour (colours::text);
    g.setFont (FontOptions (22.0f, Font::bold));
    g.drawText ("STANDUP-N-SLAP", header.withTrimmedLeft (18.0f).withWidth (240.0f), Justification::centredLeft);
    g.setColour (colours::textDim);
    g.setFont (FontOptions (11.0f));
    g.drawText ("physical double bass", header.withTrimmedLeft (20.0f).withWidth (240.0f).withTrimmedTop (34.0f),
                Justification::topLeft);
}

void StandupNSlapEditor::Content::resized()
{
    auto& e = editor;
    auto r = getLocalBounds();
    auto header = r.removeFromTop (kHeaderHeight).reduced (12, 0);
    header.removeFromLeft (230);
    auto presets = header.removeFromLeft (260).withSizeKeepingCentre (260, 28);
    e.prevPreset.setBounds (presets.removeFromLeft (28));
    e.nextPreset.setBounds (presets.removeFromRight (28));
    e.presetBox.setBounds (presets.reduced (4, 0));
    header.removeFromLeft (16);
    for (auto& t : e.tabs)
        t.setBounds (header.removeFromLeft (94).withSizeKeepingCentre (90, 28));
    e.cpuLabel.setBounds (header.removeFromRight (80));
    header.removeFromRight (6);
    e.engineSwitch->setBounds (header.removeFromRight (124).withSizeKeepingCentre (124, 50));

    for (auto& pg : e.pages)
        pg.setBounds (r);
    e.layoutPages();
}

void StandupNSlapEditor::layoutPages()
{
    const auto area = pages[0].getLocalBounds().reduced (10);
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
