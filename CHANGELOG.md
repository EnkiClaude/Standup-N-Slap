# Changelog

All notable changes are listed here. Versions follow [semantic versioning](https://semver.org/); until 1.0, presets and parameters may still change between betas.

## [Unreleased]

### Sound
- **Velocity changes the tone, not just the level:** soft plucked notes are rounder and darker, hard ones stay bright, fitted to recordings of the same notes played soft and loud (`docs/design/velocity-tone.md`). Presets are about 1-2.5 dB darker in the mids.
- **Eco engine:** no more click at the start of each plucked note, a tone much closer to the Standard engine's, and the same loudness (it was about 17 dB louder, so projects using Eco will play quieter).

### Added
- **Arco (bowing)**, Standard engine. A friction bow acts on the physical string: rosin friction, solved sample by sample, gives Helmholtz stick–slip motion. Bow force is set relative to Schelleng's limit, so every dynamic sounds clean by default; too little pressure whistles and too much crunches, as on a real bass. Strokes alternate down and up, overlapping notes slur under one bow, and the bow lifts at note-off.
  - New controls in a **Bow** panel on the Play page: Bow Position, Bow Pressure, Bow Attack and Rosin Noise.
  - Keyswitch **G0** (CC32 and program change 5 also select Arco). **CC11** (expression) and **CC2** (breath) set the bow speed while notes play.
  - The bass picture shows the bow at its contact point, moving with each stroke.
  - New preset: **Arco Section**.
  - The Eco engine bows too, with a waveguide bowed string and the same friction model (rougher than the Standard engine's).
- **Harmonics**, Standard engine. A light left-hand touch at a node damps every partial that moves there, on both polarisations of the string. Notes become natural harmonics of the open strings where one fits (partials 2, 3, 4, 5, 6 and 8), and artificial harmonics otherwise. Plucked harmonics ring on once the finger leaves; bowed harmonics keep the finger down. Hold **G#0** or switch on **Harmonics** (Instrument page, Left hand).
- **Spiccato, Tremolo and Col legno** techniques (keyswitches A0, A#0, B0; program change 6–8). Spiccato is a short bounced stroke after which the string rings on; Tremolo changes bow direction at **Tremolo Rate**; Col legno strikes the string with the stick at the bow's contact point.
- **String Age:** from a played-in set (0 %) to old, dead strings (100 %): the highs fade first, the sustain is shorter and the polarisations beat a little. Both engines.
- Arco: low notes start the bow more slowly (below 60 Hz) and the bow-contact loss is a little higher, so the open E and A settle into a clean tone sooner (mean 0.21 s instead of 0.32 s) and the steel E no longer gets stuck in a rough regime at some velocities.
- Arco: the bow lightens a little once the attack has caught, as a player's does. Bowed stopped notes are better in tune (mean error 10 → 5 cents; high notes were up to 40 cents flat), and the sustain is slightly less bright.
- Compression glides when changed (it clicked when automated); with the Low C Extension the silent E string resonates sympathetically at the note the machine holds; slapped, snapped and thumbed harmonics strike at an antinode of their partial.
- Editor: the leather, metal and wood textures are built as software images, so they draw correctly on macOS and Windows (the native images there store RGB as ARGB, and the texture's alpha was left unset). Tooltips with the full parameter name now show over the knobs, menus and switches themselves.
- Pickup levels (Mic, Piezo, Magnetic, Fingerboard) and Click Level glide over 10 ms when changed during a note: automating them made zipper noise, and switching a pickup on was a hard step. Output above 0 dB now meets the soft ceiling instead of going over full scale.
- String model fixes from a second review: when a ringing string went back from its modal copy to the grid (a re-pluck or a palm force), the first few samples jumped (about −30 dB of the signal; now below −43 dB); the body priming at a pluck on such a string included that jump; under a harmonic's touch, fingerboard contact used an inconsistent update (now solved jointly, which keeps the scheme's energy balance).
- MIDI fixes from a second review: a humanised note keeps the articulation it was played with (a keyswitch inside its delay changed it); a key pressed again on another MPE channel before the first press sounded could leave a stuck note; a held note played again stays on its string instead of taking a neighbour's; an MPE legato note starts with its own channel's bend; Reset All Controllers lifts the sustain pedal and resets per-note bends; a note expression for one channel no longer moves other channels' notes; Slap Groove accents follow the bar in any time signature and in a count-in, and stay put when a large block is processed in parts.
- Engine fixes from a second review: a bowed double stop is one stroke (the two strings used to be bowed in opposite directions); a note plucked within 10 ms of a hand slap was muted by the slap's hand; a note after a held harmonic was treated as a pull-off from the harmonic's pitch once its touch had lifted; a bowed harmonic ended with a growl of its fundamental (the finger now stays until the bow has left); bowed harmonics on low strings got the slow low-note attack; a slur now waits for the new note to catch before the bow lightens; a hand slap on a free, quiet string rings it open, not at its last note.
- Arco: the bow lightens after the attack only once Helmholtz motion has formed. Easing off during a rough attack kept some loud low notes from catching for about a second.
- Plugin fixes from a review: the selected preset is saved with the session (it came back as Init, and a host pushing the program back could reset every parameter); typed values follow the units on screen ("200" in a field showing ms is 200 ms, "2" in a field showing kHz is 2 kHz, "-30" on Mic Position is the F-hole side); the editor page is saved without touching the parameter tree from the UI thread, which could race with a host autosave.
- Stale-state fixes from a review: raising Sympathetic from 0 brought back the ringing it had when it was turned off; an EQ band or the leveller turned back up resumed from old filter state (a thump); a pickup raised from 0, or a different piezo type selected, started from the state of a note long gone.
- Body and Eco fixes from a review: at sample rates below about 19 kHz the strongest neck resonance (8.5 kHz) was folded down to a loud band-pass near Nyquist instead of being left out; the Eco plucked string retuned its delay line every block and could click when Brightness or String Age changed on a ringing note.
- String model fixes from a review: a bend made while a string had handed off to its cheap modal form, then a re-pluck, could leave the vertical polarisation at about twice the bend (the two polarisations beat); a bend changing during the 10 ms hand-off was missed by the grid; the modal and grid models read the pickup at different points on short (high) notes, so the tone jumped at each hand-off; a reset during a slide left the string between its notes.
- MIDI handling fixes from a review: a held B0 could hang if Five Strings was switched off before its release; with the humaniser on, a quickly repeated key could be cut by the previous note's delayed note-off, and tuning, MPE bend or pressure arriving in the first few milliseconds of a note were lost; a full event queue could leave a note hanging; an MPE channel's late bend could move a note now played on another channel; all-notes-off left the scoop, fall and harmonic keys latched; in an oversized host block the sustain-pedal release was dropped; CLAP note expressions piled up while bypassed.
- Engine fixes from a review of the whole engine: sympathetic resonance after the host changes sample rate (it stayed tuned for the old rate); automating a string setting during a slide (the slide froze short of its note); a pluck overlapping a bowed note on the same string (the bow kept drawing), and overlapping spiccato or col legno notes (they became hammer-ons); slurs between tremolo and arco (the old bowing carried on); a normal note after a harmonic (treated as a hammer-on from the harmonic's pitch); falls on open strings (they slid below the open pitch; now only stopped notes fall, and no further than the nut); all-notes-off during a col legno strike, hand slap or body knock; tuning or material changes during a held bowed note.
- Fixes from a code review: switching Five Strings off between an E-string pizz and its rest stroke indexed a missing string on the audio thread; a ricochet released in the air left the bow frozen mid-swing for the next stroke; the Eco bowed string clicked when the bow landed or left (its loop switched at once, now it fades over 10 ms).
- Editor: the bass picture follows keyswitched techniques (the bow appears for a keyswitched arco) and names the technique in use.
- Editor: harmonics show a lighter fingertip with a halo where the finger touches the string.
- Eco harmonics: a soft, pure pluck at the harmonic's pitch, on the string the Standard engine would use.
- Eco col legno: a stick strike with its click, instead of a pluck.
- **Ricochet:** with Spiccato, the Ricochet parameter (2–6) throws the bow so it bounces that many times per stroke, each bounce lighter and sooner.
- Eco bowing: corner rounding on both sides of the bow; 97 of 99 test notes now settle into a clean tone (48 before), and the tone is closer to the Standard engine's.
- Arco tremolo: faster reversals, full stroke speed and a little more pressure; about twice as much clean tone as before (42 % of the time instead of 24 %).
- Fixed: hand slaps struck the low B string even when it was not fitted.
- **Five Strings:** an optional fifth string tuned to B0, below the E. The usual strings keep their notes, MIDI channels and CC20 values; the B is string 5 (channel 5, CC20 = 5). Col legno is also on B-1 (11), the only col legno key with five strings, since B0 is then a note.
- New presets: **Orchestral Low C** (bowed, with the extension), **Dead Gut Slap** (old gut strings), **Five-String Walking** and **Thrown Bow** (ricochet).
- **Body knocks** on F6 (knuckle on the top), F#6 (palm thump) and G6 (fingertip on the ribs): a short force on the body model plus the contact noise; the open strings ring along and the piezo picks it up.
- **Low C Extension** (Instrument page): the E string extends past the nut to C1, stopped by an extension machine whose fingers clack as they move. Notes C1–D#1 (MIDI 24–27) play only when it is on.
- The CC32 technique bins are now nine (Pizz … Col legno).

## [0.9.0-beta.1] — first public beta

The first build for testers. Everything below is new.

### Sound engine
- **Physical string model** on each of the four strings (E1 A1 D2 G2): a finite-difference vertical polarisation that hits a distributed fingerboard, a modal horizontal polarisation, and tension-modulated pitch glide. String sets: Steel, Synthetic and Gut.
- **Techniques:** Pizz, Thumb, Slap, Snap (Bartók) and Ghost. The slap click comes from the string physically hitting the fingerboard.
- **Hand slaps** with palm, fingers or heel (C6–E6), which also mute the strings.
- **Body:** a modal body fitted to recorded pizz notes (within ±3 dB, 40 Hz – 5 kHz), in Carved, Hybrid and Plywood variants. Sympathetic resonance of the open strings and a floor-coupling shelf.
- **Recording chain:** a movable, distance-aware microphone, a bridge piezo (three positions), a magnetic pickup, a fingerboard (clack) pickup, a three-band preamp EQ, a compressor and a soft output ceiling.
- **Separate outputs:** each pickup (Mic, Piezo, Magnetic, Fingerboard) on its own optional stereo output, beside the main blend, for mixing on separate tracks.
- **Eco engine:** a light waveguide model for big sessions.

### Performance
- Legato slides, hammer-ons and pull-offs; scoop and fall-off keys; delayed vibrato; pitch bend.
- String allocation (Lowest Position, Prefer Open, Stay in Position); double stops; CC20 string select.
- **Slap Groove:** automatic hand slaps on the host tempo (Single, Double, Triplet, Swing), with swing, accent and palm/fingers alternation.
- Humaniser (repeatable), finger and winding noises, and rest-stroke follow-through.
- MPE, string-per-channel mode for MIDI guitars, and CLAP note expressions.
- Sample-accurate: offline bounces are identical at any buffer size.

### Plugin
- VST3, AU, CLAP and a Standalone app, for Windows, macOS (universal) and Linux.
- A macOS installer package (.pkg) with a choice of formats, plus `Install.command` in the macOS zip.
- Eight level-matched factory presets.
- A resizable editor styled like studio hardware (walnut header, brushed-metal panels, knurled knobs, backlit readouts) with Play, Instrument and Mix pages, a live drawing of the bass that shows its body variant, strings, hands and microphone, and a CPU meter.
- A user manual and a one-page articulation map.

### Known limitations
- The macOS and Windows builds are not signed yet; see INSTALL for how to allow them.
- No natural harmonics yet; scoops use a held key rather than the mod wheel.
