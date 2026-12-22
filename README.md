# Standup-N-Slap

An open-source, physically modelled upright (double) bass instrument plugin in **VST3, AU and CLAP**. It is built for jazz pizzicato and rockabilly/swing slap, including:

- the pitched fingerboard click;
- the hand-slap clack;
- fingerboard buzz, slides, ghost notes;
- the rest of the upright's percussive vocabulary.

- [User manual](docs/MANUAL.md) and printable [articulation map](docs/articulation-map.pdf)
- [Development plan](docs/PLAN.md)
- [Research summary & sources](docs/RESEARCH.md)

**Status:** Phases 1–6 are done: physical strings, techniques, body and pickups, the performance layer, presets, and a resizable editor. Beta testing in DAWs is next. The **Standard** engine is a physical hybrid string on each of the four strings:

- the vertical polarisation is a finite-difference string that can hit a distributed fingerboard;
- the horizontal polarisation is modal;
- the two share tension modulation (pitch glide);
- it has Steel, Synthetic and Gut presets and legato slides.

Techniques (Phase 3): pizz, thumb, slap pull, snap and ghost notes; hand slaps with palm, fingers or heel. The slap click comes from the string physically hitting the fingerboard.

Body and recording chain (Phase 4, [design notes](docs/design/body-pickups.md)):

- a modal body (A0 air mode, B1−/B1+, T1, C3 and dense high-frequency modes) whose spectrum is fitted to recorded pizz notes: within ±3 dB from 40 Hz to 5 kHz;
- the missing fundamental of the low notes, and a **Floor Coupling** shelf for the end pin;
- **sympathetic strings**: the open strings that are not being played ring along;
- pickups you can blend: **Mic**, **Piezo** (Bridge Foot, Bridge Wing or Adjuster), **Magnetic** (steel strings only) and **Fingerboard** (the slap clack);
- a preamp with a three-band EQ (sweepable mid), **Compression** and a soft output ceiling.
- **separate outputs**: each pickup can also go to its own stereo output, so mic and DI can be mixed on separate tracks.

The **Eco** engine is the Phase 0 waveguide.

### Playing it (MIDI, scientific pitch names)

| Input | What it does |
|---|---|
| E1 (28) … G4 (67) | Notes. **String Allocation** picks the string: Lowest Position, Prefer Open, or Stay in Position (follows your hand up the neck). Notes started together are double stops on separate strings. |
| Overlapping notes (legato) | Stay on the string. **Legato Style**: Slide (with winding squeak), Hammer / Pull (hammer-on going up, pull-off going down), or Auto (hammer/pull up to a whole tone, slide beyond). |
| C0 (12) Pizz · C#0 (13) Thumb · D0 (14) Slap · D#0 (15) Snap · E0 (16) Ghost · G0 (19) Arco · A0 (21) Spiccato · A#0 (22) Tremolo · B0 (23) or B-1 (11) Col legno | Keyswitches: choose the technique for the following notes. Also CC32 (nine bins) and program change 0–8, and the **Technique** parameter. |
| F0 (17) held | Scoop: the next notes start below and slide up into pitch (**Scoop Amount / Time**). |
| F6 (89), F#6 (90), G6 (91) | Body knocks: knuckle on the top, palm thump, fingertip on the ribs. |
| F#0 (18) held | Fall-off: notes released while it is held slide down before they stop (**Fall-Off Amount / Time**). |
| G#0 (20) held | Harmonics: notes started while it is held are played as natural (or artificial) harmonics. Also the **Harmonics** switch. |
| C6/C#6 (84/85) palm · D6/D#6 (86/87) fingers · E6 (88) heel | Hand slap on all strings (velocity = force). They also cancel pending Slap Groove slaps. |
| Velocity below **Ghost Velocity** | Pizz/thumb notes become ghost (dead) notes. |
| Mod wheel (CC1), channel aftertouch, poly aftertouch | Vibrato amount (delayed; **Vibrato Rate / Depth / Delay**). |
| CC11 (expression), CC2 (breath) | Arco: bow speed, i.e. dynamics, while notes play. |
| Pitch bend | ± **Pitch-Bend Range** semitones. |
| CC20 | String select: 0 = automatic, 1 = E, 2 = A, 3 = D, 4 = G, 5 = low B. |
| CC64 | Sustain: releases wait for the pedal. |
| CC74 | Pluck position for the next notes on that channel (higher = nearer the bridge, brighter). |
| CC120 / CC123 | All sound off / all notes off. |
| **MPE** on | Member channels carry per-note pitch bend (± **MPE Bend Range**), pressure (vibrato) and CC74. |
| **String by MIDI Channel** on | Channels 1–4 (2–5 with MPE) play strings E, A, D, G (5 / 6: the low B), for guitar-style controllers. |
| CLAP note expressions | Tuning (per-note bend), vibrato and pressure (vibrato amount), brightness (pluck position of the next note). |

