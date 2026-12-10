# Standup-N-Slap

An open-source, physically modelled upright (double) bass instrument plugin in **VST3, AU and CLAP**. It is built for jazz pizzicato and rockabilly/swing slap, including:

- the pitched fingerboard click;
- the hand-slap clack;
- fingerboard buzz, slides, ghost notes;
- the rest of the upright's percussive vocabulary.

- [Development plan](docs/PLAN.md)
- [Research summary & sources](docs/RESEARCH.md)

**Status:** Phase 4 (body, sympathetic strings, pickups) done; Phase 5 (performance layer) next. The **Standard** engine is a physical hybrid string on each of the four strings:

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

The **Eco** engine is the Phase 0 waveguide.

### Playing it (MIDI, scientific pitch names)

| Keys | What they do |
|---|---|
| E1 (28) … G4 (67) | Notes. Each goes to the lowest-position string; notes on the same string slide when legato. |
| C0 (12) Pizz · C#0 (13) Thumb · D0 (14) Slap · D#0 (15) Snap · E0 (16) Ghost | Keyswitches: choose the technique for the following notes. The **Technique** parameter does the same. |
| C6/C#6 (84/85) palm · D6/D#6 (86/87) fingers · E6 (88) heel | Hand slap on all strings (velocity = force). |
| Velocity below **Ghost Velocity** | Pizz/thumb notes become ghost (dead) notes. |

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

AGPL-3.0-only, see [LICENSE](LICENSE). Uses JUCE (AGPLv3), the VST3 SDK (MIT) and clap-juce-extensions (MIT).
