# Standup-N-Slap — Research Summary

This summary combines three research passes made in December 2026: instrument acoustics, playing technique, and synthesis/plugin technology.

How to read the tags:
- **[cited]**: the value appeared in the source listed at the end.
- **[est]**: an engineering estimate. Verify or measure it before treating it as fact (see Plan §9, Measurement campaign).

Network limits during research: several primary PDFs could not be opened in full (unibw.de, phys.unsw.edu.au, dafx.de, core.ac.uk). The values attributed to those papers come from abstracts and search excerpts. The full texts to read first are in §8.

---

## 1. The instrument (acoustics)

### 1.1 Strings

| Quantity | Value | Status |
|---|---|---|
| Scale length (3/4 bass) | 103.5–105 cm; default 1.05 m | [cited] maker specs |
| Tuning | E1 41.2, A1 55.0, D2 73.4, G2 98.0 Hz; optional B0 30.9 / C1 32.7 Hz | [cited] |
| Tension, gut | about 145–161 N per string (G plain 2.10 mm ≈ 145 N … wound E ≈ 161 N) | [cited] Gamut |
| Tension, steel (Spirocore medium) | about 300–324 N; Solo set about 250 N | [cited] (forum compilation) |
| Inharmonicity B, f_n = n f0 √(1+Bn²) | 1e-5 … 5e-4; steel ≈ 1e-4, plain gut ≈ 3e-4 | [est], from B = π³Ed⁴/(64TL²) |
| String-to-board gap ("action") at end of board | G ≈ 4–7 mm, E ≈ 7–10 mm; slap players set it lower | [cited] luthier/forum |

Notes on the strings:
- Steel runs at roughly 2× the tension of gut. Higher tension means less excursion per newton, longer sustain, and more "DIIING".
- Gut gives "BOOM" with a dull "clickety-clack" click. It pulls further off the board, so it is preferred for slap [cited, practitioner].

### 1.2 Damping and decay

- Measured on an E string: τ = 0.45 s, Q = 57, which gives a fundamental T60 ≈ 3.1 s [cited, Bavu/Smith/Wolfe 2005].
- Per-partial T60 falls with frequency. Fit it with T60(f) = T0 / (1 + (f/fc)^p).

| | Fundamental | ~200 Hz | ~1 kHz |
|---|---|---|---|
| Steel | 3–8 s | 1–3 s | 0.2–0.5 s [est] |
| Gut | 1–3 s | — | < 0.15 s [est] |

- Gut has about 2–3× shorter overall decay. Its upper partials are gone within 100–300 ms, leaving the "thump" [est; practitioner sources agree qualitatively].
- **Two-stage decay** [mechanism cited]:
  - The bridge admittance perpendicular to the top is much larger than the parallel one.
  - So the vertical polarisation decays fast (about 0.3–1 s) and the horizontal one slowly (2–8 s, steel) [est].
  - A small detune between the two polarisations (0.1–1 cent) gives beating [est].
- **Tension-modulation pitch glide** (Kirchhoff–Carrier):
  - The note starts about +10–25 cents sharp on a hard pluck and relaxes over 50–300 ms. The glide scales with amplitude² [est].
  - It is part of the steel-string jazz "growl".

### 1.3 Body

| Feature | Frequency | Q | Status |
|---|---|---|---|
| A0 air (Helmholtz) | ≈ 64 Hz (range 51–92 Hz across instruments) | 10–20 | [cited] / Q [est] |
| B1 / main corpus | ≈ 100 Hz | 15–40 | [cited] / Q [est] |
| T1 / A1 | ≈ 112–115 Hz | 15–40 | [cited] laser vibrometry |
| C3 | ≈ 155 Hz | 15–40 | [cited] |
| Dense modal region | > 300–400 Hz | — | [est] |
| Wolf tone | 95–110 Hz (G2–A♯2); worst on the A, D and E strings | — | [cited] |
| Bridge in-plane hump | ≈ 300–900 Hz | broad | [est] (violin scaling; student report shows ≈ 300 Hz) |

