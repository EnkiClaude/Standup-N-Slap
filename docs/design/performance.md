# Performance layer (Phase 5)

Code: `ssn/Performer.h`, `ssn/StringAllocator.h`, `ssn/HandNoise.h`, and the expression part of `ssn/BassEngine.h`.
Tests: `tests/test_Performance.cpp`, `tests/test_RealtimeSafety.cpp`.
Tools: `ssn_render_midi`, `research/prototypes/make_demo_midi.py`.

## 1. Structure

```
host MIDI / MPE / CLAP note expressions
        │  (PerformanceEvent, sample offset in block)
        ▼
Performer ── MIDI map, controller state, MPE channels
   │  ├─ Slap Groove: schedules hand slaps on the beat grid
   │  ├─ Humaniser: per-note variations and a small late offset
   │  └─ scheduler: absolute-sample queue (delayed notes / note-offs, groove slaps)
   ▼
BassEngine ── StringAllocator (policy, chord window, legato reach, hand position)
   │  ├─ per-string expression: bend, vibrato, scoop, fall (per sample)
   │  ├─ legato: slide / hammer-on / pull-off
   │  └─ hand noises: winding squeak, taps, finger lift, rest-stroke thump
   ▼
strings → body → pickups → preamp
```

Like the engine, the Performer does not use JUCE. The plugin turns the host's `MidiBuffer`, CLAP note expressions and play-head into `PerformanceEvent`s and a `Transport`.

## 2. Timing: sample accuracy and block-size invariance

- Every event carries its sample offset. The Performer renders the engine up to each event, or to each scheduled action, and applies it there.
- Scheduled actions use absolute sample time: the engine's sample counter. A slap scheduled for sample 12000 lands there whatever the host's block size.
- Everything that evolves over time does so per sample, or on counters that advance per sample:
  - expression smoothing;
  - the vibrato LFO;
  - scoop and fall ramps;
  - the HybridString's 64-sample re-configuration;
  - the squeak filter's 32-sample re-design.
- Groove beat positions come from the host PPQ at the block start plus the samples since then, or from the engine clock when the host gives no position. With a constant tempo, a beat position does not depend on where blocks start.
- **Verified:** output is bit-identical (max |diff| = 0) at block sizes 1, 7, 64, 512 and random sizes:
  - in `tests/test_Performance.cpp` ("Output is independent of the host block size");
  - by `SSN_CHECK_BLOCKS=1 ssn_render_midi` on the demo suite.

Limits: in a host tempo ramp, groove slaps use the tempo at the block where the note started. The humaniser only delays (it cannot play early); note-offs are delayed by the same amount, so note lengths are kept.

## 3. Engine features

### Allocation (`StringAllocator::allocate`)

Rules, applied in order:

1. **Forced string.** CC20, or the MIDI channel when String by Channel is on. It wins if the note is playable there.
2. **Legato reach.** A note that overlaps a held note, arriving after the chord window (30 ms), stays on that string if it is within 5 semitones. This is what makes slides and hammer-ons happen.
3. **Policy:**
   - **Lowest position:** the highest string whose open pitch is at or below the note. This is the Phase 0 rule.
   - **Stay in position:** tracks the left hand's position, the semitone of the first finger with a 3-semitone span. It chooses the string that needs the smallest shift. A stopped note under the hand beats the open string, which costs 1.
   - **Prefer open:** like stay in position, but open-string pitches always use the open string.

A string busy with a note that started inside the chord window gets a large penalty, so double stops spread across strings.

### Pitch expression (`BassEngine::updateExpression`, per sample, sounding strings)

```
offset = globalBend + stringBend + scoop − fall + depth · amount · env(t) · sin(φ)
```

| Term | Behaviour |
|---|---|
| Bends | One-pole, 5 ms. |
| Vibrato amount | 30 ms smoothing. The larger of the global amount (mod wheel, channel pressure) and the string amount (poly AT, MPE pressure, note expression) wins. |
| `env(t)` | Fades in over 0.3 s, after Vibrato Delay. |
| Rate | 5 Hz × the humaniser's ±. |
| Scoop | Linear from −Scoop Amount to 0 over Scoop Time. |
| Fall | Linear down to Fall Amount over Fall Time, then the normal release mute. |

`HybridString::setPitchOffset` applies the offset at the slide update rate (every 64 samples). Since Phase 6 this is a cheap **retune** of the last configuration rather than a full re-configure:

- **Modal parts** (horizontal and the vertical modal copy): mode frequencies scale by r = 2^(Δ/12). The new cos θ comes from cos(θ + δ) with a Taylor series in δ = θ(r − 1). Losses (the decay factor per mode) are kept, and the tension coupling scales by r².
- **FDTD grid:** N is kept and h shrinks by r, so λ² ∝ r², μ² ∝ r⁴ and the loss terms are re-derived from h. The barrier and the loss fit are not recomputed.
- **Range:** up to ±0.5 semitone from the last configuration (`FdtdString::kRetuneSemitones`). Beyond that, the string re-configures.
- **Headroom:** a grid sits at its stability limit (with a 1.15 margin), so a retune up may spend up to 2.9 % of that margin. Without this headroom every upward bend would resample the grid. That interpolation lost about 15 dB per second of vibrato, and the regression test `Hybrid string: vibrato does not shorten the decay` guards against it.
- **Stop damping:** expression no longer changes the stop's damping. Before Phase 6, an open string bent up was treated as stopped and picked up finger damping.

Full vibrato on every string costs about 0.3 % of a core (it was about 1.4 %); see `research/data/CPP_BENCH_48k.txt`.

### Legato (`BassEngine::legatoMove`)

