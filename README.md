# Standup-N-Slap

An open-source, physically modelled upright (double) bass instrument plugin in **VST3, AU and CLAP**. It is built for jazz pizzicato and rockabilly/swing slap, including:

- the pitched fingerboard click;
- the hand-slap clack;
- fingerboard buzz, slides, ghost notes;
- the rest of the upright's percussive vocabulary.

- [Development plan](docs/PLAN.md)
- [Research summary & sources](docs/RESEARCH.md)

**Status:** Phase 2 (core string engine). The **Standard** engine is a physical hybrid string on each of the four strings:

- the vertical polarisation is a finite-difference string that can hit a distributed fingerboard;
- the horizontal polarisation is modal;
- the two share tension modulation (pitch glide);
- it has Steel, Synthetic and Gut presets, legato slides and an interim body model.

The **Eco** engine is the Phase 0 waveguide. Slap and snap exciters, the hand slap, the full body and the pickups arrive in Phases 3–4.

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