**Radiation and the floor:**
- Below A0 the body radiates very poorly: about −40 dB within one octave below 64 Hz [cited, Askenfelt via summary].
- The end pin and stage floor add ≥ 5 dB at 30–60 Hz in the hall [cited, Guettler et al. JASA 2008/2012].

**Missing fundamental:**
- The fundamentals of E1–A1 are barely radiated. Their pitch is carried by harmonics 2–5, which fall in the body-mode region.
- Radiated energy concentrates at about 60–250 Hz, with a secondary presence at 300–900 Hz and a steep roll-off above about 1–1.5 kHz [est].

**Directivity:** roughly omnidirectional below about 250 Hz. It is strongly directional at the 500 Hz and 1 kHz octaves, and varies by up to 4.2 dB from note to note [cited].

### 1.4 Sympathetic resonance

- Open strings ring where harmonics coincide. In fourths tuning, the 4th harmonic of one string equals the 3rd harmonic of the next (E1×4 ≈ A1×3 ≈ 165 Hz).
- Level is about −20 to −35 dB relative to the played string [est].

---

## 2. Playing techniques and their acoustic signatures

### 2.1 Jazz pizzicato

- **Where:** at the end of the fingerboard or about 1" past it, i.e. β ≈ 0.25–0.35 of the string length from the bridge.
- **Comb filter:** a_n ∝ sin(nπβ)/n², so every 3rd–5th harmonic is weakened.
- Plucking over the fingerboard gives a rounder, "floppier" tone.

**Ray Brown / Clayton style:**
- The side of the index finger lies along the string, a wide soft contact of about 3–8 cm [est]. This acts as a spatial low-pass on the pluck.
- Finite release time of a few ms gives a temporal low-pass with a cutoff around 300–2000 Hz, depending on velocity [est].
- The string is pulled mostly **parallel** to the top, so the slow polarisation dominates and the note has a long bloom.
- Follow-through: the finger comes to rest on the next string. This adds a soft contact noise and partially damps the neighbouring string.

**Attack:**
- 5–30 ms of skin release plus body knock [est], then the spectral centroid falls over 200–500 ms.
- **Growl:** steel strings plucked hard near the end of the board graze the fingerboard (energy at about 200–800 Hz), combined with the pitch glide above.

**Variations:**
- Two-finger alternation: ±1–3 dB and small timbre differences between fingers.
- Thumb: darker and fleshier.

### 2.2 Slap (rockabilly, swing, psychobilly, bluegrass)

Naming varies by teacher. Dr. D calls the pull a "snap"; Didi Beck counts single, double and triplet slaps. The UI should explain both conventions. A slap figure is built from three separate acoustic events:

**A. Pull / snap click: the string springs back and hits the fingerboard.**
- The string is pulled perpendicular to the board, about 1–3 cm past the gap [est]. When released, the vertical wave strikes the board along a length of string, rebounds, and re-strikes for 1–4 periods (25–100 ms on E/A) [est].
- **Spectrum:**
  - A broadband impulse of 1–5 ms, with its useful "click" at about 2–10 kHz.
  - Commercial slap pickups are voiced at **4 kHz / 8 kHz**, and K&K/Vic's blenders boost the 5 kHz+ region [cited].
  - Fingerboard and neck "knock" sits at about 200–800 Hz [est].
- **It is pitched:** the rattle repeats at the string period, so the click follows the note. **A fixed noise sample is therefore wrong.**
- **Level:** about −6 to −15 dB RMS below the note peak, but it can seem as loud because of the ear's 2–5 kHz sensitivity [est]. Berklee's guidance is that the pull should not overpower the thumb.
- **Depends on:** action (lower gives more click), string tension and material (gut clacks, steel is sharper), and contact stiffness (exponent α ≈ 1.3–2.5) [est].