The style is Slide, Hammer or Auto. Auto plays a hammer-on or pull-off up to **2** semitones, and a slide beyond.

**Slide**
- Glides at the Legato Slide time.

**Hammer-on**
- The stop jumps.
- A small pluck (retain 1, 2.5 mm × (0.3 + 0.7 v), 20 % vertical) is added 15 mm behind the new stop. Near the stop the string lies on the board, so the vertical part of the blow is mostly absorbed by the barrier.
- A tap noise is triggered.
- A hammered note sounds about 5 dB below the note it continues. This is in line with RESEARCH §2.4: a pitched onset 10–20 dB below a fresh pluck.

**Pull-off**
- A mostly horizontal pluck (2 mm) at the old stop.
- A softer flick noise.

### Hand noises (`ssn/HandNoise.h`)

All are added to the airborne (mic) path and to the fingerboard pickup's clack input. Levels below are at parameter = 0 dB, measured as noise alone (render with minus render without) [est, set against RESEARCH §2.4].

| Noise | Model | Level |
|---|---|---|
| Winding squeak | Band-passed noise at finger speed / winding pitch (steel 0.8 mm, synthetic 1.0, gut 1.5). Level ∝ speed (m/s along the string), × material (steel 1, synthetic 0.6, gut 0.15), plus a broadband rub. Driven by slides, scoops, falls and bends, but not vibrato (the finger rocks, it does not slide). | Fast 5-semitone slide: steel −24 dB, synthetic −27, gut −32 dB re note RMS |
| Hammer tap | 2.5 kHz noise, 4 ms, plus a 180 Hz thud | −22 dB re note peak |
| Finger lift (release) | 1.8 kHz click plus a 120 Hz thump. Halved for open strings. | −30 dB re note peak |
| Rest-stroke follow-through | 12 ms after a pizz, thumb or ghost pluck, the finger lands on the next lower string: a 350 Hz contact thump plus a 110 Hz thud. That string is damped (T60 80 ms) if no note is held on it. | −28 dB re note peak at Follow-Through 0.5 |

## 4. MIDI and MPE mapping (Performer)

See the README table. Details:

- **Program change and CC32:** both send the engine the matching keyswitch. CC32 uses five equal bins.
- **Sustain (CC64):** releases are stored and played when the pedal lifts.
- **Scoop and fall keys:**
  - F0 latches scoop for notes started while it is held.
  - F#0 marks notes as falling if it is held at note-on or at note-off.
- **MPE (lower zone):**
  - Channel 1 is the master: its bend and pressure are global.
  - Channels 2–16 are members. Each remembers its last note:
    - bend × MPE Bend Range goes to that note's string;
    - pressure becomes vibrato;
    - CC74 sets the pluck position of its next note (0.6 m … 0.15 m from the bridge).
  - In VST3 the host's note expression arrives as MPE (`supportsMPE`).
- **CLAP note expressions:** `supportsNoteExpressions`, plus `handleDirectEvent` for `CLAP_EVENT_NOTE_EXPRESSION`. Events are queued with their sample offset and merged with MIDI in time order. Mapping:
  - tuning → per-note bend;
  - vibrato and pressure → per-note vibrato;
  - brightness → pluck position of that channel's next note.

## 5. Slap Groove (`Performer::scheduleGroove`)

For each note (double stops count once), with cell = Groove Rate beats at the host tempo, slaps are placed at:

| Mode | Slaps at (fraction of the cell) | Level |
|---|---|---|
| Single | swing | 1 |
| Double | swing, swing + (1 − swing)/2 | 1, 0.8 |
| Triplet | 1/3, 2/3 | 1, 0.9 |
| Swing | 1/3 (grace), 2/3 | 0.45, 1 |

- **Swing:** 0.5 is straight; 2/3 is the triplet swing.
- **Velocity:** note velocity × Groove Slap Velocity × level, × 1.25 on beats 2 and 4 when accented.
- **Timing:** ± Groove Timing Spread, uniformly distributed.
- **Hand part:** palm, then fingers when alternating.
- **Precedence:** pending generated slaps are cancelled by the next note and by any explicit hand-slap key. Explicit keys always play.
- **Tempo:** host tempo, even when stopped. With no host tempo, the Performer's fallback of 120 bpm is used.

## 6. Humaniser

A seeded xorshift; `reset()` restores the seed, so offline renders are repeatable. The seed is a PerformerParams field.

Per note, at Humanise = h:
- each of pluck position, finger width, release time, pull height, collision stiffness and vibrato rate is multiplied by 1 ± 5 % · h (uniform);
- timing is delayed by 0 … 6 ms · h.

The note-off is delayed by the same amount.

## 7. Tests (`tests/test_Performance.cpp`)

- **Allocation:** all policies, double stops, legato reach, forced string.
- **Pitch expression:**
  - bend reaches its target and the sounding pitch;
  - vibrato depth (0.20 semitone at 20 ct) and rate (5 Hz) after the delay, with no vibrato before it;
  - scoop timing;
  - fall depth and the mute afterwards.
- **Legato:**
  - auto picks hammer vs slide;
  - pull-off;
  - a harder hammer adds more;
  - slide squeak adds high-frequency energy (×6000 here).
- **MIDI map:** CC20, keyswitch / CC32 / program change, sustain, bend range, MPE per-note bend, channel = string, CLAP tuning expression.
- **Slap Groove:** exact sample positions for single (straight and swung), double and triplet; off; cancellation by the next note and by explicit slaps; host tempo.
- **Humaniser:** same seed gives the same output, different seeds differ, delay within the bound.
- **Block-size invariance:** described in §2.
- **Realtime safety:** the Performer with every feature active makes no heap allocations.
