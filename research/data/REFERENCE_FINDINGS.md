# Reference findings: freely licensed double-bass recordings

Generated 2026-12-09 by `research/analysis/report.py` and `aggregate.py` over the
corpus in `research/data/manifest.yaml`. The corpus is 161 files, 211 analysed notes,
and about 82 MB; the sources and licences are in `SOURCES.md`. The numbers that a synth
can load are in `research/data/reference_params.yaml`. Every value there carries
`n` (notes) and `n_files`.

Reproduce:

```bash
python research/data/fetch_corpus.py
python research/analysis/report.py research/data/audio --out research/renders/reference_report \
    --manifest research/data/manifest.yaml
python research/analysis/aggregate.py research/renders/reference_report/summary.json \
    --yaml research/data/reference_params.yaml --md /tmp/tables.md
```

Per-file JSON and diagnostic PNGs go to `research/renders/reference_report/`, which is
gitignored. Each PNG shows:
- the spectrogram with the tracked partials;
- decay fits for partials 1, 2, 4 and 8;
- the glide;
- the high-frequency envelope with the spectral centroid;
- the attack spectrum against the sustain spectrum;
- the LTAS.

## What the corpus is (and is not)

| Source | Instrument / strings | Techniques | Caveats |
|---|---|---|---|
| Sneakybass (CC0) | 1958 Rubner, **Spirocore steel**, fifths tuning C1-G1-D2-A2, about 20–30 c flat | pizz (pp), ghost, muted, fingering and release noise | Very quiet playing, so SNR is low and glide is small; long low-frequency decays |
| VSCO 2 CE (CC0) | Orchestral solo contrabass, strings unknown | pizz at 2 dynamics (v1 soft, v3 loud) | Apparent T60 is about 3 s at **every** frequency up to 2 kHz, which is consistent with room reverb in the samples (inferred, not documented), so its high-frequency T60s are not trusted |
| Philharmonia (CC BY-SA 3.0, no resale "as is") | Orchestral bass, strings unknown | pizz (p, plus phrases at p/mf/f), **snap/Bartók pizz (ff)**, col legno | **MP3**, and single notes last only about 1 s, so their T60s are censored to about 3 s or less |
| SSO (CC Sampling+ 1.0) | Solo bass, origin undocumented | pizz | Dynamic unknown |

There is **no isolated rockabilly slap** (pull click, hand-slap clack) and **no
gut-strung** material. Snap pizz is the only proxy for the slap-pull click, and it comes
from a single MP3 phrase of 12 notes. Every slap number below is therefore indicative
only.

Pitch analysis of phrase notes (snap phrase, pizz phrases) is labelled by the measured
f0. Tremolo and glissando files are analysed per file but left out of the aggregate.

## Headline numbers against docs/RESEARCH.md

Medians, with the interquartile range in brackets, n = notes. "E-register" means MIDI
28–32, assigned to the E string by lowest position. "Agree?" compares against the
[est]/[cited] value in RESEARCH.md.

