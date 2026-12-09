# User-supplied reference: `double-bass-1-57188.mp3`

**Source:** supplied by the project owner. The filename suggests the "freesound_community" account on Pixabay. Used **for analysis only**: the audio is not committed (`research/data/audio/` is git-ignored) and is never redistributed. Check the source's licence before any other use.

**Recording:** mono, 44.1 kHz MP3 (lowpassed at about 16 kHz by the encoder), 101 s.

**Content:**
- 0–7 s: a few isolated plucks; the open **A1** at 3.62 s rings on its own.
- 7–101 s: a jazz **walking line** in quarter notes at about 185 bpm, spanning C1–C3, with some ghost notes.
- No slap.

Reproduce with:

```sh
python research/prototypes/compare_recording.py research/data/audio/user/double-bass-1-57188.mp3 \
       --note-start 3.5 --note-end 5.3 --f0 54.8 --fit
```

## Isolated open A1

| Quantity | Measured | Model default | Comment |
|---|---|---|---|
| f0 | 54.78 Hz (−7 cents re A1) | — | Instrument tuned slightly flat |
| Inharmonicity B | 2.7 × 10⁻⁴ | steel A 1.2 × 10⁻⁴ | Upper end of RESEARCH's [est] range (1e-5 … 5e-4). Rough: from 10 partials of an MP3 |
| Partial levels n1…10 (dB) | 0 −3 −19 −18 −30 −36 −45 −57 −65 −54 | steel default: 0 0 −14 −31 −29 −20 −23 −30 −43 −33 | Recording is much darker above n5, with no notch at n4 |
| Decay of n1/n2 (0.4–1.2 s) | −12 to −14 dB/s, T60 ≈ 4.4–4.8 s | steel 5.4 s, gut 1.9 s | **Steel-like sustain** |
| Energy above 700 Hz at 100 ms | ≈ 50 dB below the 40–80 Hz band | — | Very dark |
| Partials 3–4 | Swell and fade with a period of about 1 s | — | **Beating**, consistent with polarisation detune and coupling (PLAN §3.1) |
| Pitch glide | within ±8 cents (noise level) | +13…20 cents on a hard steel pluck | A medium pluck; no measurable glide |
| Attack click (2–10 kHz, first 30 ms, re note RMS) | −27 dB | modal −24, hybrid −24, DWG −26 | **Matches** |
| Note end at 1.1 s | Bursts at 300–2000 Hz, then the note damps at about −100 dB/s | not modelled | Measured **left-hand release noise** |

### Fit of the modal prototype to this note

The grid search (`--fit`) varies the T60(f) curve, pluck position and finger release time. Best result: **7 dB RMS error** over partials 1–10, against 10 dB for the best stock steel or gut setting.

| Parameter | Fitted value |
|---|---|
| Pluck position | **0.40 m from the bridge** (β ≈ 0.38). Over the fingerboard, not at its end. Our default of 0.24 m causes the n4 notch |
| T60(f) | T0 ≈ 4–6 s, corner fc ≈ 160 Hz, slope p ≈ 1.8. Steel-like low end, gut-like high-frequency loss |
| Finger release | ≈ 2 ms |

The remaining error is mostly the generic body/mic model. This recording's strong 3rd and 4th partials (164 and 219 Hz) sit near its own body and room resonances, whereas our body modes are at 155 and 208 Hz.

## Walking line (119 notes)

| Quantity | Measured |
|---|---|
| Tempo | ≈ 185 bpm (median inter-onset 0.325 s) |
| Attack click (2–10 kHz, first 30 ms, re note RMS) | median **−23 dB**, IQR −26 … −20 dB |
| Spectral centroid | attack (0–30 ms) ≈ 410 Hz → body (120–220 ms) ≈ 345 Hz |
| Decay within the note (40–200 ms) | median **−59 dB/s** (T60 ≈ 1 s), about **5× faster than the open A1** |

**Long-term spectrum** (1/3 octave, dB re max):
- **Low end:** 0 at 63–100 Hz, −11 at 126, −20 at 158 Hz.
- **Mid plateau:** about −24 to −33 from 250 Hz to 1.3 kHz.
- **Upper mids:** −40 at 1.6–2 kHz.
- **Attack/finger-noise shelf:** −44 to −48 from 2.5 to 8 kHz.
- **Top:** −55 at 12.8 kHz.

## Consequences for the design

1. **A finger-stopped string must be a lossy termination.**
   - Stopped walking notes decay about 5× faster than the open string.
   - The fingertip is soft flesh, unlike the hard nut, and our cores currently stop the string rigidly.
   - Phase 2: when stopped, add frequency-dependent damping at the stopping point, scaled by "finger pressure" (and ghost notes = very light pressure).
2. **Default pizz position moves from 0.24 m to about 0.32–0.40 m.** Expose it as "Pluck Position", already in the plan's parameter list.
3. **Add a "Synthetic" string preset** from the fit: T0 ≈ 5 s, fc ≈ 160 Hz, p ≈ 1.8.
4. **Left-hand release noise** is a 300–2000 Hz burst at note-off followed by rapid damping. This confirms the "release noise" item in PLAN §2.4 and gives its spectrum.
5. **The pizz attack model needs no change.** The click level is within 1–4 dB of the recording.
6. **The LTAS above** becomes the first matching target for the Phase 4 body/mic model.
