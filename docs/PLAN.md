# Standup-N-Slap — Development Plan

A physically modelled upright (double) bass instrument plugin in **VST3, AU and CLAP**. It is open source under **AGPLv3**. It specialises in jazz pizzicato and rockabilly and swing slap, including the percussive and noise layers that make a real upright convincing.

The evidence and sources behind every number in this plan are in [`RESEARCH.md`](RESEARCH.md).

---

## 1. Goals and non-goals

### Goals

1. Playable from an ordinary MIDI keyboard. Expressive with MPE or CLAP note expressions.
2. **Slap that sounds real.** Two things carry it:
   - The *pitched* pull-click, where the string springs back and hits the fingerboard.
   - The *unpitched* hand-slap clack.

   Both must vary naturally from hit to hit, and they must follow the note, string and action height.
3. **The noises that replace "fret noise".** An upright has no frets, so these are the things listeners notice:
   - fingerboard buzz and rattle;
   - left-hand stopping thumps;
   - ghost and dead notes;
   - slide squeak on the windings;
   - release clicks;
   - sympathetic ringing of open strings;
   - follow-through noise when the plucking finger comes to rest on the next string.
4. **Sound and feel of a real upright:**
   - the "missing fundamental" body response;
   - two-stage decay;
   - tension-modulation pitch glide ("growl");
   - gut, synthetic and steel string characters.
5. **Recording-chain realism.** A blend of microphone, bridge piezo, magnetic and fingerboard "slap" pickups, as used on real rockabilly records.
6. **CPU target:** less than 5 % of one modern core at 48 kHz for a typical 4-string slap line. Zero added latency in the default mode.

### Non-goals (v1)

- Orchestral arco realism. Arco was planned as phase 7, a stretch goal; a first version is in (below).
- Electric bass.
- A full sample library. Samples are used only as optional residual transients.
- A Standalone application. The formats are VST3, AU and CLAP only.
- An AAX build. Possible later, but it needs Avid SDK and PACE signing.

---

## 2. Technology stack (decisions)

| Area | Decision | Why |
|---|---|---|
| Language | C++20 | Real-time DSP, and the JUCE ecosystem |
| Framework | **JUCE 9.0.7** with plain CMake and FetchContent (CI and signing recipes follow the Pamplejuce template) | VST3 and AU come out of the box; pluginval, signing and notarisation are well documented |
| CLAP | `clap-juce-extensions` | JUCE still has no native CLAP. Pin to a version that works with our JUCE |
| VST3 SDK | Bundled through JUCE. The SDK is MIT-licensed since 3.8 | No GPL obligations from VST3 |
| Licence | **Decided: open source, AGPLv3** (`LICENSE`) | Matches JUCE's open-source licence; the VST3 SDK (MIT) and clap-juce-extensions (MIT) are compatible |
| DSP prototyping | Python (numpy/scipy/numba) notebooks in `research/` | Fast iteration on the physics before writing C++ |
| SIMD | `xsimd`, or JUCE `dsp::SIMDRegister` | Modal and FDTD banks are vectorisable |
| Tests | Catch2 unit tests, a golden-render regression harness, pluginval (strictness 10), `auval` | Real-time-safety checks and audio regressions |
| CI | GitHub Actions: macOS universal (arm64 + x86_64), Windows x64, Linux x64 | Signing and notarisation only on tagged releases |
| GUI | JUCE components with vector graphics (SVG assets). WebView UI considered later | Simple, resizable, HiDPI |

---

## 3. Sound engine architecture

The plugin models **one instrument with four (optionally five) physical strings**. It is not a polyphonic synth. MIDI notes are assigned to strings, so notes on the same string cut each other off, slides move along one string, and open strings ring sympathetically.

```
                        ┌───────────── Articulation / Performance Layer ─────────────┐
 MIDI / MPE / CLAP ───► │ keyswitches · string allocator · slap-pattern engine ·     │
                        │ slide/legato detector · humaniser (round-robin of params)  │
                        └──────────────┬──────────────────────────────┬──────────────┘
                                       │ excitation events            │ left-hand state
                                       ▼                              ▼
   ┌─────────────── Exciters ───────────────┐      ┌──── Left hand ────────────────┐
   │ Finger pluck (width, β, release time)  │      │ stopping point (pitch)         │
   │ Slap pull (vertical displacement)      │      │ glide / slide (moving barrier) │
   │ Hand slap (multi-string impact+mute)   │      │ ghost mute / harmonic touch    │
   │ Thumb / rest-stroke / hammer / pull-off│      │ release / lift noise           │
   └────────────────┬───────────────────────┘      └──────────────┬────────────────┘
                    ▼                                             ▼
   ┌───────────────────────── String Model ×4 (two polarisations) ──────────────────┐
   │ horizontal pol. (parallel to top, slow decay)                                 │
   │ vertical pol.   (perpendicular to board)  ──► FINGERBOARD COLLISION (action)  │
   │ stiffness (B), freq-dependent loss (gut/synthetic/steel), tension modulation  │
   └──────┬─────────────────────────┬──────────────────────────┬───────────────────┘
          │ bridge force            │ string velocity @ board   │ collision force
          ▼                         │                           │
   ┌───────────── Bridge ──────────┐│                           │
   │ admittance + coupling matrix  ││ ◄── sympathetic coupling of all strings
   │ bridge modes (300–900 Hz hump)││                           │
   └──────┬───────────────┬────────┘│                           │
          ▼               ▼         ▼                           ▼
   ┌── Body ──────┐  ┌ Piezo ┐ ┌ Magnetic ┐            ┌ Fingerboard / slap pickup ┐
   │ A0 64 Hz,    │  │ model │ │ pickup   │            │ HP 2–4 kHz, 4k/8k voicing  │
   │ B1/T1/C3,    │  └───┬───┘ └────┬─────┘            └────────────┬───────────────┘
   │ wolf coupler,│      │          │                               │
   │ HF IR tail   │      │          │                               │
   └──────┬───────┘      │          │                               │
          ▼              ▼          ▼                               ▼
   ┌──── Mic model (distance, proximity, angle, floor/endpin shelf, room) ─────────┐
   └────────────────────────────── Mixer / Blend ─► Amp/Preamp EQ ─► Output ───────┘
            (+ "Noise" bus: slide squeak, hand-slap clack residuals, finger noise)
```

### 3.1 String model — the central technical decision

Two cores are built behind one shared `IStringModel` interface. The choice between them is made by measurement in Phase 2, not up front.

