// SPDX-License-Identifier: AGPL-3.0-only
// Hosts the built VST3, plays a short phrase through processBlock while the editor is open,
// and writes editor snapshots as PNG. Used to check the editor's live views headlessly
// (run under xvfb-run on Linux; needs ImageMagick `import`).
//
//   ssn_ui_snapshot <plugin.vst3> <outPrefix> [program] [page]

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdlib>
#include <iostream>

namespace
{
constexpr double kRate = 48000.0;
constexpr int kBlock = 256;

/** Advances the plugin by `seconds` in real time, so the editor's timers see the visuals. */
void run (juce::AudioPluginInstance& p, juce::MidiBuffer pending, double seconds)
{
    juce::AudioBuffer<float> buffer (2, kBlock);
    const int blocks = (int) (seconds * kRate / kBlock);
    for (int b = 0; b < blocks; ++b)
    {
        juce::MidiBuffer midi;
        if (b == 0)
            midi.swapWith (pending);
        buffer.clear();
        p.processBlock (buffer, midi);
        juce::MessageManager::getInstance()->runDispatchLoopUntil (kBlock * 1000 / (int) kRate);
    }
}

/** A hosted VST3 editor is a native child window, so grab the screen area of the host window
    (ImageMagick `import` on X11) rather than painting the JUCE wrapper component. */
void snap (juce::Component& c, const juce::String& file)
{
    juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
    const auto r = c.getScreenBounds();
    const auto cmd = "import -window root -crop " + juce::String (r.getWidth()) + "x" + juce::String (r.getHeight())
                   + "+" + juce::String (r.getX()) + "+" + juce::String (r.getY()) + " +repage " + file.quoted();
    if (std::system (cmd.toRawUTF8()) != 0)
        std::cerr << "capture failed: " << cmd << "\n";
    else
        std::cout << "wrote " << file << "\n";
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 3)
    {
        std::cerr << "usage: ssn_ui_snapshot <plugin.vst3> <outPrefix> [program] [page]\n";
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI gui;

    juce::AudioPluginFormatManager formats;
    formats.addFormat (std::make_unique<juce::VST3PluginFormat>());

    juce::OwnedArray<juce::PluginDescription> found;
    juce::VST3PluginFormat vst3;
    vst3.findAllTypesForFile (found, juce::File (argv[1]).getFullPathName());
    if (found.isEmpty())
    {
        std::cerr << "no plugin in " << argv[1] << "\n";
        return 1;
    }

    juce::String error;
    auto plugin = formats.createPluginInstance (*found[0], kRate, kBlock, error);
    if (plugin == nullptr)
    {
        std::cerr << "load failed: " << error << "\n";
        return 1;
    }
    plugin->enableAllBuses();
    plugin->prepareToPlay (kRate, kBlock);
    if (argc > 3)
        plugin->setCurrentProgram (juce::String (argv[3]).getIntValue());

    // SSN_UI_FIVE=1: a five-string bass, with the low B ringing too.
    const bool five = std::getenv ("SSN_UI_FIVE") != nullptr;
    if (five)
        for (auto* prm : plugin->getParameters())
            if (prm->getName (64).startsWith ("Five Strings"))
                prm->setValueNotifyingHost (1.0f);

    // SSN_UI_HARMONIC=1: bowed harmonics (the touching finger stays down while bowed).
    const bool harmonic = std::getenv ("SSN_UI_HARMONIC") != nullptr;
    if (harmonic)
        for (auto* prm : plugin->getParameters())
        {
            if (prm->getName (64) == "Harmonics")
                prm->setValueNotifyingHost (1.0f);
            if (prm->getName (64) == "Technique")
                prm->setValueNotifyingHost (5.0f / 8.0f); // Arco (of nine choices)
        }

    const juce::String prefix (argv[2]);
    std::unique_ptr<juce::AudioProcessorEditor> editor (plugin->createEditorAndMakeActive());
    if (editor == nullptr)
    {
        std::cerr << "no editor\n";
        return 1;
    }
    juce::DocumentWindow window ("snapshot", juce::Colours::black, 0);
    window.setUsingNativeTitleBar (false);
    window.setContentNonOwned (editor.get(), true);
    window.setVisible (true);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    snap (*editor, prefix + "_idle.png");

    // Two strings ringing, then a stopped note with the left hand high on the neck.
    juce::MidiBuffer chord;
    chord.addEvent (juce::MidiMessage::noteOn (1, 28, (juce::uint8) 120), 0); // E1 open
    chord.addEvent (juce::MidiMessage::noteOn (1, harmonic ? 52 : 45, (juce::uint8) 100), 8); // A2 stopped, or E3 as a harmonic
    if (five)
        chord.addEvent (juce::MidiMessage::noteOn (1, 23, (juce::uint8) 110), 16); // B0 open
    run (*plugin, chord, 0.12);
    snap (*editor, prefix + "_notes.png");

    run (*plugin, {}, 1.5);
    snap (*editor, prefix + "_decay.png");

    juce::MidiBuffer off;
    off.addEvent (juce::MidiMessage::noteOff (1, 28), 0);
    off.addEvent (juce::MidiMessage::noteOff (1, harmonic ? 52 : 45), 0);
    run (*plugin, off, 2.0);
    snap (*editor, prefix + "_released.png");

    window.clearContentComponent();
    editor.reset();
    plugin->releaseResources();
    return 0;
}
