# Standup-N-Slap — User Manual

Standup-N-Slap is a physically modelled upright (double) bass. It does not use samples. Each of the four strings is a simulated string that vibrates, hits the fingerboard, and drives a modelled body, microphone and pickups. That is where the slap click, the buzz, the ghost-note thud and the "growl" of a hard pizz come from: they are not layered noises.

It runs as **VST3, AU, CLAP** and a **Standalone** app. The sound is mono: the same signal goes to both channels of each output. Besides the main output, each pickup can have its own output (§3.4).

The printable one-page key map is [`articulation-map.pdf`](articulation-map.pdf).

---

## 1. Quick start

1. Insert Standup-N-Slap on an instrument track and pick a preset from the menu at the top. Use **<** / **>** to step through them.
2. Play E1 (MIDI 28) to G4 (67). The lowest open string is E1.
3. Change the technique with the keyswitches C0–E0 (Pizz, Thumb, Slap, Snap, Ghost). You can also use the **Technique** menu on the Play page.
4. For rockabilly, choose **Slap**, then set **Slap Groove** to *Double*. The plugin adds the hand slaps between your notes on the host tempo. Or play them yourself on C6–E6.
5. Hold the mod wheel for vibrato. Play overlapping notes for slides or hammer-ons.

Notes in this manual use scientific pitch, where middle C = C4 = MIDI 60. Some DAWs call MIDI 60 "C3"; in those, every note name here is one octave lower.

---

## 2. Factory presets

| # | Preset | Character |
|---|---|---|
| 0 | Init | All parameters at default: carved body, steel strings, pizz, mic only. |
| 1 | Memphis Slap '54 | Gut strings, plywood body, slap with a double groove. Early rockabilly. |
| 2 | Psychobilly Steel | Steel strings, plywood, triplet groove, fingerboard pickup up for a hard clack. |
| 3 | Swing Slap Gut | Carved body, swing groove, mic further back and towards the f-hole. Big-band slap. |
| 4 | Uptown Walking | Steel strings on a carved body, piezo (bridge wing) blended under the mic. Jazz walking lines. |
| 5 | Growl Pizz | Pizz close to the fingerboard end, more pull, for a "growling" modern jazz tone. |
| 6 | Bluegrass Thump | Synthetic strings, hybrid body, short and punchy. |
| 7 | Studio Piezo + Mic | A clean blend of piezo and mic, for recording. |
| 8 | Dark Ballad | Gut strings, soft attack, long sustain and slow vibrato. |
| 9 | Arco Section | Bowed: steel strings on a carved body, mic at a distance, light vibrato. Shape the notes with CC11 (expression). |
| 10 | Orchestral Low C | Bowed synthetic strings with the Low C Extension on (play down to C1), the bow a little towards the fingerboard for a darker tone, the mic further back. |
| 11 | Dead Gut Slap | Old gut strings (String Age 85 %) on a plywood bass, single slaps: a dull, woody thump. |
| 12 | Five-String Walking | Steel five-string on a carved bass, mic plus piezo: walking lines that can go down to the low B. |
| 13 | Thrown Bow | Ricochet: each spiccato stroke is thrown and bounces four times. Steel strings, carved bass. |

The presets are level-matched, so switching between them does not jump in volume. Presets are host programs: program change messages are *not* used for preset selection, because program change 0–5 selects the technique (see §4). Pick presets from the editor or from your host's program list.

None of the presets is meant to copy a particular player or recording.

---

## 3. The editor

The window can be resized from the corner, from 700 to 2000 px wide. It keeps its shape, and everything is drawn as vectors, so it stays sharp at any size. It reopens on the page you used last.

**Header (always visible)**
- **Preset menu, < and >:** load a factory preset.
- **Play / Instrument / Mix:** the three pages.
- **Engine:** *Standard* is the full physical model. *Eco* is a light waveguide model, for big sessions or slow computers. Most of the string and technique controls apply only to Standard. Eco has its own Sustain and Brightness controls (Instrument page).
- **CPU:** the share of each audio block's time that Standup-N-Slap uses (smoothed).

The knobs have short labels; the tables below give the full parameter names your host shows. Hover over a control to see its full name. Drag a knob up and down to change it, or double-click it to reset it to its default. In your host's generic parameter view, you can type values with units (e.g. `30 cm`, `-6 dB`, `1.2 kHz`).

### 3.1 Play page