**Core A — Modal string with lumped collision (default candidate)**
- **Modes:** N modes per polarisation, up to min(Nyquist, about 12 kHz). That is about 250 modes on E1 and about 120 on G2. They are updated in SIMD blocks.
- **Parameters:**
  - mode frequencies f_n = n f0 √(1+Bn²);
  - per-mode decay from the T60(f) material curve;
  - pluck and pickup positions as per-mode weights sin(nπx/L).
- **Collision:** a fingerboard barrier sampled at K points (K ≈ 8–24) between the stopping finger and the end of the board. Each point has a penalty force F = k[δ]₊^α that is projected onto the modes.
- **Integration:** a non-iterative energy-stable update, either Bhanuprakash/van Walstijn/Chatziioannou (DAFx-24) or an IEQ/SAV formulation (Bilbao et al., DAFx-24).
- **Precedent:** Issanchou et al. (modal plus obstacle, bass slap and pop); IK MODO BASS (modal).

**Core B — FDTD string with a distributed barrier (high-quality candidate)**
- **Scheme:** a stiff-string FDTD scheme on a grid of about 100–300 points, run 2× oversampled.
- **Fingerboard:** a distributed fingerboard barrier, with stability guaranteed by the IEQ/SAV scheme.
- **What it gives us:**
  - the rattle, multiple rebounds and pitched click emerge on their own;
  - Kirchhoff–Carrier tension modulation (pitch glide) comes for free.
- **References:** Ducceschi/Bilbao/Desvages ICA 2016 (a double-bass D string example); Bilbao et al. DAFx-24 real-time guitar.
- **Role:** used if the CPU cost is acceptable. Otherwise it becomes the "HQ / render" mode.

**Fallback / LOD (level of detail) — DWG**
- **Structure:** a two-polarisation digital waveguide with:
  - a Thiran fractional delay;
  - a dispersion allpass;
  - a loss filter.
- **Collision:** one lumped collision point (Rank & Kubin 1997). The click character comes from the transient layer (§3.4).
- **Role:** low-CPU mode for big sessions.

**Common features of every core:**
- **Two polarisations with distinct bridge admittance.** This produces the fast vertical decay and slow horizontal decay, a 0.1–1 cent detune and the resulting beating.
- **Tension modulation.** Pitch is raised by about Σ(mode energy). The default range is 0–30 cents, scaled by velocity.
- **String materials** as presets of parameters: tension, B, the T60(f) curve, collision stiffness and exponent, and winding noise.

  | | Gut | Synthetic | Steel |
  |---|---|---|---|
  | Tension | ≈ 150 N | ≈ 200 N | ≈ 300 N |
  | T60 | short, fast high-frequency loss | | long |
  | Click | soft "clack" | | sharp |

- **Stopping point.** The left hand is a moving termination, or a stiff contact in FDTD. Moving it continuously gives glissando with no frets.
- **Harmonic touch.** A light damper at a node: L/2, L/3, L/4, …

### 3.2 Exciters

| Exciter | Implementation | Key parameters |
|---|---|---|
| **Finger pluck** (jazz pizz) | A force or displacement profile applied over a raised-cosine width w (3–8 cm). Release ramp of 1–8 ms. Mainly the horizontal polarisation | position β (0.2–0.45), width, release time, angle (horizontal ↔ vertical mix), velocity→force |
| **Thumb** | A wider, softer, slower pluck | |
| **Rest-stroke follow-through** | After the pluck, a soft contact on the adjacent string: a short noise burst plus a temporary damping of that string | amount |
| **Slap pull / snap (Bartók)** | Initial vertical displacement past the action gap (1–3 cm), released over about 1 ms. The click comes from the collision model, so it is pitched and has rebounds | pull height, release sharpness, action |
| **Hand slap** | A distributed impact on all strings at once: a short force pulse driving them into the board, plus a left-hand mute. Body thump comes from the bridge/body path. Skin-on-wood noise comes from a small residual layer | palm/finger/heel timbre (3 variants), force, mute amount |
| **Left-hand hammer-on** | A stiff contact arriving at the stopping point with some velocity | force |
| **Left-hand pull-off** | A sideways pluck at the stopping point | |
| **Ghost / dead note** | A pluck while a soft damping contact sits along the string. The result decays in 30–80 ms with little pitch | mute pressure |

### 3.3 Body, bridge and radiation

- **Bridge:** a two-axis admittance, with a coupling matrix that mixes the polarisations and couples all strings (sympathetic resonance). It has 2–3 band-pass modes in the 300–900 Hz "honk" region.
- **Body:** a parallel modal bank.
  - Modes: A0 ≈ 64 Hz (Q 10–20), B1 ≈ 100 Hz, T1 ≈ 112–115 Hz, C3 ≈ 155 Hz, plus 4–8 fitted modes up to 400 Hz.
  - High-frequency tail: a short (≤ 100 ms) zero-latency partitioned convolution with a measured or designed body IR.
  - "Body" presets: a flat-back plywood rockabilly bass versus a carved round-back jazz bass.
- **Wolf coupler:** a resonator at 95–110 Hz, two-way coupled to the string. Exposed as a "Wolf" amount (0 = tamed).
- **Radiation:** a steep loss below A0, roughly −40 dB per octave, which reproduces the missing fundamental. The "Floor / end pin" control adds a low-shelf of up to +5 dB over 30–60 Hz.

### 3.4 Transient and residual layer (hybrid realism and safety net)

Some contact sounds are cheaper or more convincing as small recorded or designed residuals than as physics:
- skin-on-string squeak;
- hand-on-wood clack;
- rosin hiss later, for arco.

- **How they are played:** from a few kB of short (< 50 ms) round-robin grains, triggered by the performance layer. Every grain is filtered by the same body and pickup paths, so it sits inside the instrument.
- **Slide squeak** is procedural:
  - noise excites a resonant band-pass whose pulse rate = slide speed × winding density (windings per mm);
  - gain ∝ speed, scaled by winding type (roundwound loud, flatwound and gut quiet).
- **Grain source:** recorded in Phase 1's measurement session (§9), or designed procedurally if no bass is available.

### 3.5 Output and recording chain

These are four independent sources with a blend. Each can also go to its own output bus, for engineers who want to mix them separately.
1. **Mic:**
   - Inputs: the body radiation and a small share of direct string radiation.
   - Positions: bridge, f-hole, neck/shoulder, and a distance control from 10 cm to 1 m.
   - Response: proximity low-shelf, off-axis high-frequency roll-off, optional small room.
2. **Bridge piezo:**
   - Input: bridge force through the bridge modes.
   - Types: Underwood (bright, quacky), Full Circle (even), Realist (dark, woody).
3. **Magnetic:**
   - Input: string velocity at the end of the fingerboard.
   - Voiced like a Krivo or Gollihur pickup. Steel strings only; it is muted with a UI hint when gut is selected.
