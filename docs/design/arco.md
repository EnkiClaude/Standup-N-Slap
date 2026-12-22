# Arco: the bowed string

Status: Phase 7. Both engines: the Standard engine's modal string (below) and, since the second round, a waveguide bowed string in the Eco engine (§5).

Code:
- `ssn/BowFriction.h`: the friction law and its implicit solution.
- `ModalString::setBow` / `tickBowed`: the bow on the string.
- `BassEngine::startBow` / `updateBow`: strokes, slurs, bow changes and the bow lifting.

Tests: `tests/test_Arco.cpp`.

---

## 1. What makes a bowed bass sound bowed

- **Helmholtz motion.** A steadily bowed string settles into stick–slip with one slip per period. A single corner circulates on the string. The hair grips the string for about 1 − β of each period and slips for β of it, where β is the bow–bridge distance divided by the sounding length. The bridge force is a sawtooth, and its harmonic amplitudes fall as 1/n, with notches near multiples of 1/β (Helmholtz; Cremer, *The Physics of the Violin*).
- **The Schelleng window.** At a given bow speed v and position β, Helmholtz motion exists only between a minimum and a maximum bow force (Schelleng 1973):
  - F_max = 2 Z v / (β (μs − μd)), where Z = √(T μ) is the string's wave impedance.
  - F_min ∝ Z² v / (β² R).
  - Below the window the bow slips more than once per period (the "surface" or whistling sound). Above it the period stretches and the tone becomes raucous (crunch).
- **Attacks (Guettler 2002).** Whether a stroke speaks promptly depends on the bow's acceleration against its force. Too little force for the acceleration gives multiple slipping; too much gives prolonged, creaky periods. Bass attacks take roughly 50–200 ms to settle (docs/RESEARCH.md §2.5).
- **Rosin.** Friction depends on how fast the hair slides over the string. It falls from static μs ≈ 0.8 to dynamic μd ≈ 0.3 (Smith & Woodhouse 2000, fitted to rosin). Variations in the rosin layer give the hiss and grit of a real bow.
- **Flattening.** At high bow force a bowed string sounds slightly flat (McIntyre & Woodhouse). A large Helmholtz amplitude also stretches the string and raises its pitch: the same tension modulation that makes a hard pizz on E glide down by 10–28 cents.

## 2. Model

### 2.1 Friction (BowFriction)

μ(Δv) = μd + (μs − μd) · v0 / (v0 + |Δv|), with μs = 0.8, μd = 0.3 and v0 = 0.1 m/s (hyperbolic fit, Smith & Woodhouse 2000).

The force is solved implicitly with the string. Over one sample, the string's velocity at the bow is v = v_free + Y·F:
- v_free is the velocity it would have with no bow.
- Y = k · 2/(ρL) · Σ φ_m² is its one-step admittance at the bow point (k = 1/fs, φ_m the mode shapes there).

