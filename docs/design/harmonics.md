# Harmonics

A harmonic is played by touching the string lightly at a node instead of pressing it onto
the fingerboard. The finger does not shorten the string: it damps it at one point. Every
partial that moves at that point loses its energy into the finger within a few periods;
partials with a node there do not notice the finger and ring on. Touching at 1/n of the
length leaves the partials n, 2n, 3n, … : the note sounds n times the open pitch.

## Model

The touch is a point damper of resistance *R* (kg/s), spread over the width of the finger.

- **Modal polarisation** (`ModalString::setTouch`). A damper of resistance *r(x)* per unit
  length adds to mode *m* the decay rate

  σ_m = ∫ r(x) sin²(mπx/L) dx / (ρL) = R · mean(sin²(mπx/L)) / (ρL)

  over the finger, with mean(sin²) = ½ − ½ cos(2κx) sin(κw)/(κw), κ = mπ/L. This is the
  diagonal (modal) approximation: the damper's coupling between modes is left out. Because
  the finger has a width, partials with a node under it are damped a little too: a broad
  touch gives a duller, shorter harmonic, as it does on a real string.
- **FDTD polarisation** (`FdtdString::setTouch`). The loss term 2ρAσ u_t of the scheme gets a
  local σ_t = r / (2ρA) on the grid points under the finger, applied in the same centred way
  as the frequency-independent loss: (1 + σ0k + σ_t k) Δ = (1 + σ0k) Δ_free − σ_t k v. This is
  dissipative, so the scheme stays stable for any *R*.

Both polarisations (and the modal copy of the vertical one used by the level-of-detail
hand-off) get the same touch.

## Playing

- *R* is set relative to the string's wave impedance *Z = T / c*: 1.5 *Z* for plucked
  harmonics and 6 *Z* for bowed ones [est]. A partial with an antinode under the finger then
  decays at σ ≈ 2 f0 · R/Z (about 120 s⁻¹ on the open E): 40 dB in under 0.3 s.
- **Plucked:** the finger stays for 0.3 s (`kTouchHold`), then leaves. By then the damped
  partials are gone and the harmonic rings on with the open string's own decay. The pluck
  moves to the antinode of the harmonic nearest the usual pluck position: plucking at a node
  of the partial would not excite it.
- **Bowed (flageolet):** the finger stays while the note is held. The bow force is set for
  the segment between the bridge and the first node (β multiplied by the partial number),
  and the touch is firmer: with the 1.5 *Z* touch the bow locked onto lower partials.
- **Which harmonic:** partials 2, 3, 4, 5, 6 and 8 of the open strings, within 0.15
  semitones of the note (the 5th partial is 14 cents flat, the 7th, 31 cents flat, is left
  out). The lowest partial wins, then a string that is not sounding another note. A note
  with no natural harmonic is an artificial harmonic: stopped an octave below and touched
  halfway along the stopped length. Notes whose octave below cannot be stopped (below F#2)
  play normally.
- **Touch point:** the node nearest the nut, L(1 − 1/n) from the bridge, as bassists usually
  play them (the octave at the middle of the string, the fifth a third of the way down from
  the nut, …).

## Measured (`tests/test_Harmonics.cpp`)

| | Plucked | Bowed |
|---|---|---|
| Pitch (E2, B2, E3, D4) | within 4 cents | within 16 cents (sharp: bowing amplitude) |
| Open-string fundamental | 40–75 dB below the harmonic | 24–52 dB below |
| Ring after the finger leaves | −16 to −22 dB over 1.25 s (open strings) | — |
| G#3 (5th partial of E) | −11 cents | 0 cents |

## Eco engine

The Eco waveguide string has no touching finger. A harmonic there is planned the same way (the same string and partial), then plucked at the harmonic's pitch with half the amplitude and a contact 9 × as wide as a pizz (a strong spatial low-pass on the pluck shape): the 2nd and 3rd harmonics sit about 26 and 40 dB below the fundamental (a pizz: 10 and 24 dB), about 5 dB quieter than the pizz. Bowed harmonics in Eco bow the waveguide at the harmonic's pitch.

## Not done

- The harmonic's node is exact: a real finger is not quite at the node, which adds a little
  of the neighbouring partials. A small offset could be added for character.
- A visual marker for the touching finger in the editor.