| Quantity | RESEARCH.md | Measured | Agree? |
|---|---|---|---|
| Inharmonicity B (pizz, all notes with B > 0) | 1e-5 … 5e-4; steel ≈ 1e-4, gut ≈ 3e-4 [est] | **1.4e-4** [5.2e-5, 3.1e-4], n=107. E 9.6e-5, A 1.2e-4, D 1.2e-4, G 1.6e-4, above G2 2.3e-4. Steel Sneakybass 3.3e-4 [1.2e-4, 6.4e-4]; VSCO 1.7e-4; Philharmonia 9e-5; SSO 5e-5. 24 % of notes give B ≤ 0 (unmeasurable) | **Range agrees.** Steel was 2–3× above the "≈1e-4" estimate in Sneakybass (low-SNR, mode-pulled partials widen the spread) |
| Fundamental T60 (partial 1) | steel 3–8 s, gut 1–3 s [est]; E string 3.1 s [cited, Bavu 2005] | E-register **5.9 s** (n=16); A 3.2; D 4.5; G 2.9; above G2 2.4. Steel pp Sneakybass E/C: 13–18 s. Censored Philharmonia: 1.5–2.8 s | **Mostly agrees** with the steel range. Quiet steel low notes decay far longer (amplitude-dependent losses are absent at pp) |
| T60 around 200 Hz (all partials in 120–250 Hz) | steel 1–3 s [est] | **3.9 s** [2.8, 6.2], n=166. Sneakybass 4.9, SSO 5.7, Philharmonia 2.3 (censored) | **Disagrees**: the measurement is about 1.5–2× longer |
| T60 around 1 kHz (partials in 1–2 kHz) | steel 0.2–0.5 s; gut < 0.15 s [est] | **1.3 s** [0.6, 2.6], n=91. Sneakybass 0.74, SSO 1.0, Philharmonia 0.58; VSCO 2.7 (reverb). 2–4 kHz: 0.68 s | **Disagrees**: 2–5× longer than estimated. Even the driest sources give 0.6–1.0 s. Room reverb inflates some of this, but RESEARCH's high-frequency loss estimate looks too strong for steel |
| T60(f) = T0/(1+(f/fc)^p), pooled fit over all pizz partials | (form only) | T0 **5.3 s**, fc **550 Hz**, p **1.06** (772 partials, log-residual rms 0.68, so roughly ×2 scatter). Per-note fits are degenerate (fc IQR 180 Hz–20 kHz), and so are the per-string fits for E/high | New. Use as the default loss-filter target; the band table below is the more robust form |
| Two-stage decay | vertical 0.3–1 s, horizontal 2–8 s (steel) [est]; mechanism [cited] | A clear two-stage on partial 1 in only **8 %** of pizz notes (G string 22 %). When present: knee **0.84 s** at about **−28 dB**, fast T60 **1.6 s**, slow **7.8 s** (n=10). Broadband envelope two-stage in 15–48 % per string, knee 0.7–1.1 s, fast T60 1.7–3.3 s | **Partly agrees**: the mechanism is visible, but the fast stage is 2–4× slower than estimated and rare. That fits players plucking mostly parallel to the top. The knee sits about 25–30 dB down, so it matters for the tail and not for the attack |
| Pitch glide, size | +10–25 c on a hard pluck, scales with amplitude² [est] | E-register early offset **+10.5 c** [−0.8, +25.6] (n=22). Open E **+15 c** [9, 22]. Fitted offset at 50 ms on E: **+28 c** [11, 33]. Same note soft vs loud (VSCO E1): **+8/+14 c vs +23/+26 c**. Snap pizz: +14 c early, +33 c at 50 ms. A/D/G strings: about 0 ± 5 c, rarely significant | **Agrees** on size and on growth with level. The glide is concentrated on the E (and C) string at these dynamics |
| Pitch glide, time constant | 50–300 ms [est] | E **53 ms** [33, 154] (n=14); all notes 50 ms [28, 145]; snap 147 ms [58, 195] | **Agrees at the short end.** Typical tau is about 30–55 ms for normal pizz and longer for snap |
| Pizz attack / centroid | 5–30 ms skin release; centroid falls over 200–500 ms [est] | Attack centroid **720 Hz**, falling half-way in **17 ms** to about 220 Hz by 100 ms. Energy above 2 kHz during the attack is **−51 dB re note peak**: an orchestral pizz has essentially no click | **Disagrees** on the centroid time course: tens of ms, not hundreds. Caveat: these are orchestral and quiet pizz, not hard jazz pizz |
| Slap/snap click level | slap pull −6 … −15 dB RMS re note peak; snap 6–12 dB hotter [est] | Snap pizz click (> 2 kHz RMS over its duration) **−2.5 dB** [−7.5, −1.0] re note peak (E −2.2, A −4.4) | **Consistent** with "slap −6…−15 plus 6–12 dB" |
| Click duration / rebounds | 1–5 ms impulse; rattle 1–4 periods, 25–100 ms on E/A [est] | Snap: **28 ms** [27, 33] until the > 2 kHz envelope is 20 dB down, **2–3 impacts** within 20 dB, a second impact at about 1.1–1.2 T on E1 (see plot `…snap-pizz__n0.png`) | **Agrees** at the short end (about 1–2 periods) |
| Click spectrum | broadband, useful 2–10 kHz; pickups voiced 4/8 kHz [cited] | Snap attack is roughly flat from 100 Hz to the 16 kHz MP3 limit, about **48 dB above the sustain** in 2–10 kHz. The 2–10 kHz band holds about **⅓ (−4.8 dB)** of the first-30 ms energy. Attack-minus-sustain peaks at **10–11 kHz**; attack centroid **9.7 kHz** | **Agrees** (broadband with a strong 2–10 kHz share). The click extends above 10 kHz, so do not low-pass it at 10 kHz |
| Click pitched (rattle at the string period) | the rattle repeats at the string period [est] | **Not confirmed.** Autocorrelation of the > 2 kHz envelope is weak (< 0.3) on 11 of 12 snaps. The one strong case gives lag/T = 0.81; others cluster near 0.75 or 1.9–2.0 T | **Inconclusive.** MP3, one player, and unsure phrase f0. This needs real slap recordings |
| Col legno battuto | hard narrow tick 10–30 ms [est] | High-frequency burst **62 ms** [19–70], **−18 dB** re note, attack centroid 4.9 kHz | Longer than estimated (includes the high-frequency ring of the string) |
| Ghost note | 30–80 ms thud, little or no pitch [est] | High-frequency burst **45 ms** [40–52]; attack centroid 1.0 kHz falling to 160 Hz by 100 ms; LTAS −20 dB edge at 141 Hz (very dark). Low-level ringing of other strings continues (broadband T60 1.5 s) | **Agrees** for the transient. Add a quiet sympathetic ring |
| Muted pizz | (n/a) | Broadband T60 **1.5 s** against 3.5 s for open pizz; partial T60s 1.3–1.8 s | New |
| LTAS (pizz, all notes, 1/3 octave, re max band) | energy at 60–250 Hz, secondary at 300–900 Hz, steep roll-off above 1–1.5 kHz [est] | Peak band **100 Hz**; within 3 dB from 63–125 Hz; −7.6 dB at 250 Hz, −12 at 400, −17 at 500, −29 at 1 kHz, about −38 dB above 2 kHz (the noise floor of the quiet sources); 31–50 Hz at −8 to −14 dB | **Agrees** on shape. The roll-off starts at about 300–400 Hz, earlier than "1–1.5 kHz". Above 2 kHz the level is set by the noise floor |
| Missing fundamental | fundamentals of E1–A1 barely radiated [est] | At 100 ms, E-register fundamental **−15 dB** re the strongest partial, and partial 2 is strongest in 19/26 notes. C1: −21 dB. A-register: the **fundamental is strongest in 11/18 notes** | **Agrees for E/C, disagrees for A1** (55 Hz sits near the A0 air mode) |
| Tuning | (n/a) | Median deviation from nominal within ±3 c for the E/A/D/G bins; Sneakybass C string about 23 c flat | Not relevant to the model |