Sticking holds while the force it needs, −Δv_free / Y, stays within μs·Fn. Sliding is an exact quadratic in the slip speed. Where both solutions exist (the falling part of the curve), the previous state is kept (Friedlander's construction), which gives stick–slip its hysteresis. The solver costs a handful of flops and holds no state beyond the stick flag and the last slip direction.

### 2.2 The bow on the string (ModalString)

The bow drives the horizontal polarisation: it moves the string parallel to the top. That polarisation reaches the bridge through the existing coupling (HybridString::kHorizontalCoupling).

Each sample runs two passes over the modes:
1. Advance every mode without the bow, and collect the free velocity at the bow point, Σ φ_m Δq_m / k.
2. Solve the friction, then add g_m·F to each mode, with g_m = k² · 2/(ρL) · φ_m.

The mode weights φ_m are sin(mπx/L), multiplied by the same Hann-window factor the pluck uses for a finger. Here it represents the hair ribbon in contact (4 mm). They are recomputed when the contact point moves by more than 0.5 mm and at every configure, so slides and slurs keep them right.

**Bow-contact loss.** While the hair touches the string, σ = 50 · (f / 1 kHz)^1.8 s⁻¹ is added to every mode. The hair's compliance and the torsional motion the bow excites take energy from the string's high modes; neither is modelled explicitly. [est]
- Without this loss, steel strings (whose own high-frequency losses are low, fitted to pizz decays) stayed in multiple-slip regimes at every bow force tried. Gut and synthetic strings already have this much loss of their own.
- 35 s⁻¹ at 1 kHz is about the least that lets steel settle into Helmholtz motion across the window. At 35 the steel open E still failed to settle at two or three velocities out of twelve; 50 (second round) settles every one. Either way it changes the fundamental's decay by about 1 %.
- It switches off when the bow lifts, so a released note rings on with the string's own decay.

**Rosin noise.** While sliding, the normal force is varied by ±(noise) with white noise (0.075 by default, i.e. ±7.5 %).

### 2.3 Strokes (BassEngine)

- **Bow speed.** kMinBowSpeed + (kMaxBowSpeed − kMinBowSpeed) · dyn · expression, from 0.04 to 0.4 m/s. dyn = 0.12 + 0.88 · velocity. Expression is CC11 or CC2, smoothed, default 1. [est: Schoonderwaldt measured 0.05–0.5 m/s for violin and viola; no bass data was found.]
- **Bow force.** Bow Pressure × F_max (Schelleng), using the string's Z and β and the speed the stroke is heading for, so the bow presses before it moves. Because both window edges scale with v, a fixed fraction keeps every dynamic in the window. The force settles within 8 ms.
- **Sustain easing.** Once the bow is up to speed (within 5 %) and Helmholtz motion has formed (four slips in a row within 12 % of the period), the force eases to 0.8 × over 0.25 s, as a player lightens the bow after the attack catches. Near F_max a bowed string goes flat (the flattening effect): at Bow Pressure 0.7, G4 sounded 39 cents flat and G3 7 cents flat; lower pressures fixed the pitch but slowed the attacks (at 0.4 only 52 of 81 attacks settled within 0.4 s, against 80). Measured over 81 notes (E1–G4 × 3 materials × velocities 0.3/0.6/0.9), with the sympathetic strings off:

| Sustain force | Attacks settled < 0.4 s | Clean Helmholtz | Stopped notes, mean pitch error |
|---|---|---|---|
| 1 × (before) | 80 / 81 | 81 / 81 | 10.3 cents |
| 0.85 × | 80 / 81 | 81 / 81 | 5.0 cents |
| **0.8 ×** | 79 / 81 | 81 / 81 | 4.6 cents |
| 0.65 × | 80 / 81 | 81 / 81 | 6.0 cents |

  Waiting for Helmholtz motion matters: easing during a rough attack kept a loud G1 on synthetic strings from catching for 1.1 s (0.22 s without easing); with the wait, the attack times are the same as with no easing. The sustain is about 1–2 dB less bright above 1 kHz. Not for tremolo, spiccato or the Eco engine (whose loop is tuned for its own flattening, §5).
- **Contact point.** Bow Position, moved towards the bridge in high positions: x = x0 · (L / L_open)^0.75. Players do this. Without it, β on high notes grew to 0.3, those notes went quiet and some went unstable. [est]
- **Attack.** The bow presses, then accelerates at a constant rate. It reaches its target speed after Bow Attack × (1.6 − 1.2 · velocity) seconds (0.15 s at mezzo by default). Constant acceleration was chosen by measuring how long 84 notes (3 materials × 7 notes × 4 velocities) took to settle into Helmholtz motion:

| Attack | Mean settle | Worst | Never settled |
|---|---|---|---|
| exponential approach (τ = 0.1 s), force for the instantaneous speed | 0.38 s | 1.5 s | 2 / 84 |
| exponential approach, force for the target speed | 0.48 s | 2.9 s | ≥ 2 / 84 |
| constant acceleration (0.15 s), force for the target speed | **0.22 s** | 0.75 s | 1 / 84 (synthetic G3 at ff: raucous) |

  An exponential approach has its highest acceleration at the very start, while the force is still building. That is the condition Guettler found produces multiple slipping. Most notes now settle within 0.25 s.

  **Second round: low notes.** Below 60 Hz the bow accelerates more slowly, in proportion to the pitch (`kAttackRefHz`, at most 4× slower; the Standard engine only, because the Eco waveguide settled worse). With the contact loss at 50, the measurements were:

| | Mean settle (84 notes) | Open E and A, mean | Worst | Never settled | Low notes E1–C2, 12 velocities × 3 materials: settled < 0.4 s |
|---|---|---|---|---|---|
| before (loss 35, no scaling) | 0.156 s | 0.32 s | 0.94 s | 1 | 124 / 144 (mean 0.23 s, 3 never) |
| scaling only | 0.142 s | 0.21 s | 0.69 s | 0 | 134 / 144 (2 never) |
| **scaling and loss 50** | **0.140 s** | **0.21 s** | 0.91 s | **0** | **135 / 144 (mean 0.17 s, none never)** |

  At Bow Pressure 0.5 and 0.9, and Bow Position 8 and 18 cm, it was equal or better. Forcing the bow force to follow the instantaneous speed instead (with a floor at a fraction of the target, or at the speed gained in a few periods) was worse in every variant. The open E and A at loud dynamics still take up to about 0.5 s at worst, longer than the 50–200 ms of the literature.

- **Strokes alternate** down and up. A new stroke on a string whose bow is still moving slows through zero and reverses: the audible bow change.
- **Slurs.** A new note on a string whose bowed note is still held is a slur: the bow keeps going and only the stop moves. It is a slide or a jump, following Legato Style (Auto: a jump up to two semitones, a slide beyond).
- **Release.** The bow lifts over about 30 ms (force and speed fall to zero), and the bow-contact loss goes. The stopping finger lifts as for any note (Release Decay). A pizz note on a bowed string takes the bow off at once.

### 2.4 The playable window, measured

Bow Pressure is a fraction of F_max. Helmholtz motion (one slip per period, stuck ≈ 1 − β) was measured over all four strings, three materials and two velocities:

| Bow Pressure | Result |
|---|---|
| 0.25–0.45 | Double slips on the low strings (surface sound) |
| 0.5–1.0 | Helmholtz motion everywhere |
| 1.1–1.5 | Extra slips and period doubling (raucous), first on the high strings |

The default is 0.7, near the geometric centre of the window. The measured upper edge, about 1.0–1.5 × F_max, agrees with Schelleng's estimate to within a factor of 1.5. That is a useful check of Z, μs − μd and β in the model.

## 3. Checks (tests/test_Arco.cpp)

- **Friction:** sticking cancels the free slip exactly; sliding lies on the curve; hysteresis in the overlap region; no force with the bow off.
- **Helmholtz:** 1 ± 0.12 slips per period, stuck 0.78–0.92, for notes E1–G2 and D3/G3 on steel, synthetic and gut, at velocities 0.3 and 0.8.
- **Schelleng:** at 0.25 the E string double-slips; at 1.5 the G string period-doubles.
- **Pitch:** stopped notes within 5 cents on average (see sustain easing). Low strings go sharp with the bowed amplitude (tension modulation): on steel the open E is +18, +36 and +60 cents at velocities 0.3, 0.6 and 0.9, the open A +7, +12 and +21; synthetic and gut about two thirds of that. A rough check agrees: the Helmholtz motion of the E string at mf (0.26 m/s, β 0.11) is about 7 mm at the middle, which stretches the string enough to raise the tension about 4 %, about 37 cents. The amount depends on estimates (the strings' axial stiffness, fitted to the pizz glide, and the bow speed), so it is a candidate for listening checks. The Eco string has no tension modulation and stays in tune.
- **Sustain and release:** the level stays within 2 dB while bowed. After release the string itself falls by more than 40 dB; the open strings it set ringing may go on.
- **Strokes:** directions alternate; slurs keep the bow and its direction; CC11 at 0.2 is more than 6 dB quieter.
- **Attacks:** Helmholtz motion within 0.5 s, and within 0.9 s on the open E and A strings, for 45 cases.
- **Other:** the G0 keyswitch; a pizz takes the bow off; Eco bows arco notes (§5); the result is identical in blocks of 1 and 512 samples.
- Real-time safety (no allocation) and the soak test include arco.

**CPU:** four strings bowed take 2.3 % of one core at 48 kHz, against 1.4 % for four plucked strings, on the CI-class machine.

## 3a. Spiccato, tremolo, col legno

- **Spiccato:** the bow lands with a 12 ms attack, draws for 140 ms at velocity 0 down to 60 ms at velocity 1, then lifts with the fast (8 ms) settling time instead of the 30 ms note-off lift. The string then rings freely until the note ends, with the left hand still down.
- **Ricochet** (Ricochet 2–6, with Spiccato): the stroke is thrown. Each contact lasts 30 ms; the bow is in the air for 60 ms after the first and 0.85 × as long after each later one, landing 0.85 × as hard, in the same direction and still moving (a bouncing stick speeds up: about 11 bounces per second at first, 16 by the sixth) [est]. Between bounces the force falls with a 1.5 ms time constant: with the usual 8 ms the bow never left the string between the later, closer bounces. A note-off ends the bounces.
- **Tremolo:** strokes at the full sustained speed with a 5 ms reversal and 1.2 × the bow pressure (at most Schelleng's maximum); the low-note slow start (§2.3) does not apply. The direction flips every 1 / Tremolo Rate seconds while the note is held. Overlapping notes on the string slur (the left hand moves, the tremolo goes on).
  - Measured as the share of time in clean Helmholtz motion (one slip per period within ±12 %) over E1, A1, D2, G2, A2 × 3 materials × 2 velocities × 6, 8, 10, 12 strokes/s: the first version (0.6 × speed, 10 ms, 1 × pressure) 24 %; this one 42 %. More pressure (1.3 ×) gave no more clean time and detuned the A2 test note by up to 30 cents (the flattening effect near the force limit); less pressure (0.5–0.7 ×) dropped it to 4–9 %. Easing the force at the turnaround was tried in the first round and did not help.
  - The low strings are still the roughest (E1 about 30 % clean at 8 strokes/s, 20 % at 12/s), which a real bass shares to a degree.
- **Col legno battuto:** a half-sine force of 0.6–3 N (by velocity) over 1.5 ms, 8 mm wide, towards the fingerboard at the bow's contact point, plus a short band-passed click of wood (3.2 kHz). With 5 N the strike spiked: it reaches the fingerboard's contact range on the middle strings. Measured 10–15 dB below a pizz of the same velocity.

## 4. Not done yet

- Explicit torsional modes and a thermal friction model (Woodhouse 2003). These would replace the bow-contact loss and might shorten the low-string attacks.
- Sul ponticello / sul tasto presets, col legno tratto (drawing with the stick).
- Bow position or pressure on MPE timbre (CC74 still sets the pluck position).
- Steady arco notes sit on the body's resonances: C2 is about 15 dB louder than F2 because of the A0 air mode at 66 Hz. Real basses show this effect, but the body model was fitted to pizz averages, so its size is not checked.

## 5. The Eco engine's bowed string

`BowedWaveguide` is the classic digital-waveguide bowed string (McIntyre, Schumacher & Woodhouse 1983; Smith 1986), with the same `BowFriction` solver and the same bow driver (`BassEngine::updateBow`: speed, Schelleng force, strokes, spiccato and tremolo).

- **Loops:** bow → bridge → bow (bridge loss filter, as the plucked Eco string's, plus a corner-rounding pole while the bow touches) and bow → nut → bow (first-order allpass for the fraction of a sample, plus its own corner-rounding pole while the bow touches), both inverting. With no bow force the string's velocity at the bow is the sum of the two incoming waves; the friction force adds F/(2Z) to both outgoing waves (Y = 1/(2Z)). The output is the bridge force, 2Z × the wave at the bridge, scaled by `kEcoBowGain` to sit within ±6 dB of the Eco pluck.
- **Corner rounding:** measured over 99 cases (11 notes E1–D4, pressures 0.5/0.7/1.0, velocities 0.3/0.6/0.9), counting the notes that settle into one slip per period:

| Rounding (one-pole corner, × f0) | Clean |
|---|---|
| none | 16 / 99 |
| bridge side 35 (first version) | 48 / 99 |
| bridge side, Standard engine's contact-loss law | 10–15 / 99 |
| both sides 35 / 35, 20 / 20, 12 / 12 | 68, 70, 78 / 99 |
| 35 / 12, 20 / 8, 12 / 8 | 76, 87, 95 / 99 |
| **10 / 6 (now)** | **97 / 99** |

  Rounding on the nut side as well was the missing piece: the corner passes the bow from both directions. The heavier rounding also brings the spectrum close to the Standard engine's bowed string (6th harmonic −35 dB re the fundamental against −36; 12th −42 against −49), where the first version was much brighter (−15, −24).
- **Pitch:** the friction flattens the rounded loop by 3–15 cents (more at loud dynamics), so while the bow touches, the loop is tuned 9 cents sharp: the mean error over B0–G4 at velocities 0.3, 0.6 and 1 is then +0.3 cents, the worst 7.6. The first version was within 1.5 cents where it settled, but its double-slipping notes read up to an octave off.
- **Contact changes:** the rounding poles and the sharp tuning fade in and out over 10 ms as the bow lands and leaves (retuned every 16 samples), instead of switching at once. The switch clicked on each ricochet bounce and spiccato lift: at lift-off the transient (second difference) was 92–404 × the ringing that followed, now 39–150 ×, the rest being the free string's own sharper corner.
- **Result:** close to the Standard engine for sustained notes. Attacks are less varied, and the bow-noise character is simpler.
- **Col legno in Eco:** a small, narrow pluck (0.2 × the amplitude, 0.3 × the contact width) with the stick's click; about 14 dB below the Eco pizz, as in the Standard engine.
- **Not in Eco:** harmonics, pitch bends and vibrato, the low-C extension's clack.
