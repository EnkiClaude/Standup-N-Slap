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
| 22e6c7f, 147ce8b | **Preset 10, Orchestral Low C**, and these notes. |
| 5cbc51d | **Five strings:** an optional low B (string 5, B0), with its own string physics, allocation, sympathetic resonance and a fifth tuning machine in the editor. B-1 is the alternate col legno keyswitch. |
| 8a40305 | **Faster low-string arco attacks** (Standard engine), and a fix: hand slaps no longer excite the absent low B on a four-string bass. |
| 8c42003 | **String Age** (0–100 %): duller, shorter-sustaining strings that beat slightly. |
| 9ef034a | **Presets 11–12:** Dead Gut Slap, Five-String Walking. |
| c668365 | **Cleaner tremolo:** quicker reversals and slightly more pressure (clean strokes 24 % → 42 %). |
| 99d8dd0 | **Eco bowing:** corner rounding on both sides of the bow. 97 of 99 test notes now settle into clean Helmholtz motion (48 before), with a tone close to the Standard engine's. |
| 3c4d93d, 18c33ec | **Ricochet** (0–6 bounces per spiccato stroke, each lighter and sooner), and a fix found in review: a pluck between bounces now stops them. |
| 4aff6d7, 35300d5 | **Eco col legno** (a stick strike, not a pluck) and **Eco harmonics** (a soft, pure pluck at the harmonic's pitch). |
| 09ef66a | **Editor:** a lighter fingertip with a halo marks a harmonic's touch. |
| 6a80454 | **Preset 13, Thrown Bow** (ricochet). |
| a2b03c1 | **Arco sustain:** the bow lightens to 80 % of the attack pressure once it is up to speed, so stopped bowed notes no longer sit flat (Standard engine). |
| 4c1752b | **Editor:** the bass picture and technique label follow keyswitched techniques. |
| fa9fbc0 … f01e619 | **Code review of the whole code base**, area by area, with a regression test for each bug where one could be written: overlapping techniques, slides and falls; MIDI timing with the humaniser and MPE; string-model retuning; bypassed filters resuming from stale state (sympathetic, preamp, pickups); a body mode folded to Nyquist at low sample rates; Eco clicks on a Brightness change; presets not saved with the session; typed values read in the wrong unit. Then a review of the fixes themselves (two follow-ups). |
| 4246e89 | **Arco:** the bow lightens only once Helmholtz motion has formed (easing during a rough attack kept some loud low notes from catching for a second). |
| … HEAD | **Second, deeper review** of the engine, the MIDI performer and the string models, each followed by a review of its own fixes: bowed double stops share one bow direction; slaps no longer mute a note plucked just after them; harmonics (legato after one, the end of a bowed one, their attack speed); MPE bends on legato notes and Reset All Controllers; humanised notes keep their articulation; groove accents in any time signature; a smooth modal-to-grid hand-off; a joint touch-and-board update in the string grid. |
| … 5a6ec97 | **Third pass** over the body, pickups, plugin, editor and small DSP parts: pickup, click and compression levels glide (no zipper noise); one soft ceiling, after the Output gain; editor textures built as software images (they would have drawn without proper alpha on macOS and Windows); tooltips over the controls; the sympathetic E follows the Low C machine; slapped harmonics strike at an antinode. 5a6ec97 also fixes a macOS-only CI failure from an earlier preamp change (a flat EQ band was not bit-exact there). |

Every commit passed the full suite (91 cases at the end), a parameter soak (100–150 random sets, 0 failures) and pluginval at strictness 10 before it was pushed.

## Things to know

- **CI:** 5a6ec97 passed on Linux, macOS and Windows. Two earlier runs this session (ca3936d, a153cdf) failed on macOS only, from the preamp issue fixed in 5a6ec97.
- **Earlier CI:** 544a0fa and 2694d44 show failure or cancelled because no macOS runner picked them up (GitHub capacity), not because of the code. 5893dc0 failed on Windows only because of the test-name encoding, fixed in b1b85ce, which passed on all three platforms.
- **Eco bowing** is now close to Standard for sustained notes (`arco.md` §5); its attacks are simpler and loud notes can sit a few cents off.
- **Low-string arco attacks** in the Standard engine settle faster now (mean 0.14 s), but a few loud attacks on the open E and A still take up to about 0.9 s. Tremolo is cleaner but still rougher than sustained bowing on E and A.
- **CI on this branch:** quick successive pushes cancel the previous run (concurrency), and the macOS job often waits a long time for a runner. Linux and Windows have passed whenever a run completed.
- **Check on a Mac:** the editor textures (leather, brushed metal, wood) now use software images. Linux snapshots look the same as before, but nobody has looked at them on macOS or Windows yet.
- **Estimates to check by ear:** the low B's tension and inharmonicity, the ricochet timing, String Age amounts (all marked [est] in the code).
- **Open strings bowed loudly go sharp** (E: +18/+36/+60 cents at bow velocity 0.3/0.6/0.9), from tension modulation. This is physical but stronger than on many real basses: worth a listen.
- **The benchmark is noisy on this container** (±25 % between runs). Nothing pointed to a regression.

## Not done

- **Eco bowed string:** its 10 ms contact ramp still moves the integer delay taps in one-sample steps (found in review). A clean fix needs interpolated delay reads, which would change the Eco string's tuning and tone, so it waits for a listening check.


AAX (needs the SDK and a signing account), col legno tratto, torsional modes, and listening checks with beta testers. See PLAN §11.