## New observations worth modelling

1. **Partial beating against body modes.** Low partials near 100–125 Hz (the B1/T1
   region) show ±20–40 c frequency wobble at about 10–15 Hz during the first 0.5 s.
   Higher partials (6–11) stay steady within about ±5 c. This fits string–body mode
   splitting (coupled oscillators) and is a cue the Phase 4 bridge/body coupling should
   reproduce. It also pulls individual partials off the stiff-string law by 10–30 c,
   which is why the B fit uses robust outlier rejection.
2. **The glide is short and concentrated on the low string.** On E, about +10–30 c
   relaxes with tau ≈ 30–55 ms; on A/D/G at these dynamics it is barely measurable. A
   tension-modulation model whose glide scales with amplitude² and inversely with
   tension × length gives this naturally.
3. **Decays at very low frequency and low level are long.** On steel strings at pp,
   C1 and E1 partials show T60 of 13–20 s. The loss model should allow
   T0 > 10 s below about 60 Hz.

## Synthetic check of the analysis code

`python -m pytest research/analysis -q` runs **28 tests, all passing**. The tests feed
synthetic signals with known parameters and recover them within these tolerances:
- f0 ±0.5 c;
- B ±5 %;
- per-partial T60 ±5 %;
- the T60(f) law: T0 ±10 %, fc ±15 %, p ±15 %;
- two-stage slow T60 ±10 % and the knee;
- glide ±4 c and tau ±30 % (single and two-stage notes; no false glide on a steady
  note);
- onset ±3 ms;
- click level ±3 dB, duration within one period, rattle period ratio 1.00 ±0.05;
- LTAS slope and comparison.

Known limits:
- The fast stage of a two-stage decay that lasts only a few analysis windows is biased
  long, by up to 2×.
- The glide fit starts 2 periods after the onset (49 ms on E1), so c0 extrapolated to
  t = 0 is uncertain when tau < 50 ms. Use `glide_cents_50ms` or the observed early
  offset instead.
- MP3 sources limit click metrics above about 16 kHz and can add pre-echo.

## Unidentified file `research/data/audio/user/double-bass-1-57188.mp3`

This file appeared during the session. Its source and licence are unknown; see
`SOURCES.md`. It was analysed with `--segment` (38 notes, output in
`research/renders/user_file_report/`) and is **not** included in the aggregate.

It looks like a pizzicato line: median f0 84 Hz, a note about every 0.32 s.
- Clicks are weak: > 2 kHz energy −47 dB [−54, −36] re note peak, with attack centroid
  850 Hz.
- That suggests fingerstyle pizz rather than slap.
- 14 notes show a periodic high-frequency envelope, with lag/T 0.66 [0.5, 0.9].

If its licence permits analysis use, record it in `SOURCES.md` and add it to the
manifest.

## How to supply better recordings

The biggest gaps are **real slap** (pull click plus hand-slap clack) and **gut
strings**. Useful contributions (CC0 or CC BY, mono or stereo WAV at ≥ 44.1 kHz/24-bit,
mic 20–30 cm from the bridge, dry room, no processing):

1. Single notes on each open string (E, A, D, G): pizz at p, mf and ff, 3 takes each,
   left to ring until silent (≥ 8 s).
2. Slap pulls on each open string at mf and ff, and isolated hand slaps (palm, fingers,
   heel) with the strings muted, 3 takes each. If possible, record a fingerboard pickup
   on a second channel.
3. Snap (Bartók) pizz on each open string.
4. Ghost notes and left-hand muted plucks.

Put the files in `research/data/audio/<your_source>/` and add entries to `manifest.yaml`
(with sha256, licence and labels). Then rerun the three commands at the top. The
analysis needs only an f0 hint, which comes from the manifest's `midi` field.

## Generated tables

Produced by `aggregate.py --md`. Each cell is the median, with the number of notes in
brackets. "strings.X" are register bins (lowest-position assumption). "open_strings.X"
are true open strings of each instrument's own tuning; `G1_fifths` and `A2_fifths` are
Sneakybass's fifths-tuned G1 and A2 strings. Click metrics for ordinary pizz describe
the high-frequency attack of the note, not a separate click.

### pizz

