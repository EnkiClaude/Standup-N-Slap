# Design memo: string core selection (Phase 1)

**Status:** recommendation, pending the user's blind listening check.
**Decision:** the default ("Standard") engine is a **hybrid string**:
- the **vertical polarisation** (perpendicular to the fingerboard, where every slap event happens) uses an **FDTD stiff string with a pointwise IEQ fingerboard barrier**;
- the **horizontal polarisation** (the long pizzicato sustain) uses a **modal string**.

The DWG core stays as the Eco level of detail. Modal with K-point collisions is rejected.

All numbers come from `research/prototypes/evaluate.py` (`research/renders/eval/results.json`) and are reproducible with

```sh
pip install -r research/requirements.txt
python research/prototypes/evaluate.py          # ~5 min
python research/prototypes/render_suite.py      # listening material + blind set
```

## 1. Candidates

All three share the same physical data (`common.py`): gut/steel tensions, the T60(f) curves, inharmonicity, action heights, the excitation models and the mic and pickup models.

| Core | File | String | Fingerboard collision |
|---|---|---|---|
| DWG (Eco) | `dwg_core.py` | Dual-rail waveguide. One-pole loss fitted at 2 frequencies, allpass tuning. No dispersion, no tension modulation | Rank & Kubin-style clamp at K = 4 lumped points |
| Modal | `modal_core.py` | Exact damped-mode recursion. Arbitrary T60(f), exact inharmonicity, Kirchhoff–Carrier tension modulation | IEQ at K points; K×K linear solve while in contact |
| FDTD | `fdtd_core.py` | Stiff string, two-parameter loss (σ0, σ1), tension modulation | IEQ at **every grid point** under the board. Pointwise, so there is no solve |

**Reference ("ground truth"):** the FDTD core at 192 kHz with a 24 kHz bandwidth.

## 2. Results

### 2.1 Slap pull, gut strings, low action. Agreement with the reference

| Core | E: contact ms / rebounds | A | D | G | 1/3-octave spectrum error, first 100 ms (dB RMS, avg. 4 strings) |
|---|---|---|---|---|---|
| **reference** | 19.7 / 2 | 15.1 / 2 | 11.6 / 2 | 8.7 / 2 | — |
| FDTD 96 kHz | 75.6 / 5 | **14.7 / 2** | **11.7 / 2** | **8.5 / 2** | 5.3 |
| FDTD 48 kHz | **19.8 / 2** | **15.0 / 3** | 20.0 / 4 | 22.6 / 4 | 6.3 |
| Modal K=16 | 37.5 / 3 | 27.9 / 3 | 21.3 / 3 | 16.0 / 4 | 23.3 |
| Modal K=64 | 38.0 / 3 | 28.2 / 3 | 11.5 / 2 | 15.8 / 3 | 23.2 |
| DWG K=4 | 11.3 / 1 | 8.4 / 1 | 6.9 / 1 | 5.6 / 1 | 39.5 |

**Findings:**

1. **The linear models are validated against each other.**
   - With collisions off, modal and FDTD agree within about 2 dB per third-octave band.
   - Their fundamental T60s agree within 1 %.
   - Their tension-modulation pitch glides are identical (§2.2).
2. **Modal with lumped contact points does not converge.**
   - Increasing K from 16 to 64 barely changes the result. On E and A the contact lasts about twice the distributed-barrier value, and the click has 20–40 dB too much energy above 4 kHz.
   - The cause is lumping. At 8 kHz the wavelength (about 1.4 cm on A) is shorter than the contact spacing (2.8 cm at K=32). A converged modal contact would need hundreds of points, i.e. a 200–400² solve per sample.
3. **FDTD converges on most strings, but contact is sensitive.**
   - Rebound patterns at 48, 96 and 192 kHz agree on 5 of 8 string × rate cases; the rest differ in the number of rebounds.
   - That is a property of the physics (grazing re-contacts are sensitive to tiny phase differences), not instability.
   - **Consequences:**
     - Golden-render tests for slap must compare statistics (contact time distribution, click level, spectral envelope), not waveforms.
     - The humaniser (PLAN §4.4) gets natural slap-to-slap variation almost for free.
4. **DWG** produces one short clamp per contact point. It has no rebound pattern and too much high frequency, because its one-pole loop filter can't follow gut's steep T60(f) above about 1 kHz.