**Slap Groove** adds hand slaps after each note, on the host tempo: Single (the off-beat; **Groove Swing** moves it towards the triplet), Double, Triplet, or Swing (a light grace slap, then the main one). Groove Rate sets the cell (1/2, 1/4, 1/8), plus slap velocity, timing spread, an accent on beats 2 and 4, and palm/fingers alternation. **Humanise** varies each note's pluck position, finger width, release, pull height, click stiffness and timing by a few percent, so repeated notes never sound identical.

**Arco** bows the strings: rosin friction against the physical string gives Helmholtz stick–slip motion, the Schelleng bow-force window, bow changes, slurs under one bow, spiccato, tremolo and col legno, and dynamics from CC11 (**Bow Position / Pressure / Attack**, **Rosin Noise**; [docs/design/arco.md](docs/design/arco.md)).

Twelve factory presets (rockabilly, psychobilly, swing, walking jazz, growl pizz, bluegrass, studio, ballad, arco, orchestral low C, dead-gut slap, five-string walking) are host programs 1–12. The editor has three pages: Play (with a live view of the strings and hands), Instrument and Mix.

The demo MIDI suite is in `resources/midi/demo/`. It is generated by `research/prototypes/make_demo_midi.py`, and `ssn_render_midi in.mid out.wav` renders a file offline.

## Download

Beta builds for Windows, macOS and Linux are on the [Releases](https://github.com/enkiclaude/standup-n-slap/releases) page. On a Mac, the easiest way is the installer package (`.pkg`). Each zip holds the plugins, the stand-alone app, the manual, the articulation map and demo MIDI files. See [INSTALL](docs/INSTALL.md) (the builds are not signed yet) and, if you are testing, the [beta-testing guide](docs/BETA_TESTING.md). Changes are listed in the [CHANGELOG](CHANGELOG.md).

Every CI run also attaches the same zips to its workflow run (Actions tab), labelled with the commit.

## Building

Requirements:
- CMake ≥ 3.25 and a C++20 compiler.
- Git. JUCE 9.0.7, clap-juce-extensions and Catch2 are fetched automatically.
- Linux only: `libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxext-dev libxi-dev libxrandr-dev libxinerama-dev libxcursor-dev libxcomposite-dev libgl1-mesa-dev`.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
# macOS universal: add -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build
ctest --test-dir build --output-on-failure
```

Plugins land in `build/source/plugin/StandupNSlap_artefacts/Release/{VST3,AU,CLAP}`.

To build only the DSP library, the tests and the offline renderer (fast, no JUCE):

```sh
cmake -S . -B build-dsp -DSSN_BUILD_PLUGIN=OFF && cmake --build build-dsp
./build-dsp/tools/ssn_render_demo demo.wav 48000 standard steel   # walking line
./build-dsp/tools/ssn_render_note e1.wav 28 0.9                    # one note + click metric
./build-dsp/tools/ssn_bench 48000                                  # CPU per string
```

## Licence

AGPL-3.0-only, see [LICENSE](LICENSE). Uses JUCE (AGPLv3), the VST3 SDK (MIT) and clap-juce-extensions (MIT). The editor embeds the Oswald and Playfair Display fonts under the SIL Open Font License ([resources/fonts](resources/fonts)).
