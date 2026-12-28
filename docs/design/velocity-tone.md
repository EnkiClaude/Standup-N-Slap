# Velocity and tone

How a pluck's brightness follows velocity, and how it was fitted (2026-12-28).

## What was wrong

The VSCO 2 CE pizz has the same notes at two dynamics. Level by band, 20-60 ms after the onset,
relative to the note's level at 60-150 ms, loud minus soft (median of 6 notes, E1-E2):

| Band | Recorded | Before | After |
|---|---|---|---|
| 125-250 Hz | +4.4 dB | +0.9 | +3.4 |
| 250-500 Hz | +2.6 | +2.0 | +5.5 |
| 500 Hz-1 kHz | +8.0 | +3.2 | +7.5 |
| 1-2 kHz | +9.6 | +3.3 | +7.2 |
| 2-4 kHz | +16.2 | +6.0 | +10.6 |

(Ours: velocity 0.85 minus 0.35.) Soft notes were 7-11 dB too bright in the attack.

## The fit

Release time and finger width were swept at both dynamics. The recordings want:
- soft (0.35): release about 4 ms, width 4 cm;
- loud (0.85): release about 1 ms, width about 2 cm.

So release = Attack Softness x exp(2.67 (0.8 - v)), held below v = 0.2, and width = Finger Width x
(1.3 - 0.9 v). At velocity 0.8 the release equals the Attack Softness setting. Thumb uses the same curve.
Slap and snap are unchanged: their brightness comes from hitting the board.

## Check on recordings not used in the fit

RMS band error, 125 Hz-4 kHz, first 150 ms:

| Set | Velocity | Before | After |
|---|---|---|---|
| VSCO soft (fitted) | 0.35 | 9.2 dB | 4.9 |
| VSCO loud (fitted) | 0.85 | 4.0 | 3.3 |
| Philharmonia piano | 0.35 | 10.1 | 6.1 |
| SSO | 0.55 | 8.3 | 5.6 |
| Sneakybass pp | 0.2 | 9.2 | 5.0 |
| Sneakybass ghost notes | 0.3 | 7.6 | 6.7 |

The velocity given to each recorded dynamic is a judgement [est]. The players, rooms and
strings also differ, so a few dB of error is expected.

## Eco engine

Eco had no release filter, and three faults of its own:
- every pluck started at the shape's lowest point, a full-scale step (a click). It now enters the
  loop where the output is continuous;
- it output the string's displacement. The bridge feels its slope, so the loop now carries that;
- the finger was about four times too wide (its width was applied to a loop two strings long).

Eco was also about 17 dB louder than Standard. It is now matched (pizz within 5 dB, or 7 dB for hard
notes high on the G string). It still has no body model, so it remains
plainer than Standard.