**B. Hand slap "clack": the palm or fingers drive several strings into the board.**
- Usually muted by the left hand and mostly unpitched.
- About 5–20 ms of broadband energy, strongest at 1–5 kHz, plus a body thump at 60–150 Hz [est].
- Smeared across strings. Darker than the pull click.
- At speed, palm, fingers and heel alternate, so each hit differs in timbre.

**C. The note itself:** a hard pull or pluck with a fat fundamental. With gut strings it decays fast (0.3–1 s), which leaves room for the slaps.

**Rhythm:**
- Note on the beat, slap(s) on the subdivision.
- Single slap = note + 1 slap. Double = note + 2 slaps (sixteenths). Triplet = note-slap-slap in triplets.
- A common feel is notes on 1 and 3 with slaps backing beats 2 and 4, so the bass doubles the snare.
- Swing slap (Milt Hinton) uses multiple-slap ornaments. Bluegrass is sparser. Psychobilly is fast double and triple slaps through heavily amplified click.

### 2.3 Snap / Bartók pizzicato

- Same physics as the slap pull, but with a larger pull and no hand slap. The impact is about 6–12 dB hotter [est].
- Repeated snaps make gut strings stretch flat. Possible "string fatigue" detune easter egg.

### 2.4 Noises in place of fret noise (the upright has no frets)

| Noise | Mechanism | Character [est] |
|---|---|---|
| Fingerboard buzz / rattle | String grazes the board beyond the stopping finger when amplitude > gap | Sitar-like 1–5 kHz buzz, decays over 50–300 ms. Strongest on E/A and on low setups |
| Left-hand stop thump / hammer-on | Fingertip hammers the string onto the ebony | Body thud at 60–150 Hz plus a pitched onset 10–20 dB below a pluck |
| Left-hand pull-off pizz | Left finger plucks sideways | Softer, duller attack |
| Ghost / dead note | Left hand rests on the string while the right hand plucks | 30–80 ms thud, little or no pitch. Used on 2 and 4 in walking and rockabilly |
| Slide / glissando squeak | Finger friction on the winding | Band-limited hiss at 1–6 kHz whose level ∝ slide speed. Roundwound is loudest; flatwound and gut are quiet. Pitch moves continuously, with no "fret ladder" |
| Finger release / string stop | Left hand lifts, or right hand damps | Small click or thump |
| Open-string ringing | Undamped open strings | Sympathetic halo at −25 to −40 dB |
| Follow-through rest-stroke | Plucking finger lands on the next string | Soft contact plus partial damping of that string |

### 2.5 Arco and extended techniques (later phases)

- **Arco:** Helmholtz stick-slip, constrained by the Schelleng bow-force window and Guettler attack triangles. Bass attacks take 50–200 ms to settle. Rosin hiss.
- **Col legno battuto:** a hard narrow tick of 10–30 ms.
- **Sul ponticello:** a bright, nasal tone from plucking or bowing near the bridge.
- **Natural harmonics:** at L/2, L/3, L/4, L/5, L/6 (52.5, 35, 26, 21, 17.5 cm). Modelled as a light damping point at a node.

### 2.6 Vibrato and portamento

- **Vibrato:** double-bass vibrato averages **5.17 Hz with a 19-cent width** [cited, Mick 2025], narrower than cello (about 5.5 Hz / 26 c).
  - Defaults: 4.5–5.5 Hz, 10–25 c, starting 150–300 ms after the attack.
- **Jazz scoops:** start 1–3 semitones below the target and take 50–150 ms.
- **Rockabilly:** big slides at the end of a phrase, and fall-offs into a slap. Slides run at 50–300 ms per octave [est].

---

## 3. Recording chain (what listeners expect "upright bass" to sound like)