4. **Fingerboard / slap pickup:**
   - Input: the collision force plus board vibration.
   - Response: high-pass at 2–4 kHz, with a voicing switch of 4 kHz / 8 kHz (as on the K&K and Shadow systems).

**After the blend:** a preamp EQ (3-band with a sweepable mid), an optional "slap enhancer" compressor on the slap bus, and an output limiter.

---

## 4. Performance and MIDI layer

### 4.1 String allocation
- Each MIDI note is placed on a string, using the lowest-position heuristic by default. Options:
  - "prefer open strings";
  - "stay in position";
  - MPE channel = string;
  - CC-selected string.
- Notes on the same string are monophonic. A new note either re-stops the string (the old note is cut off by the left hand) or, if legato, slides to the new pitch.
- Open strings left undamped keep ringing and couple sympathetically.

### 4.2 Articulations

| Articulation | Triggered by |
|---|---|
| Pizz (finger), Thumb, Slap-note (pull), Snap (Bartók), Ghost/dead, Hammer/pull-off, Harmonic, Hand-slap only | Keyswitches (default C0–B0, below the playable range), CC32 / UACC-style selection, or program change |
| Hand-slap (percussive only) | A dedicated key range (e.g. C6–E6), with each key a different hand part (palm, fingers, heel) |
| Ghost notes | Velocity below a threshold (configurable) |
| Slide / legato | Overlapping notes within a time window. Also driven by MPE pitch bend |
| Scoops and fall-offs | Mod-wheel gesture or keyswitch. Scoop: 1–3 semitones, 50–150 ms |
| Vibrato | Delayed, rate 4.5–5.5 Hz, depth 10–25 cents. Driven by aftertouch or the mod wheel |

**Velocity is continuous.** It maps to pluck force, release sharpness and pull height. There are no velocity layers, because the model is continuous.

### 4.3 Slap Groove engine (key usability feature)
Many users will not want to program each slap by hand. Slap Groove adds slaps automatically around the notes they play:
- **Modes:** Off / Single / Double / Triplet / Swing-ornament.
- **Timing:** follows host tempo and the subdivision grid. Adds hand slaps after each played note, on the off-subdivision.
- **Feel:** swing %, slap velocity relative to the note, humanise (timing ±ms, timbre alternation palm ↔ fingers).
- **Accent:** an "Accent on 2 and 4" option for the backbeat.
- **Precedence:** explicit hand-slap keys always override the generator.

### 4.4 Humaniser
Each event gets small random variations in:
- pluck position β;
- finger width;
- release time;
- pull height;
- collision stiffness;
- timing.

Each variation is within ±2–5 %. This replaces sampled round-robins, so repeated notes never sound identical.

---

## 5. Parameters (v1 list)

| Group | Controls |
|---|---|
| **Instrument** | Strings (Gut / Synthetic / Steel), Body (Plywood Rockabilly / Carved Jazz / Hybrid), 4- or 5-string (low B / C extension), Tuning (A4 reference) |
| **Setup** | Action height (string-to-board gap, mm), String age (brightness / sustain), Wolf, Floor / end-pin coupling |
| **Right hand** | Pluck position, Finger width, Pluck angle (horizontal↔vertical), Attack softness, Follow-through |
| **Slap** | Pull height, Click brightness (collision stiffness), Rattle, Hand-slap level, Hand-slap tone, Slap Groove mode / swing / humanise |
| **Left hand** | Slide noise, Hammer noise, Release noise, Ghost mute threshold, Vibrato rate / depth / delay, Glide time |
| **Physics** | Pitch glide (tension modulation) amount, Inharmonicity trim, Polarisation detune, Sympathetic resonance |
| **Output** | Mic level / position / distance, Piezo level / type, Magnetic level, Slap pickup level / voicing, Room, Preamp EQ, Output |
| **Quality** | Engine (Eco DWG / Standard Modal / HQ FDTD), Oversampling |

**Preset bank (v1)** (`source/dsp/src/Presets.cpp`; descriptive names that do not refer to real artists or labels):
1. "Memphis Slap '54"
2. "Psychobilly Steel"
3. "Swing Slap Gut"
4. "Uptown Walking"
5. "Growl Pizz"
6. "Bluegrass Thump"
7. "Studio Piezo + Mic"
8. "Dark Ballad"

---

## 6. Repository layout

```
Standup-N-Slap/
├── CMakeLists.txt                 # fetches JUCE 9.0.7, clap-juce-extensions, Catch2
├── cmake/                         # JUCE / CLAP fetch, compiler flags
├── source/
│   ├── plugin/                    # PluginProcessor / PluginEditor (JUCE)
│   ├── dsp/                       # ssn_dsp: no JUCE types allowed
│   │   ├── strings/               # IStringModel, ModalString, FdtdString, DwgString
│   │   ├── collision/             # barrier, penalty/IEQ-SAV solvers
│   │   ├── exciters/              # pluck, slap pull, hand slap, hammer, ghost
│   │   ├── body/                  # bridge, modal body, wolf, partitioned IR
│   │   ├── pickups/               # mic, piezo, magnetic, fingerboard
│   │   ├── noise/                 # slide squeak, residual grains
│   │   └── util/                  # SIMD, smoothing, denormals, oversampling
│   ├── performance/               # string allocator, keyswitches, slap groove, humaniser
│   └── ui/
├── resources/                     # body IRs, residual grains, presets, SVGs
├── tests/                         # Catch2: DSP unit tests, golden renders, RT-safety
├── tools/                         # offline renderers (ssn_render_demo)
├── research/                      # Python prototypes, analysis notebooks, measurement scripts
├── docs/                          # PLAN.md, RESEARCH.md, design notes
└── .github/workflows/             # build, test, pluginval, release
```

---

## 7. Phased roadmap

Each phase ends with a **listening review** and **acceptance criteria**.

### Phase 0 — Foundation (≈ 1 week) — **in progress**
- [x] Licence: AGPLv3. Plugin IDs: manufacturer `Snsl`, plugin `Ssb1`, CLAP ID `com.standupnslap.bass`.
- [x] CMake skeleton (JUCE 9.0.7 and clap-juce-extensions through FetchContent). Targets: VST3, AU and CLAP.
- [x] Framework-agnostic `ssn_dsp` library: a four-string `BassEngine`, a "lowest position" string allocator, and a waveguide string (the Eco core). The waveguide string uses a Jaffe–Smith tuned allpass, a T60-calibrated loss filter, a pluck-position comb and a soft-finger low-pass.
- [x] Catch2 tests:
  - tuning within ±1 cent from 41 to 392 Hz at 44.1, 48 and 96 kHz;
  - fundamental T60 within ±1.5 dB;
  - release damping;
  - stability at extreme parameter values;
  - same-string monophony.