| group | files/notes | f0 dev (c) | B | T60 p1 | T60 p2 | T60 p4 | T60 p8 | 2-stage p1 | knee p1 (s) | fast/slow p1 (s) | broadband T60 (s) | early glide (c) | glide sig. | tau (ms) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| strings.C_ext | 8/9 | -23 (7) | 1.9e-04 (8) | 18.10 (5) | 9.01 (9) | 10.80 (8) | 2.41 (5) | 0% (8) | - | - | 8.48 (9) | -0.1 (4) | 22% (9) | 56 (2) |
| strings.E | 29/34 | -1 (26) | 9.6e-05 (23) | 5.89 (16) | 4.34 (29) | 3.81 (25) | 2.66 (26) | 3% (29) | 0.64 (1) | 1.41/7.75 | 5.43 (31) | +10.5 (22) | 41% (34) | 53 (14) |
| strings.A | 21/21 | +1 (18) | 1.2e-04 (18) | 3.16 (18) | 2.98 (19) | 2.97 (19) | 2.78 (16) | 5% (21) | 1.40 (1) | 3.92/17.30 | 2.91 (21) | -17.1 (4) | 14% (21) | 37 (3) |
| strings.D | 20/20 | -0 (18) | 1.2e-04 (18) | 4.53 (19) | 3.61 (18) | 5.01 (14) | 3.00 (16) | 10% (20) | 0.84 (2) | 1.60/12.90 | 3.93 (19) | -1.0 (5) | 15% (20) | 22 (3) |
| strings.G | 23/23 | +3 (23) | 1.5e-04 (16) | 2.85 (23) | 3.94 (21) | 3.19 (19) | 2.27 (19) | 22% (23) | 0.88 (5) | 1.97/7.87 | 3.48 (23) | +4.2 (1) | 0% (23) | - |
| strings.high | 26/26 | -2 (26) | 2.3e-04 (17) | 2.35 (25) | 2.87 (26) | 1.10 (23) | 0.77 (20) | 4% (26) | 0.35 (1) | 1.02/5.47 | 2.40 (26) | +4.4 (5) | 19% (26) | 21 (5) |
| open_strings.A | 1/1 | -39 (1) | - | 3.65 (1) | 3.07 (1) | 2.97 (1) | 1.63 (1) | 0% (1) | - | - | 2.11 (1) | - | 0% (1) | - |
| open_strings.A2_fifths | 4/4 | -7 (4) | 4.1e-04 (4) | 2.55 (4) | 3.71 (4) | 2.60 (2) | 0.65 (4) | 25% (4) | 0.53 (1) | 1.28/3.54 | 2.93 (4) | - | 0% (4) | - |
| open_strings.C_ext | 4/4 | -34 (4) | 1.1e-03 (4) | 18.10 (4) | 21.40 (4) | 14.20 (4) | - | 0% (4) | - | - | 21.70 (4) | - | 0% (4) | - |
| open_strings.D | 7/7 | -3 (7) | 1.8e-04 (7) | 2.77 (7) | 3.10 (7) | 6.76 (5) | 4.54 (5) | 0% (7) | - | - | 2.99 (7) | - | 0% (7) | - |
| open_strings.E | 6/6 | -1 (6) | 1.3e-04 (5) | 9.54 (2) | 4.71 (6) | 5.52 (5) | 4.41 (6) | 0% (6) | - | - | 6.54 (6) | +15.1 (6) | 83% (6) | 38 (5) |
| open_strings.G | 2/2 | +2 (2) | 4.1e-04 (2) | 4.65 (2) | 4.16 (2) | 4.23 (2) | 1.77 (2) | 50% (2) | 0.51 (1) | 1.23/7.87 | 4.35 (2) | - | 0% (2) | - |
| open_strings.G1_fifths | 4/4 | +13 (4) | 6.6e-05 (2) | 13.00 (2) | 4.70 (4) | 6.34 (4) | - | 0% (4) | - | - | 12.40 (4) | - | 0% (4) | - |
| all | 121/145 | -0 (118) | 1.4e-04 (107) | 3.39 (106) | 3.64 (123) | 3.17 (109) | 2.31 (104) | 8% (128) | 0.84 (10) | 1.60/7.81 | 3.48 (135) | +5.4 (48) | 22% (145) | 50 (32) |

