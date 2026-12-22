# Beta testing guide

Thank you for testing Standup-N-Slap! We most want feedback from people who play or record upright bass, above all in **jazz** and **rockabilly / swing**. Each session takes about 30–45 minutes.

Send feedback with the **Beta feedback** form under the project's GitHub Issues (*New issue → Beta feedback*). If you can't use GitHub, any written notes are welcome. Short audio clips (your bounce next to a reference) help a lot.

---

## 1. Setup (5 minutes)

- [ ] Install it following [INSTALL](INSTALL.md), and note your system, DAW and plugin format (VST3 / AU / CLAP).
- [ ] The plugin loads, and the editor opens and resizes from the corner.
- [ ] Play a few notes: no clicks, dropouts or silence.
- [ ] Note the **CPU** figure in the top-right corner while playing, and your DAW's buffer size.

## 2. Realism: the most important part (20 minutes)

Rate each item from 1 (unconvincing) to 5 (could fool a bassist), and say *what* sounds wrong when you can: attack, decay, low end, noises, timing, pitch.

**Jazz** — preset *Uptown Walking*, then *Growl Pizz*
- [ ] Walking quarter notes (or `Demo MIDI/walking.mid`): the attack, bloom and sustain of each note.
- [ ] Soft notes: do ghost notes sound like a bassist's dead notes?
- [ ] Slides and hammer-ons (overlapping notes), and vibrato on long notes (mod wheel).
- [ ] Open strings against stopped notes on the same pitch.

**Rockabilly / swing** — preset *Memphis Slap '54*, then *Psychobilly Steel* and *Swing Slap Gut*
- [ ] Notes only, with Slap Groove adding the slaps (`rockabilly_notes.mid`): does the groove *feel* right at 120–200 bpm?
- [ ] Slaps played by hand on C6–E6 (`rockabilly_explicit.mid`).
- [ ] The click: too much, too little, too clean, too "electronic"?
- [ ] The hand slap's "chuck" between notes, and how it chokes the ringing strings.

**Ballad** — preset *Dark Ballad* (`ballad.mid`)
- [ ] Long notes, scoops (hold F0) and fall-offs (hold F#0).

**Arco** — preset *Arco Section* (or keyswitch G0)
- [ ] Long bowed notes, slurs (overlap notes on one string) and bow changes (separate notes).
- [ ] String Age: does 100 % sound like old strings, or just like a darker EQ?
- [ ] Five Strings: does the low B sound like a real one (weak fundamental, strong octave)? Too boomy?
- [ ] Body knocks (F6, F#6, G6): do they sound like a hand on a bass's wood?
- [ ] Low C Extension (Instrument page): play C1–D#1. Do the low notes and the machine's clack sound right?
- [ ] Spiccato (A0), tremolo (A#0) and col legno (B0): do they sound like the real techniques?
- [ ] Harmonics: hold G#0 and play E2, B2, E3 and G#3, plucked and bowed. Do they ring like real harmonics?
- [ ] Swells with CC11 (expression). Does the attack speak naturally? Try Bow Pressure and Bow Position: does the tone change the way a real bow's does?

**Recording chain** — Mix page
- [ ] Moving the mic (Position, Distance), and blending in the Piezo and Fingerboard pickups. Do they sound like the real setups?
- [ ] If your DAW supports multi-output instruments: put the Mic and Piezo outputs on their own tracks (manual §3.4) and mix them as you would a real recording.

## 3. Playability (10 minutes)

- [ ] Does the string choice feel natural? Try **String Allocation → Stay in Position** for walking lines.
- [ ] Is it playable live from a keyboard (latency, velocity response)?
- [ ] Are the keyswitches (C0–E0) and slap keys (C6–E6) practical? What would you map differently?
- [ ] Is anything on the editor unclear, or missing?

## 4. Stability

- [ ] Save a project, close it and reopen it: is every setting restored?
- [ ] Bounce or freeze a track: does it match what you heard?
- [ ] Automate a few parameters while it plays.
- [ ] Report any crash, hang, noise burst or stuck note, with the steps to reproduce it.

---

## What we know already

These are planned, so you don't need to report them: no natural harmonics, scoops on a held key only, and unsigned builds on macOS and Windows.