On the left, a picture of the bass shows the strings vibrating as you play. A fingertip marks where the left hand stops each string (a lighter one with a halo where it only touches the string for a harmonic), a dashed line shows where the right hand plucks (**Pluck Position**), labelled with the technique in use (a keyswitch shows here even though the Technique menu keeps its setting), and the palm flashes on hand slaps. With Arco, the line marks the bow's contact point, and while you bow the bow appears, moving along its length with each stroke.

**Right hand**

| Control | Range (default) | What it does |
|---|---|---|
| Technique | Pizz / Thumb / Slap / Snap / Ghost / Arco / Spiccato / Tremolo / Col legno (Pizz) | How the strings are played. Also set by keyswitches C0–E0, G0 (Arco) and A0–B0 (Spiccato, Tremolo, Col legno), CC32 and program change 0–8. See §5. |
| Pluck Pos. | 15–60 cm from the bridge (40 cm) | Near the bridge is tight and bright; near the end of the fingerboard is round and fat. |
| Off Board | 0–100 % (15 %) | How much of the pull goes away from the fingerboard rather than across it. More gives more fingerboard contact and buzz. |
| Softness | 0.5–12 ms (1.2 ms) | How long the finger takes to release the string. Short is bright and hard; long is soft and dark. |
| Finger Width | 0.5–12 cm (4 cm) | Contact width of the finger. Wider is darker and fatter. Playing harder narrows it, and playing softer releases the string more slowly, so soft notes are darker. |
| Rest Stroke | 0–100 % (50 %) | After a pizz the finger lands on the next lower string: a soft thump, and that string is damped. |

**Slap**

| Control | Range (default) | What it does |
|---|---|---|
| Pull Height | 40–160 % (100 %) | How far the string is pulled away from the board in Slap and Snap. Higher gives a louder, sharper click. |
| Click Tone | 25–400 % (100 %) | Stiffness of the string–fingerboard collision. Higher is a brighter, more metallic click. |
| Click Level | Off, −40 to +12 dB (0 dB) | Level of the string-on-fingerboard click in the mic. The collision itself always happens: this sets how much of its noise you hear. |
| Hand Slap | Off, −40 to +12 dB (0 dB) | Level of the hand-slap clack (from Slap Groove or keys C6–E6). |
| Slap Mute | 0–100 % (100 %) | How much a hand slap mutes the ringing strings. 100 % is the classic choked "chuck"; lower lets the note ring through. |
| Ghost Below | 0–50 % (10 %) | Pizz and thumb notes softer than this velocity become ghost (dead) notes. |

**Slap groove**

Slap Groove adds hand slaps after each note you play, locked to the host tempo, so you only play the notes of the bass line.

| Control | Range (default) | What it does |
|---|---|---|
| Groove | Off / Single / Double / Triplet / Swing (Off) | *Single:* one slap on the off-beat. *Double:* two slaps after each note (the classic rockabilly "slap-slap"). *Triplet:* two slaps on the triplet. *Swing:* a light grace slap, then the main one. |
| Rate | 1/2, 1/4, 1/8 (1/4) | The length of one note "cell" that the slaps divide. |
| Swing | 50–75 % (50 % = straight) | Moves the off-beat slaps later. 67 % is triplet swing. |
| Slap Velocity | 0–150 % (80 %) | Level of the generated slaps, relative to the note's velocity. |
| Spread | 0–15 ms (4 ms) | Random timing variation of the slaps. |
| Accent 2 & 4 | On / Off (On) | Slaps on beats 2 and 4 are 25 % harder. |
| Alternate | On / Off (On) | Alternates palm and fingers, like a real right hand. |
| Humanise | 0–100 % (30 %) | Varies every note a few percent (pluck position, finger width, release, pull, click stiffness, vibrato rate) and delays it by up to 6 ms. Repeatable: the same MIDI always renders the same. |

A generated slap is cancelled when the next note starts, or when you play a hand-slap key yourself.

**Vibrato**

| Control | Range (default) | What it does |
|---|---|---|
| Rate | 3.5–7 Hz (5 Hz) | Vibrato speed. |
| Depth | 0–50 cents (20 ct) | Vibrato width at full mod wheel / pressure. |
| Delay | 0–1 s (250 ms) | Time before the vibrato fades in after each note starts. |

Vibrato is driven by the mod wheel, channel aftertouch, polyphonic aftertouch or MPE pressure.

**Bow** (Arco, Spiccato, Tremolo, Col legno)