| group | click re note (dB) | click dur (ms) | 2-10 kHz frac first 30 ms (dB) | attack vs sustain 2-10k (dB) | centroid attack / 100 ms / 500 ms (Hz) | centroid half-time (ms) | rattle lag/T (acf>=0.3) | LTAS peak (Hz) | LTAS -20 dB edge (Hz) | 1-5 kHz re peak (dB) |
|---|---|---|---|---|---|---|---|---|---|---|
| strings.C_ext | -53.5 (9) | 86 (9) | -49.0 (9) | +20 (9) | 816/136/120 | 19 (9) | 1.06 (2) | 62 (9) | 79 (9) | -68 (9) |
| strings.E | -53.5 (34) | 112 (34) | -45.9 (34) | +17 (34) | 832/210/265 | 17 (28) | 0.48 (14) | 99 (34) | 178 (34) | -56 (34) |
| strings.A | -55.0 (21) | 156 (21) | -46.6 (21) | +13 (21) | 576/176/255 | 21 (21) | 0.51 (7) | 62 (21) | 79 (21) | -58 (21) |
| strings.D | -51.4 (20) | 62 (20) | -42.2 (20) | +24 (20) | 819/164/191 | 22 (18) | 0.56 (10) | 79 (20) | 125 (20) | -59 (20) |
| strings.G | -48.9 (23) | 74 (23) | -40.1 (23) | +26 (23) | 922/216/267 | 19 (19) | 0.59 (8) | 99 (23) | 157 (23) | -54 (23) |
| strings.high | -38.2 (26) | 81 (26) | -34.0 (26) | +27 (26) | 629/343/442 | 15 (20) | 0.85 (6) | 198 (26) | 282 (26) | -39 (26) |
| open_strings.A | -50.2 (1) | 25 (1) | -18.1 (1) | +12 (1) | 4630/147/296 | 30 (1) | - | 99 (1) | 157 (1) | -54 (1) |
| open_strings.A2_fifths | -44.8 (4) | 44 (4) | -38.3 (4) | +34 (4) | 1330/155/136 | 24 (4) | - | 99 (4) | 157 (4) | -55 (4) |
| open_strings.C_ext | -52.9 (4) | 48 (4) | -47.4 (4) | +28 (4) | 1040/121/94 | 17 (4) | - | 62 (4) | 79 (4) | -73 (4) |
| open_strings.D | -53.4 (7) | 56 (7) | -39.1 (7) | +30 (7) | 870/101/87 | 27 (7) | 0.52 (3) | 79 (7) | 125 (7) | -68 (7) |
| open_strings.E | -60.4 (6) | 481 (6) | -51.8 (6) | +10 (6) | 393/278/198 | 24 (5) | 0.47 (3) | 102 (6) | 224 (6) | -54 (6) |
| open_strings.G | -57.4 (2) | 53 (2) | -37.0 (2) | +20 (2) | 2600/143/284 | 15 (2) | 0.86 (1) | 99 (2) | 125 (2) | -56 (2) |
| open_strings.G1_fifths | -46.7 (4) | 42 (4) | -44.0 (4) | +33 (4) | 1030/149/120 | 19 (4) | - | 50 (4) | 125 (4) | -66 (4) |
| all | -51.4 (145) | 96 (145) | -42.2 (145) | +20 (145) | 720/218/269 | 17 (125) | 0.52 (51) | 99 (145) | 157 (145) | -54 (145) |

### snap_pizz

| group | files/notes | f0 dev (c) | B | T60 p1 | T60 p2 | T60 p4 | T60 p8 | 2-stage p1 | knee p1 (s) | fast/slow p1 (s) | broadband T60 (s) | early glide (c) | glide sig. | tau (ms) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| strings.E | 1/5 | - | 1.5e-04 (5) | 2.52 (1) | 1.85 (3) | 1.48 (4) | 1.43 (5) | 0% (2) | - | - | 2.08 (5) | +22.5 (5) | 40% (5) | 41 (2) |
| strings.A | 1/6 | - | 2.8e-05 (5) | - | 1.42 (3) | 1.46 (3) | 0.79 (6) | 0% (5) | - | - | 2.23 (5) | +9.5 (6) | 50% (6) | 186 (3) |
| strings.D | 1/1 | - | 4.5e-05 (1) | 1.26 (1) | 2.37 (1) | - | - | 0% (1) | - | - | 4.78 (1) | +10.7 (1) | 100% (1) | 491 (1) |
| all | 1/12 | - | 4.5e-05 (11) | 1.89 (2) | 1.52 (7) | 1.46 (7) | 1.15 (11) | 0% (8) | - | - | 2.23 (11) | +13.9 (12) | 50% (12) | 147 (6) |

| group | click re note (dB) | click dur (ms) | 2-10 kHz frac first 30 ms (dB) | attack vs sustain 2-10k (dB) | centroid attack / 100 ms / 500 ms (Hz) | centroid half-time (ms) | rattle lag/T (acf>=0.3) | LTAS peak (Hz) | LTAS -20 dB edge (Hz) | 1-5 kHz re peak (dB) |
|---|---|---|---|---|---|---|---|---|---|---|
| strings.E | -2.2 (5) | 38 (5) | -4.0 (5) | +47 (5) | 10400/834/310 | 22 (5) | 0.81 (1) | 99 (5) | 1260 (5) | -19 (5) |
| strings.A | -4.4 (6) | 27 (6) | -5.5 (6) | +48 (6) | 8110/490/402 | 20 (6) | - | 125 (6) | 198 (6) | -27 (6) |
| strings.D | -9.2 (1) | 27 (1) | -8.9 (1) | +53 (1) | 6410/307/169 | 17 (1) | - | 79 (1) | 99 (1) | -33 (1) |
| all | -2.5 (12) | 28 (12) | -4.8 (12) | +48 (12) | 9750/518/329 | 20 (12) | 0.81 (1) | 99 (12) | 224 (12) | -25 (12) |

### col_legno_battuto