| Source | What it captures | Tonal signature |
|---|---|---|
| Mic in front of the bridge, 15–30 cm (LDC, slightly above the bridge) | Body radiation | Natural. Proximity effect plus A0 makes an f-hole position boomy. Omnis avoid the proximity effect |
| Second mic at the neck/shoulder | Left hand and slap | Articulation, finger noise |
| Bridge-wing piezo (Underwood) | Force at the bridge, through the bridge modes | Bright, mid-heavy, "quacky". Little body low end |
| Adjuster-wheel piezo (Full Circle) | Force at the bridge foot | More even, can sound nasal |
| Under-foot film (Realist) | Bridge foot plus top coupling | Dark and woody. Good for arco |
| Magnetic (Krivo, Gollihur) | String velocity near the end of the board (steel strings only) | Between an upright and a P-bass. Picks up the slap click |
| Fingerboard slap pickup (K&K Bass Master RB, Shadow RB-PRO) | Board vibration and contact | Almost no note, all click. Voiced at 4 or 8 kHz. Blended with the bridge pickup |

---

## 4. Synthesis methods (state of the art, late 2026)

| Method | Realism of slap | CPU | Control | Notes |
|---|---|---|---|---|
| Digital waveguide (DWG) / extended Karplus-Strong | Lumped collisions only (Rank & Kubin 1997) | Very low | Excellent | Thiran fractional delay, loss filter, dispersion allpass. SWAM uses DWG |
| Commuted synthesis | Pizz excellent; slap breaks the LTI assumption | Very low | Good | Body IR folded into the excitation; the strongest body modes are pulled out as biquads |
| Modal synthesis | Good, with point/few-point obstacles (Issanchou JSV 2017, Appl. Acoust. 2018 — electric bass slap/pop) | Low–medium, SIMD-friendly | Excellent: pluck/pickup positions are just weights | IK MODO BASS 2 (rockabilly upright with slap) is modal |
| FTM (Trautmann & Rabenstein) | Slapped string with frequency-dependent loss (ICASSP 2002) | Low–medium | Good | Equivalent to DWG/modal in the linear case |
| FDTD + collision | Best: distributed fingerboard, rattle and buzz emerge on their own | Medium–high | Good | Bilbao/Torin DAFx-14; Ducceschi/Bilbao/Desvages ICA 2016 (double-bass D string). **Real time since DAFx-24:** Bilbao et al. IEQ/SAV guitar with fretboard collision, and Bhanuprakash/van Walstijn/Chatziioannou non-iterative collision updates |
| Hybrid (samples plus a model) | Good for transients | Low | Medium | Samplemodeling Solo Double Bass |
| Neural (DDSP, DMSP, RAVE/BRAVE) | Not controllable enough | Medium–high | Weak | Use offline for parameter fitting, or as small residual-noise generators |

The DWG survey to start from is "Four Decades of Digital Waveguides" (arXiv 2604.12878, 2026), which includes code.

**Body modelling options:**
- Modal biquad bank for the strong modes below about 300 Hz, plus a short partitioned IR for the dense high-frequency region. Gardner zero-latency or non-uniform partitioning (FFTConvolver, MIT).
- Or commuted excitations.
- Measure the body with an impact hammer or shaker at the bridge in both directions, with the strings damped, at several mic positions and with/without floor contact.

---

## 5. Plugin technology (late 2026)

**Framework:**
- **JUCE 8/9** (AGPLv3, or commercial; the free Starter tier covers ≤ $20k/yr revenue [verify on juce.com]). JUCE 9 is out.
- **CLAP:** not native in JUCE as of 9.0.4. Use `clap-juce-extensions` (MIT) and check JUCE 9 compatibility.
- **VST3 SDK is MIT** since 3.8 (October 2025). VST trademark rules still apply.
- Alternatives:
  - iPlug2: liberal licence, but effectively pre-release; iPlug3 started in 2026.
  - Rust: nih-plug is in maintenance mode; nice-plug is the successor. Neither supports AU.

