# Body, sympathetic strings, pickups and preamp (Phase 4)

This note covers what sits after the strings: what the body does with the bridge force, how the
silent strings ring along, the pickups and the preamp. The strings are in
[string-core.md](string-core.md).

Code: `source/dsp/include/ssn/{BodyModel,Sympathetic,Pickups,Preamp}.h`,
`source/dsp/src/BodyModel.cpp`, wired together in `BassEngine::render`.

## 1. Signal flow

```
strings ──bridge force──┬──► sympathetic strings ──┐
   │                    │                          ▼
   │                    └──────────────► (+) bridge force ──► body modes ─► radiation ─► floor ─┐
   │                                          │                                     mic placement ├► Mic
   ├──contact force──► neck modes ─► click ceiling ────────────────────────────────────────────┤
   │                                          │                                hand-slap clack ┘
   │                                          ├──► Piezo (Bridge Foot / Bridge Wing / Adjuster)
   ├──string velocity at 0.2 m ──────────────────► Magnetic (× material sensitivity)
   └──contact force + bridge force ───────────────► Fingerboard
                                                          │
                       Mic · Piezo · Magnetic · Fingerboard levels ─► blend ─► EQ ─► compression ─► output gain ─► soft ceiling
```

Every block is a handful of biquads or one-pole resonators per sample; nothing allocates after
`prepare`, and every parameter change only recomputes coefficients.

## 2. Body and radiation (`BodyModel`)

**Structure.** The bridge force drives, in parallel:

- nine low modes: A0 (Helmholtz air mode, 66 Hz), CBR (82 Hz), B1− (101 Hz), B1+ (117 Hz),
  T1 (150 Hz), C3 (196 Hz) and three fitted modes at 252, 318 and 395 Hz. The frequencies are
  [est] inside the published ranges (Askenfelt 1982; Brown 2004; RESEARCH.md §3);
- a broad "bridge hill" at 480 Hz;
- 32 dense modes from 0.42 to 6.8 kHz: log-spaced with a fixed ±3 % jitter, Q 9–16, alternating
  sign (so they leave anti-resonances between them). This replaces the planned convolution
  tail. It costs ~32 biquads, has no latency, and works at any sample rate (modes above 0.45 fs
  are dropped, not folded).

Then a 4th-order radiation high-pass at 73 Hz. Together with A0 this gives the **missing
fundamental**: on E1 the fundamental sits 8–25 dB under the strongest partial; on A1 it stays
strong (A0 support). Both are as in the corpus (REFERENCE_FINDINGS.md). Last comes the **floor /
end-pin** low shelf at 120 Hz (Floor Coupling, −6 … +9 dB).

**Fit.** The mode gains were fitted, not guessed:

1. `research/prototypes/ltas_fit.py` renders every analysed corpus pizz note in the four-string
   range (124 notes; velocity from the dynamic marking) with the engine. It computes the
   1/3-octave LTAS exactly as the corpus analysis does and compares the averages.
2. `research/prototypes/body_fit.py` estimates the bridge-drive LTAS (render minus the known body
   response) and fits the body gains by least squares. It uses the same RBJ designs as
   `ssn::Biquad`, so the numbers paste straight into `BodyModel.h`.
3. Two bands came out a little over 3 dB in real renders. Those were trimmed by hand, re-checked
   with `ltas_fit.py`.

**Results** (`research/data/LTAS_phase4.txt`). Steel, default settings, mic:

| fs | 40 Hz–5 kHz rms | max | attack centroid (ours / corpus) |
|---|---|---|---|
| 44.1 kHz | 1.33 dB | 2.67 dB | 622 / 711 Hz |
| 48 kHz | 1.37 dB | 2.69 dB | 609 / 711 Hz |
| 96 kHz | 1.46 dB | 2.79 dB | 635 / 711 Hz |

All within the ±3 dB acceptance. Two things had to change to get there:

- **Too dark.** The pizz attack was half as bright as the recordings (attack centroid 335 Hz vs
  711 Hz), and no body gain could fix that without absurd boosts. The finger release default
  went from 3 ms to **1.2 ms** (still a soft, fleshy release). The steel loss curve moved to the
  measured high-frequency decay: T60(f) = 6 / (1 + (f/450)^1.15) s, giving ≈ 1.7 s at 1 kHz and
  0.6 s at 3 kHz (corpus 1.3 s and 0.68 s; RESEARCH's estimate was 2–5× too lossy).
- **The high-frequency gain rises steeply** (×15 from 0.5 to 4 kHz). The source of a pizz is dark
  and the corpus spectrum is flat-ish to 5 kHz. Physically this is plate radiation efficiency
  rising towards coincidence. It also passes part of a slap impact through the bridge (§6).

Caveat: the corpus is orchestral or quiet steel-strung playing through unknown microphones and
rooms. Above ~2 kHz part of its level is noise and reverb. The fit is "a miked steel-strung bass
as found in sample libraries", not one specific instrument. Gut and Synthetic keep their much
steeper string losses and come out far darker. That is intended, but there is no gut recording
to check it against.

**Analysis note.** The LTAS uses a fixed 16384-point FFT, so its time weighting depends on the
sample rate. At 96 kHz the attack weighs more, and the same audio read 4–6 dB brighter at 1 kHz.
`ltas_fit.py` therefore resamples renders to 48 kHz first. The audio itself is identical across
rates (partial amplitudes match within 0.1 dB).

### Body variants (Phase 6, `BodyModel::setConstruction`)

The Body parameter selects Carved (0, the corpus fit), Hybrid (0.5: carved top, laminated back
and ribs) or Plywood (1). No measured comparison of laminated and carved double basses was found.
A search turned up only qualitative reports: plywood basses are "a little quieter and often somewhat
bassier", with "less tonal complexity". The variants are therefore estimates **[est]**:

| | Carved | Plywood |
|---|---|---|
| Plate (tail) modes | as fitted | f × 1.06; Q × 0.65; gain × Q (peak mobility ∝ Q); −2 dB more above 2 kHz |
| Corpus modes (CBR … fitted) | as fitted | f × 1.04; Q × 0.8; gain kept (stiff laminated back and ribs) |
| Air mode A0 | as fitted | unchanged |
| Bridge hill | as fitted | gain × 0.75 |

Measured on the response averaged over the modes:

| Octave band | 63 Hz | 125 Hz | 500 Hz | 1 kHz | 2 kHz | 4 kHz |
|---|---|---|---|---|---|---|
| Plywood vs carved | 0 dB | +1 dB | −1 dB | −4 dB | −7.6 dB | −7 dB |

- **On notes:** 2.3 dB quieter on pizz notes across the strings. On a low walking line, whose energy is mostly in the A0 band, the level is about the same and the difference is the darker tone.
- **Ring:** the plate modes ring shorter (energy 3–12 ms after an impulse, 1–4 kHz: < 0.7× carved).
- **Tests:** `tests/test_Presets.cpp` "Body construction".

### Mic placement (Phase 6, `MicModel`)

The body was fitted to recordings made with a microphone roughly in front of the bridge. The
default placement (Mic Position = Bridge, Mic Distance = 30 cm) is therefore an **exact bypass**,
and every other placement is relative to it.

- **Position** −1 (f-hole) … 0 (bridge) … +1 (end of the fingerboard) **[est]**, from
  recording practice. The f-hole is boomier with less finger detail; toward the fingerboard
  is leaner, with more finger and fingerboard detail.

  | | Low shelf 180 Hz | High shelf 2.5 kHz | Peak 3 kHz | Click | Finger / hand noises |
  |---|---|---|---|---|---|
  | f-hole (−1) | +4 dB | −3 dB | 0 | × 0.7 | × 0.8 |
  | neck (+1) | −3 dB | 0 | +2.5 dB | × 1.6 | × 1.4 |

- **Distance** 5 cm … 2 m:
  - **Proximity effect:** cardioid, 0.5 + 0.5 √(1 + 1/(kr)²) at 80 Hz, relative to 30 cm, as a low shelf at 120 Hz: +6.6 dB at 10 cm, −3 dB at 1 m.
  - **Floor reflection:** mic and bridge 0.95 m above the floor. The reflected path is √(d² + 4h²) and the gain is 0.8 (d/r − d₀/r₀), so only the extra beyond what the fitted recordings already contain is added. The reflection is darkened by a 4 kHz low-pass and its fractional delay is smoothed over 50 ms. At 2 m the first notch is at 226 Hz.
  - **Level:** the direct level does not follow 1/r. Distance changes the tone, Mic Level sets the level.
- **Not modelled:** room reverberation (use a DAW reverb). The mic is mono; a stereo pair is not modelled.
- **Tests:** `tests/test_Presets.cpp` "Mic placement".

## 3. Sympathetic strings (`SympatheticStrings`)

Each string that is not sounding is a bank of its first 12 partials, at the stiff-string
frequencies of the **open** string with the material's T60. Each partial is a complex one-pole
`z ← r e^{jω} z + b x`, normalised to unit gain at resonance and scaled by the coupling (2.0 at
Sympathetic Strings = 100 %). The bank is driven by the bridge force of the sounding strings, and
its output is added to the bridge force that feeds the body and pickups. Its output is never fed
back into its own input, so the loop cannot run away.

- A string that starts sounding fades out of the bank within ~50 ms; its physical model takes over.
- A string under a resting hand (hand-slap mute, all notes off) stays out until it is plucked again.
- **Level.** Playing G2 on the open G and damping it leaves the open D (4th partial = G2's 3rd)
  ringing at about −55 dB re the note peak, 14 dB over the residual without sympathetic strings.
  Exactly coinciding partials (A2 against the open A, for example) ring louder. While the note
  sounds, the bank changes the level by < 0.2 dB.
- **Why it was nearly silent at first.** Strings were enabled once per render block, and a
  freshly reset string counts as "active" for its first few ms, so long blocks left the bank off.
  Enabling is now per sample. The first coupling (0.05 with 1/m weights) was also 60 dB down,
  inaudible.

Not done (left for later): the two-way bridge coupling matrix (sounding strings exchanging
energy, beating against body modes) and the **wolf coupler**. Both need the body fed back into
the string's bridge termination, which the FDTD/modal hand-off does not support yet. The corpus
shows ±20–40 c partial wobble near 100–125 Hz (REFERENCE_FINDINGS.md, new observation 1). That
is the cue to aim for.

## 4. Pickups (`Pickups`)

All voicings are **[est]**, drawn from published descriptions of each mounting. They are not
measurements. Generic names are used.

| Pickup | Input | Voicing |
|---|---|---|
| **Mic** | body radiation + neck click + hand-slap clack | the fitted body (§2) |
| **Piezo · Bridge Foot** | bridge force | HP 35 Hz, +5 dB at 450 Hz (bridge rocking), −3 dB at 1.8 kHz, LP 4 kHz; plus 35 % of the body (the foot feels the top move): full, woody, dark |
| **Piezo · Bridge Wing** | bridge force | HP 90 Hz, +9 dB at 900 Hz and +6 dB at 2.2 kHz (in-plane bridge modes), LP 7 kHz: punchy mids, little sub |
| **Piezo · Adjuster** | bridge force | HP 60 Hz, −4 dB at 320 Hz, +7 dB at 2.8 kHz, +4 dB shelf above 5 kHz: bright, quacky |
| **Magnetic** | string velocity 0.2 m from the bridge (vertical + 0.3 × horizontal) × material sensitivity (steel 1, synthetic 0.12, gut 0.03) | HP 40 Hz, resonant LP 2.4 kHz Q 1.3 (coil + cable): round, "electric" |
| **Fingerboard** | contact force (the clack) + bridge force through the neck + hand-slap clack | contact: HP 2 kHz + 4 kHz band, soft-limited at −9 dBFS; neck: HP 70 Hz, +6 dB at 1 kHz, LP 3 kHz; whole stem soft-limited at −6 dBFS (peaks run 20+ dB over its RMS) |

**Calibration.** The microphone is uneven: A0 lifts C2 and the missing fundamental drops A2.
Each pickup's gain is therefore set so that its **mean** level over five notes (two pizz, three
slap, across the strings) matches the mic. All are within ±2.5 dB (test "Pickups are calibrated
to the microphone level"). Calibrating on a single pizz note first made every pickup 4–7 dB too
hot on slaps.

**Telling them apart.** An eight-note phrase (six pizz notes, two slaps) is rendered through each
pickup alone. The level-aligned 1/3-octave spectra (40 Hz–5 kHz) differ by **3.6–10.9 dB RMS**
between every pair (test "Pickups sound clearly different", threshold 3 dB). The closest pairs
are Foot vs Magnetic and Wing vs Magnetic. In a first version Adjuster vs Magnetic was 1.96 dB,
so the magnetic coil resonance moved from 4.5 to 2.4 kHz. A spectral difference is necessary
for an ABX pass, not sufficient: the listening test (`research/renders/phase4/abx_*`) is for the
user.

## 5. Preamp and gain staging (`Preamp`, `BassEngine`)

- **EQ:** low shelf 80 Hz, peak (Q 0.9, 100 Hz–3 kHz), high shelf 4 kHz, each ±12 dB. A band at
  0 dB is bypassed.
- **Compression:** a feed-forward RMS leveller: threshold −24 dBFS, ratio 1 → 4 over the control,
  6 dB soft knee, 10 ms attack, 120 ms release, up to 6 dB make-up. At 100 % it narrows the
  pizz-to-slap gap by > 4 dB.
- **Soft ceiling:** identity below −1.9 dBFS, then tanh towards ±1. The output can no longer
  exceed full scale. `ssn_soak` therefore renders at −40 dB, so a runaway still shows.

**Levels.** The body path gain went from 0.03 to 0.055 (+5.3 dB). The neck (click) path got its
own scale (0.035) so the slap click stays inside its target when the body gain changes. At
velocity 0.8, defaults, mic:

| | E1 | A1 | D2 | G2 | G3 |
|---|---|---|---|---|---|
| pizz note peak | −26.1 | −23.0 | −20.8 | −17.8 | −17.4 dBFS |
| slap note peak / total | −7.1 / −3.2 | −6.2 / −3.5 | −4.8 / −2.2 | −7.3 / −0.9 | −2.5 / −0.3 dBFS |

Slaps are still 15–20 dB above pizz. Some of that is real: the slap pulls the string 2–3 cm
against about 6 mm for a pizz, and pulls it towards the board, which couples more strongly into
the bridge. Compression narrows the gap.

**Separate outputs (stems).** `BassEngine::render` can also write each pickup to its own buffer
(`StemOutputs`; the plugin exposes them as four optional stereo buses):

```
stem = softCeiling (pickup × outputGain)          main = softCeiling (preamp (Σ level × pickup) × outputGain)
```

- **Pre-fader:** a stem ignores its blend level, so a pickup can sit on its own track while it
  is off in the main blend. Each pickup is already calibrated to the mic level at unity (§4),
  so the stems arrive balanced.
- **Pre-preamp:** no EQ or compression; that is for the DAW. Output gain and the soft ceiling
  still apply.
- **Magnetic:** the string-material sensitivity (steel 1, synthetic 0.12, gut 0.03) is applied
  to the stem as well, since it belongs to the coil, not to the fader.
- **Cost:** a pickup is computed only if its level is above 0 or its stem was requested.
  Requesting stems leaves the main output bit-identical.

## 6. Effects on the slap (Phase 3 numbers that moved)

The fitted high-frequency body passes part of each fingerboard impact through the bridge. That
part sits about 17 dB under the note and Click Level does not touch it. With Click Level at
−12 dB the total click therefore drops by 3–5 dB rather than ≥ 5 dB, and the test was relaxed to
3 dB, with a check that the neck path still dominates. Slap clicks at velocity 0.8 now measure
−6.7 … −10.2 dB re note peak (target −6 … −15). Snaps measure −6.5 … −11.1 dB. Snap is still not
hotter than slap; real slap recordings would settle it.

## 7. Verification

- `tests/test_Body.cpp`, 8 test cases:
  - missing fundamental (E1) and A0 support (A1);
  - floor shelf;
  - sympathetic strings;
  - pickup calibration;
  - pickup distinctness;
  - magnetic pickup with gut (> 20 dB down);
  - preamp EQ and compression;
  - gain staging at 44.1/48/96 kHz.
- `tests/test_RealtimeSafety.cpp` now runs with every pickup, the EQ, compression, floor and
  sympathetic strings active.
- `ssn_soak` randomises every Phase 4 parameter (`research/data/SOAK_phase4.txt`): 2000 sets ×
  6 changes, 259 M samples at 44.1–96 kHz, **0 failures**. The first run found the fingerboard pickup passing the raw contact force unlimited (> 100 FS on a hard,
  low-action slap at 96 kHz). It is now soft-limited.
- `ssn_bench` at 48 kHz (`research/data/CPP_BENCH_48k.txt`):
  - with nothing sounding, the engine costs 0.33 % of a core with the mic alone, and 0.83 % with
    every pickup, sympathetic strings, EQ and compression on;
  - a whole slap line with hand slaps, everything on, costs **4.67 %** of a core. The Phase 6
    target is < 5 %. Hand slaps put all four strings on the grid at once, which is what
    dominates.