| group | files/notes | f0 dev (c) | B | T60 p1 | T60 p2 | T60 p4 | T60 p8 | 2-stage p1 | knee p1 (s) | fast/slow p1 (s) | broadband T60 (s) | early glide (c) | glide sig. | tau (ms) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| strings.E | 1/1 | +22 (1) | 4.6e-04 (1) | - | - | 2.79 (1) | 1.91 (1) | 0% (1) | - | - | - | +0.7 (1) | 100% (1) | 24 (1) |
| strings.A | 1/1 | +1 (1) | 1.1e-04 (1) | - | - | - | 1.18 (1) | 0% (1) | - | - | - | +15.0 (1) | 100% (1) | 18 (1) |
| strings.D | 1/1 | +9 (1) | 2.6e-04 (1) | - | 1.58 (1) | 1.68 (1) | 0.83 (1) | 0% (1) | - | - | - | -7.4 (1) | 0% (1) | - |
| strings.G | 5/5 | -64 (5) | 3.2e-04 (4) | 1.84 (3) | 1.96 (2) | 1.26 (4) | 0.67 (5) | 0% (5) | - | - | 2.07 (4) | - | 0% (5) | - |
| strings.high | 2/2 | -157 (2) | 4.7e-04 (1) | - | 2.16 (2) | 1.09 (2) | 0.28 (2) | 0% (2) | - | - | 2.21 (1) | - | 0% (2) | - |
| open_strings.D | 1/1 | +9 (1) | 2.6e-04 (1) | - | 1.58 (1) | 1.68 (1) | 0.83 (1) | 0% (1) | - | - | - | -7.4 (1) | 0% (1) | - |
| open_strings.E | 1/1 | +22 (1) | 4.6e-04 (1) | - | - | 2.79 (1) | 1.91 (1) | 0% (1) | - | - | - | +0.7 (1) | 100% (1) | 24 (1) |
| open_strings.G | 1/1 | +24 (1) | 4.0e-04 (1) | 1.84 (1) | 1.72 (1) | 1.23 (1) | 0.67 (1) | 0% (1) | - | - | 2.17 (1) | - | 0% (1) | - |
| all | 10/10 | -31 (10) | 3.3e-04 (8) | 1.84 (3) | 2.01 (5) | 1.26 (8) | 0.67 (10) | 0% (10) | - | - | 2.17 (5) | +0.7 (3) | 20% (10) | 21 (2) |

| group | click re note (dB) | click dur (ms) | 2-10 kHz frac first 30 ms (dB) | attack vs sustain 2-10k (dB) | centroid attack / 100 ms / 500 ms (Hz) | centroid half-time (ms) | rattle lag/T (acf>=0.3) | LTAS peak (Hz) | LTAS -20 dB edge (Hz) | 1-5 kHz re peak (dB) |
|---|---|---|---|---|---|---|---|---|---|---|
| strings.E | -10.7 (1) | 23 (1) | -11.1 (1) | +43 (1) | 7990/385/415 | 17 (1) | - | 157 (1) | 500 (1) | -36 (1) |
| strings.A | -11.7 (1) | 70 (1) | -20.3 (1) | +12 (1) | 3840/799/282 | 8 (1) | - | 62 (1) | 79 (1) | -32 (1) |
| strings.D | -10.6 (1) | 19 (1) | -7.4 (1) | +50 (1) | 7060/299/333 | 22 (1) | - | 157 (1) | 397 (1) | -38 (1) |
| strings.G | -21.2 (5) | 68 (5) | -30.4 (5) | +5 (5) | 3350/582/389 | 2 (5) | - | 62 (5) | 198 (5) | -30 (5) |
| strings.high | -31.7 (2) | 41 (2) | -26.9 (2) | -9 (2) | 6060/1940/391 | 7 (2) | - | 94 (2) | 236 (2) | -25 (2) |
| open_strings.D | -10.6 (1) | 19 (1) | -7.4 (1) | +50 (1) | 7060/299/333 | 22 (1) | - | 157 (1) | 397 (1) | -38 (1) |
| open_strings.E | -10.7 (1) | 23 (1) | -11.1 (1) | +43 (1) | 7990/385/415 | 17 (1) | - | 157 (1) | 500 (1) | -36 (1) |
| open_strings.G | -18.4 (1) | 65 (1) | -26.3 (1) | +13 (1) | 4630/625/356 | 14 (1) | - | 62 (1) | 157 (1) | -32 (1) |
| all | -18.1 (10) | 62 (10) | -23.4 (10) | +9 (10) | 4900/588/372 | 10 (10) | - | 81 (10) | 257 (10) | -31 (10) |

### ghost_note