- [x] pluginval at strictness 10 passes on the Linux VST3.
- [x] `ssn_render_demo` offline renderer for listening reviews.
- [x] GitHub Actions on Linux, macOS (universal) and Windows: build, run tests, pluginval, `auval`, render the demo, and upload the plugins.
- [ ] **Accept:** CI green on all three operating systems; the plugin loads in Reaper, Logic, Ableton and Bitwig (CLAP).

### Phase 1 — Research prototypes and reference data (≈ 2–3 weeks)
- **Python prototypes** of all three string cores:
  - DWG;
  - Modal + K-point collision;
  - FDTD + IEQ/SAV barrier.

  Each renders WAV for pizz, slap pull and hand slap on E1, A1, D2 and G2.
- **Reference corpus:**
  - Collect or record reference phrases, from the listening list and from our own recordings.
  - Analysis scripts that extract:
    - per-partial T60;
    - pitch glide;
    - click spectra and level;
    - the two-stage decay fit.
- **Measurement campaign** (§9), if an instrument is available.
- **Accept:** decision memo (`docs/design/string-core.md`) choosing the default core, based on blind listening scores and CPU estimates per sample.

### Phase 1 — status
- [x] Prototypes, evaluation and blind set (`research/`). Decision memo: [`docs/design/string-core.md`](design/string-core.md). Recommendation: hybrid string (FDTD vertical polarisation with the fingerboard barrier + modal horizontal polarisation); DWG as Eco.
- [x] User-supplied walking-bass recording analysed (`research/data/USER_SAMPLE_FINDINGS.md`). Adds a lossy stopping finger, a new default pluck position, a Synthetic preset, and release noise.
- [x] Freely licensed reference corpus (161 files: Philharmonia, VSCO-2, SSO, Sneakybass) and analysis toolkit (`research/analysis/`, 28 tests). Findings in `research/data/REFERENCE_FINDINGS.md`. No free slap recordings were reachable.
- [ ] User's blind listening ratings.

### Phase 2 — Core string engine in C++ (≈ 3–4 weeks)
- Port the chosen core(s) to C++ with SIMD, using real-time-safe memory (no allocation on the audio thread).
- Two polarisations, stiffness, frequency-dependent loss, tension modulation, string material presets.
- Finger pluck exciter; stopping point; legato slides.
- Unit tests:
  - tuning accuracy (±1 cent across the range, including with B > 0);
  - T60 against the target curves;
  - energy stability (no blow-ups across 10⁶ random parameter sets);
  - denormals.
- **Accept:**
  - jazz pizz phrases pass a blind A/B test against reference clips at ≥ 40 % "real" votes;
  - CPU below 1 % of a core per string at 48 kHz (Standard engine).