### 2.2 Pizzicato (steel, hard pluck)

| | E | A | D | G |
|---|---|---|---|---|
| Target fundamental T60 (s) | 5.58 | 5.40 | 5.17 | 4.86 |
| DWG | 4.82 | 5.13 | 4.92 | 4.71 |
| Modal | 4.94 | 5.26 | 4.98 | 4.68 |
| FDTD | 4.95 | 5.27 | 4.98 | 4.68 |
| Initial pitch glide, modal / FDTD (cents) | +26 / +26 | +20 / +13 | +5 / +5 | +11 / +11 |
| DWG glide | none (by design) | | | |

- The measured T60 is about 5–10 % below target in every core. That is consistent with energy leaking into the faster vertical polarisation at the bridge.
- The glide sits inside the +10 to +25 cent band estimated in RESEARCH §1.2. This is the "growl" ingredient that DWG lacks.

### 2.3 Cost

| | E | A | G |
|---|---|---|---|
| FDTD grid points, 96 kHz (λ≈0.36) | 408 | 313 | 187 |
| FDTD grid points, 48 kHz | 275 | 210 | 130 |
| Modal modes, up to 12 kHz | 291 | 218 | 122 |
| FDTD dispersion, partial 20 (cents), 96 / 48 kHz | −1.5 / −3.0 | −2.6 / −5.1 | −7.4 / −13.0 |

**Python CPU, measured** (numba, scalar, one core, × real time):

| Core | Cost |
|---|---|
| DWG | 0.01–0.04 |
| FDTD 96 kHz | 0.06–0.14 |
| FDTD 48 kHz | 0.02–0.06 |
| Modal pizz (no contact) | 0.03–0.07 |
| Modal slap (K=16) | 0.3–0.9 |

The modal slap cost comes from the K×M contact projection every sample while the bound test is triggered, plus the K×K solve.

**C++ estimate for the hybrid** (AVX2, 8 lanes, about 50 % efficiency):
- Vertical FDTD at 96 kHz is about 5.6 k flops/sample on the A string, roughly **1–1.5 % of a 3 GHz core per string**.
- Horizontal modal at 48 kHz (no collision, so no oversampling) is roughly **0.2 %**.
- The vertical polarisation decays about 3× faster (T60 scale 0.3), so its FDTD grid can be **put to sleep** below an energy threshold. Steady-state sustain then costs only the modal part.

Expected cost of a typical slap line (two strings ringing at once): **about 3 %** of one core. This meets the PLAN target of < 5 %.

### 2.4 Robustness

Random-parameter fuzz: 25 runs per core.
- action 0.05–1.5 × the low setup;
- velocity 0–1.5;
- pluck position 0.18–0.5 m;
- finger width 5 mm – 10 cm;
- stopped notes up to +12 semitones.

**Result: 0 failures** (all outputs finite and bounded). The FDTD grid needs a 15 % margin over the linear stability limit, because tension modulation raises the effective wave speed. At the exact limit, 3 of 8 cases blew up.

## 3. Why the hybrid

| Requirement | Modal | FDTD | Hybrid |
|---|---|---|---|
| Distributed fingerboard contact (pitched click, rebounds, buzz near the finger) | ✗ biased unless hundreds of points | ✓ pointwise, no solve | ✓ (vertical = FDTD) |
| Gut's steep T60(f), exact partial tuning in the long sustain | ✓ | ✗ two-parameter loss, flat high partials | ✓ (horizontal = modal) |
| Tension-modulation glide | ✓ | ✓ | ✓. ΔT is shared by both polarisations, so it also couples them |
| CPU | ✓ without contact / ✗ with contact | ✓ | ✓, and the vertical grid sleeps once decayed |

The vertical polarisation is short-lived, so FDTD's weaknesses are inaudible there:
- its partial dispersion is only a few cents up to partial 20 at 96 kHz;
- its coarse loss model matters little in a component that decays in well under a second.

The horizontal polarisation is where the ear judges tuning and decay over seconds, and that is where the modal core is exact.

**Coupling between the polarisations in Phase 2:**
- the shared tension modulation term;
- the bridge admittance matrix (PLAN §3.3), which also adds the slow beating;
- left-hand events (re-stopping, mutes) applied to both.