**Tooling:**
- Pamplejuce template (CMake, Catch2, pluginval, GitHub Actions on macOS/Windows/Linux, codesign, notarisation).
- `auval -v aumu <sub> <mfr>`; `xcrun notarytool submit --wait` then `stapler staple`.
- macOS universal binary: `CMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.
- Windows: Azure Trusted Signing.

**Expression:**
- JUCE `MPESynthesiser` for per-note bend, pressure and timbre.
- JUCE's VST3 Note Expression support is minimal. CLAP note expressions are cleaner.

---

## 6. Competitive landscape

| Product | Method | Upright slap? |
|---|---|---|
| IK MODO BASS 2 | Modal | Yes ("Rockabilly" upright). The main modelled competitor |
| Audio Modeling SWAM Double Bass v3 | DWG (plus behavioural sample elements?) | Not documented; arco and pizz focus |
| Ample Bass Upright | Samples | Yes (13 articulations incl. slap, pop, tap) |
| NI Session Bassist – Upright | Kontakt samples plus patterns | Yes |
| Spectrasonics Trilian | Samples | Not confirmed for the upright |
| Samplemodeling Solo Double Bass | Hybrid | Not documented |
| AAS String Studio VS-3, Logic Sculpture | Generic modelled strings | Only as a preset recipe |

No independent comparison of upright slap realism was found. Our own blind A/B tests can fill that gap and serve as a marketing claim.

---

## 7. Reference listening list

| Style | Players and recordings |
|---|---|
| Rockabilly | Bill Black (Elvis Sun sessions 1954–55: "That's All Right", "Baby Let's Play House"), Lee Rocker (Stray Cats; plays steel and gut basses) |
| Psychobilly / modern | Kim Nekroman, Jimbo Wallace (Reverend Horton Heat), Didi Beck |
| Swing / early slap | Milt Hinton (Cab Calloway, from 1937), Pops Foster, Bill Johnson |
| Blues | Willie Dixon (Chess) |
| Jazz pizz | Ray Brown, Charles Mingus (gut, growl, slides), Paul Chambers, Scott LaFaro, Ron Carter, NHØP, Christian McBride, John Clayton |
| Roots | Mark Rubin, Joe Fick |
| Extended technique | Mark Dresser |

---

## 8. Key sources (read in full before Phase 2)

**Instrument acoustics:**
- Askenfelt, "Double Bass", in Rossing (ed.), *The Science of String Instruments*, Springer 2010, ch. 15. https://link.springer.com/chapter/10.1007/978-1-4419-7110-4_15
- Askenfelt, "Eigenmodes and tone quality of the double bass", STL-QPSR 4/1982.
- Fleischer, "Basses II: Diagnosis" (string time constants). https://www.unibw.de/lrt4/veroeffentlichungen/
- Brown, ISMA 2004 plate modes; Vienna dissertation 2004. https://awbmusic.com/wp-content/uploads/2021/06/2004_Acoustical_Studies_on_the_Flat_backed_and_Round_backed_Double_Bass.pdf
- Guettler, Buen, Askenfelt, "Double basses on the stage floor", JASA 131:795 (2012); Guettler, JASA 123(5):3198 (2008).
- Bavu, Smith, Wolfe, "Torsional waves in a bowed string", Acta Acustica 2005. https://arxiv.org/pdf/physics/0505059
- Wollman, Smith, Wolfe, ISMA 2010. https://www.phys.unsw.edu.au/jw/reprints/WollmanISMA2010.pdf

**Collision and slap modelling:**
- Ducceschi, Bilbao, Desvages, "Modelling collisions of nonlinear strings against rigid barriers", ICA 2016. http://www.ness.music.ed.ac.uk/wp-content/uploads/2016/12/ICA2016-0560.pdf
- Bilbao & Torin, DAFx-14 fretboard. https://www.dafx14.fau.de/papers/dafx14_stefan_bilbao_numerical_simulation_of_s.pdf
- Bilbao, Torin, Chatziioannou, ISMA 2014. https://www.arxiv.org/pdf/1501.01493
- Desvages & Bilbao, DAFx-15. https://www.ntnu.edu/documents/1001201110/1266017954/DAFx-15_submission_71.pdf/680773a8-e63b-4bf8-8e15-e83f8b75f96b
- Desvages, PhD thesis, Edinburgh 2018. https://era.ed.ac.uk/bitstreams/339a88bd-99b0-4a6d-b0f4-3dff86a836b2/download
- Bilbao, Russo, Webb, Ducceschi, "Real-Time Guitar Synthesis", DAFx-24. https://cris.unibo.it/retrieve/72eb6e06-6400-4de1-9e26-7c57443b4689/dafx24.pdf
- Bhanuprakash, van Walstijn, Chatziioannou, DAFx-24 paper 40. https://dafx.de/paper-archive/2024/papers/DAFx24_paper_40.pdf
- Ducceschi et al., JASA 2021 collision schemes. https://cris.unibo.it/retrieve/3a730db0-65eb-4ac6-b523-0fd2ad2914cd/10.0005008-2.pdf
- Issanchou et al., JSV 2017 (modal + obstacle). https://hal.science/hal-01461730v1/file/Issanchou_contactmodalJSV.pdf
- Issanchou et al., ISMA 2017. https://perso.ensta-paris.fr/~touze/PDF/ISMA_2017_paper_15.pdf
- Issanchou et al., Appl. Acoust. 2018 (electric-bass slap and pop).
- Rank & Kubin, "A waveguide model for slapbass synthesis", ICASSP 1997. https://www2.spsc.tugraz.at/people/franklyn/ICASSP97/pdf/author/ic970443.pdf
- Trautmann & Rabenstein, FTM slapped string, ICASSP 2002. https://cris.fau.de/converis/portal/publication/123559744

**Waveguide techniques:**
- Tablas de Paula, Smith, Välimäki, Reiss, "Four Decades of Digital Waveguides", 2026. https://arxiv.org/pdf/2604.12878
- J.O. Smith, PASP: commuted synthesis, two polarisations, tension modulation. https://ccrma.stanford.edu/~jos/pasp/
- Tolonen, Välimäki, Karjalainen, "Modeling of tension modulation nonlinearity in plucked strings", IEEE TSAP 8(3), 2000.

**Datasets:**
- Fraunhofer IDMT bass synthesis and the IDMT-SMT-Bass dataset (11 techniques). https://www.idmt.fraunhofer.de/en/publications/datasets/bass_synthesis.html

**Playing technique:**
- Mick, "An Analysis of Double Bass Vibrato", 2025. https://dx.doi.org/10.1177/19484992241238989
- Dr. D slap series (NoTreble). https://www.notreble.com/buzz/2010/02/01/the-lowdown-with-dr-d-upright-slap-bass-rockabillypsychobilly-etc-intro-part-1-of-3/
- Art of Slap Bass (Didi Beck). https://www.artofslapbass.com/rockabilly-slapbass-by-didi-beck/

**Pickups:**
- K&K Bass Master RB: https://www.kksound.com/bass-master-rb
- Shadow SH-RB-PRO: https://www.shadowelectronics.com/products/sh-rb-pro
- Gollihur blend guide: https://gollihurmusic.com/pickups-and-microphones-getting-a-good-blend/

**Plugin stack:**
- VST3 MIT licence: https://steinbergmedia.github.io/vst3_dev_portal/pages/VST+3+Licensing/VST3+License
- JUCE licence tiers: https://forum.juce.com/t/amendments-to-the-juce-end-user-licence-agreement-for-juce-8/61265
- clap-juce-extensions (free-audio).
- Pamplejuce (sudara).
