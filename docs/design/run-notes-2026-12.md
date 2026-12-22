# Unattended run, December 2026

Work on `claude/modest-darwin-bapp91` while the owner was away. Nothing merged to `main`, no tag, no release, nothing posted publicly.

## What changed (commits, in order)

| Commit | What |
|---|---|
| 544a0fa | **Harmonics:** a light left-hand touch on both polarisations (G#0 held or the Harmonics switch). Natural harmonics where the note is a partial of an open or nearby string, otherwise an artificial harmonic an octave above a stop. Plucked and bowed. |
| 2694d44 | **Spiccato, tremolo, col legno** (keys A0, A#0, B0; CC32; program change 6–8). Tremolo Rate parameter. |
| 5893dc0 | **Low C Extension** on the E string (C1–D#1), with the gate clack. |
| b1b85ce | **Eco engine bowing** with a waveguide bowed string (it used to pluck arco notes). Also fixed the Windows CI failure: CTest could not match a test name with an en dash. |
| 08e586f | **Body knocks** on F6 (knuckle), F#6 (palm), G6 (fingertip). |
| (this commit and the one before) | **Preset 10, Orchestral Low C**, and these notes. |

Every commit passed the full suite (69 cases at the end), a parameter soak (100–150 random sets, 0 failures) and pluginval at strictness 10 before it was pushed.

## Things to know

- **CI:** 544a0fa and 2694d44 show failure or cancelled because no macOS runner picked them up (GitHub capacity), not because of the code. 5893dc0 failed on Windows only because of the test-name encoding, fixed in b1b85ce, which passed on all three platforms.
- **Eco bowing is rougher than Standard.** Every note is in tune, but only about half the notes settle into a clean one-slip-per-period motion; the rest double- or triple-slip. This is documented in the manual's limitations and in `arco.md` §5.
- **Low-string arco attacks** in the Standard engine still take up to about 0.7 s to settle at loud dynamics, and tremolo on E and A is grainy (known since the arco commit).
- **The benchmark is noisy on this container** (±25 % between runs). Nothing pointed to a regression.

## Not done

A 5-string bass, AAX, ricochet and col legno tratto, torsional modes. See PLAN §11.