The prototype hybrid (`render_suite.py: sim_hybrid`) runs the two parts independently and still renders plausibly.

## 4. Design changes discovered in Phase 1

1. **Hand slap needs a force, not an initial velocity.**
   - An impulsive velocity only displaces the string by about V·w/2c ≈ 1 mm, because the wave spreads out.
   - The palm must *push*. A static 4 N bends the A string about 6 mm at 0.33 m.
   - Model it as a 10–40 N half-sine of about 7 ms, then a mute. Implemented in all cores.
2. **Pulled-string onsets must pre-charge the output filters.**
   - A slap pull starts from a displaced string whose static bridge force is large. Starting the body and mic filters from zero turns that into a full-band click on every note.
   - Real-time fix: initialise the filter states to the steady state for the initial bridge force. The prototype uses a 100 ms pre-roll.
3. **The click needs its own radiation path to the mic.**
   - Through the bridge and body alone, the slap click (2–10 kHz, first 50 ms) is −30 to −38 dB relative to the note.
   - Practitioners report the click as nearly as loud as the note (RESEARCH §2.2, est. −6 to −15 dB). On a real bass the fingerboard and neck radiate it directly.
   - Phase 4 adds a fingerboard/neck radiation filter, driven by the collision force, into the mic model. The fingerboard pickup already uses that signal.
4. **The FDTD grid needs a stability margin of at least 15 %** (see §2.4).
5. **Contact-sensitivity-aware testing.** See finding 3 in §2.1.
6. **Bound test for skipping contact work.** If Σ|q_m| is below the minimum gap, contact is impossible. This saves almost all collision work in pizz playing. The FDTD equivalent is a per-grid-point check that is already O(1).

## 5. Open items

- **Blind listening (user):**
  - Open `research/renders/listening/blind/clip_*.wav` (20 clips: pizz E/A, slap E/A and the groove, from each of the 4 cores).
  - Rate realism 1–5 without looking at `blind_answer_key.json`.
  - Per-core folders hold the individual notes, snaps, ghost notes, hand slaps, and `_blend` versions with the fingerboard pickup.
- **Comparison with reference recordings:** see `research/data/REFERENCE_FINDINGS.md`, produced by the Phase 1 corpus/analysis work, and §6 below.
- **Phase 2 port order:**
  1. modal horizontal string (C++, SIMD) with an arbitrary T60 table;
  2. FDTD vertical string with the IEQ barrier, sleep logic and filter pre-charge;
  3. shared tension modulation;
  4. bridge coupling.

## 6. Comparison with reference recordings

### 6.1 User-supplied walking-bass recording

Full analysis: [`research/data/USER_SAMPLE_FINDINGS.md`](../../research/data/USER_SAMPLE_FINDINGS.md).

**What the recording confirms about the models:**
- **Pizz attack click:** −27 dB (open A1) and a −23 dB median over 119 walking notes. The prototypes give −24 to −26 dB.
- **Steel-like fundamental sustain:** T60 ≈ 4.4–4.8 s.
- **Partial beating:** about 1 s period on partials 3–4, the polarisation-coupling behaviour.

**What it changes:**
1. **Lossy stopping finger (Phase 2).** Stopped notes decay about 5× faster than the open string.
2. **Default pluck position moves to about 0.32–0.40 m.**
3. **New "Synthetic / dark steel" T60 preset:** T0 ≈ 5 s, fc ≈ 160 Hz, p ≈ 1.8. The fitted modal core gets within 7 dB RMS of the recording's partial levels.
4. **Measured left-hand release noise:** a 300–2000 Hz burst at note-off.

It contains **no slap**, so the slap-specific conclusions in §2.1 still rest on the simulation reference alone.

### 6.2 Freely licensed corpus (161 files, 211 analysed notes)

**Sources** (licences quoted in `research/data/manifest.yaml`; audio fetched by `fetch_corpus.py`, never committed):
- Philharmonia (CC BY-SA 3.0);
- VSCO-2 CE (CC0);
- Sonatina Symphonic Orchestra (CC Sampling+);
- Sneakybass (CC0: pizz, snap, col legno, ghost, muted, fingering and release noise).

**No true slap recording was reachable.** Full results: [`research/data/REFERENCE_FINDINGS.md`](../../research/data/REFERENCE_FINDINGS.md); loadable values: `research/data/reference_params.yaml`.