| group | files/notes | f0 dev (c) | B | T60 p1 | T60 p2 | T60 p4 | T60 p8 | 2-stage p1 | knee p1 (s) | fast/slow p1 (s) | broadband T60 (s) | early glide (c) | glide sig. | tau (ms) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| strings.E | 4/4 | +134 (4) | 1.5e-04 (2) | 1.95 (4) | 1.27 (4) | 2.40 (4) | 1.30 (4) | 0% (4) | - | - | 1.52 (4) | - | 0% (4) | - |
| strings.D | 2/2 | -258 (2) | 8.2e-05 (2) | 2.04 (2) | 1.55 (2) | 3.41 (2) | 0.59 (2) | 50% (2) | 1.38 (1) | 1.57/9.23 | 1.64 (2) | - | 0% (2) | - |
| strings.G | 2/2 | -16 (2) | - | 1.95 (2) | 0.73 (1) | 0.58 (1) | 0.55 (2) | 0% (2) | - | - | 2.31 (2) | - | 0% (2) | - |
| open_strings.A2_fifths | 2/2 | -16 (2) | - | 1.95 (2) | 0.73 (1) | 0.58 (1) | 0.55 (2) | 0% (2) | - | - | 2.31 (2) | - | 0% (2) | - |
| open_strings.D | 2/2 | -258 (2) | 8.2e-05 (2) | 2.04 (2) | 1.55 (2) | 3.41 (2) | 0.59 (2) | 50% (2) | 1.38 (1) | 1.57/9.23 | 1.64 (2) | - | 0% (2) | - |
| open_strings.G1_fifths | 2/2 | +141 (2) | - | 1.55 (2) | 1.27 (2) | 3.20 (2) | 3.01 (2) | 0% (2) | - | - | 1.52 (2) | - | 0% (2) | - |
| all | 8/8 | -16 (8) | 8.2e-05 (4) | 1.95 (8) | 1.24 (7) | 2.25 (7) | 0.74 (8) | 12% (8) | 1.38 (1) | 1.57/9.23 | 1.52 (8) | - | 0% (8) | - |

| group | click re note (dB) | click dur (ms) | 2-10 kHz frac first 30 ms (dB) | attack vs sustain 2-10k (dB) | centroid attack / 100 ms / 500 ms (Hz) | centroid half-time (ms) | rattle lag/T (acf>=0.3) | LTAS peak (Hz) | LTAS -20 dB edge (Hz) | 1-5 kHz re peak (dB) |
|---|---|---|---|---|---|---|---|---|---|---|
| strings.E | -48.5 (4) | 40 (4) | -46.1 (4) | +33 (4) | 877/177/167 | 17 (4) | - | 99 (4) | 141 (4) | -62 (4) |
| strings.D | -46.3 (2) | 46 (2) | -35.0 (2) | +30 (2) | 961/117/180 | 28 (2) | - | 62 (2) | 125 (2) | -61 (2) |
| strings.G | -39.7 (2) | 52 (2) | -34.2 (2) | +30 (2) | 1350/178/272 | 15 (2) | 0.58 (1) | 99 (2) | 157 (2) | -53 (2) |
| open_strings.A2_fifths | -39.7 (2) | 52 (2) | -34.2 (2) | +30 (2) | 1350/178/272 | 15 (2) | 0.58 (1) | 99 (2) | 157 (2) | -53 (2) |
| open_strings.D | -46.3 (2) | 46 (2) | -35.0 (2) | +30 (2) | 961/117/180 | 28 (2) | - | 62 (2) | 125 (2) | -61 (2) |
| open_strings.G1_fifths | -50.6 (2) | 50 (2) | -48.1 (2) | +34 (2) | 959/159/167 | 14 (2) | - | 99 (2) | 157 (2) | -62 (2) |
| all | -46.2 (8) | 45 (8) | -41.4 (8) | +32 (8) | 998/159/175 | 17 (8) | 0.58 (1) | 99 (8) | 141 (8) | -61 (8) |

### muted_pizz

| group | files/notes | f0 dev (c) | B | T60 p1 | T60 p2 | T60 p4 | T60 p8 | 2-stage p1 | knee p1 (s) | fast/slow p1 (s) | broadband T60 (s) | early glide (c) | glide sig. | tau (ms) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| strings.C_ext | 2/2 | -41 (2) | 9.8e-04 (2) | 1.96 (2) | 1.47 (2) | 1.64 (2) | - | 0% (2) | - | - | 1.64 (2) | - | 0% (2) | - |
| strings.E | 4/4 | -89 (4) | 2.4e-04 (2) | 1.39 (4) | 1.31 (4) | 1.94 (4) | 0.92 (3) | 0% (4) | - | - | 1.22 (4) | - | 0% (4) | - |
| strings.D | 2/2 | -122 (2) | 3.0e-04 (1) | 1.81 (2) | 1.34 (2) | 0.83 (1) | 0.63 (1) | 0% (2) | - | - | 1.77 (2) | - | 0% (2) | - |
| strings.G | 2/2 | -53 (2) | 1.3e-03 (1) | 1.75 (2) | 1.85 (1) | 0.32 (1) | 0.39 (2) | 0% (2) | - | - | 1.60 (2) | - | 0% (2) | - |
| open_strings.A2_fifths | 2/2 | -53 (2) | 1.3e-03 (1) | 1.75 (2) | 1.85 (1) | 0.32 (1) | 0.39 (2) | 0% (2) | - | - | 1.60 (2) | - | 0% (2) | - |
| open_strings.C_ext | 2/2 | -41 (2) | 9.8e-04 (2) | 1.96 (2) | 1.47 (2) | 1.64 (2) | - | 0% (2) | - | - | 1.64 (2) | - | 0% (2) | - |
| open_strings.D | 2/2 | -122 (2) | 3.0e-04 (1) | 1.81 (2) | 1.34 (2) | 0.83 (1) | 0.63 (1) | 0% (2) | - | - | 1.77 (2) | - | 0% (2) | - |
| open_strings.G1_fifths | 2/2 | -131 (2) | 2.4e-04 (2) | 1.58 (2) | 1.31 (2) | 2.66 (2) | 0.69 (1) | 0% (2) | - | - | 1.49 (2) | - | 0% (2) | - |
| all | 10/10 | -63 (10) | 6.0e-04 (6) | 1.74 (10) | 1.35 (9) | 1.42 (8) | 0.66 (6) | 0% (10) | - | - | 1.53 (10) | - | 0% (10) | - |