| Control | Range (default) | What it does |
|---|---|---|
| Bow Position | 3–30 cm from the bridge (12 cm) | Where the bow touches the open string. Near the bridge (sul ponticello) is bright, glassy and needs more pressure. Further away (sul tasto, past 17 cm over the fingerboard) is soft and flute-like. In high positions the bow moves closer to the bridge, as a player's does. |
| Bow Pressure | 10–150 % (70 %) | Bow force, relative to the most a string can take and still sound cleanly at that speed and position (Schelleng's limit). About 50–100 % gives a clean tone at every dynamic. Lower gives a breathy, whistling "surface" sound; higher crunches and growls. |
| Bow Attack | 20–500 ms (150 ms) | How long the bow takes to reach its speed at a medium velocity. Harder notes accelerate faster. Short attacks bite; long ones swell in. |
| Rosin Noise | 0–100 % (25 %) | Grit and hiss from the rosin while the hair slides. |
| Tremolo Rate | 4–20 /s (10 /s) | Bow changes per second with Tremolo. |
| Ricochet | 0–6 (0) | With Spiccato: 2–6 turns each stroke into a thrown bow that bounces that many times, each bounce a little lighter and sooner (about 11 to 16 bounces per second). 0 or 1: a single spiccato stroke. |

Velocity sets the bow speed (louder and faster), and **CC11 (expression)** or **CC2 (breath)** changes it while the note plays: use it for crescendos, swells and fades. Overlapping notes on the same string are slurred under one bow. Separate notes change bow direction, down then up.

### 3.2 Instrument page

**Instrument**

| Control | Range (default) | What it does |
|---|---|---|
| Strings | Steel / Synthetic / Gut (Steel) | Steel is bright with long sustain (modern jazz). Gut is dark, thumpy and short (rockabilly, early jazz). Synthetic sits between them. |
| String Age | 0–100 % (0 %) | 0 % is a played-in set. Turn it up for old, "dead" strings: the highs fade first, the notes sustain less and beat a little. Many rockabilly and old-school jazz players prefer them. The attack is unchanged. |
| Body | Carved / Hybrid / Plywood (Carved) | Carved is rich and ringing. Plywood (the classic slap bass) is drier and punchier, with less top end. |
| Action | 0–150 % (80 %) | String height above the fingerboard. Low action buzzes and clicks more easily. |
| Stopped Damping | 0–20 /s (5 /s) | Extra damping of stopped notes (the fingertip absorbs energy). Open strings are not affected. |
| Release Decay | 0.03–2 s (0.15 s) | How quickly a note dies when you release the key. |
| Sympathetic | 0–400 % (100 %) | How strongly the open strings you are not playing ring along. |
| Floor Coupling | −6 to +9 dB (0 dB) | Low-end lift from the end pin resting on the floor (a wooden stage gives more). |
| Tuning | 415–466 Hz (440 Hz) | Reference pitch of A4. |
| Low C Extension | Off / On (Off) | A C extension on the E string, as on many orchestral basses: the string continues past the nut over the scroll, and a machine with metal fingers stops it at C1–D#1 (MIDI 24–27). The fingers clack as they move (level: Hammer Noise). Notes there cannot slide or hammer, and nothing on the extension touches the fingerboard. Ignored when Five Strings is on. |
| Five Strings | Off / On (Off) | Adds a fifth string tuned to B0 (MIDI 23) below the E, as on many orchestral and some jazz basses. The four usual strings keep their notes, channels and CC20 values; the B is string 5. Its fundamental is weak and its octave strong, as on a real low B. Because B0 is then a note, use **B-1 (11)** for Col legno. |

**Left hand**

| Control | Range (default) | What it does |
|---|---|---|
| Legato Style | Slide / Hammer / Pull / Auto (Auto) | What happens when notes overlap on one string. *Auto* hammers on (going up) or pulls off (going down) up to a whole tone, and slides for wider intervals. |
| Legato Slide | 0–300 ms (60 ms) | Slide time. |
| Scoop Amount / Time | 0.5–5 st (2), 30–300 ms (100 ms) | Depth and time of the scoop when F0 is held. |
| Fall-Off Amount / Time | 1–12 st (5), 0.1–1 s (0.3 s) | Depth and time of the fall-off when F#0 is held. Only stopped notes fall, and no further than the open string. |
| Slide Noise | Off, −40 to +12 dB (0 dB) | Winding squeak of the finger sliding along the string. It is loudest with steel and nearly silent with gut. |
| Hammer Noise | Off, −40 to +12 dB (0 dB) | The finger tap of hammer-ons and pull-offs. |
| Release Noise | Off, −40 to +12 dB (0 dB) | The small click when a finger leaves a stopped string. |
| Harmonics | Off / On (Off) | Every note is played as a harmonic (§5). Holding G#0 does the same for the notes played while it is held. |

**MIDI**

| Control | Range (default) | What it does |
|---|---|---|
| String Allocation | Lowest Position / Prefer Open / Stay in Position (Lowest Position) | How a note picks its string. *Stay in Position* follows your left hand up the neck, as a bassist would. With every setting, a note that overlaps a held one stays on that string if it is within 5 semitones (a slide or hammer-on). CC20 can force a string. |
| String by MIDI Channel | Off / On (Off) | For guitar-style MIDI controllers: channels 1–4 (2–5 with MPE) play strings E, A, D, G, and channel 5 (6 with MPE) the low B when Five Strings is on. |
| Pitch-Bend Range | 0–12 st (2) | Pitch bend range for ordinary pitch bend. |
| MPE | Off / On (Off) | MPE lower zone: per-note bend, pressure (vibrato) and slide (CC74). |
| MPE Bend Range | 1–96 st (48) | Per-note bend range on MPE member channels. |

**Eco engine** (used only when Engine = Eco)

| Control | Range (default) | What it does |
|---|---|---|
| Eco Sustain | 0.3–10 s (3 s) | Decay time (T60) of the Eco strings. |
| Eco Brightness | 0–100 % (60 %) | Tone of the Eco strings. |

### 3.3 Mix page

The bass picture shows where the microphone is. Its dot moves between the bridge, the f-hole and the neck, and it gets smaller as the mic moves away.

**Microphone**

| Control | Range (default) | What it does |
|---|---|---|
| Level | Off, −60 to +12 dB (0 dB) | Mic level in the blend. |
| Position | F-hole −100 % … Bridge 0 … Neck +100 % (Bridge) | *Towards the f-hole:* boomier, fewer finger noises. *Towards the neck:* more click, finger noise and definition, less boom. |
| Distance | 5 cm – 2 m (30 cm) | Closer gives more bass (proximity effect); further gives a thinner, roomier sound with a floor reflection. |

**Pickups.** All pickups can be blended with the mic and with each other. Each is *Off* at the bottom of its range.

| Control | Range (default) | What it does |
|---|---|---|
| Piezo | Off, −60 to +12 dB (Off) | A bridge piezo: the direct, punchy amplified sound. |
| Piezo Type | Bridge Foot / Bridge Wing / Adjuster (Bridge Foot) | Where the piezo sits. *Foot* is full, woody and dark. *Wing* (in the side of the bridge) has punchy mids and little sub. *Adjuster* (in the bridge's height adjusters) is bright and quacky. |
| Magnetic | Off, −60 to +12 dB (Off) | A magnetic pickup under the strings, 20 cm from the bridge: round and "electric". It reads only steel strings; with synthetic it is much quieter, and with gut nearly silent. |
| Fingerboard | Off, −60 to +12 dB (Off) | A transducer under the fingerboard that picks up mostly the slap clack. Blend it in for psychobilly attack. |

**Preamp**

| Control | Range (default) | What it does |
|---|---|---|
| Low | ±12 dB (0) | Low shelf. |
| Mid | ±12 dB (0) | Mid peak, at Mid Freq. |
| Mid Freq | 100 Hz – 3 kHz (700 Hz) | Mid frequency. |
| High | ±12 dB (0) | High shelf. |
| Compression | 0–100 % (0) | Evens out the level of plucks and slaps. |
| Output | −48 to +12 dB (0) | Final level, after a soft ceiling that catches the hottest slaps. It also sets the level of the separate outputs. |

### 3.4 Separate pickup outputs

Engineers usually record upright bass on two or more tracks, for example a mic and a DI, and balance them in the mix. Standup-N-Slap can do the same. Besides its main output (the blend from the Mix page), it has four extra stereo outputs, one per pickup:

| Output | Carries |
|---|---|
| **Main** (outputs 1–2) | The blend of the four pickups through the preamp, as on the Mix page. |
| **Mic** (3–4) | The microphone, at its Position and Distance. |
| **Piezo** (5–6) | The piezo, of the chosen Piezo Type. |
| **Magnetic** (7–8) | The magnetic pickup. It is nearly silent with gut strings, as on a real bass. |
| **Fingerboard** (9–10) | The fingerboard pickup (the slap clack). |

- The extra outputs are **off** until you enable them in your DAW, and they cost no CPU while off.
- Each carries its pickup at full level **whatever its level knob says**, so a pickup can be on its own track while it is Off in the main blend. They skip the Preamp EQ and Compression, for you to process in the DAW, but follow **Output** and have the same soft ceiling.
- How to enable them depends on the DAW:
  - **Logic Pro:** choose the *Multi-Output* version of Standup-N-Slap when you insert it, then click **+** on the instrument's channel strip in the Mixer to add the extra channels.
  - **Ableton Live:** on a new audio track, set **Audio From** to the Standup-N-Slap track, then choose the output (Mic, Piezo, …) underneath.
  - **Reaper:** open the plugin's routing (the **I/O** button) and send the extra output pins to the track's channels 3–10, or to new tracks.
  - **Other DAWs:** look up "multi-output instruments" in your DAW's manual.

---

## 4. Playing it (MIDI)

| Input | What it does |
|---|---|
| **E1 (28) … G4 (67)** | Notes. Notes started together become double stops on separate strings. With **Low C Extension**, C1 (24) … D#1 (27) too, on the E string. With **Five Strings**, B0 (23) … on the low B string. |
| **Overlapping notes** | Legato on one string: slide, hammer-on or pull-off (**Legato Style**). With Arco, a slur under one bow. |
| **C0 (12)** Pizz · **C#0 (13)** Thumb · **D0 (14)** Slap · **D#0 (15)** Snap · **E0 (16)** Ghost · **G0 (19)** Arco · **A0 (21)** Spiccato · **A#0 (22)** Tremolo · **B0 (23)** or **B-1 (11)** Col legno (B-1 only with Five Strings) | Keyswitches for the technique of the following notes. CC32 (nine equal bins, Pizz … Col legno, in this order) and program change 0–8 do the same. |
| **F0 (17)** held | Scoop: notes started while it is held slide up into pitch. |
| **F#0 (18)** held | Fall-off: notes released while it is held slide down as they stop. |
| **G#0 (20)** held | Harmonics: notes started while it is held are played as harmonics (§5), with any technique. |
| **C6 / C#6 (84 / 85)** palm · **D6 / D#6 (86 / 87)** fingers · **E6 (88)** heel | Hand slaps on the strings (velocity = force). |
| **F6 (89)** knuckle · **F#6 (90)** palm · **G6 (91)** fingertip | Body knocks: the hand knocks on the wood (top, upper bout, ribs). The body rings and the open strings answer faintly; the piezo hears it too. Standard engine. |
| **Velocity below Ghost Below** | Pizz and thumb notes become ghost notes. |
| **Mod wheel (CC1), aftertouch** | Vibrato amount. |
| **CC11 (expression), CC2 (breath)** | Arco: bow speed (dynamics) while notes play. 127 = as the velocity says. |
| **Pitch bend** | ± Pitch-Bend Range. |
| **CC20** | Force the string: 0 = automatic, 1 = E, 2 = A, 3 = D, 4 = G, 5 = low B (Five Strings). |
| **CC64** | Sustain: note releases wait for the pedal. |
| **CC74** | Pluck position for the next notes on that channel (higher = nearer the bridge, brighter). |
| **CC120 / CC123** | All sound off / all notes off. |
| **MPE** | Per-note pitch bend, pressure (vibrato) and CC74 (pluck position). |
| **CLAP note expressions** | Tuning (per-note bend), vibrato and pressure (vibrato), brightness (pluck position). |

---

## 5. Techniques

| Technique | How it is played | Sound |
|---|---|---|
| **Pizz** | Side of the index finger, pulled across the string. | The standard jazz pluck: round, with a long bloom. |
| **Thumb** | Soft pad of the thumb. | Darker and softer than pizz; good for ballads and bossa. |
| **Slap** | The string is pulled away from the fingerboard and let go, so it slaps back onto it. | The pitched "click" or "clack" of rockabilly: a short burst of fingerboard contact, then the note. |
| **Snap** | Pulled further and released harder (a Bartók pizzicato). | Louder and harder than slap, with a longer buzz. |
| **Ghost** | Left hand lightly touching the string. | A pitch-less, percussive thud. |
| **Hand slap** (C6–E6 or Slap Groove) | The palm or fingers hit the strings against the fingerboard. | The "chuck" between notes. It mutes the strings (Slap Mute). |
| **Arco** | Bowed. The bow grips and releases the string once per cycle (Helmholtz motion), simulated from the rosin friction. | A sustained, singing tone that lasts as long as the note is held. Its colour follows Bow Position and Bow Pressure. The Eco engine bows too, with a simpler string (see §7). |
| **Spiccato** | A short stroke dropped from the air: the bow bounces off after 60–140 ms (shorter for harder notes) and the string rings on until the note ends. | Light, bouncing bowed notes with a little "chiff" at the start. |
| **Tremolo** | Fast short strokes back and forth (Tremolo Rate) for as long as the note is held. Overlapping notes slur, the tremolo going on. | The shimmering, agitated orchestral tremolo. |
| **Col legno** | Col legno battuto: the bow is turned over and the wooden stick bounces off the string at the bow's contact point. | A dry, quiet, pitched knock with a wooden click, 10–15 dB softer than a pizz. |
| **Harmonics** (G#0 held, or the Harmonics switch) | A left-hand finger touches the string lightly at a node instead of stopping it. Every partial that moves at that point dies away; those with a node there ring on. | Bell-like, pure and high. Each note becomes a natural harmonic of an open string where one fits (octave, fifth, two octaves, major third, …; for example E2 is the E string's octave harmonic, E3 the A string's 3rd partial). Other notes become artificial harmonics: stopped an octave lower and touched halfway. Notes below F#2 have no harmonic and play normally. Plucked harmonics ring after the finger leaves; bowed ones (flageolet) keep the finger down while the note is held. |

**Rockabilly slap in two ways:**
1. *Groove:* choose Slap and a Slap Groove (Double for the classic sound), then play only the notes. The groove follows the host tempo, even when transport is stopped.
2. *By hand:* choose Slap, leave Slap Groove off, and play the slaps on C6–E6 between the notes. Alternate palm (C6) and fingers (D6) for the most natural result.

**Arco:** load *Arco Section*, or choose Arco and play long notes.
- Overlap notes on the same string to slur them; separate notes change bow direction.
- Ride CC11 for dynamics, and add a little mod wheel for vibrato (it starts after Vibrato Delay).
- For a harder attack, play with higher velocity or shorten Bow Attack. For a breathy pianissimo, lower Bow Pressure.
- The open E speaks a little slower than the other strings, as on a real bass.

**Walking jazz:** Pizz on steel strings with String Allocation set to *Stay in Position*, Legato Style *Auto*, and a little piezo under the mic. Use velocity: soft notes become ghost notes.

---

## 6. Performance tips

- **CPU:** the Standard engine uses about 4–5 % of one core on a typical slap line (measured at 48 kHz on a slower cloud machine; a desktop is usually faster). Silence costs very little, because strings that have stopped switch to a cheap model. If a session gets heavy, switch to *Eco*, or freeze or bounce the track.
- **Sample rate:** any rate works. The string model runs at the host rate, so 44.1 and 48 kHz are the cheapest.
- **Latency:** none. The plugin reports no latency and a tail of 8 s.
- **Determinism:** with the same MIDI and settings, offline bounces are identical every time, at any buffer size.

---

## 7. Known limitations

- Bowed low strings go sharp at loud dynamics, as a real string does when it swings widely (the open E by up to about 60 cents at full velocity on steel strings). Lower velocity or CC11 keeps them closer to pitch.
- Arco is new. Most notes settle into a clean tone within 0.25 s, but a few loud attacks on the open E and A take up to about 0.9 s (a real bass takes 0.05–0.2 s). Tremolo is rougher than sustained bowing, most on the E and A strings and above about 12 strokes per second.
- The Eco engine bows with a simpler (waveguide) string. Sustained notes come close to the Standard engine, but attacks are less varied, and loud notes can sit a few cents off. Its col legno is a simpler strike, its harmonics are a soft, pure pluck at the harmonic's pitch (no touching finger), and it has no pitch expression. Changes to Bow Position and the Eco string settings reach a bowed note from the next note (moving the bow on a held Eco note would click).
- Harmonics use the octave, 3rd, 4th, 5th, 6th and 8th partials (the 5th is 14 cents flat, as on a real string); the 7th is left out. A bowed 6th or 8th partial is quieter than the lower ones.
- No dedicated "hand slap only" articulation (use the C6–E6 keys).
- Scoops are triggered by a held key (F0), not by the mod wheel.
- The Slap Groove follows tempo changes at each note, not inside a beat.
- The body variants and mic model are based on published acoustics and careful estimates. They are not measured from specific instruments.

---

## 8. Licence

Standup-N-Slap is free software under the GNU AGPL v3. Source code and build instructions: <https://github.com/enkiclaude/standup-n-slap>.