| Measured | Corpus | Prototype / assumption | Verdict |
|---|---|---|---|
| Inharmonicity B | median 1.4e-4 (E 9.6e-5, A 1.2e-4, D 1.2e-4, G 1.6e-4); steel set 3.3e-4 | 1.0–1.8e-4 (steel) | ✓ defaults confirmed |
| Pitch glide, E string | +10…15 c early, +28 c at 50 ms, τ ≈ 50 ms; soft +8…14 c, loud +23…26 c | modal/FDTD +26 c on a hard steel E | ✓ magnitude and velocity scaling match |
| Glide, other strings | ≈ 0 c | +5…20 c | ✗ model a bit high on A/G. Check EA (axial stiffness) per string in Phase 2 |
| T60 by band | 30–60 Hz 5.9 s · 120–250 Hz 3.9 s · 0.5–1 kHz 2.6 s · 1–2 kHz 1.3 s · 2–4 kHz 0.68 s | steel curve ≈ 5.4 / 3.1 / 1.0 / 0.6 / 0.3 s | ≈. Some reverb inflation (VSCO). With the user's dark recording at the other extreme, **T60(f) must be a user-facing material control**, not a fixed table |
| Two-stage decay | clear on partial 1 in 8 % of notes (22 % on G); knee ≈ 0.84 s / −28 dB; stages 1.6 s → 7.8 s | always present (vertical polarisation 0.3× T60) | ≈. Make the vertical/horizontal excitation mix and the bridge coupling parameters, not constants |
| Missing fundamental | E fundamental ≈ 15 dB below partial 2; partial 2 strongest in 19 of 26 notes | radiation high-pass below A0 | ✓ |
| Body coupling | low partials beat ±20–40 cents at 10–15 Hz near 100–125 Hz | body is an output filter only | ✗ **Phase 4: couple string and body two-way** (the same mechanism as the wolf) |
| Muted pizz | broadband T60 1.5 s vs 3.5 s open | mute = added damping | ✓ calibration target for the mute amount |
| **Snap (Bartók) click** | **−2.5 dB re note**, 28 ms, **2–3 impacts**, flat to 16 kHz, centroid 9.7 kHz | FDTD: 2 contacts in 8–20 ms; click −30…−38 dB at the mic via the bridge alone | Contact count ✓. **Click level ✗ by about 30 dB: strong confirmation that the fingerboard/neck radiation path (§4.3) is essential.** A pitched rattle was not observed in the snap; the click is broadband |
| Col legno | 62 ms, −18 dB, centroid 4.9 kHz | — | target for a Phase 7 exciter |

**Net effect on the decision:**
- **No change to the hybrid recommendation.**
- It raises the priority of two Phase 4 items, the fingerboard radiation path and the two-way string–body coupling.
- It adds a check on the tension-modulation stiffness of the upper strings in Phase 2.

## 7. Phase 2: C++ implementation

Code: `source/dsp/include/ssn/{StringPhysics,ModalString,FdtdString,HybridString,BodyFilter}.h`.

### 7.1 What was built
- **Modal horizontal polarisation.**
  - Exact damped two-pole recursion per mode, arbitrary T60(f) per mode.
  - Partials f_m = m f0 √(1+Bm²).
  - Up to 320 modes ≤ min(12 kHz, 0.45 fs).
- **FDTD vertical polarisation.**
  - Explicit stiff-string scheme with (σ0, σ1) loss fitted at f0 and max(1 kHz, 8 f0).
  - Grid h = max(1.15 h_min, ck/λ_target), where h_min includes 25 % tension-modulation headroom.
  - Runs 2× oversampled when the host is below 70 kHz, with a 31-tap Blackman-windowed-sinc decimator.
  - Pointwise IEQ barrier: no linear solve.
- **Shared tension modulation.** ΔT/T = modal share + grid share, one sample behind.
- **Pluck.** Modal coefficients with a Hann finger and a release low-pass. On the grid the same shape is synthesised by a sine recurrence.
- **Glides.**
  - The grid is kept while it stays stable, so pitch slides smoothly.
  - Otherwise the state is re-sampled on normalised position.
  - During a slide the string is re-configured every 64 samples.
- **Priming.** The decimator and the body filter are pre-charged with the step in static bridge force when a pluck is applied (§4.2).