| group | click re note (dB) | click dur (ms) | 2-10 kHz frac first 30 ms (dB) | attack vs sustain 2-10k (dB) | centroid attack / 100 ms / 500 ms (Hz) | centroid half-time (ms) | rattle lag/T (acf>=0.3) | LTAS peak (Hz) | LTAS -20 dB edge (Hz) | 1-5 kHz re peak (dB) |
|---|---|---|---|---|---|---|---|---|---|---|
| strings.C_ext | -48.0 (2) | 56 (2) | -43.6 (2) | +26 (2) | 560/182/664 | 14 (1) | - | 81 (2) | 197 (2) | -55 (2) |
| strings.E | -45.1 (4) | 51 (4) | -39.7 (4) | +29 (4) | 1180/164/450 | 14 (3) | - | 62 (4) | 157 (4) | -54 (4) |
| strings.D | -42.3 (2) | 34 (2) | -40.2 (2) | +38 (2) | 1030/153/147 | 17 (2) | 0.44 (1) | 62 (2) | 125 (2) | -57 (2) |
| strings.G | -41.0 (2) | 47 (2) | -37.6 (2) | +36 (2) | 1450/216/359 | 10 (2) | - | 47 (2) | 157 (2) | -44 (2) |
| open_strings.A2_fifths | -41.0 (2) | 47 (2) | -37.6 (2) | +36 (2) | 1450/216/359 | 10 (2) | - | 47 (2) | 157 (2) | -44 (2) |
| open_strings.C_ext | -48.0 (2) | 56 (2) | -43.6 (2) | +26 (2) | 560/182/664 | 14 (1) | - | 81 (2) | 197 (2) | -55 (2) |
| open_strings.D | -42.3 (2) | 34 (2) | -40.2 (2) | +38 (2) | 1030/153/147 | 17 (2) | 0.44 (1) | 62 (2) | 125 (2) | -57 (2) |
| open_strings.G1_fifths | -42.1 (2) | 68 (2) | -36.3 (2) | +33 (2) | 1390/256/185 | 14 (2) | - | 65 (2) | 236 (2) | -52 (2) |
| all | -42.7 (10) | 46 (10) | -39.1 (10) | +33 (10) | 1110/180/332 | 14 (8) | 0.44 (1) | 62 (10) | 157 (10) | -54 (10) |

### fingering_noise

| group | files/notes | f0 dev (c) | B | T60 p1 | T60 p2 | T60 p4 | T60 p8 | 2-stage p1 | knee p1 (s) | fast/slow p1 (s) | broadband T60 (s) | early glide (c) | glide sig. | tau (ms) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| all | 4/4 | - | - | - | - | - | - | - | - | - | 3.19 (4) | - | - | - |

| group | click re note (dB) | click dur (ms) | 2-10 kHz frac first 30 ms (dB) | attack vs sustain 2-10k (dB) | centroid attack / 100 ms / 500 ms (Hz) | centroid half-time (ms) | rattle lag/T (acf>=0.3) | LTAS peak (Hz) | LTAS -20 dB edge (Hz) | 1-5 kHz re peak (dB) |
|---|---|---|---|---|---|---|---|---|---|---|
| all | -57.5 (4) | 88 (4) | -45.8 (4) | +19 (4) | 547/121/110 | 3 (4) | 0.43 (1) | 62 (4) | 102 (4) | -50 (4) |

### release_noise

| group | files/notes | f0 dev (c) | B | T60 p1 | T60 p2 | T60 p4 | T60 p8 | 2-stage p1 | knee p1 (s) | fast/slow p1 (s) | broadband T60 (s) | early glide (c) | glide sig. | tau (ms) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| all | 4/4 | - | - | - | - | - | - | - | - | - | 1.25 (4) | - | - | - |

| group | click re note (dB) | click dur (ms) | 2-10 kHz frac first 30 ms (dB) | attack vs sustain 2-10k (dB) | centroid attack / 100 ms / 500 ms (Hz) | centroid half-time (ms) | rattle lag/T (acf>=0.3) | LTAS peak (Hz) | LTAS -20 dB edge (Hz) | 1-5 kHz re peak (dB) |
|---|---|---|---|---|---|---|---|---|---|---|
| all | -25.8 (4) | 74 (4) | -15.5 (4) | +20 (4) | 2280/534/439 | 22 (4) | - | 62 (4) | 407 (4) | -31 (4) |