### Phase 2 — status
Implementation notes: [`docs/design/string-core.md` §7](design/string-core.md#7-phase-2-c-implementation).
- [x] `ssn_dsp` string cores (no JUCE types):
  - `ModalString` (horizontal polarisation);
  - `FdtdString` (vertical polarisation, stiff string with pointwise IEQ fingerboard barrier, 2× oversampled below 70 kHz);
  - `HybridString` (shared tension modulation; grid→modal level-of-detail hand-off once the string is clear of the board);
  - interim `BodyFilter` (body + neck/click path, step priming);
  - material presets Steel / Synthetic / Gut.
- [x] Engine: Eco (waveguide) / Standard (hybrid) switch; legato slides on the same string; release damping; velocity → 1.5–8 mm pull.
- [x] Plugin parameters: Engine, Strings, Pluck Position, Finger Width, Attack Softness, Pull Off Board, Action, Stopped-Note Damping, Legato Slide, Release Decay, Click Level, Tuning, Output (+ Eco Sustain/Brightness). pluginval strictness 10 passes.
- [x] Tests (21 cases):
  - tuning < 1 cent: modal < 0.05 c, FDTD < 0.55 c;
  - T60 ±1.5 dB;
  - slaps bounded;
  - fuzz of plucks, slides and palm forces;
  - hand-off error < −45 dB;
  - idle and exact zeros;
  - no heap allocation on the audio path.

  The fuzz covers 144 randomised runs, not 10⁶. A long soak run followed in Phase 3 (`ssn_soak`).
- [x] Cross-check against the Python prototype hybrid (`research/prototypes/crosscheck_cpp.py`, report `research/data/CPP_CROSSCHECK.txt`):
  - pizz spectra within 0.1–0.6 dB;
  - slap spectra within 3.8 dB;
  - rebound counts and click levels agree.
- [x] CPU (`ssn_bench`, `research/data/CPP_BENCH_48k.txt`): ≤ 0.75 % of a core per string for a 2 s note at 48 kHz. Attack phase (grid only): 0.7–2.5 %. **Accepted.**
- [ ] Blind A/B of jazz pizz phrases against reference clips (needs the user's ratings).

### Phase 3 — Fingerboard collision and slap (≈ 3–4 weeks) ← the defining feature
- Distributed fingerboard barrier with action height as a parameter.
- Slap-pull and snap exciters. Pitched clicks emerge from the model; verify that the rebound count and decay match the references.
- Hand-slap exciter: multi-string impact, mute, three hand-part timbres.
- Fingerboard buzz and rattle on hard attacks.
- Fingerboard pickup output, used to audit click spectra.
- **Accept:**
  - click energy peaks in the 2–10 kHz region and tracks the note's pitch;
  - level is −6 to −15 dB RMS relative to the note, adjustable;
  - stable at the extremes: zero action with maximum pull;
  - slap phrases score ≥ 40 % "real" in blind A/B against Bill Black / Lee Rocker-style references.

### Phase 3 — status
Implementation notes: [`docs/design/string-core.md` §8](design/string-core.md#8-phase-3-slap-snap-and-hand-slap).
- [x] Exciters (`ssn/Exciters.h`): Pizz, Thumb, Slap pull, Snap, Ghost. Velocity drives amplitude, width and release; hard pizz pulls slightly off the board, so it buzzes.
- [x] Hand slap: palm / fingers / heel. Each is a half-sine push on all four strings, then a mute, plus a procedural skin-on-wood clack and thump.
- [x] Board contact loss (wood damping while touching), fitted to the corpus snap statistics.
- [x] Click path: neck resonances tilted towards 2–10 kHz, calibrated level, and a smooth click ceiling for headroom.
- [x] Fingerboard pickup stem (`BassEngine::render` third argument; `ssn_render_note` writes `*.fb.wav`).
- [x] Minimal performance layer:
  - keyswitches C0–E0 (MIDI 12–16);
  - hand-slap keys C6–E6 (MIDI 84–88);
  - ghost-velocity threshold;
  - Technique parameter.

  The full layer (CC selection, Slap Groove, humaniser) came in Phase 5.
- [x] Plugin parameters: Technique, Slap Pull Height, Click Brightness, Hand-Slap Level, Hand-Slap Mute, Ghost Velocity. Action now goes down to 0. pluginval strictness 10 passes.
- [x] Acceptance tests (`tests/test_Slap.cpp`; 28 test cases in total):
  - **Click band:** click energy peaks between 2 and 10 kHz.
  - **Click level:** slap click −7.6 … −8.8 dB re note peak (target −6 … −15), adjustable with Click Level, peaks < 0 dBFS at velocity 0.8.
  - **Pitch tracking:** the second impact comes 0.5–0.75 periods after the first on every string and sample rate.
  - **Snap rebounds:** 2–5 impacts within 20 dB, the last 15–50 ms in (corpus: 2–3 in about 28 ms).
  - **Extremes:** zero action, maximum pull, stiffness × 0.25 … × 4, all materials: finite, bounded, penetration < 2 mm.
  - **Hand slap:** touches all four strings and mutes the held note by more than 30 dB.
  - **Articulation layer:** keyswitches and ghost notes behave as specified.
- [x] Soak run (`ssn_soak`, `research/data/SOAK_phase3.txt`): 2000 random parameter sets × 6 changes each (12 000 configurations), 44.1–96 kHz, 258 M samples (≈ 1.5 h of audio). **0 failures.** The worst peak was 4.7 FS, with click and clack levels at × 4.
- [ ] Snap is not hotter than slap in the model (both about −8 … −10 dB). Measured snaps reach −2.5 dB [§7.3]; real slap data is needed to settle this.
- [ ] Blind A/B of slap phrases against Bill Black / Lee Rocker-style references (needs the user's ratings).

### Phase 4 — Body, bridge, sympathetic strings, pickups (≈ 2–3 weeks)
- Bridge admittance and coupling matrix; sympathetic resonance.
- Modal body (A0, B1, T1, C3 plus fitted modes), wolf coupler, high-frequency IR tail.
- Radiation curve with missing-fundamental behaviour; floor / end-pin shelf.
- Mic, piezo (three types), magnetic and fingerboard pickup models; blend; preamp EQ.
- **Accept:**
  - spectral envelope within ±3 dB of the measured or reference long-term average spectrum (LTAS) from 40 Hz to 5 kHz;
  - pickup types are clearly told apart in an ABX test.

### Phase 4 — status
Implementation notes: [`docs/design/body-pickups.md`](design/body-pickups.md).
- [x] Modal body (`ssn/BodyModel.h`): A0, CBR, B1−, B1+, T1, C3 plus three fitted low modes, a bridge hill, and 32 dense high-frequency modes (in place of the convolution tail).
- [x] Radiation high-pass (missing fundamental) and a Floor Coupling shelf.
- [x] **Accept: LTAS within ±3 dB from 40 Hz to 5 kHz.** Against the 124 corpus pizz notes the error is 1.3–1.5 dB RMS, worst band 2.7–2.8 dB, at 44.1, 48 and 96 kHz (`research/data/LTAS_phase4.txt`). Getting there took a brighter finger release (3 → 1.2 ms) and the measured steel high-frequency loss.
- [x] Sympathetic resonance of the silent open strings (`ssn/Sympathetic.h`); hand mutes and all notes off silence it.
- [x] Pickups (`ssn/Pickups.h`): Mic, Piezo (Bridge Foot / Bridge Wing / Adjuster), Magnetic (scaled by string material), Fingerboard. Each has a blend level; all are calibrated to the mic's mean level within ±2.5 dB.
- [x] Preamp (`ssn/Preamp.h`): 3-band EQ with a sweepable mid, a Compression (leveller) control, and a soft output ceiling.
- [x] Gain staging: pizz at velocity 0.8 peaks at −17 … −26 dBFS and slaps stay below 0 dBFS, at 44.1, 48 and 96 kHz.
- [x] Plugin parameters (version hint 4): Floor Coupling, Sympathetic Strings, Mic, Piezo, Piezo Type, Magnetic and Fingerboard levels, EQ Low/Mid/Mid Frequency/High, Compression. pluginval strictness 10 passes.
- [x] Pickups are spectrally distinct: 3.6–10.9 dB RMS (1/3 octave) between every pair. **The ABX listening test is the user's to run** (`research/renders/phase4/abx_*`).
- [ ] Two-way bridge coupling between sounding strings, and the wolf coupler. They need body feedback into the strings' bridge end; deferred.
- [ ] Mic positions and distance, body presets (plywood vs carved), and separate output buses per pickup. Deferred to Phase 6, together with the UI. *(Phase 6: mic placement and body construction done; separate pickup buses still open.)*
- [ ] Snap is still not hotter than slap (−6.5 … −11 vs −6.7 … −10 dB re note).

### Phase 5 — Performance layer (≈ 2–3 weeks)
- String allocator, keyswitches and CC selection, ghost-note threshold.
- Slides with procedural winding squeak; scoops and fall-offs; vibrato.
- Hammer-ons, pull-offs, release noises, rest-stroke follow-through.
- Slap Groove engine, synced to the host transport.
- Humaniser.
- MPE support (JUCE MPE) and CLAP note expressions.
- **Accept:** a scripted demo MIDI suite (walking bass, rockabilly single/double/triplet, ballad with slides) plays correctly in three DAWs. Sample-accurate timing is verified by offline render diffs.

**Status (Phase 5).** Design: `docs/design/performance.md`.
- [x] `ssn::Performer` (framework-free):
  - MIDI / MPE / CLAP-note-expression mapping;
  - its own absolute-sample scheduler;
  - the plugin feeds it the MIDI buffer, CLAP note expressions and the host play-head.
- [x] String allocation:
  - Lowest Position, Prefer Open, Stay in Position (hand-position tracking);
  - a 30 ms chord window for double stops;
  - a legato reach of 5 semitones (overlapping notes stay on their string);
  - CC20 string select and String by MIDI Channel.
- [x] Articulations: keyswitches, CC32, program change, ghost threshold.
- [x] Pitch expression, per sample: pitch bend (range parameter), MPE per-note bend (range 48), delayed vibrato (rate, depth, delay; from mod wheel, channel/poly aftertouch, MPE pressure, CLAP vibrato/pressure), scoops (F0 held), fall-offs (F#0 held).
- [x] Legato styles: Slide, Hammer / Pull, Auto. Hammer-ons and pull-offs are small plucks near the stop, with tap noises.
- [x] Hand noises (`ssn/HandNoise.h`), calibrated against RESEARCH §2.4:
  - winding squeak (speed and material dependent);
  - finger-lift release noise;
  - rest-stroke follow-through, which damps the next lower string.
- [x] Slap Groove: Single / Double / Triplet / Swing on the host tempo; Groove Rate, Swing, Slap Velocity, Timing Spread, accent on 2 and 4, palm/fingers alternation. The next note and explicit slap keys cancel pending slaps.
- [x] Humaniser: seeded and repeatable. ±5 % × amount on pluck position, width, release, pull, collision stiffness and vibrato rate; 0–6 ms late timing, with note-offs shifted the same.
- [x] Plugin parameters (version hint 5): 25 performance controls. `supportsMPE`, CLAP `supportsNoteExpressions` and `handleDirectEvent`.
- [x] Sample-accurate timing: output is bit-identical at block sizes 1, 7, 64, 512 and random, both in the unit test and in `SSN_CHECK_BLOCKS=1 ssn_render_midi` on the demo suite.
- [x] Demo MIDI suite (`resources/midi/demo/`, generated by `research/prototypes/make_demo_midi.py`): walking, rockabilly notes-only (for Slap Groove) and with explicit slaps, ballad (slides, scoop, vibrato, bend, fall-off), techniques tour, MPE. Offline tool: `ssn_render_midi`.
- [x] Checks: 44 test cases pass; pluginval strictness 10 passes; soak (2000 sets × 6 changes, 258.7 M samples, Phase 5 features randomised) has 0 failures, worst peak 0.22 of the allowed.
- [x] CPU (`research/data/CPP_BENCH_48k.txt`): full vibrato on every sounding string adds about 1 % of a core (the 64-sample re-configuration). On this container a pizz line costs 5.6 % without vibrato and 6.5 % with it; the slap line costs 5.5 %. This host is about 30 % slower than the Phase 4 one (silent engine 0.46 vs 0.33 %). The < 5 % Phase 6 target needs a cheaper vibrato path (modal-only re-tune) or re-measuring on a desktop CPU. *(Met in Phase 6: see below.)*
- [ ] **Playing the suite in three DAWs (VST3 / AU / CLAP) is the user's to do.** It is not possible from the build machine.
- [ ] Not done yet: harmonics, "hand-slap only" articulation, a mod-wheel scoop gesture (scoops are on a held key), and groove that follows tempo ramps within a beat.

### Phase 6 — UI, presets, polish (≈ 2–3 weeks)
- Resizable vector UI with three pages:
  - **Play:** the main controls plus a visual bass that shows string vibration and the slap hand.
  - **Instrument / Setup.**
  - **Mix / Pickups.**
- Preset bank (§5). Factory presets are covered by golden-render tests.
- Engine level-of-detail switch; CPU meter; oversampling choice.
- Documentation: user manual, articulation map PDF.
- **Accept:**
  - beta testers (bassists in jazz and rockabilly) rate realism and playability;
  - no pluginval or auval failures;
  - CPU target met (< 5 % of one core in a typical slap line, Standard engine).

**Status:**
- [x] **CPU** (`research/data/CPP_BENCH_48k.txt`; same container as the Phase 5 numbers, which runs about 30 % slower than the Phase 4 host):

  | Case | Phase 5 | Phase 6 |
  |---|---|---|
  | slap line | 5.5–5.8 % | 4.1–4.5 % |
  | pizz line | 5.6 % | 4.0–4.3 % |
  | pizz line, full vibrato | 6.5–7.0 % | 4.4–4.6 % |
  | silent engine, all features | 1.07 % | 0.66–0.70 % |

  Callgrind: 1385 M → 709 M instructions for the vibrato pizz line. Changes:
  - **Cheap retune for expression** (see `docs/design/performance.md`), which also fixes a vibrato energy loss (regridding on every upward bend).
  - **Vectorised body:** a structure-of-arrays biquad bank, with 42 mode filters in one loop.
  - **Vectorised sympathetic strings:** a structure-of-arrays bank of 48 resonators.
  - **AVX2/FMA clones** of the modal string tick (x86-64 Linux).
  - **Faster hand-off:** muted strings (hand slaps, releases, ghosts) leave the grid after 0.04 s instead of 0.15 s.

  Checks:
  - Demo renders: LTAS within 0.2 dB of Phase 5. Vibrato tails ring up to 5 dB longer, because the energy loss is gone.
  - Bit-identical output across block sizes.
  - 2000-set soak (`research/data/SOAK_phase6.txt`): 258 M samples, 0 failures. The worst peak is 0.34 of the allowed (Phase 5: 0.22), because vibrato notes no longer lose energy.
  - pluginval at strictness 10.
- [x] **Presets, body construction, mic placement:**
  - **Parameter registry** `ssn/Parameters.h`, framework-free: the plugin builds its parameters from it, and tests and tools apply presets through the same mapping. A script checked that the 58 released parameters keep their IDs, version hints, names, ranges, skews, steps and defaults.
  - **New parameters (version 6):** Body (Carved / Hybrid / Plywood), Mic Position, Mic Distance.
  - **Toggles** are now two-entry choices ("Off" / "On"; same values and host mapping). `AudioParameterBool` failed pluginval's state-restoration test on some seeds.
  - **Factory presets** (`ssn/Presets.h`) are host programs 1–8 (0 = Init), level-matched to −25.7 … −29.0 dB RMS on their test phrases (the sparse ballad phrase −35.7 dB, with peaks matching the pizz presets). Golden-render tests (`tests/test_Presets.cpp`, `tests/golden/presets.txt`) compare level, peak and octave bands. A Debug (-O0) build lands within 0.14 dB of the Release golden values; the tolerance is 0.75 dB (2 dB for the top octave). Every pair of presets differs by > 1 dB RMS across the bands.
  - **Body variants and mic model:** `docs/design/body-pickups.md` §2. Both are estimates; no measured plywood-versus-carved data was found.
  - **Renderer:** `ssn_render_midi` takes `SSN_PRESET` and `SSN_SET=id=value,…`.
  - **pluginval:** strictness 10 passes with seeds 1–6.
- [x] **UI** (`source/plugin/ui/`): a vector editor drawn in code (no bitmaps), designed at 1000 × 620 and scaled as a whole from 700 to 2000 px wide with a fixed aspect ratio.
  - **Header:** preset menu with previous / next, the three page tabs, the Engine (quality / level-of-detail) switch and a smoothed CPU meter (`AudioProcessLoadMeasurer`).
  - **Play:** a visual bass, with string vibration from per-string levels, a finger dot at the stopped position, the right-hand line at Pluck Position and a palm flash on hand slaps. Next to it are Right hand, Slap, Slap groove and Vibrato.
  - **Instrument:** Instrument, Left hand, MIDI and Eco engine.
  - **Mix:** the bass with the mic placement (position and distance), plus Microphone, Pickups and Preamp.
  - The controls are built from the parameter registry: knob, menu or toggle by kind, with unit-aware text in and out (ms, cm, dB, Off, Hz / kHz, cents, Bridge / F-hole / Neck). The plugin remembers the last page.
  - **Visual taps:** the engine publishes per-string levels, pitch offsets and a hand-slap counter after each block, through atomics read by the editor's timers. They are not in the signal path.
  - **Checks:** pluginval at strictness 10 passes, including the editor tests, under Xvfb. `ssn_ui_snapshot` (CMake option `SSN_BUILD_UI_SNAPSHOT`) hosts the built VST3, plays notes while the editor is open and saves screenshots.
  - Not done: an oversampling choice. The Engine switch (Eco / Standard) is the quality control, and the FDTD grid already runs at its stability limit.
- [x] **Documentation:** a user manual (`docs/MANUAL.md`: every control by page, MIDI map, techniques, tips, limitations), and a one-page articulation map (`docs/articulation-map.pdf`, generated by `tools/make_articulation_map.py`).
- [ ] **Acceptance, for the user:** beta testers (jazz and rockabilly bassists), DAW checks of VST3 / AU / CLAP. pluginval passes on Linux, and CI runs auval on macOS.

### Phase 7 — Stretch goals (post-v1)
- [x] **Arco** (`docs/design/arco.md`): a rosin-friction bow (hyperbolic curve, implicit stick–slip solution with Friedlander hysteresis) on the modal horizontal polarisation.
  - Bow force is a fraction of Schelleng's limit, from the string's impedance, the bow speed and β. The contact point follows the stop towards the bridge.
  - Constant-acceleration attacks. While the bow touches the string, a contact loss stands in for the hair's compliance and for torsion [est].
  - Down/up strokes, slurs under one bow, bow changes, CC11/CC2 bow speed, keyswitch G0, a Bow panel and the bow drawn on the bass, and the *Arco Section* preset.
  - Measured: Helmholtz motion for Bow Pressure 0.5–1.0 on every string and material; attacks settle in 0.25 s typically and 0.75 s at worst (the open E and A at ff). Four bowed strings take 2.3 % of one core.
  - Then: **Spiccato** (short bounced stroke, the string rings on), **Tremolo** (bow changes at Tremolo Rate, slurs keep it going) and **Col legno battuto** (the stick strikes at the contact point, 10–15 dB below a pizz); keyswitches A0–B0, program change 6–8, nine CC32 bins.
  - Then: **Eco-engine bowing** (waveguide bowed string with the same friction solver; in tune, about half the notes settle into clean Helmholtz motion, the rest into 2–3 slips per period).
  - Not done: torsional modes and a thermal friction model, sul ponticello / sul tasto presets, ricochet, col legno tratto. Tremolo on the low strings is grainy (the attacks are slow there).
- [x] **Harmonics** (`docs/design/harmonics.md`): a light left-hand touch as a point damper on both polarisations (modal: σ_m from the mode shape under the finger; FDTD: centred local loss). Natural harmonics of the open strings (partials 2–6 and 8), artificial harmonics an octave above a stopped note, plucked (the finger leaves after 0.3 s) and bowed (the finger stays). G#0 held or the Harmonics switch.
- Sul ponticello / sul tasto presets.
- Neural residual generator (RTNeural) for skin and wood noises.
- Parameter fitting from recordings ("make it sound like this bass"), using differentiable versions of the model.
- [x] **String Age** (common in comparable physical models): scales the HF decay corner, the sustain and the polarisation split of the material (both engines).
- [x] **Five strings:** a low B (B0) as string index 4, so the usual strings keep their indices, channels and CC20 values; allocation follows pitch order (`kStringsHighToLow`); the sympathetic bank leaves the B out when it is not fitted; col legno also on B-1.
- [x] **Body knocks** (from comparable instruments' feature lists): F6–G6 knock on the body (knuckle, palm, fingertip) with a half-sine force into the body model and band-passed contact noise.
- [x] **Low-C extension:** the E string continues past the nut (no fingerboard there) to C1; the machine's fingers stop it like a nut (no finger damping) and clack when they move. No legato across the nut. Off by default.
- AAX build.

### Release engineering (in parallel from Phase 4)
- macOS: Developer ID signing, hardened runtime, a `.pkg` installer, then `notarytool` and `stapler`.
- Windows: Azure Trusted Signing, plus an Inno Setup or WiX installer.
- Linux: a tarball with VST3, CLAP and Standalone.
- Versioning, changelog, crash-free telemetry: opt-in, none by default.

**Status:**
- [x] **Beta packaging:** version 0.9.0. CI packages a zip per platform on every push (`tools/package_release.sh`): plugins, the stand-alone app, HTML docs, the articulation map, the licence and demo MIDI. macOS bundles are ad-hoc signed. A macOS installer package (`tools/macos/make_pkg.sh`: one component per format, a choice for each, system-wide, not relocatable) is built and test-installed on the CI runner, where auval checks the installed AU. A `v*` tag builds everything and attaches the zips to the release: it creates a **draft** release if there is none, or fills in the one made on github.com (publishing a release for a new tag there creates the tag). Once the workflow is on the default branch, its **Run workflow** button with a version does the same without a tag.
- [x] Tester material: `docs/INSTALL.md`, `docs/BETA_TESTING.md`, a *Beta feedback* issue form, and `CHANGELOG.md`.
- [x] **Separate pickup outputs** (after the beta packaging): four optional stereo buses (Mic, Piezo, Magnetic, Fingerboard) beside the main blend, off by default. Each carries its pickup at unity, pre-preamp, through Output and the soft ceiling; the magnetic stem keeps its string-material sensitivity. Stems are computed only for enabled buses. `BassEngine::render` takes a `StemOutputs` set (`tests/test_Stems.cpp`: the main output is unchanged when stems are requested, each stem equals its pickup soloed through a flat preamp, gut is > 20 dB quieter on the magnetic stem, the Eco engine feeds only the mic stem).
- [ ] Developer ID signing and notarisation (macOS) and Authenticode signing (Windows) need accounts and certificates from the owner.

---

## 8. Quality, testing and real-time safety

- **Unit tests (Catch2):**
  - tuning;
  - inharmonicity;
  - decay fits;
  - collision energy balance (the discrete energy must be non-increasing when losses > 0);
  - parameter smoothing;
  - denormal flushing.
- **Golden renders:** every preset and demo MIDI file is rendered offline. Each render is compared against stored references with a tolerance on spectral distance and RMS, so CI flags unintended sound changes.
- **Real-time safety:**
  - no allocation, locks or system calls on the audio thread, enforced in debug builds by an allocation trap;
  - fuzz the parameter automation.
- **Validation:** pluginval at strictness 10 on every platform; `auval` on macOS; manual tests in Logic, Ableton, Reaper, Bitwig, Cubase, FL Studio and GarageBand.
- **Perceptual tests:**
  - **Blind A/B/X:** our renders against reference recordings, and against competitors (MODO BASS 2 Rockabilly, Ample Bass Upright, Session Bassist Upright).
  - A target of "indistinguishable or preferred" in ≥ 40 % of trials for slap by v1.
  - **Panel:** about 10 listeners, including at least 3 upright players.

---

## 9. Data strategy without a physical instrument

**Decision:** the team has no access to a real upright bass. The **[est]** values in RESEARCH.md are closed by these means instead, in order of preference:

1. **Published measurements.**
   - Read in full: Askenfelt ch. 15 (Rossing 2010), Askenfelt STL-QPSR 1982, Fleischer "Basses I/II", Brown 2004, Guettler et al. JASA 2008/2012, Ducceschi/Bilbao ICA 2016.
   - Put the numbers into `research/data/published_params.yaml`, with citations.
2. **Freely licensed isolated-note recordings,** used for analysis only. *Check every licence before use; nothing is shipped in the plugin.*
   - Candidates: University of Iowa Musical Instrument Samples (double bass arco/pizz), Philharmonia Orchestra sound samples (double bass pizz and Bartók pizz), and freesound.org CC0 slap and upright clips.
   - Analysis scripts in `research/analysis/` extract per-partial T60, inharmonicity B, pitch glide, two-stage decay, click spectra and long-term average spectrum (LTAS).
3. **Commercial reference recordings** (listening list, RESEARCH.md §7). Used only for blind A/B comparisons and LTAS matching. Never redistributed.
4. **Designed body IRs.** Synthesise the body from the modal table (A0, B1, T1, C3 plus fitted modes) and a noise-shaped, exponentially decaying dense tail above 400 Hz. Tune them by LTAS matching against items 2 and 3.
5. **Procedural transients.** Hand-slap clack, skin squeak and winding noise are synthesised procedurally (shaped noise plus resonators), not sampled. The fingerboard click comes from the collision model itself.
6. **Community measurement kit** (open-source advantage). Ship `research/measurement/` with sweep and impulse-capture scripts and a protocol, so bassists can contribute body IRs and slap recordings under CC0 or CC-BY. The protocol is the one originally planned:
   - bridge excitation by impact hammer or shaker in two directions, with the strings damped and mics at the bridge, the f-hole and the neck;
   - single-note decays at three velocities;
   - isolated pull-clicks, hand slaps and snaps at several action heights;
   - slides, hammer-ons and releases;
   - a wolf-tone scan.

### Original measurement plan (kept for contributors)

These recordings would close the gaps marked **[est]** in RESEARCH.md and supply body IRs and residual grains.

1. **Body impulse responses.**
   - Excite the bridge with an impact hammer, or with a small shaker driven by sine sweeps.
   - Two directions: perpendicular to the top, and in-plane.
   - Strings damped.
   - Mics: 30 cm in front of the bridge, at the f-hole, and at the neck. Also an accelerometer on the bridge.
   - With the end pin on a wooden stage floor and decoupled.
   - Two basses if possible: a plywood rockabilly bass and a carved jazz bass.
2. **String decays.**
   - Single pizz notes on every string at 3 velocities, gut and steel.
   - Close mic plus an accelerometer on the bridge.
   - Extract per-partial T60, the two-stage decay, pitch glide and inharmonicity B.
3. **Slap events.**
   - Isolated pull-clicks, hand slaps (palm, fingers, heel), snaps and ghost notes.
   - Each at 3 action heights (adjustable bridge wheels), gut and steel.
   - Through a fingerboard contact pickup and a mic.
   - Extract click spectra, durations, rebound counts and levels.
4. **Noises.** Slides (slow, fast) on roundwound, flatwound and gut strings; hammer-ons; releases; follow-through.
5. **Wolf.** Locate the wolf frequency with a slow bowed or plucked chromatic scan.

Scripts for capture (sweep generation, deconvolution) and analysis go in `research/measurement/`.

---

## 10. Risks and mitigations

| Risk | Likelihood | Impact | Mitigation |
|---|---|---|---|
| Collision solver too CPU-heavy in real time | Medium | High | Three engine levels (DWG, Modal, FDTD); K-point lumped barrier; render-time HQ |
| Collision instability at extreme settings | Medium | High | Energy-stable non-iterative schemes (IEQ/SAV); parameter clamps; fuzz tests |
| Slap click sounds "synthetic" | Medium | High | Residual grain layer (§3.4) as a fallback; measurement-driven tuning; early listening tests in Phase 1 |
| Low notes sound weak because of the realistic missing fundamental | High | Medium | "Floor / end pin" and "Fundamental restore" controls; pickup blend (piezo/magnetic carry the fundamental) |
| JUCE licence or price changes | Low | Medium | Decide the licence in Phase 0; keep the DSP framework-agnostic (no JUCE types in `dsp/`) |
| CLAP wrapper incompatible with the JUCE version | Medium | Low | Pin versions; CLAP is optional for v1 |
| No access to a real bass for measurements (**confirmed**) | Certain | Medium | §9 data strategy: published data, freely licensed recordings, designed IRs, procedural transients, community measurement kit |
| Trademark or likeness issues in preset names | Low | Medium | Use generic names; describe styles, not artists, in shipped presets |

---

## 11. Immediate next steps

Phases 1–6 and most of Phase 7 are done (see the run notes in `docs/design/run-notes-2026-12.md`). Next:

1. Owner tasks: merge the branch to `main`, tag v0.9.x, publish the beta (the release workflow builds the installers from a tag). Check the AU with `auval` and the CLAP in Bitwig and Reaper on a Mac.
2. Listening feedback from beta testers on arco, harmonics and the body knocks (BETA_TESTING.md).
3. Five-string: listening checks on the low B (tension and inharmonicity are estimates).
4. Eco bowing: a cleaner Helmholtz regime on the notes that double-slip (a bow-width model, or friction on a few waveguide taps).
5. AAX (needs the AAX SDK and a PACE signing account: owner decision).