### 7.2 Findings during the port
1. **Single precision needs the difference form.**
   - The textbook three-level updates lose the low partials' tuning in float. The coefficient 2 cos ωk carries the pitch in its 6th significant digit.
   - Measured errors were 4–7 cents on E1 at 96 kHz.
   - Both cores now integrate v = q[n] − q[n−1] and add it to q. Modal tuning is now < 0.05 cent and FDTD < 0.55 cent.
2. **Denormals.**
   - Fast-decaying upper partials drift into the denormal range. Gut/Synthetic renders were 2.5× slower until flush-to-zero was set.
   - `BassEngine::render` sets FTZ/DAZ itself, so it does not rely on the host.
3. **ψ must be clamped at ≥ 0.**
   - The IEQ auxiliary variable ψ = √(2V) can go negative when the string leaves the board.
   - The next touch then pulls the string *towards* the board, giving sticky, chattering contacts: 25 bursts instead of the prototype's 5.
   - The prototype already clamped ψ; the port now matches.
4. **Finger-width definition.**
   - The prototypes smooth the triangle with a Hann kernel of total width w.
   - The first port used box² (sinc²), which is twice as wide and gave a 9 dB duller attack.
   - All Phase 1 fits use the prototype definition, so the port now uses its exact transform sin z / (z(1−(z/π)²)).
5. **Cost.**
   - The grid is limited by stability (stiffness), not by bandwidth, so it cannot be made coarser.
   - Cost reductions:
     - SIMD pre-check for contact;
     - fused tension sum;
     - modulo-free decimator;
     - an AVX2 clone of the hot loop on x86-64 (`target_clones`).
   - Together these halved the grid cost to about 2.4 % on open E. That is still above the 1 % budget, which led to item 6.
6. **Level of detail (new).**
   - The vertical polarisation only needs the grid while it can reach the board.
   - The hand-off to the modal core happens when the string has stayed above 40 % of the gap everywhere over the board for 100 ms, at least 150 ms after the excitation.
   - At hand-off the grid state is projected onto modes with a discrete sine transform.
   - Each mode is rotated analytically back by the decimator's group delay, so the modal copy continues the *heard* signal.
   - The two are cross-faded over 10 ms.
   - Error against a grid-only render is −53 … −59 dB at the hand-off and −42 … −54 dB 0.3 s later. The later drift comes from the different loss models.
   - A pluck or palm force projects back onto the grid.
7. **Cross-check against the prototype hybrid.**
   - Same excitations, same Python mic model.
   - Pizz: 0.1–0.6 dB spectrum error.
   - Slap: ≤ 3.8 dB.
     - Rebounds 3–11 vs 5–12.
     - Clicks within 3 dB.
     - Contact durations vary, as expected from §4 (compare statistics, not waveforms).
   - The C++ glide on E (+26 c) is larger than the prototype hybrid's 0 c. This is because the prototype hybrid simulated its polarisations with separate tensions, while the port shares ΔT/T as designed. +26 c matches the full models and the corpus.

### 7.3 Interim body and click path
- **Body.** `BodyFilter` reproduces the prototype `mic_model`: 8 body modes, bridge hump, direct path, 4th-order 58 Hz radiation high-pass. It stays in place until Phase 4.
- **Neck path.** The fingerboard contact force goes through a 4th-order 800 Hz high-pass and four neck resonances [est] at 1.4/2.7/4.8/8.5 kHz, Q 6–7.
- **Click calibration (provisional).**
  - At the default level, a full pull-off at maximum velocity gives a click (> 2 kHz, first 30 ms) of −1 … −8 dB re note peak. Measured snap click: −2.5 dB.
  - A 60 % pull gives about −18 dB.
  - Phase 3 recalibrates this with real slap/snap exciters.
- **Peaks.** Hard pull-offs peak around +6 dBFS at 0 dB output, because the click is much spikier than the note. Phase 3 should check the click's crest factor against references and decide on output headroom.

### 7.4 Pizz cross-check against the user recording
Open A1, Synthetic preset, defaults, compared with `compare_recording.analyse`:

| | Recording | Port |
|---|---|---|
| partials 1–4 | 0/−3/−19/−18 dB | 0/−3/−36/−22 dB at the old 0.34 m pluck position |
| fundamental T60 | 4.4–4.8 s | 3.6–4.2 s |
| attack click | −27 dB | −32 dB |

- Partial 3 was in a notch because 0.34 m ≈ L/3.
- The default is now the Phase 1 fit: 0.40 m pluck position and 3 ms release.

## 8. Phase 3: slap, snap and hand slap

Code: `source/dsp/include/ssn/{Exciters,Transients}.h`, `BassEngine` (articulations, hand-slap scheduler), `FdtdString` (contact loss).

### 8.1 Exciters
- **Sources.** Values come from the Phase 1 prototypes, which were checked against the corpus.
  - Slap pull: 8–25 mm off the board at 0.26 m, released in 0.8 ms.
  - Snap: 15–35 mm at 0.30 m, released in 0.5 ms.
- **Slap Pull Height** scales both.
- **Thumb:** wider, softer and slower, pressed a little towards the board.
- **Ghost:** a 60 % pizz with a 60 ms mute right after the pluck. Pizz or thumb notes below the Ghost Velocity threshold become ghost notes.
- **Hard pizz** adds up to 25 % vertical pull. Very hard notes on stopped strings therefore buzz against the board near the finger, as in jazz recordings.

### 8.2 Hand slap
- **Push.** A half-sine push towards the board on all four strings (palm 10–40 N, 7 ms, 9 cm wide at 0.33 m).
- **Hand parts.** Fingers are narrower, shorter and brighter; the heel is heavier and darker.
- **Mute.** After the push the hand mutes the strings (T60 30–50 ms, × Hand-Slap Mute). Mutes only get firmer until the next pluck lifts them.
- **Clack.** The skin-on-wood part, which the string model cannot make, is procedural: band-passed noise with a 0.3 ms attack and 3–5 ms decay, plus an 80–120 Hz thump. Level is set by Hand-Slap Level.

### 8.3 Findings
1. **Contact loss.**
   - With the lossless barrier, snaps rebounded for about 100 ms: 6 impacts within 20 dB on E.
   - A damping term −r u_t, active only while touching, fixes this. It goes into the pointwise IEQ update implicitly (centred), so the scheme stays unconditionally stable.
   - r = 1200 N·s/m² gives 3 impacts within 20 dB over 22–40 ms on E/A/D (corpus: 2–3 in about 28 ms [27, 33]). Slaps barely change.
   - The Python cross-check keeps r = 0 for parity.
2. **Impact timing tracks pitch.**
   - The second impact comes about 0.6 periods after the first on every open string: 15.4 / 11.7 / 8.6 / 6.5 ms on E/A/D/G.
   - It comes about 0.36 periods after on notes stopped a fifth or more up. The ratio depends on where the pull sits relative to the stopped length.
   - The corpus snap showed a second impact at 1.1–1.2 T on E1 with weak periodicity, so this remains to be checked against real slap recordings.
3. **Click spectrum.** With the first neck voicing (800 Hz high-pass, strong 1.4 kHz mode), the D-string click peaked at 1.26 kHz. Moving the high-pass to 1.6 kHz and weighting the upper neck modes puts the click peak between 2 and 10 kHz on every string. The corpus snap has its centroid at 9.7 kHz.
4. **Headroom.**
   - The click's peaks sit 20–25 dB above its RMS. Linear mixing put slaps at +6 … +15 dBFS.
   - The neck path now goes through a smooth ceiling, 0.5 · tanh(x / 0.5) before the output gain, as a mic preamp would. The overall gain dropped 6 dB.
   - Result: slaps and hand slaps peak at about −3 … 0 dBFS at velocity 0.8.
   - Pizz walking lines now peak around −21 dBFS. Phase 4's pickup/mic models should revisit gain staging.
5. **Tension-modulation limit.**
   - A maximum-pull snap (56 mm) on E drove ΔT/T past 0.37. At 44.1 kHz that made the top modal partials unstable (NaN).
   - Both cores now clamp ΔT/T at `kMaxTensionFactor` = 0.25. The FDTD grid has been sized for 0.25 since Phase 2.
6. **Snap vs slap level.**
   - Physically the click grows in step with the note, so the snap is not 6–12 dB hotter than the slap: both sit at −8 … −10 dB.
   - The measured snap (−2.5 dB) is hotter.
   - Raising the global click level would push slaps past the [est] range. This is left for real slap recordings.
