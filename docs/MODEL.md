# The model

String Model is a physical model of a bowed string instrument. The physics
follows the knowledge base in
[10d6/instrument-research](https://github.com/10d6/instrument-research)
(`docs/bowed_string_physical_modeling_kb.md`, cited here as **KB §n**).
Values marked **[T]** are tuning choices made here, not measurements.

```
keys, CCs ─► Performer (gesture layer)            model/Performer.h
              v_b, F_b per string, beta, finger pitch, vibrato, chords
                 │
                 ▼
   ┌──── 4 × BowedString (waveguide, oversampled) ────┐   model/BowedString.h
   │  nut/finger ◄─ dN ─► [bow junction] ◄─ dB ─► ─┐   │   model/Friction.h
   └───────────────────────────────────────────────│───┘
                       shared bridge: modal Y(z) ◄─┘        model/Bridge.h
                 │ bridge force (N), decimated              model/Instrument.h
                 ▼
   body/output: modelled radiation (stereo modes)      model/Radiation.h
                or CC0 library-mic response (convolution), or raw pickup
                 ▼
   room (synthkit dsp::Reverb)                               src/Synth.cpp
```

## Where it runs

The instrument is a single object owned by the synth, running in
`processGlobal`. `processEvents` takes every note and controller for it. The
kit's voices only track keys (for the meter and the lit keys) and make no
sound. This is because the four strings share one bridge (sympathetic
ringing, double stops; the cello's wolf note later), solved sample by sample.
Per-note voices render separately in 32-sample blocks and couldn't do that.

The strings run at 2× the host rate below 70 kHz (96 kHz at 48 kHz). A
49-tap Blackman–Harris FIR decimates them back to the host rate.

### Voices (a multi)

String Model is a synthkit multi (API.md §5b): up to 8 voices, each a whole
instrument with its own patch, Keys, performer, key check, body and room.
Zones route the keys to them; keyswitches skip the zones and reach every
voice on their channel (§4).

- **Zone gain is plain volume** (the owner's choice), never the bow, since
  less bow force would change the tone. Each key down keeps its note-on's
  `e.gain` (a zone's fade and level). The instrument's output (the bridge
  force, before the body, so the room follows) is scaled by the loudest key
  down's gain:
  - set at once for a note with no other key down;
  - ramped over ~3 ms between overlapping notes;
  - held after the last key goes up, so a ringing string stays at its
    note's level.

  A zone at −12 dB renders as the full-level render × 0.251, to −96 dB
  (`noteGain`).
- **Zones**: a voice added with *Add voice* covers its instrument's range,
  the violin presets G3–G7 (`synth.json` `defaultZone`, each preset's
  `"zone"`) and the cello presets C2–E6.
- **Start-up**: a multi prepares a voice when a layout first uses it
  (synthkit #98; before, all 8 at once), between two blocks of sound in the
  page. What every voice builds the same way is built once per process:
  - the radiation's modes and calibration (`preparedRadiation`, copied; the
    copies share its patterns, "Memory" below);
  - the library-mic responses (`preparedIrs`; each voice's convolvers
    `shareImpulse` them);
  - the room's reverb spaces (the kit shares them, API.md §8b).

  Natively, an 8-part multi started in ~0.2 s, against ~0.9 s building each.
  In the page (Chromium in the workspace) the engine is ready ~170 ms after
  it is made, against ~245 with all 8 voices prepared at once; each voice
  added later takes 7-25 ms.
- **Memory** (the page, 48 kHz; WebAssembly's memory only grows, so the
  largest multi played sets it):

  | Voices | 1 | 2 | 3 | 4 | 8 |
  |---|---|---|---|---|---|
  | Memory, MB (before #116: 192 always) | 44 | 55 | 67 | 79 | 126 |

  What a voice doesn't need of its own, it shares:
  - **The radiation's patterns** (`Radiation::coef_`: each mode's
    spherical-harmonic coefficients, 0.25-0.7 MB an instrument) never change
    once built, so every copy points at the original's: a copy is 0.04 MB.
  - **The strings' memory** (`StringMemory`: 1 MB an instrument, nearly all
    delay lines). At most two of a voice's four instruments sound at once,
    the one playing and the one an Instrument switch is fading out, so they
    take turns with two sets (`strings_`): at a switch the new one takes the
    set the old one isn't using (`moveStrings`, no allocation). Both are at
    rest then: the last fade ended with a `reset`, and a line clears all of
    its slot when it is prepared, also at half rate. Poly's three extra
    players can all sound, so each has its own.
  - **The landing's scratch** (`snapT_`, `snapR_`) is one pair an instrument:
    a finger's landing uses it only within one call.

  Of the 12 MB a further voice takes, 5.5 are strings (the two sets and
  Poly's three), about 2 the Library Mic's convolvers and 1.5 its reverb's.
- **The key check** runs in every voice. The widget hears every voice's
  reports and says which spoke.
- **The shared room** (the multi's bus, API.md §5b). When it's on, a voice
  plays into it instead of running its own room:
  - **The feed:** the Modelled output sends its radiation's room channels
    (the power response, KB §12.3e), the other outputs what they play,
    through `ctx.send()`. The kit applies the voice's level, pan, mute, solo
    and Send. The voice's own reverb gets no input and rings out what it had.
  - **The level:** the shared room at its defaults (Level −6 dB) is as wet as
    a voice's own room at its default (Room 20%), within 0.02 dB per Space and
    instrument (`kSend`, `kBusTrimDb`, measured by
    `tools/room_power.py --bus`). The bus is levelled and damped a little
    differently from String Model's own reverb (~4 dB apart before the
    correction), and decays a little faster.
  - **The distance trim** reads the shared room's level (`BusInfo::wetGain`)
    and Decay in place of Room %. Loudness from 0.5 m to 6 m matches a
    voice's own room within 0.15 dB. A voice's Send isn't in `BusInfo`, so
    the trim takes it as 0 dB: a Send moves the balance.
  - **Own** keeps a voice in its own room, bit-identical to the single synth.
    The Room panel's Room and Space then apply; while the voice plays into
    the shared room they do nothing.
  - **Cost:** 4 voices all playing render 22 s in 9.1 s with four rooms and
    7.2 s with the shared one (one room costs ~1.1 s there).
- **Linked controls** (API.md §5b "Linked controls", `synth.json` `links`):
  one knob for a control in every voice, on the multi's Link bar.
  Articulation, Attack Swell, Dynamics, Vibrato Delay, Legato Slurs,
  Contact Point (sul tasto to sul ponticello), Polyphony, Poly Load,
  Ponticello Style, Bow Tilt, Intonation, Intonation Style, String Rate and
  Sympathetic Ringing, all
  on the bar when Link is first turned on. Linking is absolute: turning it on gives every voice the
  selected voice's values, so a pizzicato bass and a bowed violin both take
  the selected one's articulation until a voice is unlinked (its dot on the
  bar). A keyswitch or the Dynamics controller (CC 11) still sets a voice's
  own value; the link puts it back only when the linked value moves. The
  plugin's host parameters are `mix.link.<id>`: add to the list's end, never
  remove one. `tests/multi-linked.json` plucks the violin through the link
  while the unlinked cello bows.
- **Duplicate** (the voice strip) copies the voice's Player number too: a
  copy of Player 1 is the same violin, ~6 dB louder (three copies: +9.6 dB,
  "Players" below). For a section, set the copy's Player to another number.
- Factory multis: `multis/duo.json` (cello up to F♯3, violin above) and
  `multis/octaves.json` (violin over a cello an octave down), both in the
  shared room, and the String Trio. Their voices are in Poly, Poly Load Light (the
  owner's choice); CI stresses them so and in Solo with slurs, on the strict build.
- **Voiced Trio** (`multis/voiced-trio.json`) shares a chord out by note, not by
  key range (the kit's *By note* zones, API.md §5b): the cello the lowest note (up to
  B3), the violin the highest (from C4), the viola the rest (the cello takes the rest below
  the viola's C3). A moved note is a new stroke in the voice that gets it, or a slur in
  Solo with Legato Slurs. Chord wait 20 ms: without it a chord played by hand starts
  bows on notes that then move. The viola needs Poly to hold several notes.
  - **Pedal:** the instrument has none (`synth.json` `sustainPedal: false`), so all three
    voices stop with their keys. Where it does hold keys, for a voice's arpeggiator or
    sequencer, a note that moved to another voice is let go
    (`MidiEvent::moved`, `processEvents`).
  - Checked by `tools/voices_check.py` (CI).
- **Tape Violins** (`multis/tape-violins.json`; its sound is in the multi): a
  tape-replay keyboard's three violins in unison, made with the mod matrix. Players 1–3
  on the same keys, each in Poly (Light), a cello below G3. Per note, a shape on Voice
  Level stops the note after 8 s as the tape runs out; one slow LFO (0.6 Hz, wow) and a fast
  drifting one (9 Hz, flutter) on Pitch Offset are Global, so every key wobbles together, as on
  one capstan; Random moves the contact point, so no two notes are the same take.
  Velocity changes only the attack. The narrow band is the multi's EQ (140 Hz–5.5 kHz).
  It has no saturation or hiss. Heavy: a four-note chord is 12 players, ~2–3× realtime native.

### Poly: a player per key

(`Polyphony`, `chord.poly`: Solo / Poly; the Chords panel; a linked
control.) A bowed string can't be polyphonic: one player has one bow, two
strings at most. **Solo** (the default) is that player, unchanged and
bit-identical: slurs, double stops, rolled chords. **Poly** gives each key a
player of its own, up to four (`kPoly`), as a small section plays divisi.

- **Players**: player 0 is the voice's own instrument (`body_`); players
  1-3 are whole instruments too (`extra_`: strings, bridge, performer and a
  radiation each), but one each, of the current type. `prepare` puts each
  through every type, so its buffers fit any; at an Instrument switch one
  still sounding fades over 30 ms (`kSwitchFade`; player 0's old instrument
  rings out as in Solo), then each is set to the new type, one a block
  (`switchExtras`: `Instrument::prepare` and a radiation copy, which no
  longer allocate: `tests/reprepare_tests.cpp`, in CI). Until then, keys go
  to the players that are ready. (The first version prepared every type for
  every player: its start-up pushed the browser test's first chord past
  1.5 s on GitHub's runners.) The Library Mic, the Pickup and the room are
  linear and the same for every player, so they take the players' sum once
  per voice; the Modelled output keeps a radiation per player, since each
  sways on its own (Tone Wander).
- **Styles**: players 1-3 differ from the voice's player as Players do
  ("Players" below): their own random choices (seeds 8 and up, past the
  Player numbers'), vibrato rate and width, Intonation Style, Vibrato
  Shaping and Portamento, scaled by Vibrato and Habit Variation, and a
  tuning error per note within Tuning Spread. For every voice, Player 1
  too: the variety is the point. No timing spread between them (a voice's
  lateness is decided before a player is).
- **Which player**: a key goes to a free player (holding no key), the one
  whose last note is nearest (the same note first: that player plays it
  again, so two players never sit on one pitch; a line stays with its
  player; ties: the latest to let go). With all four holding keys, the one
  holding the oldest key leaves it for the new one: the bow lifts as at a
  key-up and the string rings, then a new stroke. The old key stays down
  (lit), held by no player; its release goes nowhere.
- **No slurs or double stops**: each player hears one key at a time, so
  every key is a new stroke. `Chord Window`, `Chord Roll`, `Legato Slurs`,
  `Slur Range` and `Portamento` grey out. A legato line needs a free
  player for the overlap: over a three-note chord, overlapping melody notes
  take the chord's oldest note. Detached melody over a held chord keeps it.
- **Switching** Solo and Poly stops the held notes, as the Instrument switch
  does; the strings ring on. Poly's loop (`polyLoop`) runs while Poly is on
  or an extra player still sounds; then Solo's own loop takes over again.
- **Sleep**: each player sleeps on its own, and the voice once all of
  them and its room do. A released player (no key, no bow) whose note has
  died away, 60 dB under its own peak since its note-on (`kDecayedRatio`,
  the reverberation-time point) for 50 ms, fades out over 20 ms and sleeps:
  its strings, bridge and radiation go to rest (`Instrument::silence`), its
  performer carries on, so its next note plays as it would have. Otherwise,
  as before, under −110 dBFS for 0.5 s. (The owner: released notes were
  kept running well past audibility.) Measured, room off: a released violin
  note's player ran 1.4–1.6 s after the key-up, now 0.65–0.76 s; the cello
  3.6–4.4 s, now 1.4–2.4 s (open strings ring above −60 dB that long); the
  bass 2.6 s, now 1.35 s. A fast passage (16ths over a chord a beat,
  violin): released players' time 9.9 → 6.2 player-seconds, all players'
  37.9 → 34.2. Against the old renders the difference stays 28 dB or more
  under the sound (the room's tail covers it); a lone cello note with the
  room off now ends at about −68 dBFS instead of trailing on to −110.
- **The key check** runs each player's own rules (`Performer::audit`, the
  stray-key check); a key a player was taken from is down but held by none,
  which is no break. Every test scenario replayed in Poly on the strict
  build passes, as does the stress test (CI: violin overlapping, cello, the
  duo).
- **Cost** (workspace; best of three): one bowed player 8.1× real time in
  the browser (17× native), four bowing at once 4.3× (7×): each extra
  player adds ~4% of real time in the browser, since the room and the rest
  of the output are shared. The chorale (`tests/poly-chorale.json`) 5.1×.
  Memory: one instrument per extra player, mostly its strings' delay lines
  (1.1 MB; every type per player took over twice that; today's totals are
  under "Memory", above). Start-up to
  the first chord in the browser: 167–230 ms (before Poly 142–203, every
  type per player 234–294; four runs). On GitHub's runners the browser
  test's first chord took 655–854 ms before Poly and 1053–1500+ ms with
  every type per player.
- **Poly Load** (`chord.polyLoad`: Full / Light; the Chords panel, Poly
  only; a linked control, so one switch lightens every voice of a multi). Full is the above, unchanged. Light takes two things away, each a
  player's own, for less processing:
  - **One body for all.** The players play through player 0's radiation
    (Modelled output), so it runs once instead of four times, swaying with
    player 0 (Tone Wander). The Library Mic and the Pickup already took the
    players' sum, so there Light saves only the second part. A sharing
    player's level, for its sleep, is its force through a two-pole high-pass
    at the body's low cut (`peakHpA_`), standing in for its radiated level.
  - **No sympathy in players 1-3** (`Instrument::setSympathy`): the bridge's
    motion no longer wakes a resting string, so each runs only the strings it
    plays; a string it left rings on. Player 0 keeps its sympathetic ringing.

  It takes effect at each player's next note (`Slot::shareRad`): a player
  that starts sharing lets its own radiation ring out over `kSwitchTail`
  with no input (`radTail`), so turning it on or off mid-passage doesn't
  click (checked by toggling it every 0.7 s through the strict stress test
  and four scenarios: the largest second difference stays as Full's).
  Measured (workspace, best of 5 natively, of 3 in the browser):

  | | Before (#90) | Full | Light |
  |---|---|---|---|
  | Chorale, native | 7.9× real time | 9.2× | 11.3× |
  | Cello chorale, native | 6.1× | 6.8× | 9.3× |
  | `poly-steal`, native | 10.1× | 11.6× | 14.8× |
  | Chorale, browser | 4.6× | 5.0× | 5.9× |
  | Cello chorale, browser | 3.4× | 3.8× | 4.6× |

  (Full's gain is the control-rate work, bit-identical: "Speed" below.) Of
  Light's natively: the shared body 9.2× → 10.5× (cello 6.8× → 8.4×), no
  sympathy the rest. What it sounds like: another take of the same section.
  Against Full, per 200 ms window over the Poly scenarios, the level's 90th
  percentile difference is 0.3-3.7 dB and the spectral centroid's 2-28%, the
  same range as Full against Full with Player 2 (0.9-3.5 dB, 8-28%); no
  direction beyond a slightly louder sum (median +0.03 to +0.22 dB per window;
  centroid median −0.9% to +0.7%). Its released players can ring up to ~0.5 s
  longer before they sleep (the chorale's open G: the high-passed force keeps
  more of a low open string's fundamental than the body radiates), 60 dB
  under their peak. `tests/poly-light.json` is the chorale in Light;
  `tests/multi-poly-light.json` a duo with Polyphony and Poly Load linked
  (Poly, Light), chords in both voices.
- Tests: `poly-cello.json` (the chorale on the cello, an octave down: its
  extra players are set to the cello in the first blocks, under `--check`'s
  allocation check; every chord note within 12 dB of the loudest),
  `poly-chorale.json` (four parts sustained: every chord note
  within 12 dB of the loudest, the open G's weak fundamental aside, where
  Solo rolls the chord and keeps two), `poly-steal.json` (a fifth key takes
  the oldest player: G3 stops, the other three sustain).

### Players

Two voices of one preset playing the same notes would be the same samples,
one violin 6 dB louder. **Player** (1–8, the Player panel) makes them
different players of the same instrument (player doc §4.1; Phase 9 M5).

- **Player 1** is the reference player: today's sound, bit-identical.
- **Players 2–8** each get the following, fixed by the number:
  - **Their own random choices:** seeds for the performer's jitters and
    drifts, the friction noise and the bow noise (`Instrument::seed`). Bowing
    is chaotic, so two players' waveforms diverge within a note.
  - **Their own habits** (`applyPlayer`): vibrato rate up to ±0.6 Hz and
    width up to ±30% (*Vibrato Variation* at 100%); Intonation Style,
    Vibrato Shaping and Portamento each up to ±0.3 (*Habit Variation*).
    Performers differ mostly in how strongly each habit is applied (player
    doc §4).
  - **A little late:** each note starts, and ends, within 0..*Timing Spread*
    after the key, around the player's own tendency (0.25–0.6 of it). Real
    ensembles spread by tens of ms (player doc §4.1). A late player's notes
    wait in the queue (`due_`); nothing overtakes. A keyswitch reaches its
    instrument in its place among the waiting notes (a marker in the queue),
    so a note pressed before a switch plays as pressed
    (`tests/player-keyswitch-order.json`). *Stop all sound* drops the waiting
    notes. The key check compares Keys with the performer only once the
    queue has emptied, as before.
  - **A little out of tune:** each stopped note gets an error within about
    ±*Tuning Spread* (triangular), plus a quarter of it the player's way
    (`PerformerControls::noteCents`). A chord moves as a whole, so its
    intervals stay pure. Open strings can't be retuned.
- *Add voice* with the same
  preset gives a copy until Player is changed: the kit doesn't tell a voice
  which part it is.
- **Measured** (one passage, Players 1–4, defaults):
  - waveform correlation with Player 1: 0.04–0.08 (0 in the 2–5 kHz band);
  - summed, two players add as independent sources (+0 dB re incoherent on
    average; the worst 1/12-octave dip is −2 to −7 dB, from beating);
  - onset lag (pizzicato): 8–10 ms on average, within the 20 ms spread;
  - tuning (no vibrato): within ±5 cents of Player 1, SD 1.5–2 cents.
  - Three copies of Player 1 sum to +9.6 dB (one violin, louder); Players
    1–3 to +5 dB (three players).

### Modulation

The kit's mod matrix (API.md §6): 12 routes, 3 LFOs and 2 shapes. A patch
without routes sounds as it did before (185 renders bit-identical).

- **Per-note sources.** The kit evaluates the matrix per voice, and globally
  with per-note sources (velocity, key, random, note age, Per Voice LFOs,
  Note shapes) counting as 0. The instrument plays in `processGlobal`, so
  on its own it would only hear the global kind. Each silent voice therefore
  leaves its note's values in `noteMod_` from its `render`, which runs before
  `processGlobal` in the same block, and every setting the instrument takes
  goes through `modulated(note, destination)`.
- **Which note.** Solo: the last key pressed of those down
  (`Performer::following`), else the last played. Poly: each player its own
  key. A note-on applies its note's values just before the performer
  hears it, since Attack Bite, Attack Swell and the shift are taken there; so a late
  Player's note gets its own too. What the players share (`instrumentControls`,
  the radiation, the room: one per voice) follows the last key pressed.
- **After the key-up** the silent voice is gone but the string rings: the note
  keeps its own part (its value less the global one), and global sources go on
  moving under it, so a tremolo carries on through the tail. A voice renders
  once more after its release, for `release.vel`.
- **Pitch Offset** (`sk.pitch`) moves the strings being bowed
  (`PerformerControls::pitchMod`), smoothed as the bend is (~5 ms). It is apart
  from the bend because a bent open string counts as stopped (its tuning
  allowance goes): an LFO crosses 0 twice a cycle and the allowance would
  switch with it. **Voice Level** (`sk.level`) scales the bridge force before the body,
  ramped over ~3 ms, per player. Poly's died-away test allows for it, or a
  tremolo's dip would put a ringing player to sleep.
- **Destinations** are the continuous bow, left hand, body, mic and room
  controls (`kDst`). Not the switches, nor the settings that decide how keys are read (Slur
  Range, Chord Window), nor a player's identity.
- **The mod wheel** is a route to Dynamics in every preset (amount 0.45: from
  the knob's default 0.55 to full), not a fixed mapping. `migratePatch` adds it
  to sounds saved before (patch version 2), with the amount that takes theirs to full.
  CC 11, CC 74 and aftertouch keep their mappings.
- **Cost** (one held note, native, ±10%): bow and vibrato routes nothing
  measurable; a moving body or mic control +40 to +65% (the radiation's modes are
  worked out again).
- Checked by `tools/mod_check.py` (CI): every source and destination, Solo and
  Poly.

### The arpeggiator

The kit's arpeggiator and step sequencer (API.md §4b; `features.arp`, the
Arp / Sequencer panels), off by default. They run after `processEvents`, so
an instrument fed from there would hold the chord while the arpeggio reached
only the silent voices. Every note therefore reaches the instrument from
`ctx.events()` in `processGlobal` (`hear()`; synthkit #83): what the voices
were just given, played or arpeggiated. With it off, renders are bit for bit
what they were before; with it on, an arpeggio is bit for bit the same notes
played by hand (`tools/arp_check.py`).

- **Bowing**: Gate up to 100% makes every note a stroke of its own; over 100%
  the notes overlap and slur, as overlapping keys do. How far over doesn't
  matter: an overlap is an overlap. `Slur Range` (12 semitones) takes a new
  bow on wider leaps, so the slurred presets set it to 24. By default Gate
  is 85% (`kitDefault`).
- **Notes and keys differ** (`Sounding`, `model/Keys.h`): with Gate over 100% a
  repeated note starts before the last one's note-off, so the arpeggiator's
  notes are counted per pitch and the pitch ends with its last. Uncounted, a
  repeated note at Gate 110% lost 16 dB. The key check, sleep and the voice
  count go by what sounds, not by the keys.
- **The sustain pedal** holds the keys for the arpeggiator and sequencer, as in
  the kit. The pedal itself stays hidden from the kit's voices, so the
  note-offs wait in `processEvents` until it comes up, All notes off, or the
  type changes. Only keys pressed since the arpeggiator came on are held.
- **The phrase ends with the keys**: the kit's phrase release (50 ms by default)
  is a fade of its voices, which make no sound here; a step inside it played
  one more note at full strength. Its default is 2 ms. The note and phrase
  envelope panels are left out for the same reason; `arp.env`, `arp.phrase` and
  `arp.step` work as mod sources (the phrase to Voice Level is a fade).
- **Key Sound** (the sequencer's `arp.keyOn`) off: the held key isn't bowed at
  all, so the player has only the sequence. Switched while a key is held, the
  note ends or starts as if let go or pressed (`muteKeys`).
- **Automation curves** reach the instrument as the matrix does, through the
  silent voices. One in the bend wheel's place moves no event; the voice's
  `ctx.bendOffset()` is its part of the bend, for that note (`bendOwn_`).
- **The sequencer**'s Key and Seq Level are each note's level (`noteGain`), set
  as it starts. In Solo one player has the key and the pattern, so they slur
  or double-stop, at the louder one's level; Poly keeps them apart.
- **A late Player** is late on the arpeggiator's steps too. Its keyswitch
  markers travel with the notes, to keep their place.
- **Fast rates**: at 120 bpm, 1/16 (125 ms) speaks on every instrument; at 1/32
  (62 ms) bowed notes often haven't settled.
- The arpeggio presets went in #111; two live on as `tests/patches/`.
  `arp_check.py --presets` measures how evenly their notes speak.

### Scales

The kit's scales (API.md §4c) say which keys play and how high each sounds.
A scale at the piano's pitches (Major, Dorian, …) only picks keys: the
instrument plays them as ever, bit for bit. In a **retuned** one (Bayati, just
intonation, 19 equal steps) the player aims at the scale's own pitch:

- **The pitch travels with the note** (`MidiEvent::pitch`, to
  `Performer::noteOn`): strings, fingers, shifts, slur distances, vibrato by
  register and the swell all go by how high a note is, never by its key. The
  key only says which note it is (its release, its modulation).
- **Nothing shades it**: Intonation Style (the Pythagorean leaning, pure
  double stops) and the double-stop ear stand aside; each finger still
  corrects the bow's flattening by ear, to the scale's pitch. Vibrato, Pitch
  and Tone Wander, and a Player's own Tuning stay: they are set by hand.
- **The open strings keep their own tuning** (the owner's choice, 25 December
  2026), and so does their sympathetic ringing. One plays a scale's note only
  if it's there already, within 2.5 cents (`kOpenTol`) of where it's tuned;
  otherwise the note is fingered on the string below. So Bayati's E half-flat
  is on the A string, and at the default Style (G -2.7, D -1.4 cents) a D is
  fingered on the G string. A note less than 0.35 semitones above a nut is
  fingered below too. The lowest string has none below it: it plays its own
  note open, and anything else stopped at the exact pitch.
- **Harmonics**: a natural one only where the open string's partial is in tune
  with the scale; else artificial, its stop set for the exact pitch.
- **How it knows** a scale is retuned: the kit says (`ctx.retuned()`), as one
  note can't: it has only its own pitch, and the root's is the piano's.
- **Two keys on one note** (Lock Keys to Scale) aren't a key pressed again: the
  kit ends the first key's note before it starts the second's (API.md §4), so
  the instrument restrikes and the key check has nothing to report. (Nor does it
  for a key pressed again in the page or a plugin, which play every sound as a
  multi: the kit's router ends the earlier press itself, and counts it in the
  diagnostics report's `engine.router`, API.md §10a.)
- **Keyswitches keep C0-B0.** With more than 12 keys to the octave the low notes
  move up the keyboard, into them: in 19 equal steps from C the cello's lowest two
  notes and the bass's below about C#2 are on those keys. Turn Keyswitches
  off (or transpose) to reach them.
- Checked by `tools/scale_check.py` (CI); numbers in EVALUATION.md "Scales".

### EQ

Each instrument has its own EQ (the **EQ** panel, `eq.*`; the kit's `dsp::Eq`,
API.md §8c: a high-pass, a low-pass, three bells). It belongs to the
instrument: it sits between the body and the mics, so the mics and the room
both hear it (the owner's choice, 26 December 2026). Off by default.

- **Where it runs** (`instrumentEq`): the body is linear and nothing after it
  reaches the strings, so an EQ on the bridge force and the same EQ on
  everything that hears it are the same sound. It runs on the mics' two
  channels and, for Modelled, on the room's feed, once for all of Poly's players
  and an instrument ringing out after a switch. Against a build with the EQ
  on the force itself: within -72 dB, with the room and a swaying mic.
- **Every Output** has it. The strings don't feel it: bowing, wolf and
  sympathetic ringing are the same notes with it on or off.
- **In a multi** each voice has its own, also in what it sends to the shared room;
  the FX tab's EQ is on the whole mix.
- **Modulation**: every knob is a destination; as with the body and mics, the
  last key pressed leads in Poly.
- **Bypass FX** fades it out with the multi's effects; a voice's own Room stays.
- Checked by `tools/eq_check.py` (CI) and `mod_check.py`.

### Sleep

A silent instrument stops costing CPU, so an idle voice of a multi is
nearly free (Phase 9 M2, docs/HISTORY.md). Once the whole output (strings, body,
room, after the distance trim) has stayed under −110 dBFS for 0.5 s, with no
key down, no bow on a string, no Instrument switch fading and no *Stop all
sound* in progress (`sleepCheck`), the instrument sleeps:

- the strings, bridge, output filters, the body outputs and the room aren't
  run, and it outputs silence;
- the performer and the control tick still run every sample, on the same
  clock, so the next note finds the bow direction, the hand's place, the
  fingers and the smoothed controls just where they'd have been.

It wakes on the sample anything touches a string (`Instrument::process`
with `awake`: the bow's force, a pluck, a finger's tap). That covers a note,
a "stop" release resting the bow and a finger lifting late, with no list of
the performer's timers to keep in step. Nothing is reset: the strings,
bodies and room resume from a residue far below hearing.

What changes:

- a render's tail below about −120 dBFS becomes exact silence;
- a note after a sleep is a different take. Bowing is chaotic, and the
  residue and the strings' friction-noise sequence differ, so the waveform
  differs, but not the sound. Measured on both instruments, all four
  outputs, bowed and plucked: per-note level within 0.3 dB, spectral
  centroid within 1.5%.

Cost, rendering Phase 9's 22 s benchmark passage (docs/HISTORY.md "Phase 9") in the workspace,
with multis on:

| | Without sleep | With sleep |
|---|---|---|
| 4 parts, 1 playing | 2.9× real time | 6.2× |
| 8 parts, 1 playing | 1.6× | 5.1× |

A sleeping voice costs ~12% of a playing one (its performer, the
radiation's control tick and the kit's own work), down from 60–65%.

For A/B builds that must stay bit-identical through silences (comparing
with a build before sleep, say), configure with `-DSM_NO_SLEEP=ON`.
`tests/sleep-wake.json` sleeps between notes and checks the next note and a
pizzicato sound.

### Speed: the mode banks, four at a time

(2026-12-13, #82.)

The body's ~200 modes (`Radiation::process`) and the bridge's ~50
(`Bridge::advance`, `advanceWeighted`) run four modes per instruction with
`F4` (`model/Simd.h`): GCC/Clang vector types (SSE, NEON, simd128), SSE
intrinsics on MSVC, plain arrays elsewhere. Lane by lane each operation is
the scalar one, and every sum keeps its order (the radiation's four lanes as
before; the bridge's history mode by mode, per string), so renders are
bit-identical to the scalar loops. GCC had compiled the radiation's loop as
scalar code natively, where it was ~30% of a voice; it is now ~9%. The
strings' delay reads truncate instead of calling `floor` (delays are >= 2)
and are inlined, and `Zeff` is computed when the string or its torsion
changes rather than every step.

Measured in the workspace against `main` before the change (PR "Speed"),
every `--check` render and the browser's cello render bit-identical:

| | Before | After |
|---|---|---|
| Held note (violin) | 9.8× real time | 13.3× |
| Cello scenario | 12.2× | 17.1× |
| Viola scenario | 15.9× | 21.8× |
| Bass scenario | 11.8× | 19.1× |
| Trio multi, 3 parts playing | 3.8× | 5.3× |
| Browser, chord | 5.7× | 8.4× |
| Browser, cello | 5.1× | 8.3× |

**Control rate** (2026-12-20, the Poly Load PR). Most of each 16-sample
control tick is recomputed from inputs that haven't moved, and Poly runs four
instruments' worth: callgrind put a quarter of the Poly chorale there. Now,
each the same arithmetic, so every render is bit-identical:

- `BowedString::setGeometry` recomputes its loss shelves, their delays
  (`atan2`) and the torsion's corner only when the pitch, the stop, the
  slide, Release Ring or the touch has moved (open strings, the vertical
  polarisations and a note without vibrato repeat them): 9.3% → 2.1% of the
  chorale.
- `Radiation::applySettings` keeps each mode's level (`Mode::an`, a dozen
  `pow`s) until a body control moves; a moved mic (Tone Wander's sway, a few
  times a second per player) recomputes only the patterns' products.
- The residues glide in the audio loop's arrays (`glide`, vectorised), and
  rest once a whole pass moves none of them, until the targets move.

The Poly chorale: 7.9× → 9.2× real time natively, 4.6× → 5.0× in the
browser.

Where a playing voice's time goes now (callgrind, the cello, room off):
the strings ~35% (delay reads half of it), the bridge and the body ~9%
each, friction ~5%. With its own room on, a single instrument spends about
a quarter more in the kit's convolution reverb.

**The output's path** (2026-12-22, #107). Three loops between the bridge and
the mic, none of which feeds the strings:

- the decimator (49 taps at 48 kHz) and the mic patterns' dot products
  (`Radiation::pattern`) added one product after another, so each addition
  waited for the last. `dot` (`model/Simd.h`) keeps eight running sums. **Not
  bit-identical**: the rounding differs, typically 96 dB under the signal and
  at worst 70 dB (the bass; peak difference -79 dBFS). The calibration calls
  `pattern` too, so `data/RadiationCalib.h` was regenerated (no mode moved
  more than 0.00003 dB).
- String Colour filters the four strings side by side (`Peak4`, a lane per
  string): bit-identical.

Native CPU, best of 11: held note -10%, cello -15%, bass -14%, viola -8%,
pizzicato -7%, Poly chorale -7%, trio -5%, a busy mod matrix (the mic moving
all the time) -21%. The browser gains less, 1-6%.

`dot` is for the output only: in the strings' loop the rounding would feed
back, and bowing is chaotic.

**Idle players** (2026-12-28). An instrument asleep still ran its whole
control tick, strings and output filters included, though nothing would read
them: Poly's silent players and a multi's silent voices, most of the time. The
performer's part runs as before; the rest (`Instrument::stringTick`) waits
until something touches a string, and then runs on that sample. What moves tick
by tick (the level law's glide, the intonation's correction letting go) keeps
moving (`tickGlides`), and the first tick after the strings were put to rest
always runs in full, since it places their lengths. Bit-identical. It saves
about 3-5% of a Poly or trio passage, nothing for one player.

### Lighter strings: String Rate and Sympathetic Ringing

(2026-12-28.) Two switches in the Instrument panel, both linked controls, off
by default (the default renders are bit-identical).

**String Rate** (`string.rate`: Full / Half). Half runs the strings, the bow's
friction and the bridge at the host's rate instead of twice it
(`Instrument::setHalfRate`). Just halving the rate cost the violin and viola
their top (single notes 5-6 dB and tens of cents off), plucked notes their
treble (-11 dB near 5.6 kHz) and bowed notes 3-4 dB above 14 kHz. Each had its
own cause, and its own remedy, all only at half rate:

- **The shortest segments.** `minD_` keeps the bow at least 2 samples from the
  bridge, twice as far at half rate: above ~A6 the bow was simply in the wrong
  place. It is 1 sample there, the ribbon at least 1 (`minWidth_`), and the
  shortest period 14 samples (3.4 kHz at 48 kHz; G7, the violin's top, is 15.3).
  Reads under 2 samples use the 3 points at 1, 2, 3 samples: the 4-point formula
  stretched to there gains up to 0.6 dB in the treble, and fast playing at the top ran
  away (single notes up to 31 dB too loud).
- **The reads' own loss.** A 4-point read loses 16 times as much treble at 48 kHz as
  at 96, six times a round trip, so plucked partials died early. At half rate
  the reads are 6-point (`Delay::readPair`; pairs share their weights), and the
  touch point, when no finger is on it, rests exactly 2 samples from the nut
  (`restT`), where a read doesn't interpolate: two of the six losses gone.
- **The bow's slips** still come out duller, an even tilt outside the loop's
  control: a high shelf on the output gives it back, bowed notes only
  (`InstrumentDef::halfTrebleHz`, `halfTrebleDb`: violin and viola 3.8 dB at 12 kHz,
  cello 1.4 dB at 6.75 kHz, the bass none).
- **Tuning.** A bowed period comes out ~0.3 samples late (open strings 2-5 cents
  flat): the string is shortened by as much under the bow (`kHalfLate`).

What is left is in EVALUATION.md "String Rate: half against full". Changing it
while notes sound fades the instrument out over 10 ms and starts the strings
again from rest under the same bow: held keys stay held, and nothing is
allocated (`tests/reprepare_tests.cpp`). From 88.2 kHz up the strings already run at
the host's rate, and it changes nothing.

**Sympathetic Ringing** (`string.sympathy`, on). Off, the bridge's motion no
longer wakes a resting string (`setSympathy`, as Poly Load's Light does for
players 2-4), in every player. A string that was played rings on.

CPU re Full with ringing (native, best of 5, room 20%, as shipped):

| | Half | No ringing | Both |
|---|---|---|---|
| Violin | -27% | -6% | -27% |
| Viola | -21% | -4% | -25% |
| Cello | -24% | -4% | -26% |
| Double bass | -21% | -6% | -25% |
| Violin pizzicato | -21% | -6% | -22% |
| Violin, Poly, 4 notes | -31% | -16% | -38% |
| String Trio multi | -25% | -11% | -31% |

(Against `main` before this; timings here vary by about 5%.) In the browser,
Half: the cello scenario 8.4x -> 11.7x real time, `chord.json` 6.3x -> 7.4x.

### Open strings: the segments merged

(2026-12-13, #83.)

Most of the time most strings aren't bowed: the three of four strings
ringing in sympathy, every vertical polarisation, a plucked note. With the
bow off and nothing on the string (no finger landing, harmonic touch,
pluck, finger noise or resting bow), every junction of `BowedString` passes
the waves straight through, so each direction is three interpolated delays
in a row (bridge → bow → touch → nut and back). That chain is one fixed
filter: the three Lagrange kernels convolved, 10 taps (`chain`), read
straight from the two lines that are written every sample anyway
(`fromBridge_`, the bridge's reflections; `nutToTouch_`, the nut's) with
`Delay::fir12`. Two reads a sample instead of six, and no junction
arithmetic (`stepMerged`).

- **An open string's junctions hold still.** Where a transparent junction
  sits doesn't matter, but moving one shifts the waves passing it, and
  every string's targets follow the bow's place (`setGeometry`'s `beta` is
  shared): before, bowing one string slightly modulated the others (a
  ringing open string with the bow sweeping vs still: ~−30 dB apart). Open,
  only the length glides; when the bow, a pluck, a finger or a touch arrives
  after a spell longer than a round trip, the junctions move to their places
  at once (`placeJunctions`), the waves re-laid from the histories
  (`refillAll`, as below). This is the one change to the full path.
- **When:** a string merges once it has been open, with its length still
  (per sample: the 1 ms glide stalls a rounding step short of its target on
  long strings), for longer than a round trip. Merged, the length glides
  exactly as in `step` and the chain is rebuilt when it has moved `kRebuild`
  (2.5e-4 samples). A real change of length (> 0.5 samples: a new note,
  vibrato) or anything touching the string returns it to the full path.
- **Back to the full path** (`unmerge`): the four lines not written while
  merged are refilled from the same two histories through the matching part
  of the chain, as deep as the string's open length (+2 semitones), so the
  full step carries on from the state it would have had. The landing's
  re-layout unmerges first.
- **What it changes:** merged vs the same model unmerged (`-DSM_NO_MERGE=ON`)
  is the same filter: one string, plucked, ringing, re-plucked, moved to a
  new note, with the bow sweeping: −80 to −130 dB re signal (rounding);
  while its length drifts (the intonation's slow corrections), ~−45 to −60
  dB (the three segments' own glides give a slightly different delay in
  transit, ~1e-5 of the pitch); the pizzicato tests −71 dB (violin) and −67
  dB (cello). Against `main` (both builds; the held junctions are the
  difference), per 200 ms window over every `--check` render: level 90th
  percentile 0.24 dB, centroid 90th percentile 2.1%, against 0.12 dB and
  1.3% for rounding alone (an FMA build, `-mfma -ffp-contract=fast`), and
  no direction (19 files brighter, 16 darker, mean −0.01%).
  `instrument_lab sympathy` (violin, cello): the strings that ring match
  `main` within 0.3 dB; strings 30-80 dB below the note differ by a few dB
  (their level is a matter of phase). The browser and native builds still
  agree on `tests/chord.json` to −69 dB (CI's comparison).
- **Cost** (best of 5, the workspace), unmerged → merged: held note 15.5× →
  16.8× real time, legato scale 14.9× → 16.1×, cello 19.8× → 23.9×, viola
  25.7× → 27.3×, bass 21.0× → 24.0×, pizzicato 18.8× → 23.0×, trio multi
  5.8× → 6.3× (5.9× → 6.8× dry). Skipping open strings entirely would have
  bought 18-32%: the rest is the instrument's per-string work and the bowed
  strings themselves.
- **A/B:** `-DSM_NO_MERGE=ON` keeps every string on the full path (with the
  held junctions): merging alone, up to rounding.

### Keys: how a note starts and stops

Every key event takes one path (`src/Synth.cpp` `processEvents`,
`model/Keys.h`), then through the kit's arpeggiator (above; off, it changes
nothing) to the voices and the instrument alike (`hear()`), so the instrument and the kit's silent voices (the page's
lit keys and voice count) always agree on which keys are down. A note sticks
when one of them hears a key go down and never hears it come up; it stops
early when it hears a key come up that another press still holds.

| Event | Instrument (Performer) | Silent voices |
|---|---|---|
| Note-on | `noteOn` | a voice starts |
| Note-off, the key's last press | `noteOff` | its voice is released |
| Note-on of a key already down, within 30 ms of its press, on any channel (one key arriving twice: a keyboard the browser sees as two MIDI inputs, a doubled route, a keyboard layering two channels) | nothing | nothing |
| Note-off matching such a doubled note-on | nothing | nothing |
| Note-on of a key already down, later than that (its release never arrived, as when the page's lit key stays on; or two sources overlap the same note, a sequencer) | `noteOn` again: a restrike. Reported by the key check | the earlier press's voice is released (a note-off on its channel), then the new one starts: one voice per key |
| Note-off of the press a re-press ended | nothing | nothing |
| Note-on / note-off in C0–B0 with `Keyswitches` on (a key not already down as a note), as the kit marks them (`MidiEvent::keyswitch`, `synth.json` `keyswitches`: the keys as played, untouched by the voice strip's Transpose and Scale; a key they move into C0–B0 is a note) | nothing: sets `String` or `Articulation` | nothing |
| The release of a key pressed as a keyswitch | nothing, even if `Keyswitches` was turned off meanwhile | nothing |
| The release of a key pressed as a note | `noteOff`, even if `Keyswitches` was turned on meanwhile | released |
| Note-on with velocity 0 | a note-off (key-up velocity 64) | |
| Sustain (CC64), sostenuto (CC66) | ignored: a violin has no pedal (sustain holds the arpeggiator's keys, above) | kept from them too, so a voice is held exactly while its key is down |
| All notes off (CC123) | `allNotesOff`: the bow lifts, the strings ring out | released; every key forgotten, so their late releases go nowhere |
| Stop all sound (CC120) | `allNotesOff`, the strings fade over 5 ms, then the instrument is reset; the body and room ring out their short tails. A note in those 5 ms plays | as CC123 |
| The `Instrument` switch | the old instrument's `allNotesOff`; it fades and rings out (below). Keys still down don't sound on the new one; their releases are ignored | unchanged |

A key is down or up, whatever the channel: a real key can't go down twice,
so a second press of a key that is down ends the first (a stuck note clears
when its key is pressed again, as on any keyboard instrument). The voices
are paired per channel, as the kit pairs them, so Keys remembers the
channel of the press holding each key. (A first version counted a second
press as a second, overlapping one, for sequencers: then a lost release
needed two releases, and pressing the stuck key again didn't clear it. The
owner found it; `keys_lost_release_then_pressed_again`, `keys-repeats.json`.)
The instrument's events
wait on a queue and apply at their own sample in `processGlobal`; if the
queue (512 per host block) ever fills, a note-off takes the place of the
latest event that isn't one, so no key is left down.

Inside the performer (the gesture layer, below) the keys are a list,
newest last, of up to 16: one more forgets the oldest. Letting go of the
key of the note sounding hands over to the newest key down; letting go of
any other key changes nothing; the last key up ends the note. (Until the
key check below, the hand-over followed "the newest key", which isn't
always the note sounding: a chord drops the keys that don't fit, the newest
among them, and a chord let go down to one note plays that note. Its key
going up while the newest was down left the note bowed with no key: in
fast tremolo, sautillé and overlapping chords.) A note-off for a key it
doesn't hold is ignored.

**The key check.** The notes sounding needn't match the keys down: a slur
(two keys, one note), a rolled chord (four keys, two strings bowed), a chord
too wide for the hand (its top note), a keyswitch (a key, no note), a
ringing string (no key) all differ, so counting them would cry wolf. These
rules hold however the keys are played, and are checked:

| Rule | Checked by |
|---|---|
| The bow is on at most two strings, and on as many as the note or chord being bowed | `Performer::audit` |
| The bow is never on with no key down (a "stop" release rests on the string up to ~0.2 s, never more than 2 s) | `Performer::audit` |
| The note, or every chord note, being bowed is a key down; no key is held twice | `Performer::audit` |
| Every note the instrument holds is sounding: its key down, or the arpeggiator playing it (once the queue has caught up: a late Player's notes wait there) | `Sounding::strayHeld` |
| The page shows no more voices than notes given to it (for longer than 0.25 s) | `checkKeys` (`ctx.activeVoices()`) |
| A key isn't pressed while it's down: if it is, its release never arrived (reported; handled by the re-press above). Two keys a locked scale puts on one note look the same; the page's widget leaves those out ("Scales") | `Keys` (`Repress`), `checkKeys` |

`key_tests` and `performer_fuzz` check the performer's rules every
millisecond, and `key_tests`' router fuzz checks all but the last on random
MIDI through Keys. The synth checks all of them once per control block
while you play (`checkKeys`): where it's safe a break is repaired (a stray
key is let go, a bow left on with no key is lifted; a re-press, above, ends
the earlier press), always, and a new break is posted to the page
(`keys.check`). Reporting is quiet: a status line in the collapsed Model
panel (`ui/custom.js`), the details in the browser's console, and a toast
only if "Alert me" is ticked there. Each new break also goes into the kit's
diagnostics report (API.md §10a), in order with the events that led to it:
`bow.tooManyStrings`, `bow.countWrong`, `bow.noKey`, `bow.stopTooLong`,
`bow.notHeld`, `keys.heldTwice`, `keys.stray`, `keys.extraVoices` (value:
voices shown) and `keys.repress` (logged as it happens; value: keys down).
The names are part of the report: don't rename them. The widget stays as
the live alert, since the report is only made when asked for. The checks cost nothing measurable (30 s
of playing, check on vs compiled out: within run-to-run noise, ±5%).
A build with `-DSM_KEYCHECK_STRICT=ON` aborts on
any break but a re-press, for the stress test (CI runs it). The tests never trip it, so a report means a path no test reaches. The
re-press report is the exception: it's about the MIDI coming in, a release
lost before the synth (the page's lit key stays on too), and says which key.
A stuck note can't be caught before then: until its key is pressed again,
the synth has no way to know the key isn't still held.
Found with it at once: the hand-over above (stress seed 46; `performer_fuzz`
tremolo seed 19, sautillé seed 24).

Tested by `tests/key_tests.cpp` (every row above that the model owns, on
both instruments, chords and their roll included; each bug found gets a
case), `performer_fuzz` (random playing: all keys up must lift the bow,
then one key bows one string), the
scenarios `tests/keys-*.json` (the synth's routing, rendered) and
`synthkit/tools/stress.py` (random playing through the whole synth: the
output must go silent).

## Instruments (Phase 8)

Each instrument is an `InstrumentDef` (`model/InstrumentDef.h`; the data in
`model/defs/Violin.h`, `model/defs/Cello.h`, `model/defs/Viola.h`, listed in order of the
Instrument switch in `model/defs/Instruments.h`): its strings, losses,
bridge modes and dense band, bow and force law, output levels, radiation
target, and two smaller parts:
- `RadiationShape` (`model/Radiation.h`): the mode bank's lowest mode, the
  monopole band, the body's effective radius, the treble beam's elevation,
  and where Air Resonance and Nasality act (violin: 180 Hz, 600 Hz, 0.2 m,
  +35°, 280 Hz, 1.1 kHz; cello: 60 Hz, 300 Hz, 0.4 m, −11°, 102 Hz, 660 Hz;
  KB §5.4, §12.1, §12.3a).
- `HandDef` (`model/InstrumentDef.h`, used by `model/Performer.h`): the left hand's reach around its place,
  where a shift lands, the widest chord, vibrato's register centre (violin:
  −1/+5 semitones, third/second finger, a fifth, A4; cello in the neck
  positions: −1/+4, a minor third with an extension, a fourth-ish chord span
  of 5 semitones, A3) [T].

The synth prepares every instrument in `prepare` (strings, bridge,
radiation, library-mic IRs) and plays one. Switching stops the notes: the old
instrument's bridge force fades over 30 ms and its body (radiation or
library-mic IR) rings out over 0.25 s with no input, then it is reset, so a
switch needs no allocation. The labs test the violin unless
`SM_INSTRUMENT=cello` or `viola` is set (`tools/LabInstrument.h`).

**The cello** (8.1 the KB alone; 8.2 strings, losses, playability; 8.3 the
measured body, per-string mode strengths, the wolf's acceptance tests; 8.5
radiation; 8.6 attacks and the hand):
- Strings: Kaplan (Z₀ 1.46 / 1.00 / 0.67 / 0.56 kg/s, KB §2.1), Z_R 3.3 Z₀
  (KB §2.4), scale 0.69 m.
- Losses fitted to the Iowa MIS pizzicato (every partial's decay, pp/mf/ff,
  all strings; `tools/partial_q.py --iowa`): σ_L 1.4/s, σ_H 24/s (the C ÷
  0.8), f_T 900 Hz; a stopping finger adds 2.9 / 5/s. Median Q per band
  within ~15% of the recordings' up to 2 kHz (EVALUATION.md). Far less
  treble loss than the violin: cello partials ring long.
- **Body modes, measured** (cello doc §3.1, §8): A0 100 Hz (Q 40, weak at
  the bridge), T1 140 Hz (weak), the wolf mode 185 Hz (Q 50, 0.17 s/kg at
  the C: m_eff 0.25 kg, in the measured 0.12–0.36), 209 Hz, 281 Hz, and the
  measured corpus mode at 433 Hz (Q 53, m_eff 180 g); the bridge hill at
  1.35 kHz (Q 3, 0.06 s/kg; the cello bridge's in-situ resonance, 1.2–1.5
  kHz on three cellos) over a dense band from 0.8 to 5 kHz every ~100 Hz.
  The cello doc's guess of a dense band from ~400 Hz ([D]) made the open
  strings' partials at 500 Hz–1 kHz decay twice as fast as the Iowa
  pizzicato's; from 800 Hz they are within ~25% (`partial_q.py`).
- **Per-string mode strengths** (`BridgeMode::w`, `Bridge::solveWeighted`):
  Zhang et al. found the wolf mode strongest at the C string's notch,
  falling toward the A, and the 209 Hz mode the reverse. Weights 1 / 0.9 /
  0.75 / 0.6 and 0.6 / 0.75 / 0.9 / 1 (C..A; residue ∝ w²) [T: the order is
  measured, the ratios aren't]. Each weighted mode is driven by Σ w_s F_s
  and moves string s's end by w_s times its velocity: a 4×4 admittance,
  solved as u = (I + Y0 Z)⁻¹(Y0 S + h) with the inverse precomputed when the
  coefficients change. With all weights 1 it matches the scalar solve to
  −111 dB (float rounding); the violin has none and keeps the scalar path.
  Native speed 10× real time (14× before), the browser 5.9× (6.6×).
- **The wolf** comes from the 185 Hz mode through the bridge solve: Z₀|Y|
  there is 0.25 on the C, 0.14 on the G, 0.07 on the D (the violin's
  strongest, its B1 modes, ~0.06). As the performer plays (`wolf_check.py
  --simple`), F#3 wolfs on the G string at mf (rough, beating) and on the C
  at every dynamic (sub-harmonic at pp, multiple slipping beating at 6–8 Hz
  at mf–ff); its neighbours and the D string are clean. The cello doc's six
  acceptance tests (§5; `wolf_check.py`, bow pinned after the performer's
  attack):
  1. it wolfs only within ±25 cents of the mode: pass;
  2. its beating gets faster with bow speed and slower with force (beat
     rates 5–6 Hz; measured 4–14): pass, wherever it beats;
  3. the worst note rises as the bow nears the bridge: **not reproduced**
     (from β 0.13 to 0.09 it stays near the mode; at 0.06 it falls);
  4. the Wolf Eliminator removes it: pass;
  5. odd harmonics beat more than even ones (Firth): pass (4.7 vs 1.7 dB);
  6. lower string impedance shrinks its range: pass (3 pitches → 1 at
     Z₀ × 0.7).
  Pinning the bow from the first sample started the wolf note in steady
  multiple slipping; pinned after the attack, it beats.
- **Wolf Eliminator** (`body.wolf`, 0–1; `InstrumentDef::wolfMode`,
  `Bridge::setDamper`): a mass damper on that mode, as a real eliminator
  clamped on a string's afterlength: its Q ÷ (1 + 3 a), its frequency
  × (1 − 0.03 a), its mass kept, so its peak admittance falls with its Q.
  0.5 cures the G string and the C at mf–ff (the C's pp at F#3 stays weak
  even at 1: its narrow pp window). The radiation's own modes don't follow
  it. Greyed for the violin, which has no `wolfMode`.
- **Friction: the violin's rosin**, deliberately. The cello doc (§4.1)
  has two measurements of cello rosin, static μ ≈ 0.65 and sliding
  friction falling hyperbolically to 0.35. Fitting the enhanced model's
  speed terms to them (`hSpeed` 0.05, `hFloor` 0.6, within 0.02 from 0.2 to
  25 cm/s) put the D string's Helmholtz window far above Galluzzo's
  measured one (`tools/schelleng_check.py`: F_min 5×, F_max 1.6× his; the
  thermal model alone 13× and 3×). With the model's own rosin (μ 1.2 cold,
  0.35 hot) the window's centre matches his within 6%, but it is 2.4× too
  narrow (F_min 1.7×, F_max 0.7×). The thermal model's ambient μ is a
  cold-contact value, and Galluzzo also measured μs roughly doubling (to
  ~1.3) when the bow starts slowly, so the measured 0.65 isn't this
  model's parameter. Widening the window is friction-model work for later
  (the CC BY mdw Vienna data would be the test, held back for now).
- **Published acceptance tests**, on the open G alone (`string_lab tone`):
  - pitch flattening in Helmholtz motion −1 to −30 cents, growing toward
    the top of the window and at slow bow speeds (measured −6 typical, −50
    to −60 at worst, cello doc §4.4);
  - ALFs: at 5 cm/s, forces above 2–4 N drop to half or a third of the slip
    rate (measured: mostly above 4 N, ~f₀/2), none at 20 cm/s (as measured).
- **The playability assistant** (`tools/calibrate_force.py --instrument
  cello`, Helmholtz by the stick test of KB §7.3: stick fraction, slips per
  period, jitter): clean at Pressure 0 with a mean margin of 0.62 (the
  violin 0.62; 0.57 before 8.3's gentler body-force term), every cell
  clean at Pressure 0. An earlier test of the synth's output by periodicity
  (`playability.py`, removed) passed notes that slipped an extra time every
  few periods, as the KB warns. The changes from the violin's law, all
  `InstrumentDef` fields the violin leaves at its own values:
  - force across strings × (Z₀/Z_ref)^1.0 (`forceZExp`; the violin's 1.39
    asked 2× too much on the C; the window's centre grows as Z₀, and Beigi
    & Conneely's F_min as Z^1);
  - the body-force term `bodyForceK` 4 (the violin's 25 counted nearly every
    cello note: Z₀|Y| ~0.04 is common on these strings; 8 pressed 2.8×
    harder on the wolf note and hid the G string's wolf);
  - **the contact point between per-string limits** (`betaFloorA/B`,
    `betaCeil`) from the coupled instrument's windows (`tools/window_map.py`,
    β, speed and force pinned): β ≥ A + B·v_b (a fast bow near the bridge
    can't hold Helmholtz motion on a heavy string at any force: F_min ~
    Z₀²v_b/β²; C 0.04 + 0.2 v_b, G 0.05 + 0.1 v_b, D 0.05 + 0.12 v_b, A
    0.065 + 0.1 v_b) and β ≤ the ceiling where windows break up (C 0.09, G
    0.13, D/A 0.15). Cellists in repertoire average β 0.15–0.22 (cello doc
    §6); this model's windows break up there;
  - the bow's speed: 5 cm/s at pp (`vbPP`, `vbGrowth`: ~0.33 m/s at ff),
    the C and G at the violin's 0.10 m/s pp (`vbPPScale`: at 5 cm/s their
    windows are one Pressure step wide);
  - force trim 0.85 on the C; ff lifts 0.4 / 0.6 / 0.6 / 1.0, pp lift 0.1
    on the G; forces capped at 20 N.
  - Pinning speed and force from the first sample (`window_map.py`) can
    start a note in multiple slipping that then persists: Galluzzo's
    starting force is ~4× the sustaining one. The performer's own attack
    (`calibrate_force.py`) is the reference.
- **Dynamic range** (pp → ff, a held note on each string, Modelled output):
  C 4, G 10, D 11, A 11 dB; the Iowa arco recordings (anechoic, the same
  mic for every dynamic) C 13, G 13, D 10, A 9 dB; the violin ~20 dB on
  every string. The C's pp sits at its contact ceiling, the price of a
  playable pp on its narrow windows: the model's main limit on the cello.
- Attacks (8.6, cello doc §4.2-4.3): starting from rest needs ~4x the
  force that sustains the note (Galluzzo), so from the air the bow lands
  with twice the note's force (`InstrumentDef::attackLift` 1, settling over
  50 ms, ±20% per note: identical gestures don't give identical onsets).
  `instrument_lab attacks` (the performer's own attacks: each string open
  and +2/+4/+7, three velocities, five runs; periods from the first slip to
  Helmholtz motion): within 10 periods 3 → 83 of 240, median 21 → 13
  periods; the bow now catches ~5 ms before the first slip (1 ms before).
  +150% did a little better on attacks but moved the open G's pp window off
  Pressure 0 (`calibrate_force.py`). The violin: median 27 periods, 16 of
  240 within 10 (unchanged). Slow-start stiction (μs up to 2x below
  ~0.6 m/s²) is not modelled: the performer's attacks accelerate at 2.5 m/s²
  or more.
- Attack swell (8.6): the cello's own table (`InstrumentDef::swellDb/T`),
  fitted to the Iowa arco's onsets. At velocities 45/80/110 the recordings
  come within 3 dB of the held level after 138 / 218 / 55 ms, their first
  60 ms 17 / 22 / 11 dB under (the synth with the violin's table: 178 / 65 /
  15 ms, 17 / 10 / 5 dB; now 148 / 210 / 50 ms, 16 / 19 / 10 dB). The
  Philharmonia cellist, measured only, agrees (f 195 ms and 19 dB, ff 75 ms
  and 11 dB): cellists start mf-f notes much softer than the violinist.
- **Stopped notes in tune** (after 8.6; `InstrumentDef::stoppedTuneCents`): the bow
  flattens stopped notes as it does open strings, the heavier strings most. Measured held
  (Intonation Style 0, no vibrato, vel 45/80/110), stopped notes sat C −6 to −12 cents
  (−16 at F#2 ff), G −2 to −4, D ~−1, A 0, while the recordings' C string is within a few
  cents. A player hears it and places the finger a little higher: bowed stopped notes on
  the C string are raised 8.5 cents, on the D 1 (harmonics about half, pizzicato none) [T].
  The C string's stopped notes are now within ±2.5 cents but F#2 from mf up (−8 to −11):
  its second harmonic locks to the wolf mode (185 Hz) and pulls it flat, as a real wolf
  does; the Wolf Eliminator puts it in tune. Not the G string: its 2-4 cents are within
  the recordings' spread, and +3 moved F#3 off the wolf mode the wolf was tuned and tested
  around (`wolf_check.py`'s test 5 failed; moving the mode with it to 185.4 Hz didn't
  restore it). The violin: none (bit-identical).
- **The C string's fundamentals** (after 8.6; `celloRadiationDb()` in `model/defs/Cello.h`):
  against the Iowa arco (anechoic, `attack_sustain.py --iowa`), the C string's notes had
  their fundamental 5.6 dB too strong re their harmonics, every note above within ~1 dB
  (the Philharmonia's lowest notes read 15 dB, its mic and room; bigcat 4-5). The
  radiation target is lowered 6 dB below 85 Hz, easing to none at 100 Hz (raised cosine
  in log frequency) [T: fitted]: the C string 5.6 → 2.9 dB, above unchanged. C2 and C#2
  follow (+9.8 → +2.7, +6.5 → −7.1); D#2-F#2 (78-92 Hz) stay +5 to +7: there the
  radiation stays 9 dB over its target (`radiation_lab`: band 79), the A0 mode's skirt
  most likely, a refit of its own. Moving the radiation's low cut (80 → 105 Hz) does
  nothing: the modal fit compensates it. `radiation_target.py --iowa`: within the same
  scatter as before from 125 Hz up.
- **The held tone's noise** (after 8.6; `model/BowNoise.h`, `tools/bow_noise.py`, Bow Noise):
  measured by octave band (125 Hz-8 kHz) as what is left of a held note once its harmonics
  are taken out (tracked and heterodyned as for the onsets, 0.4-1.4 s after the onset), re
  the harmonics, the synth's held tone was 10-25 dB too clean between 125 Hz and 2 kHz
  against the Iowa arco and bigcat (which agree within ~5 dB), and about right at 4-8 kHz,
  where the friction's own noise (Rosin Noise) lies. Added to the bridge force with the
  onsets: white noise in seven octave bands (0 dB-peak band-passes, Q √2), each band at the
  missing level per string and dynamic (`data/CelloBowNoise.h`: the recordings' ratio less
  the synth's, times the band's share of the bridge force's harmonics from the Pickup
  output) re the note's bridge force (RMS over 20 ms), and gated by the bowed strings'
  slipping (0.2 ms smoothing): a burst at each slip, as real bow noise (KB §7: Chafe,
  Demoucron). Trim +22 dB (`InstrumentDef::bowNoiseTrimDb`), fitted in the loop: the gate
  passes only the slips (~a tenth of a period), and the measure's window folds much of a
  broadband noise into the harmonics on both sides [T]. Re-measured: synth − recordings
  median −0.1 dB over every string, dynamic and band (was −10.3), most cells within ±4 dB;
  C and D at 1-2 kHz still 4-6 dB under, the A string ~2 over. The violin: none at first
  (bit-identical); now its own (below).
  - **Through the string** (`BowNoise::throughString`; cello, viola and bass): the owner
    heard the bow noise as a separate noise, "breath over an open tube". Added straight to
    the bridge force, it had no relation to the note: its spectrum was as strong between the
    harmonics as on them (0 dB), so only the body's resonances coloured it, a cavity being
    blown. Real bow noise starts at the contact point and reaches the bridge through the
    string, which rings at the note's harmonics (KB methods §3.3). The noise now passes a
    feedback comb at the lead string's sounding pitch (gain 0.85, power-normalised, so the
    total level stands) [T: by ear]. The noise on the harmonics re between them: 0 → +15 dB
    (0.5: +8, 0.7: +11; the owner chose 0.85 from the three). Measured between the
    harmonics (the skirts, 0.12-0.3 f0 off each, re the valleys halfway): recordings 3-5 dB
    (bigcat), 5-6 (Iowa cello), 2-5 (Iowa violas); the synth 1-3 dB before, 4-7 at 0.5,
    4-8 at 0.85 with the valleys 3-12 dB under bigcat's. The recordings' own hiss fills
    their valleys, so they read less pitched than the bow is. `bow_noise.py` (cello; it
    counts only what lies off the harmonics) moves synth − recordings median +1.2 →
    −2.8 dB: expected, as the noise moved onto the harmonics; the trim stays, so the
    level is the one heard.
  - **The violin** (`data/ViolinBowNoise.h`, `bow_noise.py --instrument violin --goodsounds
    ~/data/goodsounds --fill --screen`): measured against MTG's Good-sounds violin notes,
    only the 141 on Freesound ("Violin single notes", CC BY 3.0; 122 steady), all mf, so
    every dynamic takes the mf row (`--fill`). Without bow noise the violin's held tone
    already sat near the recordings off the harmonics (synth − recordings median −2.5 dB;
    the cello's was −10.3): its friction noise does more on the thinner strings, so the
    missing noise is small in most cells (−55 to −70 dB re the bridge force). With the
    cello's and viola's trim (+22 dB) and the comb, the noise sits −33.7 dB under the tone
    on a phrase (viola −33.4, cello −30.8), the off-harmonic measure −2.3 dB (the cello's,
    as approved by ear, −2.8): the trim stays.
- **Recorded onsets** (after 8.6; `model/Onsets.h`, `tools/make_onsets.py`, Bow Catch):
  measured against the Philharmonia cello and bigcat (EVALUATION.md "Attacks and sustains
  by register"), the model's attack opened like a filter and was too clean: its treble
  grows with the swelling bow, a real bow's catch and scratch are full-band from the first
  ~20 ms. Each stroke now adds a real cellist's onset to the bridge force (so the body,
  mics and room act on it):
  - The clips: the Karoryfer x bigcat cello's bowed sustains (CC0; 17 notes C2-C6 a minor
    third apart, p/mp/mf/f, down and up bow), the first 0.2 s with the harmonics removed
    (each heterodyned along the tracked pitch, as 10d6/strings does; the estimate divided by
    the window's coverage, since the files start at the attack, and faded in over the 5 ms
    before the onset), equalised by S/H (the recording's held harmonics against a
    sawtooth's, a third of an octave smoothed, ±24 dB) so the residual-to-harmonics balance
    survives in every band whatever bigcat's mic and body did. Odd takes (residual 9 dB over
    the note's median, a click 22 dB over the RMS, the bounced takes 10d6/strings heard) use
    the same note and bow at the nearest other dynamic. 32 kHz, mu-law 8-bit: 0.87 MB (the
    browser page 1.49 → 2.7 MB).
  - Playing: the nearest note (transposed, at most 1.5 semitones), the velocity's nearest
    layer, the bow's direction. From the air the clip is scaled by the synth's own
    bridge-force envelope (2.5 ms) over the recording's tone envelope (stored with it), so
    it keeps the recording's noise-to-tone ratio while the note builds up: scaled by the
    held level instead, the scratch came 20-40 ms before the note (the synth's attack starts
    ~20 dB under its note, bigcat's near it). Capped at twice the note's level by the
    performer's law (Z₀ (v_b/β)^0.886). Bow changes on the string get half, at that level;
    spiccato and sautillé a clip cut to 80 ms; slurs, harmonics and pizzicato none [T].
  - Level: `InstrumentDef::onsetGain` 0.19, fitted with `tools/onset_level.py` (Bow Catch 1
    less 0, which is exactly the onset: it is added after the strings): the onset against
    the note 40-120 ms after it starts, synth against recording, within ±5 dB per string and
    dynamic but the D string's f (−10 dB; median −0.1 dB) [T].
  - Measured (`attack_sustain.py`, Philharmonia soft / loud): the C string's treble arrives
    141 → 56 / 26 → 8 ms late, its attack's treble re its sustain −9 → −4 / −6 → −3 dB; C3–B3
    soft 58 → 10 ms; the attacks' aperiodicity nearer both recordings in most registers
    (thumb position now 6 dB over). Not reached: G2–B2 (bigcat's onsets there are among its
    quietest, and what's left is the model's own harmonics darkening through the swell, the
    string's speed and contact point: a change of its own). The violin has no onsets (none
    recorded yet): bit-identical.
  - Then the cello's swell depths ×0.35/0.75 (the owner, by ear: the onsets alone were
    masked by a first 80 ms 15-20 dB under the note): the treble's lag is gone on every
    string, the first 60 ms between the two cellists; the attacks' aperiodicity now runs
    over the recordings on loud notes (EVALUATION.md).
  - The viola has its own (10.8, from the Iowa violas): MODEL.md "The viola".
- The hand (8.6): thumb position from the octave up (the thumb across the
  strings; thumb to third finger a fourth, a semitone back; shifts down land
  three above the new place). `instrument_lab hand 3 24` (a two-octave
  scale on the A string): 12 → 10 shifts. Intonation Style needs nothing of
  its own: it tunes the open strings in pure fifths from A (the C 5.9 cents
  flat) whatever they are. Vibrato keeps the shared Rate (KB §11.2: cello
  6.5 Hz in concerto recordings, 5.3 in TinySOL; the violin's sample set
  5.3/4.5). Spiccato and sautillé keep the violin's timed templates: they
  have no gravity in them to lose (KB §11.1), and the cello's spiccato
  separates like the Philharmonia cellist's low-register spiccato (~7-11 dB
  between notes at 100-125 ms). The bow's mass (~80 g) appears nowhere in
  the model.
- Pizzicato: the violin's second polarisation (2.5× T60, gain 1). Against
  the Iowa pizzicato (`pizz_decay.py --iowa`) it scores 0.71 (0.69 before
  8.5's radiation); a weaker,
  longer one fits the two stages better but breaks the per-partial loss fit
  (docs/HISTORY.md "Phase 8", 8.4).
- Open strings: the allowance 13 / 16 / 12 / 11 cents (C..A), within ~6
  cents p..ff except the open A at pp and ff (+6.5, −6.5)
  (`open_strings.py --instrument cello`).
- Radiation (8.5): a solo, anechoic library-mic response fitted from the
  Iowa arco (instrument-research `body_response.py` on all 24 runs, pp-ff:
  545k partials, the multi-note files tracked frame by frame; split-half r
  0.99, fine detail 0.86 even without vibrato; `data/cello/
  cello_solo_response.csv`). The Iowa files are mono, so the Library Mic is
  mono (left = right); it replaced the CC0 cello section's responses, which
  were 5-10 dB brighter above 1 kHz (a section, closer mics). The target
  (`data/cello/radiation_target.csv`): that curve below 800 Hz,
  `radiation_target.py --iowa` above (the synth's own bridge force against
  the recordings, p and f), and the Modelled output's own residual below
  800 Hz smoothed over an octave folded back in (`combine_target.py
  --residual`): the cello's force is not 1/n at its low partials, and the
  1/n curve left 125-500 Hz ~3 dB strong. Modelled vs Iowa per half octave:
  within ±3 dB from 125 Hz to 9 kHz (EVALUATION.md).
  Then (December 2026, the owner: a dull middle register) the mean of the
  Modelled output's residuals against Iowa and the Good-sounds cellists
  (`radiation_target.py --goodsounds`), octave-smoothed, added below 1 kHz
  (`tools/shift_target.py`): −5 dB at 100-200 Hz, −3.3 at 400, −0.7 at 800.
  Both cellos had had less low-mid than the synth (3 and 5-7 dB); the output
  now sits between them, within ~2-3 dB of each from 100 Hz up.
  `radiationGain` 1.21 → 1.60 keeps the loudness (EBU R128; the calibration
  matches power, which the low-mids dominate). EVALUATION.md "Good-sounds:
  the cello".
- Directivity (KB §12.1, Pätynen & Lokki, Meyer): omni below ~300 Hz; the
  cellist's torso shades the rear half from the mid band up (a high shelf on
  each mic's output, centred at 350 Hz, 16 dB at the back: the low modes'
  skirts carry much of the 0.5-1 kHz sound, so shading the modes' patterns
  alone left the back only 4 dB down); the forward beam from 300 Hz, a
  little below horizontal; the head behind and above. Front to back: 10 dB
  in the 500 Hz octave, 18 at 1 kHz, ~20 above. Part of each mode's power
  (0.4) follows the smooth envelope, so the fine pattern varies less from
  note to note than the violin's: the maximum directivity's spread across
  notes 3.7-5 dB (violin 4.9-7; KB: the cello's class 1.2-3.2, the violin's
  2.2-8.1). More smoothing reaches the range but takes the treble's stereo
  life (L/R correlation at 0.7-6 kHz 0.49 at 0.4, 0.76 at 0.6, 0.42 before).
  This draw's 500 Hz octave leans down (bottom +4.6, front −2: KB says
  forward), one strong mode's lobe; a stronger beam doesn't move it.
- Levels: the Library Mic (Smooth) as loud as the violin's (60 Hz-8 kHz;
  within 0.4 dB: the section response had left the cello 3.6 dB under);
  Modelled 1.5 dB above it at 300 Hz-5 kHz, as on the violin. The room
  (`room_power.py --instrument cello`): each Space's wet/direct power about
  half what it was, the front now louder than the sphere's mean.
- **smoothShare 0.4 → 0.1** (December 2026; docs/EVALUATION.md "The cello's
  buzz"): the smooth share's same-sign residues made each slip's treble one
  click per period (crest above 1 kHz 12-15 dB, the Iowa and bigcat cellos
  8-11), heard as buzz on C3-A3, as the bass's rattle before 11.6. At 0.1 the
  crest is within 1-2 dB of both cellos, and the owner rated C3-A3 buzzy 3,
  real 7 (was 6, 5). Paid for with the note-to-note spread above (2 / 4 kHz
  6.0 / 5.6 dB, was 5.0 / 4.8) and a wider treble stereo.

**The viola** (Phase 10; docs/HISTORY.md "Phase 10"; research:
instrument-research `viola_modelling_data.md`, "viola doc"). 10.1 is the
research alone, with the violin's player:
- Strings: Thomastik Dominant medium at 0.37 m (viola doc §2.1): Z₀ 0.496 /
  0.325 / 0.226 / 0.181 kg/s (C G D A), Z_R 3.5 Z₀ as the violin's. The A,
  D and G carry the violin's G, D and A impedances; the C is 1.5x the violin
  G, half the cello G.
- Losses (10.2), fitted to both Iowa violas' pizzicato (mf/ff, 1,064
  stopped partials; `partial_q.py --instrument viola`): σ_L 2.5/s, σ_H 22/s,
  f_T 1.3 kHz, the finger 14 / 38/s: the stopped notes' median Q per band
  within 10% of the recordings' up to 4 kHz. In this model the finger's
  rates count for less than they say (the measured totals as the string's
  own decayed 1.5-2x too slowly), so they are fitted, not taken from the
  viola doc's shelf. Open strings: too few partials to fit (2-17 per band).
- Playing (10.2, `calibrate_force.py --instrument viola`: every cell
  straddles Pressure 0, mean margin 0.53): the violin's law on the G, D and
  A with more force at ff (ffLift 0.9 / 0.6 / 0.6) and a little less on the
  G at pp; the C's bow is held at or under 0.25 m/s (`InstrumentDef::vbMax`)
  and no nearer the bridge than beta 0.045, with ffLift 1.0 and ppLift −0.6.
  At 0.35 m/s the C has no Helmholtz window below beta 0.11, and none at
  0.5 (`window_map.py --instrument viola`); a contact floor rising with
  speed (the cello's way) held ff in its window but made it quieter than mf,
  as the sustain slows the bow and keeps the contact point. With the cap,
  pp→ff on the C is 8.5 dB (Iowa 9.6).
- Body at the bridge (the measured admittance, after 10.6): fitted to a
  measured viola's |Y_hh| (Maestre, Scavone & Smith, SMAC 2013, a McGill
  viola, digitized in instrument-research `data/bridge_admittance/`, CC BY
  3.0; viola doc §3.2): A0 235 Hz (0.025 s/kg), weak CBR 320 and A1 400 [T],
  B1− 361 (0.065), B1+ 452 (0.095: the more mobile, as measured), measured
  peaks at 780 / 925 / 1057 Hz, the bridge hill at **2.2 kHz** (Q 5; was
  1.7 kHz from radiation peaks), the dense band from 1.15 kHz.
  `tools/admittance_lab viola <csv>`: third-octave bands 160 Hz-4 kHz within
  2.6 dB rms of the measurement; the synth's violin sits 2.8 dB rms from
  the violin measured in the same rig, which is why the measurement's dB
  are read as re 1 s/kg (the cello: 6.8 dB, another instrument, unchanged).
  The viola's low modes are 3-9 dB less mobile than the violin's, as
  measured. B1+ is the wolf mode (`wolfMode` 4).
- The wolf: with the measured body there is none to speak of. Z₀|Y| at
  B1+ is ~0.05 on the C (the cello's G 0.14): `wolf_check.py --instrument
  viola --simple` finds no beating on the C, G or D around A4-B4, one
  raucous ff note (A4 high on the C). 10.3's wolf came from B1− at 0.3 s/kg
  weighted toward the C, a guess 15 dB above the measured admittance. The
  Wolf Eliminator stays (for the cello, and for a stronger viola body
  later). The Iowa pizzicato's partials near 361 Hz still decay 1.7x faster
  than the rest; the synth's 1.3x.
- Output: the library-mic IRs fitted from the Iowa 2012 viola (anechoic,
  ff, stereo: the left and right mics of a Decca tree; viola doc §7.3) and a
  first radiation target from the same curve (`combine_target.py … -`; 10.4
  measured it: below), with
  the low cut at 195 Hz: the C string's fundamentals radiate ~20 dB under
  the notes above G3, as both Iowa violas do. Radiation omni below 630 Hz
  (viola doc §8), a 0.23 m body, the violinist's posture.
- Radiation (10.4): the target measured against the Iowa 2012 ff arco
  (`radiation_target.py --iowa`, the Pickup output vs each note's harmonics;
  the library curve below 800 Hz, the measurement above), then the low band
  corrected by the Modelled output's own residual (`combine_target.py
  --residual`), as the cello's: every half octave 250 Hz-8 kHz within ±2.3 dB
  of the recordings (the 1 kHz notch both measure is the deepest miss). Below
  ~220 Hz the recordings have too few harmonics to measure (the C string's
  weak fundamentals). Against the other Iowa viola (pre-2012, a cardioid)
  the same output is 8-20 dB too strong below 500 Hz: that viola (and mic)
  is far weaker in the low end (viola doc §7.4), the spread between violas.
  Directivity: omni to the 500 Hz octave, the beam from 1 kHz (2-4 kHz DI
  ~7 dB). Presets: Small & Bright (Voice +7%, Air −2, Brilliance +2) and
  Large & Dark (Voice −7%, Air +2, Brilliance −2), the viola doc's body sizes.
- Pizzicato (10.5): the second polarisation longer and weaker than the
  violin's (4x the string's T60 at 0.3 of its level): the two-stage decay
  against both Iowa violas scores 0.92 (the violin's values 1.50; the late
  stage −43 vs −29 dB/s, was −68). As on the cello, fitting the envelope
  further pulls each partial's decay off the recordings (the 10.2 loss fit
  leans on the second polarisation): stopped partials now ring ~30% longer
  than the recordings' below 2 kHz.
- The violist's playing (10.6), measured against the Philharmonia viola
  (measuring only) and the Iowa pre-2012 viola (pp/mf/ff, no vibrato) with
  `attack_sustain.py --instrument viola`:
  - the attack swell: the violin's table, deeper at f and ff (14 / 12 / 11
    dB at velocities 80 / 100 / 120): loud attacks rose to the held level in
    18-67 ms, the Philharmonia violist's in 70-100, the Iowa player's
    190-300. Now 40-95 ms above the C string (the C itself 96 vs the
    Philharmonia's 70). Soft attacks stay at ~150 ms, between the two
    players (Philharmonia 60-80, Iowa 330-440);
  - by register (10.8, `InstrumentDef::swellTPerOct/swellDbPerOct`): scored
    against the held note (EVALUATION.md "The attack's scale"), the high
    notes started too loud too soon. Above C4 the swell grows x2^0.35 longer
    and x2^0.8 deeper per octave, at most x2 (C6: 1.6x longer, 2x deeper);
    below C4 it is unchanged. mp's depth is 14 dB, not the violin's 23 (the
    violist's mp notes rise in 84 ms, faster than their p). Perceptual score
    36.4 -> 33.7, C6+ 45.6 -> 40.2. The first 60 ms of the loud high notes
    now sit where the recordings' do, but the last 3 dB take longer (C6+ loud
    174 ms to within 3 dB, the recordings 86): the recordings' level arrives
    early and their treble late, and shorter, deeper swells scored worse;
  - the held tone's bow noise (`BowNoise.h`), fitted with `bow_noise.py
    --instrument viola` on both Iowa violas (`model/data/ViolaBowNoise.h`,
    trim 22 dB as the cello's): the synth was 5-15 dB too clean at 1-4 kHz;
    now within ~3 dB per octave band (250-500 Hz +3, 2-8 kHz −3). The bow
    noise no longer needs recorded onsets (the viola has none): the cello
    renders bit-identical;
  - no recorded onsets at first (no CC0 viola onset recordings; 10.8 added
    the Iowa violas', below); tremolo at 10.3 reversals/s in the viola
    presets (the VSCO viola section, KB §11.2).
- Recorded onsets (10.8; `tools/make_onsets_iowa.py`, `model/data/ViolaOnsets.h`):
  the owner heard little difference from the register-dependent swell alone and
  asked for recorded attacks. The clips are made as the cello's (above, "Recorded
  onsets"), from the Iowa pre-2012 viola's runs (pp/mf/ff, anechoic, no vibrato;
  the 2012 viola's ff single notes where a note is missing). Those recordings are
  free "without restrictions" but have no formal licence: get written confirmation
  from Iowa before a commercial release, as for the other Iowa data, and more so
  here, since the clips ship in the plugin and the page.
  - The notes are found by level and named by their measured pitch (`iowa.py`'s
    tracker loses most notes above C5). The bank: 16 notes a minor third apart,
    C3-A6, at pp/mf/ff (velocities 45/80/110), each from the string the performer
    plays it on. Two takes per note fill the two bow slots (the note and the
    semitone above it), so repeated notes alternate as the cello's down and up
    bows do. Odd takes (the clip as played, equalised into bridge force, 9 dB
    over the same dynamic's within a fifth: the Iowa player's ff is far
    scratchier than his mf, so a note's other dynamics are no reference; or a
    click) give way to the nearest good take at the same dynamic. 1 ms bursts 8 dB
    over their surrounding 20 ms are limited to it, and each note's two takes are
    brought to one level (they are there for texture). 0.61 MB.
  - A click on every other loud note around G4 (the owner heard it; MIDI 65-67,
    "F5-G5" where middle C is called C5): the second take there, the Iowa G4 ff
    on the D string, passed the odd-take check at the microphone (5 dB over its
    partner) but came out 19 dB over it once equalised, its onset 2 dB over the
    held note itself. Judging the clip as played caught it, and five others;
    matching each pair's level took the remaining every-other-note swings
    (up to 9 dB, G#4-C#5) to within ~2.5 dB.
  - Level: `onsetGain` 0.5, trims C −3.2, G +6.6, D +3.0, A −4.9 dB
    (`onset_level.py --instrument viola`: each string's median within 0.1 dB of
    the Iowa runs; by dynamic within ~±8 dB, pp a little loud). Above C5 −12 dB
    per octave (`InstrumentDef::onsetDbPerOct`, off for the cello): at full level
    the C6+ attacks were 7-16 dB more aperiodic than both recordings.
  - Measured (`attack_sustain.py`, the Philharmonia violist, synth − recording):
    the attack's aperiodicity C4-B4 loud −9.7 → −3.6 dB, C5-B5 −14.1 → −5.2
    (above 2 kHz −19.5 → −8.9, −28.7 → −15.1), soft C4-B4 −6.9 → −1.3, G3-B3
    −12.7 → −3.6: the model's attacks were far too clean. Against the Iowa
    player, whose attacks are cleaner, they now run a few dB over. The
    perceptual score doesn't hear it (33.7 → 33.8): its attack term is a
    loudness spectrum, and the grit is ~25-35 dB under the note.
  - A shallower swell (Attack Swell 0.35, as the cello's onsets needed) scored
    far worse here (37.0).
- Fundamentals against the Philharmonia viola (`fundamental_strength.py
  --instrument viola`, mf/f): the C string's as weak as the recordings'
  (C3 −32 / −30, D3 −19 / −20 dB re partials 2-4); from G3 up 2-8 dB
  stronger (median +3.9), from the Iowa-fitted radiation.
- String balance: at ff the synth's C, G and D are +6.9, +3.2 and +3.1 dB
  over its A; the Iowa 2012 viola's +4.6, +3.4, +3.6 (first octave per
  string), the pre-2012 one's −0.5, −2.1, −0.5. Left as it is.
- Bow, force law, attacks, swell and hand: the violin's (forceMax 10 N for
  the C, viola doc §4.2); vibrato widens above the open D.
- Prepare cost: a third instrument made the page's first note ~40 ms later
  (a part's start-up 80 → 93 ms natively; the kit's browser test, which
  wants voices 500 ms after the first key, failed on CI every time). Each
  radiation's calibration is now computed ahead, at 44.1 and 48 kHz
  (`model/data/RadiationCalib.h`, written by `radiation_lab calib`, checked
  to the bit by `radiation_lab calib-check` in CI; other rates calibrate as
  before), and the viola's library-mic IRs are cut at 4096 taps (−44 dB of
  their energy, faded; `gen_ir.py --max=4096`), and the library-mic IRs are
  resampled to 44.1 kHz with each phase's weights computed once (48 → 44.1
  kHz is 160/147: 147 phases; the browser runs at 44.1 kHz, where
  resampling was a third of the start-up): a part starts in 68 ms natively
  at 44.1 or 48 kHz (`main` with two instruments: 98 / 79), renders
  bit-identical at both rates.

**The double bass** (Phase 11; docs/HISTORY.md "Phase 11";
research: instrument-research `docs/bowed_strings/double_bass_modelling_data.md`,
"bass doc"). 11.1 is a first bass from the research, `model/defs/Bass.h`:
- Strings: Spirocore Orchestra ¾ at 1.04 m, E1 / A1 / D2 / G2 (28 / 33 /
  38 / 43), Z₀ 3.78 / 2.74 / 1.99 / 1.47 kg/s (§2.1). Losses: the Iowa
  Krutz bass's pizzicato totals (open 1.24 → 30/s, finger +1.5 / +2 at
  0.9 kHz; §7.5), to be refitted with the body's own losses (11.2).
- The keys play at sounding pitch: the open E is E1. The keyswitches moved
  to C0–B0 for every instrument (they were on C1–B1, where the bass plays).
  The String choices are named by position (Lowest … Highest).
- Tuned in fourths: a slur stays on its string up to the next string's open
  note (`HandDef::stayReach`, 5; 7 on the others). Open strings in pure
  fourths around A give the same cents as the violin family's pure fifths
  (E +2.0, D −2.0, G −3.9): `openPureCents` needed no change.
- Delay lines: `InstrumentDef::lowestHz` (40 Hz on the others, 30 on the
  bass). The lines hold half a period and round up to a power of two, so the
  bass reaches ~12 Hz at 96 kHz in the same memory.
- Friction at bass forces (`SM_INSTRUMENT=bass string_lab sweep`, before
  anything was tuned): the bass G behaves as the cello C (the same Z₀), with
  a slightly wider window; the E's window is narrow, ~4x the G's force at
  β 0.065 (Z₀ alone gives 2.6x), and flattens Helmholtz notes by 8-27 cents
  (cells marked `r` beside the `H`s are flattened Helmholtz motion, 0.97-1.00
  slips per period). The contact heats 20-30 K (the cello C 12-14), no
  runaway. Force trims 1.55 / 1.3 / 1.13 / 1 for now (11.2 calibrates).
- Body at the bridge: no bass admittance has been measured; the modes are
  the Krutz bass's radiation peaks (A0 67, T1 92, 130, 177, 414 Hz) at
  mobilities estimated from its pizzicato's excess loss near T1 (σ = 2 Z₀ G
  f₀: ~0.015 s/kg at T1's peak), 5-10x below the cello's: no wolf by default
  (the owner's choice; neither Iowa bass has one). The Wolf Eliminator acts
  on T1. Hill 0.9 kHz, Q 2.5; the dense band from 400 Hz [T].
- Output: the library-mic response fitted from the Iowa 2012 bass (stereo,
  anechoic), extended below its 55 Hz edge by the measured weakness of the
  lowest fundamentals (`tools/extend_low.py`: −24 dB re the 0.1–1 kHz mean
  at 41–48 Hz, −32 at 35, −40 at 30; bass doc §7.4); the IRs exported from
  it with instrument-research's `export_ir.py` and cut at 8192 taps (the
  left and right keep −27 dB of their energy past that, the smooth −45; the
  body's low modes ring long); the first radiation target is the same curve
  (`combine_target.py … - --from=30`). Monopole to 200 Hz, a 0.6 m body,
  the bassist behind the bass (the cello's shades, weaker). Loudness as the
  others' (Library Mic (Smooth) 60 Hz–8 kHz as the violin's legato scale;
  Modelled +1.5 dB at 300 Hz–5 kHz). Room power and bus trims measured.
- Fundamentals against the Philharmonia bass (`fundamental_strength.py
  --instrument bass`, mf/f; measuring only): E1 −25 vs −21, F1 −21 vs −21
  dB re partials 2-4, but F#1 and G1 10-17 dB too strong (the extension's
  step from G1 to A♭1 sits between them), B1–C2 10-13 dB too weak, B2–E3
  12-16 dB too strong: the radiation's residual for 11.4.
- The force law, assistant and attack lift are the cello's; the swell and
  the held tone's bow noise are fitted to the Iowa basses, the hand is
  Simandl's (11.6).
- 11.2, strings and the bowing window (EVALUATION.md has the numbers):
  - Losses fitted to both Iowa Krutz pizzicato sets (`partial_q.py
    --instrument bass`, which now takes the bass's longer windows, up to 40
    partials and a 40-150 Hz band, and `--cache`): low 4.5, high 52/s
    rising from 1.45 kHz, finger +0.8 low / +46 high. The bass doc's
    measured totals rose too early for this model, whose second
    polarisation carries part of every decay; on the recordings the
    finger takes about 45% of the treble's loss. The low band's lumps
    (1.4x near T1, 0.6x near A0, more at 110-150 Hz) are the body's (11.3).
  - The bowing window (`window_map.py --instrument bass`): the E speaks
    only with a slow bow near the bridge (~0.1 m/s, beta 0.03-0.08,
    6-33 N); the A a little higher; the D and G have wide windows. The E's
    bow is capped at 0.12 m/s and kept at beta 0.03-0.075, the A's at
    0.15 m/s, the D's and G's at 0.3 m/s with a gentle speed floor. vbMax now
    wins over the law's beta >= 0.02 speed (it put the E's ff bow at
    0.18-0.22 m/s: raucous at every dynamic). The other instruments render
    bit-identical (the viola C's cap is above that speed).
  - The dynamic range is half the recordings' (pp re ff −1 to −6 dB vs −8
    to −10): mf and ff both sustain at the violin's long-note speed
    (`kLongVb`), and the heavy strings' windows don't allow ff nearer the
    bridge at speed. The model's limit here, as on the cello's C.
  - The bow flattens the E most (open −16 cents at ff, stopped −9 to −22
    before the finger's correction): open-string allowance 26 / 22 / 17 /
    14 cents, stopped correction 14 / 4.5 / 3 / 0.
  - performer_fuzz found a crash: a lossy stop on a long, bent-down period
    underflowed a loss shelf's treble gain to 0 (`LossShelf::set`: NaN
    coefficients, then a NaN delay length at the next finger landing).
    The shelf's pole/zero ratio now stays >= 1e-6; renders unchanged.
- 11.3, the body and the wolf:
  - Body modes where the Iowa Krutz bass's pizzicato partials lose more
    than their neighbours (stopped partials within 3% of a mode, `partial_q.py
    --json` per partial): 82 Hz 1.4x, 92 (T1) 1.3x, 107 1.7x, 130 1.1x, 145
    1.2x; A0 0.9x. 82 and 107 Hz are radiation dips (bass doc §3.1): modes
    that load the strings but radiate little. Eight modes: A0 67, 82, 92,
    107, 130, 145, 177, 414 Hz, Q 20 for the five measured ones.
  - Their mobilities can't be fitted from those ratios here: a mode damps the
    horizontal polarisation, and the vertical one (no body coupling, a fixed
    fraction of the horizontal's rate) carries the decay the tool measures.
    A fundamental right on T1 decays 3x faster than its neighbours; at
    Y = 0.06 the string and body modes split and the tracked partial decays
    slower; partials near the modes stay at 0.8-0.9x (recordings 1.1-1.7x).
    Fitting the vertical polarisation is 11.5's. The bowing window decides
    instead: at 0.015-0.02 the 82 Hz mode took the open E's window at mp, so
    the others 0.006-0.008, and T1 0.03, set by the wolf below
    (`calibrate_force.py`: mean margin 0.14, worst -0.8, F#2 on the D at
    mf-ff wanting a little more force; no cell without a window).
  - The wolf: none at Body Coupling 1 (F#2 held at velocities 55-115 on the A
    and D: no beating; `wolf_check.py --instrument bass --simple`, which now
    takes `--param body.coupling=`, agrees). The "Double Bass, Wolfy" preset (until #111) was
    Body Coupling 2: F#2 on the A string beats 2.7-3.0 dB at 2.6-4.4 Hz at
    every velocity, the D's at some; the Wolf Eliminator (on T1) removes it.
    With T1 at 0.02 (0.04 doubled) the lab found a 2.2 dB beat but played
    notes beat only now and then: a wolf preset has to wolf as played.
  - The dense band's start (400 vs the bass doc's 200 Hz) doesn't move the
    pizzicato's two-stage decay (`pizz_decay.py`, 205 notes, score 0.63 both;
    `main` 0.63: the body's changes leave the pizzicato as it was).
- 11.4, radiation and output:
  - The brightness tilt per instrument (`InstrumentDef::tiltDb`; the
    violin's 5 dB per octave of force stays the default). The Krutz runs'
    pp/ff pairs (`brightness_spread.py --instrument bass --iowa`, 79 notes,
    which adds 60-250 and 250-500 Hz bands for the bass) brighten only
    +1.3 / +1.4 dB at 2-4 / 4-8 kHz; the violin's tilt gave the bass +2.5 /
    +4.4; 1 dB gives +1.0 / +1.6. The low end's share moves as the
    recordings' does.
  - The radiation target as the cello's: the Pickup's measure above 800 Hz
    and the library curve plus the Modelled output's residual below, each
    the mean of the Krutz singles and runs (`radiation_target.py`'s bands
    now reach ~31 Hz for low notes). Every half octave within ±2 dB (11.1:
    2-6 dB too loud at 125-500 Hz, 5 dB too quiet at 8-9 kHz).
  - The low cut at 53 Hz (50 let E1-G1 through 6-18 dB too strong): steady
    C1-F1 fundamentals within ~1 dB of the Krutz singles; F#1-A#1 8-12 dB
    strong (one or two takes each; the two basses disagree there: the
    Philharmonia's B1-C2 fundamentals are 6-8 dB above the Krutz's).
    Measured 0.3-0.8 s after onset (`fundamental_strength.py`, the
    Philharmonia), E1-F1 are 21-29 dB weak: the synth's lowest fundamentals
    build up late (attacks: 11.6 brought them to 7-10 dB weak).
  - Directivity: the bassist's back shade 4 dB (10 left the back 13-20 dB
    under the front above 1 kHz; Brown: ~5 dB overall). 500 Hz front and
    back within 1 dB; omnidirectional below 250 Hz.
  - Per string, the recordings have the bass doc's colours (slope of
    partials 2-24, re the strings' mean: E -1.3, A 0, D +0.3, G +0.9 dB per
    octave of harmonic number); the synth's E is the brightest (+1.2, G
    -0.6): its window keeps the bow near the bridge (11.2). The treble loss
    per string hardly moves a bowed note (E 0.55 / G 1.1: +1.0 / -0.3) and
    an output shelf can't reach the E's partials (below 1 kHz): left for a
    pitch-relative tilt per string.
  - No fuller-low-end preset: Air Resonance +6 dB lifts E1-F#1 only ~2 dB
    (the Wurlitzer's are 10-15 dB stronger than this bass's) and overshoots
    A1-D2; the low cut isn't a control.
  - Radiation gain 0.93 (Modelled +1.5 dB over Library Mic (Smooth) at
    300 Hz-5 kHz), room power and bus trims remeasured.
  - After 11.6 (the owner: C1-A1 "a higher frequency sound repeating" at
    ~15-25 Hz, gone with much less Pressure): every E-string note (C1-A1,
    with vibrato A1 too) was a sharp treble click once per period. The
    radiation's `smoothShare` (0.4, the cello's) gave all modes a shared,
    same-sign residue, so they added up at each slip. Treble crest (peak
    over RMS above 1 kHz, per 100 ms) 16-20 dB on C1-A1 against the
    recordings' 11.5-13.4; at 0.1, 11-15. Much less Pressure had helped
    because the E then slips twice per period: half the click, twice the
    rate, an octave up. Not the cause, tried on the way: the E's force
    trim (1.2 steadier at C1-D1 by period-to-period difference, but the
    stick test puts its mf-ff windows a little above the law), the rosin
    (`hFloor`, `hSpeed`, `tDrop`, mu: no clean E window anywhere), the bow's
    width (12-20 mm), the E's treble loss, its torsion. The new research's
    sound points (bass doc §6.2-6.5: β ≈ 1/7, β ≥ 1/13 on the E and A)
    aren't reachable: the model's coupled E has Helmholtz only at β
    0.045-0.09 near 0.1 m/s (`window_map.py --instrument bass`), as 11.2
    found; its F_max at β 0.13 is ~1/5 of the doc's scaled figure.
    The target refitted for the new patterns (they moved the front's
    treble ~2.5 dB re the low band): the stored residual below 800 Hz
    shifted by its median change (60-700 Hz, −2.5 dB; the monopole band
    keeps 11.4's shape), the new residual above 800 Hz folded into the
    Pickup's measure. Residual RMS 2.3 / 2.4 dB (singles / runs; main
    2.15). Directivity: front over back 5-7 dB from 1 kHz as before, the
    note-to-note spread at 1 kHz 5.0 → 6.0 dB. Room power and bus trims
    remeasured. The E's treble stays 2-8 dB brighter than the recordings
    (its bow near the bridge).
- 11.5, pizzicato:
  - `pizz_decay.py` summarises open strings and stopped notes by f0 (the bass
    doc's §7.5 classes) and takes `--cache` (the recordings' side, ~1 min a
    refit).
  - The vertical polarisation got three controls, all defaulting to the
    others' behaviour (bit-identical): `vertHighT60` (its treble's T60
    factor; 0 = vertT60), `vertFinger` (the finger's low loss in it, x its
    share). On the recordings the finger damps the late stage much more than
    the early one (stopped late 3.5x open's, early 2.3x), which one T60
    factor for the whole string can't give.
  - The bass: vertT60 6, vertHighT60 3, vertFinger 6, vertGain 0.4; the
    horizontal's low loss 4.5 -> 3.0. Open strings ring on (late -12 dB/s
    against the recordings' -6; 11.4 -20); stopped notes' late stage matches
    at every pitch; the early stage still rises steadily with pitch where the
    recordings jump between notes under 80 Hz (-30) and 80-200 Hz (-54), and
    the score over all notes is flat across every setting tried (0.63-0.68:
    11.4 0.63, this 0.65; the Wurlitzer 0.57 -> 0.51).
  - Stopped partial Qs stay near 11.2's (150 Hz-2 kHz 193 / 199 / 210 vs the
    recordings' 212 / 163 / 222); open strings' run 1.3-1.7x long, the price
    of their ringing.
  - 11.3 thought the vertical polarisation hid the body modes' extra loss;
    with it 8 dB quieter, partials near the modes are still less damped
    (0.56-0.87x), so that explanation doesn't hold.
  - From instrument-research's new sources (Askenfelt 1982, Bissinger 2003):
    a held bass's A0 at Q 15 and the two non-radiating modes, C1 at 41 Hz
    and the neck mode at 62 Hz (in place of 177 and 414 Hz): the pizzicato
    unchanged (0.65), the bowing window the same overall but the open E
    missing slightly at three dynamics (C1 sits on its fundamental). Not
    kept.
- 11.6, the bassist's hands and attacks (EVALUATION.md "Attacks and
  sustains by register" has the numbers):
  - The hand: a shift up lands on the first finger and a shift down on the
    fourth (Simandl: the hand's whole tone lies ahead of the line), so a
    two-octave scale up and down shifts 8 times, not 14.
  - Vibrato and tremolo are the presets': 5.2 Hz, 19 cents, 10 strokes/s
    (bass doc §6; Vibrato Depth's default stays 26 cents for the others).
  - The swell, fitted to the Krutz runs: the cello's depths at full scale,
    mf a little shallower, pp and ff half as long again. With the cello's
    swell the bass's notes started 5-15 dB too loud and reached their level
    in 6-170 ms against the recordings' 70-370; now the first 60 ms sit
    within ~5 dB of both basses (Krutz and Philharmonia) in every register
    and dynamic, and the rise within ~60 ms in most (the Krutz bass's soft
    C2-B2 still 130 ms quicker, the Philharmonia's soft A1-B1 100 ms
    slower). The treble now follows
    the swell (`rise_hf` 50-150 ms slow): the cello had the same lag and
    answered it with recorded onsets, which the bass hasn't.
  - `InstrumentDef::swellLift` (default 1, unchanged): how far the swell's
    quiet start takes the force toward the soft dynamics' lift. On the bass
    0: the lift put the E's mf start over its window, raucous for ~0.5 s
    (held-tone noise −3 dB re the harmonics; −17 now, the recordings −26).
  - The held tone's bow noise (`bow_noise.py --instrument bass`, both Iowa
    basses → `data/BassBowNoise.h`, trim 25 dB): A, D and G were 10-20 dB
    too clean per band, now within ~5.
  - `attack_sustain.py` and `bow_noise.py` leave out the recordings' C
    extension (C1-D#1), which the synth doesn't play.
  - Left: the E at ff still starts raucous (its force is at the 40 N
    clamp, where the swell can't lower it in proportion; 60 N was
    scratchier), and its stopped notes run 10-30 cents flat at mf-ff (the
    flattening grows with force). VSCO's onsets weren't tried: the attacks
    aren't too clean (their scratch at most ~9 dB under the recordings',
    the E's over them).
- **The E and A after the period-doubling fix** (December 2026;
  docs/EVALUATION.md "Period doubling and slip regularity"). The E-string
  attacks spent 0.3-0.5 s period-doubled, a 20 Hz flutter the owner heard as
  roughness. Two causes: Rosin Noise at 0.12 breaks the E's Helmholtz motion
  at the bassists' contact point (beta 1/7: raucous at 1.4-16 N; at 0.06 a
  1.4-5.6 N window), and the contact-point limits fitted to that shrunken
  window put the E at beta 0.03 and the 40 N clamp. Now
  `InstrumentDef::rosinScale` halves the noise on the E and A, their contact
  point is 0.07 / 0.06 to 0.15, and a level law (`levelDbPerDyn`,
  `levelTrimDb`) scales each string's share of the output, not the bridge's
  force, with the dynamic: away from the bridge the model's E has no window
  at a fast bow (0.2-0.3 m/s), so its bowing can't get louder. Plucks are
  untouched by the law (gains 1, bit-identical). The radiation residual
  below 800 Hz moved by −4.2 dB (the string's low end is fuller away from the
  bridge; data/README.md). Measured: no period-doubled attack among 42 Krutz
  notes (9 before); `calibrate_force.py` mean margin 0.35 (0.15), every E and
  A cell straddling 0; pp/mf re ff and balance within ~0.7 dB of the Krutz
  runs; radiation residual within ~±3 dB per half octave on both Iowa sets;
  open strings under the bow within 8 cents (the E at d 0.85 −7.9, was −0.2).
  Left (both fixed by the slip drop, below): the E has no window at a fast
  bow; the D has half the recordings' dynamic range (pp −4.4 against −9.5); every held note is ~10 dB more periodic than
  the Iowa basses'.
- **The bass's slip drop** (December 2026; docs/EVALUATION.md "The bass E at
  a fast bow"). Why the E had no window at a fast bow: the contact's
  temperature follows the slip speed v_b / beta, not the force, so a bass E
  bowed at 0.25 m/s runs at 35-55 K, past the enhanced friction's drop
  (30 K). There the yield Y(T) is at its hot end and the only difference
  between sticking and sliding is the slip drop h(u), whose floor 0.8 is a
  guess (the paper's constants weren't available, KB §3.2a [T]); Schelleng's
  F_min ~ Z0² v_b / (beta² delta-mu) left the E stuck in multiple slipping
  up to ~80-115 N (string_lab: the classic curve, delta-mu 0.5, held
  Helmholtz at 29-40 N with a slip fraction of exactly beta). Ruled out: a
  per-string contact radius (larger on thicker strings: the fast window
  opens, but the slow strokes barely heat and lose theirs), a rosin that
  softens later (pp turns raucous, slip jitter 0.15 → 0.3), a thicker rosin
  layer (its heat capacity cancels its convection). A deeper drop,
  `InstrumentDef::hFloor` 0.6 on the bass (bass rosin is much stickier, bass
  doc §4.1 [DB16]), keeps the sliding level and lifts the hot sticking one:
  the E at 0.22 m/s holds Helmholtz from beta 0.11 to 0.2 (2-14 N up; the
  bass doc's scaled table, 25-49 N near beta 1/13, is its pessimistic
  bound), and the slow windows widen a little. So the bass now plays its doc's
  recipe (§6.5) with its own dynamics law (`ratioA`, `ratioB`; the violin's
  0.6, 3 elsewhere): pp ~0.11 m/s at beta ~0.15, ff 0.22 at ~0.11. The level
  law is a string balance only. The violin, cello and viola are
  bit-identical.
- Cost: start-up natively unchanged (~0.1 s); in the browser, sound 225 ms
  after the first keys (`main` 200); the bass's scenario renders 5.1x real
  time in the browser (the cello's 5.7x).

## String (KB §6.1, §10)

Four one-way fractional delay lines (4-point Lagrange) carry velocity waves:
bow→nut, nut→bow, bow→bridge and bridge→bow. The string's own losses are
lumped into the terminations as first-order loss shelves (below).

- **Lengths:** the bridge side is β × the note's period. It doesn't move with
  vibrato, because vibrato moves only the finger (KB §11.2). The filters'
  phase delay at the pitch is subtracted from the loop, so the loop is in
  tune. Both lengths glide over about 1 ms.
- **Losses: decay rates by frequency, not by note** (KB §2.3, Valette–Cuesta:
  1/Q = air + viscous ∝ f² + thermoelastic). Each partial decays at
  σ(f) = σ_L + (σ_H − σ_L)·f²/(f² + f_T²) per second, whatever note it
  belongs to [T]:
  - the string's own: σ_L 2.6/s, σ_H 40/s ÷ the string's `hf` (G 0.55,
    D 0.7, A 0.85, E 1), f_T 2 kHz; 10% at the bridge end, 90% at the nut or
    finger end;
  - a stopping finger adds 7.5/s low, 18/s high (KB §2.3: η_F × 3). A
    sliding finger presses lighter: its share × (1 + 1.5 v).
  Each end is a first-order shelf (`LossShelf`, `model/Delay.h`), designed
  per note so one round trip (one period) applies exp(−σ(f)/f0) at every f.
  Fitted with `tools/partial_q.py`: each partial's decay after a pluck
  (Philharmonia pizzicato, initial 25 dB), as Q = π f τ. The bridge and body
  add their own losses in the synth, so the fit was iterated on the totals.
  Median Q, real / synth:

  | | 150–500 Hz | 0.5–1 kHz | 1–2 kHz | 2–4 kHz | 4–8 kHz |
  |---|---|---|---|---|---|
  | stopped | 177 / 182 | 260 / 266 | 304 / 322 | 355 / 412 | 651 / 699 |
  | open | 444 / 450 | 444 / 468 | 398 / 407 | 273 / 478 | 1420 / 1038 |
  | stopped, before (low-passes) | / 148 | / 128 | / 120 | too fast | too fast |

  Until this change the losses were one-pole low-passes (bridge 9 kHz, nut
  12 kHz, finger 5 kHz) with g from a T60 (open 2.2 s, stopped 0.9 s). A
  low-pass takes the same fraction on every pass, and a high note makes
  more passes per second, so stopped notes' treble died in milliseconds
  instead of ringing ~0.5 s: the recordings' decay rates level off at
  25–30/s above ~2 kHz. Open strings' 2–4 kHz partials still ring longer
  than the (few) measured ones.

  A top low-pass above the measured range (to round the Helmholtz corner)
  was tried and dropped: it made the treble's damping depend on the note
  again (stopped 4–8 kHz Q 255 vs 651).
- **The loop's gain at DC must not exceed its gain at the fundamental.**
  The shelves' gain falls with frequency, so this holds by construction.
  Phase 1 raised g to make up for the low-passes. On high notes that pushed
  the loop's DC gain to ~1, and the waveguide then held a DC wave: a uniform
  slope that a string fixed at both ends can't have. The bow's one-way drag
  fed it, and it barely decayed (the open E "rang" for ~15 s at DC, hidden by
  the output DC blocker but offsetting the velocity the bow sees). Now g
  wasn't raised. Two fixes that failed, for the record:
  - Blocking DC in the loop breaks Helmholtz motion. The bow's mean drag is
    held by a static deflection, which in a waveguide is a DC wave in each
    segment.
  - Making the ends lossless only at DC made a ~5 Hz resonance.
- **Open strings carry a bow allowance while bowed [T].** Bowing flattens a
  string, and no finger can correct an open one. Violinists tune while
  bowing, so the performer raises an open string the bow is on by G +15.5,
  D +10.3, A +11, E +9.2 cents at p–mf (`openTuneCents`), falling smoothly
  to 70% by ff, where the faster bow with its force at the cap flattens the
  string less. Earlier values: G +16.5, D/A/E +6.5 at every dynamic (the
  loss shelves, when long notes still slowed); G +15.5, D +11.5, A +14,
  E +16 (low-pass losses). It eases in and out over
  ~30 ms as the bow lands and leaves. Harmonics, bowed much lighter, get
  0.55× of it. Unbowed open strings sit at true pitch, so they ring in
  sympathy with stopped notes. `tools/open_strings.py`: D, A, E within
  ±1.7 cents; G +3.1 at p, −0.7 at mf, −2.3 at ff.
  - Until the open-strings PR the allowance (+7/+4/+9/+12) applied to every
    open string. It was held to 60% so unbowed strings could still ring,
    which left bowed open strings 4–10 cents flat.
  - In tune, an open string's partials that coincide with another open
    string's (D's 3rd = A's 2nd) come out 2–4 dB lower: they interact
    through the bridge. Open notes are 0.7–1.9 dB quieter than before
    (none of it with body coupling off).
- **Flattening that follows the force (13.1b, `Performer::flatCents`).** The
  allowance is fitted at Pressure 0, so Pressure (and aftertouch) used to move
  an open string's pitch by this model's own flattening, which at a slow bow is
  many times the real string's: the robot-bowed cello G (mdw Vienna part 1, CC BY
  4.0; `tools/mdw_steady.py`) flattens about linearly with force, 0.32 (1/v_b −
  1/0.25) cents per newton, none past 0.25 m/s and about the same at every β
  (EVALUATION.md "The steady string against the robot"); other strings by F / Z₀
  [T]. This model's open strings flatten up to 80 cents per newton at pp (the
  violin's), little at mf–ff, and steeply just under the window's top; its stopped
  notes no more than the real string (so they get nothing).
  - `InstrumentDef::flatExcess`: per open string, at dynamics 0, 0.125 .. 1, how
    much more this model flattens per newton than the real string (≥ 0), measured
    in the whole instrument with Pressure ±0.15 (`tools/pressure_pitch.py --fit`:
    4 s notes, the median pitch over 0.2 s windows; one window wanders ±5 cents).
  - The performer knows Pressure's share of each string's force (`pShare_`: the
    force at Pressure 0 re now, through the cap), and the allowance takes back
    excess × (F − F₀), interpolated at the bow's dynamic, at most ±30 cents.
    Nothing at Pressure 0, so every render without Pressure is bit-identical.
  - A slope measured with small steps under-corrects near the window's top (the
    model's flattening steepens there): the pitch never overshoots for it.
  - Tried and dropped: one curve a·xⁿ, x = Fβ/(v_b Z₀) (this model's flattening
    collapses on it only at slow bows; at mf the bow hardly flattens at any force,
    so the correction went 3–20 cents sharp in played notes), and the same curve
    with free exponents (it fitted 1.6 cents rms and missed held-out dynamics by
    22).
- **Tuning:** the shelves delay low partials a little more than high ones
  (~0.4 vs ~0.1 samples). The loop is tuned at the partial that sounds: the
  fundamental, or the k-th for a harmonic touched at 1/k.
- **Torsion (KB §3.6):** the bow sees 1/Z_eff = 1/Z₀ + 1/Z_R, with Z_R ≈
  3.5 Z₀ [T]. The torsional part is **high-passed** at 2× the pitch. A pure
  resistance (the KB's "lumped Z_eff") lets a steady bow spin the string
  forever, so the string never slips; that was the first bug found here.
  Only f/(2Z₀) goes into the transverse waves.
- **Bridge end:** the string meets the moving bridge (below). The incoming
  wave a (after the string's own loss) reflects as r = u − a, where u is the
  bridge velocity, and pushes with F = Z₀(a − r) = Z₀(2a − u).
- **Sleep:** a string with the bow off that has decayed below 1e-7 m/s for
  2048 samples stops running. It wakes when the bridge moves.

## Bridge (KB §5.1–5.3)

One driving-point admittance Y = v/F in the bowing direction, shared by the
four strings: a passive modal filter bank (`model/Bridge.h`),
Y(s) = Σ (1/m_k) s / (s² + (ω_k/Q_k) s + ω_k²). Each mode has a positive
mass, so Y is positive real. The bilinear transform, pre-warped at each
mode, keeps it passive. Each mode's biquad has a direct term, so the strings
and bridge are solved together each sample without a delay:

    F = Σ Z_i (2 a_i − u) = S − Zs·u,   u = Y0·F + h   ⇒   u = (Y0·S + h) / (1 + Y0·Zs)

This is the reflectance −1 + 2Z₀Y of KB §5.1, solved exactly. A sleeping
string still loads the bridge (its Z is in Zs) and wakes when the bridge
moves; that's how open strings ring in sympathy.

**Violin admittance [T]:**

| Mode | Hz | Q | peak (s/kg) |
|---|---|---|---|
| A0 (air, weak at the bridge) | 280 | 40 | 0.024 |
| CBR (weak) | 400 | 30 | 0.030 |
| B1− | 460 | 40 | 0.15 |
| B1+ | 550 | 40 | 0.18 |
| | 660 / 820 | 30 | 0.06 / 0.072 |
| ~1 kHz cluster | 1000 / 1150 | 25 | 0.12 / 0.09 |

Above those is a dense band from 1.3 to 7 kHz: random modes (deterministic
seed) about 150 Hz apart, Q falling from ~40 to 8. Their levels are shaped
by the bridge hill: 2.6 kHz, Q 3, peak 0.15 s/kg (KB §5.3). That's 45 modes
in all. `Body Coupling` scales Y (0 = rigid bridge).

**How the levels were set.** My first guesses were the upper half of the
KB's ranges (B1± 0.25–0.30, hill 0.35), and they were too strong:
- 4·Z₀·Re(Y) took ~16% of the energy per reflection at 1–4 kHz. That gives
  partials a Q of ~40, made the coupled instrument 4–10 dB quieter and
  darker, and stopped A6 from sustaining.
- Notes matching an open string's harmonic became wolf-like at pp. Under
  D5, the open D rang only 8 dB below the bowed string, and soft D5 lost
  9 dB.

With the values above, coupled versus rigid costs 0–3 dB on most notes.
Measured with `instrument_lab sympathy`:

| Bowed | Open string response |
|---|---|
| G4 (D string) | open G (2nd harmonic) rings +1.6 dB, vs −27 dB under G#4 |
| D5 (A string) | open D −7.8 dB, open G −15 dB; under D#5 both ≈ −27 dB |
| E4 (D string) | open E −7 dB |

Two exactly tuned high-Q resonances exchange energy efficiently even
through a weak coupling, which is why sympathy is so audible on real
violins.

String impedances (KB §2.1, Z₀ = μc mid-range): G 0.33, D 0.24, A 0.20,
E 0.19 kg/s.

**High-frequency loss per string [T]:** the string's high decay rate is
divided by G 0.55, D 0.7, A 0.85, E 1 (until the loss shelves, the
low-pass corners were multiplied by them). Thicker, wound strings lose their high
partials faster, since internal viscous loss grows with frequency and
diameter (KB §2.3). Without this, D5 sul G came out brighter than D5 on the
A string. Now A4 sul D is clearly darker than the open A (spectral centroid
2359 vs 2723 Hz). D5 sul G is close to D5 on the A string (2311 vs
2184 Hz); its remaining brightness is the extra force high positions on a
thick string need. After this change the radiation target was re-measured
and the force calibration re-run (both unchanged in quality).

## Friction (KB §3)

**Enhanced Thermal (default since Phase 6): the structure of Woodhouse &
Galluzzo 2025 (KB §3.2a).** Friction = Y(T) × h(u): a temperature-dependent
yield stress times a function of the slip speed u with h(0) = 1. The 2003
thermal model can only lower friction as the contact heats; h makes it drop
the moment the string slips, which is what measured Guettler transients show.
The paper's fitted constants weren't available here (the publisher's page
lacks the equation bodies), so both are tuned [T]:
- h(u) = 0.8 + 0.2 · 0.6 / (0.6 + u), a hyperbola like the classic curve's;
- Y(T) falls from 1.2 to 0.35/0.8 = 0.44 over 30 K (the paper's crossover is
  ~26 K above ambient; the 2003 model ran ~10 K hotter), so steady sliding
  matches the thermal model. The heat paths below are shared.
- With h the junction can have several slip solutions. It keeps the
  hysteresis rule (KB §3.4): it sticks until the stick force exceeds Y, then
  slips while a root of u + k·Y·h(u) = |a| exists.

h was chosen by attack quality: `string_lab guettler` starts the bow from
rest at constant acceleration (0.25–8 m/s²) and force (0.05–3.2 N) and counts
attacks that reach Helmholtz motion within 50 ms of the first slip. Over five
grids (open D at β 0.1 and 0.06, G3, A4 at β 0.08, E5), out of 210 attacks:

| Model | Perfect (Helmholtz from the first slip) | Within 50 ms |
|---|---|---|
| Thermal 2003 | 0 | 50 |
| Classic | 23 | 71 |
| Enhanced, h = 0.6 + 0.4·0.1/(0.1+u) | 22 | 65 |
| **Enhanced, h = 0.8 + 0.2·0.6/(0.6+u)** | **29** | **112** |

Through the synth (`instrument_lab hold`, G3–C6, three velocities) attacks
reach −6 dB of the steady level 5–10 ms sooner, and bow-change gaps are
shorter (e.g. D4 mf: 30 → 15 ms). The Schelleng map below keeps its wedge and
Demoucron's points with slightly less flattening; `calibrate_force.py`
straddles 0 on every row. The string comes out a little darker above 4.5 kHz
(2–4 dB), so the radiation target was re-measured (Output).

**Thermal: Woodhouse 2003 (KB §3.2a).** μ depends only on contact
temperature: 1.2 at ambient, falling smoothly to 0.35 at 40 K. With μ fixed
at each instant, the junction (string line v = v_h + f/2Z_eff against
|f| ≤ F_b μ) has one solution, found in closed form. There's no hysteresis
rule; hysteresis comes from the thermal lag. The temperature is updated
implicitly, so it's stable at any step size. Heat leaves the contact by four
paths:

| Path | Model |
|---|---|
| Rosin layer storage | C₀ = ρc · A · δ (A ∝ F_b, a = 250 µm at 1 N, δ = 1 µm) |
| Conduction into the string | half-space disk: A·λ_s·√s, a Foster network of 7 RC branches (τ = 20 µs × 5ᵏ up to 0.3 s), + 4Ka at long times |
| The bow hair | **moving heat source**: the hair passes through the contact at v_b, so each bit is heated for 2a/v_b. Conductance λ_bow · A · √(v_b / 2πa) |
| Rosin carried through | 2aδρc (v_b + slip) |

The moving-hair term isn't in the KB's summary. Without it, fast heavy
strokes overheated and slid continuously (0.3 m/s, 1.2 N, β 0.05 on the A
string: 68 K, no stick).

**Heat-path calibration [T].** Until Phase 12.4: ×3 on every conductive
path. With ×1, ff strokes (β 0.03–0.04, 2–2.5 N) lost Helmholtz motion; with
×3 they kept it, and contact temperatures swung about 7–46 K over a period
(Woodhouse reports 17–31 K).

**Since Phase 12.4: ×1.5 into the string and the bow at rest (`heatScale`),
×4 through the moving hair (`moveScale`), and the slip drop's floor 0.6 on
every instrument (`InstrumentDef::hFloor`; the bass already had it).** Fitted
to the mdw robot-bowed cello G string (instrument-research
`data/mdw_bowed_responses/`, CC BY 4.0; `tools/mdw_window.py`): the
model's string at every measured point, classed as the robot's. The window's
floor must rise with bow speed (Schelleng: ∝ v_b; measured ×2.9 from 0.05 to
0.1 m/s, ×7.2 to 0.2), and at the lightest forces the string slips several
times per period rather than irregularly. The contact's heat sensitivity is
what moves both: less cooling (or a smaller temperature drop, the same thing)
keeps the contact warm through the sticking part of the cycle, so the stick
level falls and the floor rises with speed. All cooling halved overheated the
synth's ff bow (0.3–0.4 m/s, past the robot's 0.2): no window at ff on most
violin notes. The moving hair carries more heat away the faster it moves, so
it keeps its ×3 and more (×4), and only the slow paths are halved
(`EVALUATION.md` "The string's window", 12.4):

| | rise ×(0.1 / 0.05 m/s), ×(0.2 / 0.05) | same regime as the robot | measured M, model aperiodic |
|---|---|---|---|
| robot | ×2.88, ×7.23 | | |
| before (×3, h 0.8) | ×1.46, ×2.94 | 57 / 65 / 67% | 262 / 299 / 332 |
| heat ×1.5, h 0.6, hair ×4 | ×1.82, ×5.15 | 74 / 75 / 74% | 139 / 153 / 189 |

(β ≤ 0.1.) Contact temperatures now swing 5–37 K. Attacks from rest
(`string_lab guettler`, five grids) are unchanged (27 / 99 against 28 / 102);
Demoucron's three points stay in Helmholtz motion; the window at mid β
reaches lighter forces. Flattening is smaller (−2 cents at mf on the open D,
was −5), so the open strings' allowance was refitted.

**Classic** (the `Friction Model` switch): the hyperbolic curve μs 0.8,
μd 0.3, v₀ 0.15 m/s, with the hysteresis rule, solved in closed form
(KB §3.4).

**Bow width (KB §3.5).** The hair ribbon touches the string over a few mm,
so the bow is two contact points ~6 mm apart (2–5 samples at 96 kHz: the
wave speed on a string is 2 × scale × open pitch on any stop), each with its
own friction and contact temperature. The outer edge carries 80% of the force
(tilted hair) [T]: with 50/50 the low-force, far-from-the-bridge corner of
the Schelleng map (pp) turned to multiple slipping. The points can slip at
slightly different moments (differential slipping), which adds 3–5 dB of
noise between the harmonics at 5–10 kHz (A4 mf). Where the bow is within a
few samples of the bridge (very high notes), it's one point. Bow Tilt
(Phase 12.5, "Sul ponticello") moves the distance and the share; 6 mm and 80%
are its default.

**Rosin noise (KB §6.4):** during slip, μ × (1 − A·u) with u uniform in [0, 1).

### Measured with `string_lab` (open D, v_b = 0.13 m/s, 96 kHz)

Enhanced Thermal with the bow width and the loss shelves (`LAB_WIDTH=3 string_lab sweep 1 62 0.13 enhanced`):

```
beta \ F    0.02  0.04  0.08  0.15  0.30  0.60  1.20  2.40  4.80
   0.020     r-99   r-99   r+85   m +6   m +4   m +2   m +0   H -1   r-22
   0.030     r-99   r-99   m +5   m +4   m +2   m +1   H -1   H-11   r +5
   0.045     r-99   r-99   m +4   m +2   m +0   H -1   H -7   r-60   r+99
   0.065     r-99   r-99   m +2   m +0   H -1   H -6   r-22   r+30   r-99
   0.090     r-99   m +1   m +0   H -1   H -4   H-13   r-83   r-51   r-99
   0.130     r-99   m +0   H -1   H -3   H -7   r-28   r+79   r+99   r+99
   0.180     r +0   m -1   H -2   H -5   H-14   r-88   r+31   r-11   r-99
```

The window's low-force edge moved up with the loss shelves (Schelleng's
minimum force rises as the string's damping falls), and flattening is
smaller. Before them:

```
beta \ F    0.02  0.04  0.08  0.15  0.30  0.60  1.20  2.40  4.80
   0.020     r-99   r-99   r-99   m -1   m -2   m -4   H -5   H-13   r +1
   0.030     r-99   r-99   m -1   m -1   m -3   H -4   H -9   r-27   r+99
   0.045     r-99   r-99   m -1   m -2   H -3   H -7   r-15   r+28   r+99
   0.065     r-99   m -0   m -1   H -3   H -5   H-11   r-31   r -4   r-99
   0.090     r-99   m -1   H -2   H -4   H -7   r-18   r-84   r-99   r-99
   0.130     r -0   m -1   H -2   H -5   H-10   r-38   r+61   r-99   r+99
   0.180     m -0   H -1   r -3   H -6   H-13   r-89   r+99   r -9   r-99
```

Thermal 2003, one contact point (Phase 1–5):

```
beta \ F    0.02  0.04  0.08  0.15  0.30  0.60  1.20  2.40  4.80
   0.020     r-99   r-99   r-99   r-99   m -3   m -3   H -6   H-14   r +2
   0.030     r-99   r-99   r-99   r -2   m -4   H -5   H-10   r-29   r+99
   0.045     r-99   r-99   r-99   m -3   H -4   H -8   r-18   r+23   r-99
   0.065     r-99   r-99   m -2   r -3   H -6   H-13   r-35   r+29   r-99
   0.090     r-99   r-99   m -3   H -4   H -9   r-21   r-79   r-99   r-99
   0.130     r-99   r -2   H -3   H -6   r-15   r-41   r+68   r-99   r+99
   0.180     r-99   m -2   H -4   H -7   H-15   m -7   r+99   r+99   r+99
```

Key: H = Helmholtz motion (one slip per period, pitch within 15 cents), m =
multiple slipping, r = anything else. The number is the pitch in cents. Many
`r` cells next to `H` are still Helmholtz motion that has flattened by more
than 15 cents.

What this shows:
- A Schelleng wedge: the window narrows towards the bridge and moves up in
  force.
- Flattening grows with force (KB §1.2).
- Demoucron's measured pp / mf / ff points (β 0.16 / 0.07 / 0.04 at
  0.17 / 0.47 / 1.15 N) are all inside, or at the edge, flattened.

## Gesture layer (KB §7.3, §11.5)

**Keys.** Last-note priority, plus double stops and chords:
- Overlapping keys **slur**: the same bow, and the left hand changes the note
  (below). Keys further apart than `Slur Range` (1–24 semitones, default
  12) take a new bow instead, so only close notes slur. Letting go of the
  key of the note sounding goes back to the newest key still held, by the
  same rule; in pizzicato it re-sounds nothing.
- A key played after all keys are up starts a **new stroke** in the other
  bow direction.
- With `Legato Slurs` off, every key is a bow change.
- **A key arriving twice** (a note-on for a key already held, within 30 ms
  of its press) is ignored: a keyboard the browser sees as two MIDI inputs
  (with "All MIDI inputs"), or a doubled MIDI route, sends every key twice,
  and a real key can't go down twice without coming up. In separate strokes
  (sautillé, spiccato, martelé) the repeat restarted the stroke, a doubled
  attack, and its zero gap read as a very fast passage; in arco it slurred
  inaudibly. A fast sautillé passage with every event doubled 2 ms later now
  renders bit-identical to the single one. The synth now drops the second
  arrival before either listener hears it (Keys, above), so the voice count
  shows one voice per key too; the performer's own check stays for the
  labs, which drive it directly.
- The string is chosen per note: the highest string whose open note is at or
  below it. Through a slur, the current string is kept if the note is within
  a fifth above its open note.
  - **Open strings can't take vibrato** (`Avoid Open Strings`, default on;
    the left-hand PR). With vibrato on, arco or martelé, and the keys at
    least 0.25 s apart, a note that would be an open string (D4, A4, E5) is
    stopped with the fourth finger on the string below; fast passages keep
    the open string, as players do. The Philharmonia's D4, A4 and E5 swing
    15–70 cents like the stopped notes around them, so its players stopped
    them too. The open string then rings in sympathy at the note's pitch
    and loads the bridge there: the stopped A4's fundamental is ~7 dB
    weaker than the open A's (−10.9 vs −3.4 dB re partials 2–4; −4.3 with
    the bridge decoupled), level with G4 and G#4 on the same string (−8,
    −10). The labs and `open_strings.py` turn the habit off.
  - **A slide keeps the string:** with `Portamento` above 0, a slow (≥ 0.3 s)
    slurred leap of a third or more from a stopped note stays on the string,
    up to an octave above its open note, and shifts (below).
- Leaving a string lifts the bow from it and lets it ring. After 0.25 s
  [T] the finger lifts too, so the string rings open, and in sympathy.
- **Double stops and chords.** Keys pressed within `Chord Window` (35 ms) of
  each other are one chord.
  - The notes go on adjacent strings, lowest note on the lowest string, at
    the lowest positions, with the hand spanning at most a fifth.
  - If the whole chord doesn't fit (C4–E4–G4: G4 is below the open A), its
    top notes are played instead (E4 on G, G4 on D).
  - Two notes share the bow.
  - Three or four are **rolled** (KB §11.2): the bow takes the lower pair,
    then moves up a pair every `Chord Roll` (60 ms) and sustains the top
    pair, while the lower strings ring.
  - Releasing a chord note leaves the bow on the rest.
  - A key outside the window slurs out of the chord.
  - Measured with `instrument_lab chord`: every pair tried (G–D, D–A, A–E;
    open and stopped; 3–4 note chords) gives one slip per period on both
    strings, at their own pitches.

**Playability assistant.** `Dynamics` (CC 11, the mod wheel's route, plus velocity ×
`Velocity → Dynamics`) gives d ∈ [0, 1]. Then:
- v_b/β = 0.6 e^{3d}: the level law L ≈ 7.7 ln(v_b/β), about 23 dB from
  pp to ff.
- v_b = 0.1 e^{1.4d} m/s, so 0.1–0.4 m/s and β 0.17–0.03.
- `Contact Point` (CC 74) multiplies β by 2^(−1.5 c). Toward the
  fingerboard (c < 0) the force follows the players' line below. Toward the
  bridge it leaves it (`Performer::contactForceOct`): the force, in octaves
  re the ordinary contact point's, is 2.09 c (1 − c / 0.58), at least −1. It
  rises with the line at first (+0.3 octave at most, near c = 0.3: a brighter
  Helmholtz tone), is back to the ordinary force at c = 0.58, and below it
  beyond (−0.97 at the preset's 0.85). **Sul ponticello** (KB §1.2, §11.2):
  the Helmholtz window's floor rises as ~β⁻², so the string falls below it
  into multiple slipping: two to five slips per period, the 1st partial
  10–40 dB down and the 2nd–5th strongest, periodic (Guettler, "The Sound
  Sculpturing bow" §2.3: β = 1/24, seven slips, −11 dB, "glassy").
  Along the players' line it had stayed in Helmholtz at up to 5 N, 7–10 dB
  louder than ordinario, and raucous at mf–f on the E string's high notes
  and the G at f (the "crunchy" sound): `tools/ponticello.py`,
  docs/EVALUATION.md "Sul ponticello". More Pressure brings back the pressed,
  gritty kind. The brightness tilt follows the same force law, and the open
  strings' bow allowance falls to nothing by c = 0.9 (the light bow hardly
  flattens them).
- **Ponticello Style** (`bow.pontStyle`, Phase 12.2; pont doc §1, §3.1, §4)
  chooses which of two sounds the bridge side makes. **Glassy** (1, the
  default) is the law above, unchanged bit for bit. **Ordinario** (0) is what
  the Good-sounds cellist played at mf and f: Helmholtz motion near the bridge,
  louder, the same colour. Its force stays on the players' line at the moved
  β, a share of the line's rise per string (`InstrumentDef::pontOrdLine`:
  cello 1; bass E, A 1, D, G 0.55; violin G, D, A 0.55, E 0.3; viola C 0.4,
  G, D 0.55, A 0.7): the line held the cello but turned the other instruments'
  upper strings raucous at ff, and less let the lower ones slip twice per
  period at mf (`tools/ponticello.py --style 0`). Its brightness tilt and open-
  string allowance don't follow the contact. In between, the force (in
  octaves), the speed trade and the tilt blend linearly.
- **The speed trade** (`Performer::contactSpeedOct`): players slow the bow
  near the bridge and speed it over the fingerboard, so the level moves ~3–4 dB
  per step rather than the ~7 dB of β alone (the cellist: +3.1 / +4.3 at
  ponticello, −2.2 to −4.7 at tasto). The bow speed moves by half the
  contact's octaves of β, the other way (2^(−0.75 c)): toward the fingerboard
  always, toward the bridge in the ordinario kind only. It applies after the
  long-note cap (`kLongVb`), which would otherwise undo a faster tasto bow.
  Toward the fingerboard the tilt no longer follows the lighter force either:
  the recordings keep the middle's colour there (it had been 5–7 dB dull above
  the 15th partial). So Sul Tasto is louder and less dull than before 12.2
  (−3 to −5 dB under the middle, was −7.5 to −10).
- **Glassy unsteadiness** (`Performer::glassyTick`, Phase 12.3; pont doc
  §3.2): in the glassy kind the bow sits below the window's floor, where a
  player's light, unsteady bow keeps knocking the string between slip
  patterns. Poppy Crum's violinist added +6 to +9 dB of noise between the
  harmonics at 250 Hz–4 kHz at sul pont; the robot's steady bow doesn't (its
  glassy bridge force is quieter and only 4.4 dB noisier). The force on each
  string wobbles by `InstrumentDef::glassyJitSd` rms (violin and viola 0.25,
  0.15 before the friction's heat change in 12.4; cello and bass 0: the
  Good-sounds cellist's collapse was clean), low-passed
  at 20 Hz, from a generator of its own, faded in with the glassy kind's
  weight (smoothstep over contact 0.58–0.85, × Ponticello Style). Contact
  ≤ 0.58 and Ordinario are untouched bit for bit. The violin's sul pont at pp
  now has the recordings' noise (harmonic-to-noise −11.2 dB re normal; −11.7)
  and a shallower fundamental (−13.5 dB; −9.9, was −18.0).
- **The glassy bow's depth since 12.4** (`Performer::contactForceOct`): the
  friction's heat change widened the window at mid β, and the old light bow
  (the parabola, at most 1 octave under) stayed in Helmholtz motion at
  contact 0.85 on the violin at pp (fundamental −6 dB re normal, Poppy's
  −9.9). Past the knee the parabola is now ×1.75, at most 1.75 octaves under
  (`kGlassyGain`, `kGlassyMax`), fitted with the wobble to Poppy Crum's pairs:
  level −3.8 (−4.9), fundamental −14.3 (−9.9), centroid +1.43 (+1.44),
  harmonic-to-noise −11.0 (−11.7). Ordinario's shares moved too: the violin's
  E 0.3 (B5 at ff is rough near the bridge at any share), the viola's A 0.55,
  the cello's A 0.7.
- **Ordinario's open strings** (Phase 12.6, `InstrumentDef::pontOrdTuneCents`):
  under the players' line the bow flattens an open string less than in the
  middle, and the open-string allowance (set for the middle) left them 3–10
  cents sharp near the bridge, more the lighter the string's share. The
  Good-sounds cellist's open strings sit +0.7 cents above the middle there
  (median of 36 takes, pont doc §3.1). Per string, cents off the allowance in
  Ordinario × contact / 0.85 (at most ×1.2), × (1 − 0.6 smoothstep) toward ff:
  violin 6 / 4 / 4 / 6.5, viola 6.5 / 4 / 3.5 / 1, the cello's A 3, the bass's D
  and G 7 / 6.5 [fitted]; within ±4 cents of the middle at pp and mf (at ff
  the cello's A +5, the bass's G +8). The
  bass E's share is 0.8: on the full line it flattened 11–25 cents and was
  rough at mf.
- **The glassy depth per instrument** (Phase 12.6, `InstrumentDef::glassyDepth`,
  × the light bow's octaves in `contactForceOct`, and so its brightness term):
  1 (the law fitted to the violin) except the viola, 0.7. On the violin's law
  the viola fell much further below its floor: level −10 to −12 dB re the
  middle (median over 12 notes at pp, mf and ff; the violin −2 to −4, the
  violin recordings −4.9, the robot −9); at 0.7, −5 to −9 dB with the
  fundamental 6–23 dB down on most notes (the open A at pp and ff stays in
  Helmholtz motion, as the violin's E does at pp); at 0.55 more notes went back
  to Helmholtz.
- **Bow Tilt** (`bow.tilt`, Phase 12.5; pont doc §1.3): 0 flat hair .. 1
  tilted toward the fingerboard (about 45°); 0.5, the default, is the bow
  before 12.5 bit for bit. Tilting narrows the ribbon and makes the hair more
  compliant. Four effects, each zero at 0.5:
  - **The ribbon** (`Instrument`, `setBowWidth`): the two contact points'
    distance × (1 + 1.2 (0.5 − tilt)), 9.6 mm flat to 2.4 mm tilted, and the
    outer point's share 0.8 + 0.4 (tilt − 0.5), 0.6 to 1.0 (clamped 0.95)
    [T]. It barely changes the tone: one sample is ~3 mm of string on the
    violin's A at 96 kHz, and the width is at least 2 samples, so on the upper
    strings flat and tilted are the same width.
  - **The brilliance** (`ribbon_`): the narrower ribbon sharpens the slip's
    corner (Pitteroff, in SP5: release and recapture shorten). SP5 measured
    flat → 45° near the bridge: partials from the 6th +1 dB, rising past
    +5 dB at the 50th. A first-order output shelf carries it, in the bowed
    note's partials: 6.25 dB over the tilt's range at the 11th partial
    (`kRibbonDb`, `kRibbonPartial`; fitted: +1.0 / +2.3 / +4.2 / +5.4 dB at
    partials 6 / 10 / 20 / 50), × how near the bridge the bow is,
    clamp((contact + 0.5) / 1.5) (a third in the middle, none at tasto −0.5)
    [T]. Off at 0.5.
  - **Partial slipping** (SP3, SP5: a wide ribbon slips in part during the
    stick, noisier near the bridge): the rosin noise × (1 + 0.6 (1 − 2 tilt) ×
    the same nearness), ×1.6 flat at the bridge, ×0.4 tilted (`kSlipNoise`)
    [T].
  - **The compliance** (KB §11.5: fewer hairs, a softer contact spring, a
    slower bounce): spiccato's force ripple at 13 Hz × 2^(−(tilt − 0.5) / 2),
    15.5 Hz flat, 11 Hz tilted [T].
  Measured with `tools/bow_tilt.py` (EVALUATION.md "Bow tilt").
- The force follows the players' line through the Schelleng diagram:
  F = F_ref (v_b / 0.13) (β / 0.07)^−1.39 (Z / 0.22)^1.39. F_ref = 0.35 N
  [T], trimmed from Demoucron's 0.47 N to sit mid-window in this model.
  F is capped at 5 N × the high-position factor below (3 N flat until the
  loss shelves: the less damped string needs more force low on the G at ff,
  and up the G and D strings the window has no upper edge up to 20 N).
  Forces here are this model's, trimmed to its windows; they run above
  players' (0.5–2.5 N).
- **Calibrated against the coupled instrument** (`tools/calibrate_force.py`).
  The script sweeps Pressure for notes on every string at four dynamics and
  reports the range with clean Helmholtz motion. Four corrections followed:
  - **A margin**, most at pp: log₂ F += 1.5 (0.1 + 0.8 (1 − d)² + k d²).
    Soft notes sat at the bottom of the window; with the loss shelves, so
    did ff close to the bridge on the lower strings: k = G 0.6, D 0.3,
    A 0.3, E 0 (`ffLift`; the E is near the top of its window at ff). Since
    the long-note change the open G at pp double-slipped now and then with
    the full pp lift, so the G's is 0.3 instead of 0.8 (`ppLift`).
  - **The E string × 1.22.**
  - **High positions:** × (max(1, f/(1.5 f_open)))^0.7. Short, high strings
    are loaded by the body. A6 went from −19 cents and unstable to −3 cents.
  - **Body load:** log₂ F += 1.5 · min(1, 25 Z₀ |Y(f₀)|) for notes whose
    fundamental sits on a body mode. C#5 is on the 550 Hz B1+ mode and
    needed +0.7 pressure.
- After these corrections, every note in the sweep (each string's open
  note, third and fifth, at dynamics 0–0.9) is clean at the default
  pressure, with at least ±0.3 of margin on both sides.
- `Pressure` (+ aftertouch × `Aftertouch → Pressure`) multiplies F by
  2^(1.5 p).

**Attacks.** The bow lands with force rising over 8 ms and accelerates at
a = k F (the Guettler plane, KB §7.2), with k = (6 + 8 vel)(1 + 1.5 bite)
m/s² per N. The acceleration is at least 2.5 m/s² [T]: below about
2 m/s², soft notes (pp force ≈ 0.07 N) took 0.25 s to speak; from 2 m/s²
they settle within ~50 ms. Loud notes also get an accent, a force boost
decaying over 70 ms.

**Long notes save bow** (KB §7.3 step 2; Demoucron measured 12 cm/s on whole
notes, 22 on halves, 54 on quarters, with the bow 25–40 mm from the bridge
throughout). From 0.25 s into a stroke, over 0.6 s, the bow slows to no
more than 0.22 m/s (Demoucron's half notes). β stays where the attack put it, as Demoucron's players kept
theirs, so the slowed note settles softer (7.7 ln of the slowdown, dB).
p–mf notes (0.12–0.2 m/s) keep their attack speed and f–ff long notes slow
to 0.22 m/s (ff ~−4.5 dB). Slowing further was a control, `Long-Note Bow
Speed` (0.25–1, default 1), removed with Auto Bow Change: below 1 it only
made the measured sag worse (next point).
- **Why (the bow-brightness PR):** until then the default was 0.6 and β
  moved toward the bridge to keep v_b/β, the loudness, the same, no closer
  than β 0.06. At p that moved the bow a lot (β 0.17 → 0.10) and
  brightened it; at f it was already at the floor, so it only slowed and
  dulled. The string's own p→f brightening (it has some since the loss
  shelves) was erased: +0.5 / +0.6 / −0.2 dB at 2–4 / 4–8 / 8–16 kHz with
  the output tilt off, against +1.3 / +2.9 / +3.4 without it (VSCO +2.5 /
  +6.4 / +8.0). Slowing at the same β instead (default 0.6) sagged every
  long note ~4 dB, and the perceptual distance got worse (nearer on 157 of
  448 notes); no slowing was nearer on 269.
- **The 0.22 m/s cap:** an ff bow held at its attack speed (0.4 m/s,
  β 0.034) heats the rosin until no force holds Helmholtz motion (A4: clean
  only near 2 N, raucous from 2.8 N, between 1 and 1.5 s). Players can't hold
  it either: it spends the bow in ~1.5 s. At 0.25 m/s B3 at ff still needed
  more than the 5 N cap.

**Attack swell (`Attack Swell`, default 0.75; the perceptual-distance work).**
A bowed note grows into its level. Measured on the Philharmonia violin (arco,
0.25–1 s notes, onsets aligned): the first 60 ms sit 12–13 dB under the
note's peak at pp–mp, ~7 dB at mf, 3–5 dB at f–ff, and the level is within
3 dB after ~200 / ~100 / ~68 ms (median), whatever the note's length. The
synth was at full level in 32–42 ms at every dynamic. Now each stroke from
rest starts D0·(1 − t/T)² dB under its level, times the control, with D0 and
T per dynamic (interpolated; d = 0.24 … 0.79 are velocities 20 … 120 at the
default Velocity → Dynamics) [T: fitted to the per-dynamic rise and attack
distance, the attack-rise PR]:

| | pp (0.24) | p (0.35) | mp (0.46) | mf (0.571) | f (0.681) | ff (0.792) |
|---|---|---|---|---|---|---|
| D0, dB | 18.5 | 20 | 23 | 12 | 6.6 | 5.9 |
| T, s | 0.36 | 0.36 | 0.356 | 0.2 | 0.268 | 0.26 |
| rise, synth / recordings, ms | 166 / 153 | 166 / 176 | 174 / 201 | 78 / 75 | 52 / 50 | 34 / 34 |

mf starts deep and recovers fast: the recordings are ~7 dB down at 60 ms yet
within 3 dB by 75 ms. Until this PR D0 was 15 dB at d ≤ 0.45, falling 45 dB per
unit of d to a 4 dB floor, and T 0.36 → 0.26 s: f had no swell left (30 ms vs
50), mf was slow (104 vs 75), the soft notes not deep enough. The recordings'
soft notes also swell faster when short (pp: 114 ms on 0.5 s notes, 184 on
1 s); a keyboard doesn't know a note's length, so the table sits between. 40% of the deficit is a slower bow (the bow accelerates through
each stroke, KB §11.5) and 60% a contact point further from the bridge, on the
level law (L = 7.7 ln(vb/β)); the force follows the players' line for both, and
the soft-playing force lift (the margin) uses the momentary dynamic. A new bow
mid-phrase (détaché) gets 40% of the depth over half the time, and none in
passages faster than ~0.12 s between keys; slurs don't start strokes. Only
arco. Measured at 1 (0.75): soft notes within 3 dB after 176 (160) ms, first
60 ms −10.2 (−8.5) dB; mf 121 (103) ms, −6.7 (−5.2); loud 58 (50) ms, −3.0
(−2.4). The strings stay in Helmholtz motion: at pp the G string's first
100 ms multi-slipped on main (2.3–2.5 slips per period) and does less now
(1.2–1.4 at 1); after 100 ms every window of 12 notes G3–E6 is within
0.9–1.1 slips per period at 0.75 (at 1, G3 and A#3 stay at ~1.3 until
~200 ms). Perceptual distance: 53.4 → 41.6 (attack 72.4 → 47.3), 390 of 448
notes nearer. With the per-dynamic table (attack-rise PR) soft attacks
(G3–G6, velocity 20) keep everything below the note 13–60 dB down from the
first 20 ms, as on main.

**Bow changes.** The bow position along the hair is tracked (62 cm). A long
note changes bow at the tip or the frog when `PerformerControls::autoChange`
is on. The synth leaves it off, an endless bow: it was a control, `Auto Bow
Change`, off by default since the slurs PR and removed once Tone Wander gave
held notes their life (the owner's choice). The labs keep it on (`LAB_AUTO=0` turns it off in `instrument_lab`). A key-driven bow change (détaché) reverses in `Bow Change`
(default 20 ms) at constant acceleration. An automatic change (the bow ran
out) takes the same time but follows a half cosine through zero, like a
tremolo reversal, so less of it is spent near zero speed. Each automatic
change varies (KB §11.2): its time ±20%, the new stroke's force ±6%, and
where the bow turns next, 3–8% from the end. Force dips towards 20% at zero speed (0.2 + 0.8 (v/v_t)²):
players lighten the bow here, and the KB reports that a deeper dip shortens
the gap.

Measured above 1 kHz (where the body boosts) at each change, over 35 held
notes (D4–A5, five velocities): mean dip 12.5 dB, more than 6 dB down for
15 ms on average (30 ms at most), with changes about every 4–5 s at mf.

Rounded automatic changes (instrument_lab hold, `LAB_HF=1`, G3–E6 at three
velocities): the gap more than 6 dB down fell from a median of ~25 ms
(constant acceleration) to ~15 ms, with a shallower dip. Keeping the force
on through the turn, as tremolo does, made no measurable difference (floors
0.2–1.0 all gave the same gap at 20 ms), and slower round turns (40–100 ms)
lengthened the gap to 25–60 ms.

What made the difference:
- The first version (60 ms reversals, no bow saving) changed every 2.5 s
  with 27–31 dB, 50–70 ms cuts.
- Faster reversals hardly help, and the force dip's shape barely matters.
  This matches the KB's simulations, where even a halved bow change left a
  ~12 ms gap.
- What does matter: a playable β on long notes and enough force (the
  calibration above).

**Controls are smoothed by the performer, not the kit.** The instrument's
parameters have `smoothing(0)`, so they step at the controller's own sample
whatever the host block size. The performer smooths dynamics, pressure and
contact (15 ms) on its own fixed 16-sample clock. Bowing is chaotic: the kit's
per-control-block smoothing made renders differ by 1.9 dB between block sizes.

**Release** (`Release`; KB §11.2: three releases that sound very different):
- **Lift:** the force falls over 25 ms and the string rings.
- **Stop on String:** the bow decelerates to rest in ~40 ms with its force
  held. Once nearly still, the contact turns into a damper over 15 ms: a
  point resistance R = 2Z₀ (matched, so it absorbs best) in place of the
  friction junction. The bow lifts after 150 ms.
  - A rigid stick would only pin the string at the bow point (a node), and
    both halves rang on at 1–2 kHz. That was the first version.
  - Measured (`instrument_lab release`): −40 dB in ~270 ms, against
    0.5–1.3 s for a lift. Through the synth, it's −26 dB 100 ms after the
    key-up, against −8 dB.
- **Finger Off:** the bow lifts, and 40 ms later the playing finger lifts,
  so the ringing note falls to the open string (B4 → A4, E4 → D4).
- **Auto (default):** uses the key-up velocity. Above 0.7 (a quick release)
  it stops on the string; otherwise it lifts. Keyboards that don't measure
  key-up speed send 64, which lifts.
- **Release Ring** (`bow.releaseRing`, 0-100%, default 100%: as before). The
  owner: with a keyboard that sends no key-up speed every note lifts, and the
  ring after it is loud, the cello's most. Below 100%, 25 ms after a lift
  (Lift, Finger Off, Auto's gentle key-up; not a stop, not pizzicato), all
  four strings take an extra decay rate, the same on every partial (added to
  the nut end's loss shelves, `BowedString::setRingLoss`): 30 × (1 − ring)²
  per second (0%: ~260 dB/s), reached over 30 ms, held 2 s, then let go over
  20 ms; a new note ends it at once [T].
  - All four strings, not only the bowed one: the tail is mostly the others
    ringing in sympathy (the cello's G3 leaves its open G ringing). Damping
    the bowed string alone, or the bow-point damper of a stop (which hardly
    reaches a low string's fundamental: the bow is near the bridge), left
    the tail within ~3 dB of a free ring.
  - Level after a key-up at velocity 64, re the held note at +0.1 / +0.3 s
    (room 0; violin A4, viola D4, cello G3, bass D2): violin 100% −4.5 /
    −28, 50% −6.4 / −42, 0% −12 / −89; viola −7.6 / −23, −11 / −40, −18 /
    −81; cello −0.6 / −7.8, −3.4 / −23, −12 / −60; bass −5.6 / −14, −6.9 /
    −22, −11 / −25. The Good-sounds players' notes 0.3 s after their level
    starts to fall: cello −17 dB (median of 96; IQR −27 to −13), violin −21
    (30): the cello's free ring is the long one, ~65% matches its players,
    and the violin's already ends sooner than theirs.
- A note played during a stop starts a new stroke from rest.

**The left hand in a slur** (KB §11.2 "Left-hand articulation", "Shifts";
player doc §3.3). Until this PR every slurred change slid the pitch over
~10–20 ms, even a half step or a slur to and from an open string: a small
portamento and a whoosh of winding noise on every note. A player slides only
when the hand changes position. So the performer tracks the hand's place
(the first finger's, in semitones above the open string; 2 is first
position; the same on every string) [T]:
- **Within reach** (from one below the hand's place, a low first finger, to
  five above, an extended fourth), or to or from the open string: a **finger
  change**, with no slide, no lighter finger and no winding noise. On the
  sounding string the finger lands softly (`BowedString::land`): it meets
  the string as a touch, a resistance at the new stop, growing log-linearly
  from 0.5 Z (a graze, as on a harmonic: the fundamental and the partials
  without a node there die) to 1000 Z (a stop) over 25 ms; only then is the
  string the new, shorter length. A lift-off is the reverse over 20 ms, the
  freed segment starting at rest. The touch sits exactly at the new stop in
  the vibrating string: the finger side's delay lines are re-laid out from
  a snapshot of the travelling waves (the same waves at the same places),
  once as the finger arrives and once when it's done. The finger dropping on
  after a quick shift lands the same way.
  - Why: the pitch used to switch in 2–3 ms (the KB's hammer-on), every
    partial at once; same-string slurs sounded artificial, an attack with
    too much high end (the owner), where crossings, whose old string rings
    on as the new one starts, didn't. The Philharmonia cellist's legato
    steps take a median 34 ms from pitch to pitch (17–65; the synth's was
    16 ms, the method's own floor ~10). The owner compared a 30 ms pitch
    glide (it cured it, but swept audibly on leaps) and this touch (best).
    Ruled out by measurement first: no high-frequency burst at the synth's
    changes (none above the cellist's), clean slipping after them (one slip
    a period, `instrument_lab slurs` with LAB_SLIPS=1), and the tap, the
    bow's place, its speed and force made no difference.
  - The cellist's transition times don't follow the register (correlation
    0.09 over ten phrases), so the landing time doesn't depend on the
    string's height over the fingerboard [T: 25 / 20 ms].
  The landing finger taps the string and a
  lifting one plucks it sideways: a 1.5 ms raised-cosine velocity pulse at
  the finger end, 0.05 m/s (landing) or 0.09 m/s (lifting) × (0.5 +
  velocity), random sign [T level]. The landing tap is the smaller because a
  hammer-on mostly moves the other polarisation.
- **Out of reach: a shift** (Flesch's B-type: the old finger slides; earlier
  docs called it L-type, which is Flesch's name for a finger change during
  the slide). Going up, the hand moves so
  the note lands on the third finger; going down, on the second. The old
  finger slides with the hand, then the new finger lands (or, going down,
  the old one lifts off onto it). If the slide reaches the note, it is a
  same-finger slide. A note after an open string or a new bow moves the hand
  silently.
- **Measured** (`tests/slurs.json`-like phrases, 12 ms pitch windows): the
  time from leaving the old pitch by 40 cents to within 40 cents of the new
  went from a median of 10–11 ms to 4 ms (the window's limit) for finger
  changes. A slurred A4→E5 (open string to fourth finger, slow keys) was a
  59 ms slide up from the open string; it is now 3 ms. On a forced A string
  a two-octave scale shifts twice per octave each way.

**Shifts** (KB §11.2 "Shifts, portamento"). The slide takes 8 ms + `Shift
Time` × min(1, slide/5 st) × (1.6 − 1.2·velocity) [T]: a gentle key slides
slowly (×1.4 at 0.2), a hard one quickly (×0.4 at 1). It follows a
minimum-jerk curve, 10u³ − 15u⁴ + 6u⁵, the usual model of a human
point-to-point reach (Flash & Hogan 1985), in warped time u = t^1.61, so its
fastest point falls at 0.65 of the slide: players' slides leave gently and
speed into the note (Yang & Chew's logistic fits of performed portamenti:
violinists' inflection after the midpoint, erhu players' before it; the
value is ours [T]). Through a shift the vibrato pauses (the sliding hand
can't vibrate): it fades out over 40 ms as the slide starts and comes back
0.1 s after arrival, ramping in over 0.3 s (KB §11.2: a new note's vibrato
starts after 100-300 ms, ramps over 150-400) [T]. Until 2026-11 it ran on at
full depth through the glide and into the new note: a synth's portamento
with an LFO on top, the main thing that sounded wrong. A 5-semitone shift (B4→G5 on the A
string, velocity 64) measures 40 ms, the fast end of the KB's 50–150 ms. The
finger's speed along the string,
v = |dx/dt| with x = L(1 − 2^(−p/12)) and L = 0.328 m, does two things:
- **Lighter finger:** the finger's decay rates are × (1 + 1.5 v) [T]. The
  note dips ~6 dB during a slow 5-semitone slide.
- **Winding noise** on the wound strings (G 1, D 1, A 0.7, E 0) [T]:
  - White noise band-passed (Q 2) at v / 0.12 mm (the turns of winding the
    finger crosses), with level `Slide Noise` × 0.3 × v.
  - It's injected at the finger end. Since a sticking bow reflects it back
    toward the finger, it also goes straight into the bridge force (in
    reality it also reaches the body through the neck and the string's
    other wave types).
  - Measured during a slow shift: about −20 dB re the note at `Slide Noise`
    1, −23 dB at 0.4 (not linear: the noise also nudges the chaotic bowing).

**String choice** (`String`: Auto / Lowest / Second / Third / Highest). A
chosen string plays every note from its open note up two octaves; others
fall back to Auto. **Keyswitches** (`String Keyswitches`, on): C0 Auto,
C#0 to E0 the strings lowest to highest (C1-E1 before 11.1: the double bass
plays there). They set the `String` parameter (`ctx.setParam`, so the page and host
follow) and don't sound. The kit marks them (`synth.json` `keyswitches`,
API.md §4): they stay on C0–B0 whatever the voice strip's Transpose and
Scale, the page's keyboard tints and names them, and in a multi they'll
reach every voice on the channel. Checked with `LAB_STRING`: G-string notes up to
G5 and D-string notes up to G5 keep clean Helmholtz motion at soft and loud
dynamics, except G5 on the G at p and mf (already so before the loss
shelves). High on the E, G6 at ff and C7 at mf now hold; A6 at ff does not
(nor did it before).

**Vibrato (stopped, bowed strings).** `Vibrato Depth` is peak-to-peak at mf,
scaled 0.6–1.4× by dynamics; the rate is ×0.9–1.1. It ramps in over 350 ms
after `Vibrato Delay`, with ±5% rate and ±15% depth drift per cycle.
Defaults 26 cents after 0.1 s (until the shimmer PR, 16 cents after 0.25 s,
the VSCO player): both recorded players vibrate from the onset, VSCO's at
~11–21 cents and the Philharmonia player's at ~31–36, so the default sits
between them, moderate like the other habits.

**The vibrato's centre wanders (the shimmer PR).** The owner heard a ring in
the synth's vibrato, like beating, that real vibrato doesn't have. A vibrato
around a perfectly fixed centre leaves each partial a steady line at its
centre pitch (the frequency modulation's carrier): the per-cycle rate and
depth drift smear the sidebands but not that line, so it rings against the
moving ones. Measured (`tools/perceptual.py`, ring: the line's level over
the vibrato's smear, partials 2–8): synth 11.7 dB, recordings ~7. Real
players' centres wander: 2.2 cents (std, on a ~0.17 s moving mean) on the
Philharmonia violin, 3.4 on VSCO's, against 0.6 for the synth (the tracker's
noise). Their cycle-to-cycle irregularity disagreed (Philharmonia 3% period,
5% width, like the synth's; VSCO 30%, 46%, partly its narrow vibrato), so it
isn't the consistent difference. Now the centre drifts, an
Ornstein-Uhlenbeck process (τ 0.25 s, 2.5 cents std) scaled with the
vibrato (none on a straight note) [T]: measured 2.7 cents. With the wider
default, ring 8.3 dB.

**Bow wander (tried and left out, the shimmer PR).** A delayed-correction
loop drifting bow speed, contact and force. Letting speed and contact drift
apart made the level sag (an unsteady player); moving them in step shifted
the overtone balance at a steady level, but the owner wasn't convinced either
way: the recordings' sustain variation may have better explanations (the
player's note shaping, vibrato through the body, the room). Not in the synth.

**Tone wander** (`Tone Wander`, `bow.wander`, 0-100%, default 50%; the sustain
PR). The owner: apart from the vibrato a held note has no long-term variety.
Measured with vibrato off against the Good-sounds players (very steady
teachers, close mic; `tools/sustain_wander.py`), main
was 5-15x stiller on every count: level 0.03-0.08 dB (std, 50 ms frames,
quadratic trend removed) against 0.43-0.54, brightness (partials 4-12 re
1-3) 0.03-0.04 against 0.33-0.44, each partial's own level 0.04-0.05
against 0.48-0.70, pitch 0.10-0.14 cents against 0.34-0.85. Now slow
Ornstein-Uhlenbeck drifts, from a random generator of their own (so the
performer's other choices are unchanged), at control rate, ×2 × Tone Wander:
- the bow's speed, shared (sd 9%, τ 1 s): the level;
- its contact point, shared (sd 10%, τ 0.8 s): brightness, but it moves a
  bowed string's pitch (at 0.20 the cello wandered 1.1 cents, its players 0.34);
- the force on each string (sd 5%, τ 0.6 s): little on its own;
- each stopped string's finger (0.3 cents, τ 0.5 s): its own control,
  `Pitch Wander` (`finger.wander`, Left Hand, default 50%; the owner wanted
  it separate). At 0 the fingers hold still; the contact point's drift
  still moves a bowed string's pitch (Tone Wander);
- the player's sway against the mic (azimuth 4°, elevation 2°, τ 2 s): each
  partial moves through the radiation's patterns. The bow alone left the
  partials' own movement at a third of the players'; the close-miked
  recordings move each partial more than their bow explains. Quantised to
  0.05° (the radiation re-evaluates its patterns at most every 16 control
  ticks, `kMicEvery`); none on Library Mic.
At 50%: cello level 0.45 dB (players 0.43), brightness 0.23 (0.33), partials
0.45 (0.48), pitch 0.78 cents (0.34); violin 0.60 (0.54), 0.54 (0.44), 1.00
(0.70), 0.52 (0.85). The cello's level moves more at 1-8 Hz than below 1 Hz
(the players' is about even), from the speed and contact drifts through the
string, not the sway. 0%: the wander adds nothing (the performer's other
random choices are untouched). [T]
- Cost: the contact point, the fingers' pitch and the sway are published 20
  times a second: changed every control tick, they made the strings redo
  their geometry and the radiation its patterns, doubling a held note's
  cost. Now a held violin D4 renders 6% slower than without it.

**Double stops are tuned by ear** (the sustain PR). The owner heard a beat
"too strong and regular" with two notes. Double stops beat 12-18 dB deep at
one rate; vibrato didn't smear it (one hand: both notes move together). Two
causes:
- Thirds and sixths were tuned 70% of the way to pure (Intonation Style
  0.7): a third ~4 cents wide beats ~3 Hz.
- Open fifths (violin D-A, cello C-G and D-A) sat 1.4-5 cents wide: each
  string flattens less in a double stop (less force each) than the open
  allowance assumes, and no finger can correct an open string.
Now the intonation loop (`Instrument::onPeriod`) tunes a double-stopped string
to its partner's measured period (`leaderFor`: an open string leads a stopped
one, else the lower note) at the interval the player means, pure from
Intonation Style 0.5 up (0: as the targets, equal temperament). Two open
strings: the upper settles to the lower (`openPair`), standing in for pegs
tuned by bowing the fifths), ten times slower than a finger (~1 s): pegs are
set, not played. Measured:
every pair within 0.4 cents of pure (thirds −13.6 to −14.0, sixth +13.7,
fifths +1.8 to +2.4 re ET); the beats left are slow phase drift from Tone
Wander's independent strings (the strongest component at the measure's
lowest bin, 0.3 Hz; `tools/double_stop_beats.py`).

The owner then heard a comb-like colour in double stops (masked before by
the beat). Held exactly pure, the partials the two notes share keep a fixed
phase: some add, some partly cancel, a frozen comb. The ear had held the
interval still: it removed the follower finger's own drift, and the open
pair's settle tracked the bow's drift on each string as fast as a finger.
Now the ear aims at pure but leaves each finger's Pitch Wander on top
(`StringTarget::wanderCents`), and an open pair settles over ~1 s. The
interval moves 0.56-1.05 cents (std, stopped pairs) and 0.85-2.53 (open
fifths), where it was frozen to 0.56-1.76 with the cello's shared partials
steady to 1.8-2.4 dB; now they move 3.1-6.5 dB, slowly (the strongest
component 0.3-0.6 Hz; `tools/double_stop_interval.py`).

**Intonation (the player's ear).** Bowing flattens the pitch, by about 10 cents
at mf here. On stopped notes, the time between slip onsets is compared with
the wanted period, and the finger moves to correct it. The correction is
`Intonation` × 1.6% of the error per period, within ±60 cents, and only while
the motion is steadily periodic (±4%). Open strings can't be corrected by
a finger: they carry a fixed bow allowance instead (above).

### Player habits (instrument-research `player_technique_and_responsiveness.md`)

What players measurably do, so a keyboard sounds like a musician without
extra controls. Each one has an amount, on at moderate settings by default.

**`Intonation Style`** (0 equal temperament … 1 expressive, default 0.7;
player doc §3.2). It sets the target that the intonation loop above aims for:
- **Open strings in pure fifths** around A: G −3.9, D −2.0, E +2.0 cents.
- **Stopped notes by fifths from the open strings** (Pythagorean). A fifth is
  1.955 cents wide, so each note's place on the chain of fifths sets its
  tuning. This raises leading tones in the usual keys: C# +7.8 in D, G# +9.8
  in A. Notes matching an open string match it exactly, so it rings in
  sympathy (player doc: the player's tuning cue).
- **Which spelling.** A note's place on the chain depends on the key. The key
  comes from a decaying count of recent pitch classes (~7 notes) against the
  Krumhansl–Kessler major profile. Each note is spelled within 5 fifths flat
  to 6 sharp of the key's centre, so minor-key leading tones are sharps.
- **Double stops and chords pure** against one reference note: an open
  string if the chord has one, else the lowest note at its melodic tuning.
  Major thirds come out 13.7 cents narrow, minor sixths 13.7 wide, fifths
  2 wide.
- **Measured** with Intonation Style 1, vibrato off, against Intonation
  Style 0:
  - D-major scale: E +3, F# +6, G −4, B +4, C# +8 cents.
  - D–F# third: −13; E–C and F#–D sixths: +14.
  - Open strings: at Intonation Style 1, the open D lands at −2 cents (its
    pure-fifth target) since the open-string allowance fix (before: −10).
- **Measured behaviour, not lore:** the player doc's rule that a crescendo
  shouldn't speed up the bow is teaching advice. Demoucron measured bow speed
  rising 10 → 50 cm/s across crescendos (KB §11.5), as the assistant already
  does, so it was not adopted.

**`Vibrato Shaping`** (0 the same on every note … 1 by context, default 0.7;
player doc §3.1, KB ref 65 / P15):
- **Register:** wider higher up, ×(1 + 0.25 per octave above A4), from 0.8×
  to 1.35×.
- **Fast passages:** narrower. If the key came within ~0.12 s of the last
  one, the vibrato is ~30%. It opens up over 0.5 s if the note is held, so a
  long note ending a run gets its full vibrato.
- **Long strokes:** it keeps widening, by 25% over the first 1.5 s.
- **Measured** (5–95% pitch range, Shaping 0 vs 0.7):
  - B4 at 0.5–1 s: 15 vs 13 cents; later: 15 vs 15.
  - B6: 15 vs 18.
  - B4 straight after a run, at 0.2–0.5 s: 7 vs 5; at 0.7–1.3 s: 17 vs 15.
- **Rate:** faster on metrically weak notes, ±4% (below).

**Double stops** put more weight on the lower string: ×1.12 lower, ×0.9
upper (player doc §2.6) [T]. In `instrument_lab chord`, both strings of
D–A, G–D, A–E and E–C slip once per period.

### Meter and tempo

Each note's position comes from the kit (beats are quarter notes; the
transport gives the bar start and time signature). `model/Meter.h` turns it
into a metric strength [T]:

| Position | Strength |
|---|---|
| downbeat | 1 |
| mid-bar strong beat (4/4 beat 3, 12/8) | 0.7 |
| beat (dotted quarter in 6/8, 9/8, 12/8) | 0.5 |
| subdivision (half a beat; a third in compound meters) | 0.25 |
| finer | 0.1 |

Played timing isn't quantised: a note within a tenth of a beat (at most a
third of the grid step), early or late, counts. The meter applies only while a
transport plays (a DAW, or the page's Play), since the kit's clock always
runs. Otherwise these rules are off, and tempo-dependent ones use the time
between keys.

**`Metric Emphasis`** (default 0.5; player doc §4, KTH metric rules) [T]:
- **Velocity:** ×(1 + 0.5 · amount · (strength − 0.4)), so +15% on the
  downbeat and −4% on subdivisions at the default. On repeated eighths in
  4/4: downbeat +1.3 dB, beat 3 +0.6, subdivisions −0.5 dB.
- **Bowing to the meter** (player doc §2), for strokes from the air:
  - a down-bow (frog to tip) on a strong beat (≥ 0.7), or on any beat that
    starts a phrase after a rest of 0.25 s or more;
  - an up-bow on a pickup that starts a phrase (off the beat, after a rest);
  - only if 40% of the bow is left that way. With less, a long note runs
    out of bow and changes mid-note, which sounds like an extra note. The
    first version allowed 20% and re-took pickups to the tip, so each
    downbeat after a pickup rebowed;
  - with 80 ms or more in the air, the bow is re-taken first: to the frog
    for a down-bow, to the middle for a pickup up-bow, so the downbeat after
    it has most of the bow.

  Otherwise notes alternate, unless the bow is nearly at one end. Checked
  with a C++ harness on the performer, replaying 3/4 phrases with pickups:
  - pickups are up-bow from mid-bow;
  - every downbeat is down-bow, with ~60% of the bow;
  - mid-phrase notes alternate;
  - no bow changes mid-note, except in a 3.4 s slurred passage, which
    rebows with Metric Emphasis at 0 too.
  - limit: separate quarters through a 3/4 bar can land the next downbeat on
    an up-bow (the bow is just past the 40% rule). Players hook two up-bows
    or re-take there (`bowing_lab`; docs/PLAN.md "Backlog").
- **Leading tones** rise up to +3 cents more on weak notes (player doc §3.2),
  scaled by `Intonation Style`.
- **Vibrato rate** goes ×(1 + 0.12 · Shaping · (0.5 − strength)): faster on
  weak notes (Timmers & Desain, KB ref 65).

**Bow weight** (player doc §1.4): the hand balances the bow's weight
imperfectly. Force is +6% at the frog and −6% at the tip, plus ±3% per
stroke, so down-bows from the frog start a little heavier [T].

**Spiccato length** follows the note rate (the time between keys): contact
and stroke ×0.7 at 9 notes/s, up to ×1.5 at 3/s [T].

**`Portamento`** (default 0.3; player doc §3.3) [T]:
- Applies to slurred shifts of a third or more, after a slow key gap
  (0.3–0.8 s); notes within the hand's reach never slide.
- Until the left-hand PR it almost never sounded: string choice moved most
  such leaps to another string (it kept a slur on the string only within a
  fifth of the open note), so no shift happened. Now a player who slides
  keeps the string (Gesture layer, string choice). `tools/portamento_glide.py`
  (10 slow slurred leaps; those that cross strings or leave an open string
  don't slide): at 0 every glide 0–12 ms; at 0.3, 46–74 ms on the five that
  shift; at 1, 130–186 ms (before the glide reached the note: 78–116 and
  178–292, the 10–90% span then including the gap before the finger drop).
- The slide is up to ×7 longer at 1: none in fast passages.
- It glides into the note: the new finger takes over part-way (its tap at
  half the slide) and completes the slide, the "Russian" way from underneath,
  instead of the old finger stopping at the intermediary note and the new
  one dropping a third higher (Flesch's B-portamento; Flesch himself slid
  "most of the way"). Quick shifts keep the B-type.
- The bow eases off through it (players slide "with a slight diminuendo"):
  3 dB at the slide's middle, a bell over the slide and 60 ms after, on the
  swell's level law (slower bow, further from the bridge; short shifts
  scaled down below 150 ms). Before, the glide swelled ~5 dB passing a body
  resonance; now ~2.
- The four changes (shape, vibrato pause, diminuendo, gliding in) were A/B'd
  by ear one at a time on violin and cello; each helped, all four together
  best (PR "Portamento").
- A slurred B4→G5 on the A string (a shift), keys 1 s apart: 40 ms at 0,
  106 ms at 0.3, 264 ms at 1. Keys 0.25 s apart: 39 ms at any setting.

## Articulations (KB §11)

`Articulation` (Arco / Martelé / Spiccato / Tremolo / Pizzicato / Harmonics),
also on keyswitches F0–A#0. Martelé, spiccato and tremolo replace the
assistant's bow speed and force with a stroke template from Demoucron's
measured strokes (KB §11.5); the per-string force factors (impedance,
position, body load, trim) still apply on top. Templates set the bow speed
directly (it is already smooth) and turn off the automatic bow change.

- **Martelé.** The bow pinches, still, for 0–60 ms (more when loud) at
  0.8–2.7 N; then a stroke of 0.25–0.33 s whose speed rises to 0.5–1.2 m/s
  (42% of the stroke) and falls to rest, while the force drops to 0.25–0.45 N
  over 0.2 s with the bow's ~13 Hz ripple. At rest the bow damps the string.
  Separate strokes, never slurred. The pinch delays the first sound: ~60 ms
  at soft velocities.
- **Spiccato.** A ~75 ms force bell (rise 45%), a half-sine stroke of 0.14 s
  with peak speed 0.08–0.78 m/s, then the bow is in the air. The bow sits
  further from the bridge (β 0.18 → 0.08 from p to f). Demoucron's peak
  forces (0.5–3 N) are scaled ×0.4 onto this string: at ×1 the notes went
  20–40 cents flat (crushed). At ×0.4 they are within ~15 cents, most within 10.
- **Tremolo.** Near-sinusoidal bow speed at `Tremolo Rate` reversals per
  second (VSCO median 12.2/s, KB §11.2), ±12% rate and ±15% force jitter per
  stroke; down-bows lighter than up-bows (×0.8 / ×1.2).
- **Sautillé** (B0). The bow bounces by itself (Guettler & Askenfelt 1997,
  KB §11.5): its speed is a sine at half the note rate, one note per half
  cycle starting at the reversal, and the force a cosine at the note rate,
  clipped at 0 (briefly in the air), peaking 53° of its cycle after the
  reversal, the phase their simulations found "perfect". The cycle is the
  time between key presses (60–200 ms). At 9 notes/s the notes are within
  ~10 cents and dip 8–12 dB between notes.
- **Pizzicato.** The bow lifts and a force pulse acts at the pluck point
  (β 0.2 ± 0.05, KB §11.2): it rises over 12–24 ms to 0.6–3.6 N (velocity),
  then lets go. The release ramp is 1–2.5 ms but never longer than ~0.35 of
  the period: a ramp as long as the period cancels the fundamental, which
  made open-E plucks 10–20 dB weak and uneven. Force, rise, release and
  point vary per pluck (KB §11.2: identical plucks sound mechanical). Keys
  pressed together strum, 12 ms apart. Open strings sound at pitch (no
  bow-flattening allowance). A quick key-up damps the string with the
  hand; `Finger Off` lifts the finger. Plucked notes peak about as loud as
  an mf bowed note.
  - **Second polarisation (Phase 6).** The pluck's angle (14–46° from the
    bowing plane, random) splits it between the horizontal string and a
    second, vertical one: an unbowed copy of the string on a rigid bridge,
    with 2.5× the decay time, 1.5 cents sharp (slow beating), whose bridge
    force goes straight to the output at the same gain. The horizontal
    polarisation gives its energy to the body quickly; the vertical one rings
    on: the two-stage decay (KB §4, §11.2). Fitted to VSCO-2-CE solo-violin
    pizzicato (forte, A3–A6), comparing the early decay rate, the late one and
    the level 1 s after the pluck. The recordings' tails (~25–35 dB/s on
    almost every note) include the room, so the synth was measured with its
    default room. Mean error, early and late rates in units of 30 dB/s plus
    level in 10 dB: 1.71 with one polarisation, 1.02 now. Open strings
    plucked hard ring for more than 3 s. A damping hand stops both.
- **Harmonics.** A light finger touches the string at 1/k of its vibrating
  length from the nut-side end. In the waveguide the bow–nut segment is split
  at that point by a resistive junction, R = 4·Z0, gliding in over ~10 ms:
  v_t = 2Z(a1 + a2)/(2Z + R), with a1, a2 the incoming waves. It is
  transparent at R = 0. The touch point allows for the nut filter's delay.
  Each note uses a natural harmonic if one exists (an open string's 2nd,
  3rd or 4th partial: touched at 1/2, 1/3, 1/4), else an artificial one: a
  stopped note two octaves, a twelfth or an octave below, touched at 1/4,
  1/3 or 1/2 of the stopped length, lowest position first.
  - **Bowing a harmonic.** The string vibrates in k segments, like a string
    1/k as long. β is divided by √k (until the left-hand PR by k, which put
    the bow as far along the segment as a stopped note's and gave the
    harmonic a stopped note's spectrum), and the force is ×0.3 (octaves and
    twelfths) or ×0.15 (two octaves). With the arco force the motion falls
    back toward the fundamental (D6 on the D string came out a series at
    2.6 × f0); at force ×0.45–0.6 the harmonics were still 10–30 cents flat.
  - **Intonation** aims for k slips per fundamental period.
  - Measured through the synth (open and stopped, A5–B6): within ±5 cents,
    the fundamental 33–65 dB down; B6 still ~15 cents flat. Since the
    left-hand PR (`harmonics_tuning.py`): within ±3 cents, B6 −1.
  - **Timbre (the left-hand PR).** A harmonic sounds purer than a stopped
    note at the same pitch. In the Philharmonia recordings (harmonic vs
    arco-normal at the same pitch, so mics and body cancel) partials 3–6 are
    5–12 dB weaker; the synth's harmonic had the stopped note's spectrum
    (`tools/harmonic_timbre.py`: +0.7 / +5.6 / +9.9 / +6.7 / +12.2 dB at
    partials 2–6). The physical reason is the finger pad (~1 cm, not the
    KB's point): the sounding partial's multiples have their nodes under it
    but not quite at its edges, so higher ones are damped more. Modelled
    that way (an extra loss shelf on the touched string) it stopped the
    light bow a harmonic needs: the notes broke, even with more force. So,
    like the brightness tilt, the output is low-passed instead, outside the
    loop: 2-pole, Q 0.707, at 3 × the sounding pitch, crossfaded in over
    ~20 ms while a bowed string is touched [T]. Now −0.5 / +1.9 / +2.6 /
    −2.1 / −2.0 dB (mean 1.8; 7.0 before).

## Output (KB §12)

**Modelled (default): `model/Radiation.h`.** A bank of body modes driven by
the total bridge force (KB §12.3a):
- 16 per octave from 180 Hz (the cello: 60 Hz; `RadiationShape`) to 1 kHz
  (Q 22), and 48 per octave from 1 to 10 kHz (Q ~80, falling slowly), with a
  little random jitter: 199 modes (the cello 225).
  Until the shimmer PR, 24 per octave at Q ~40 (120 modes). Above 1–2 kHz the
  body's modes overlap and its response is effectively random (KB §5); how
  fast it changes with frequency is set by the modes' bandwidth. At Q 40
  (2.5% wide) a vibrato partial barely changed level, so the synth's
  band-against-band shimmer was a third of the recordings' (below). Q 80 is
  a loss factor of ~1.25%, mid-range for violin plates; the density keeps the
  modes overlapping (~0.9) rather than ringing as separate peaks. Fit sd
  0.57 dB (was 1.09); browser speed unchanged within noise.
- Each is a peak-normalised band-pass. The microphones share the modes and
  mix them with their own residues: the residue toward the mic's direction
  (KB §12.3a: shared poles, direction-specific residues).
- **Low band (below 600 Hz; the cello 300 Hz):** a monopole, the same
  residue in every direction (KB §5.5, §12.1).
- **High band (above 1.2 kHz, blended over 600–1200 Hz; Phase 7a):** each
  mode has a random radiation pattern: real orthonormal spherical harmonics
  up to order ⌈ka⌉ + 1 (violin a = 0.2 m: order 6 at 1.2 kHz, 17 at 4.3
  kHz, 39 at 10 kHz; cello a = 0.4 m, capped at 39 from ~5 kHz) with random
  Gaussian coefficients. It is smooth at 1 kHz and
  changes every few degrees at 8 kHz. On top, the measured overall shape
  (KB §12.1, Pätynen & Lokki) [T]: above 1 kHz (full from 4 kHz) the treble
  beams toward the front, 35° up, at 4.5 dB × (cos angle − 1), and at 2–6.3
  kHz it is up to 3 dB weaker toward the floor. Each pattern has unit mean
  power over the sphere, so the fitted levels are the same in every
  direction on average.
- **The mics (Phase 7a):** a spaced pair of omnis 1.5 m from the violin at
  `Mic Angle` (azimuth in the player's frame: 0 in front, +90° on the
  player's left) and `Mic Elevation` (0 level, 90° overhead), `Stereo Width`
  × 60 cm apart across the mic's view. Each hears the body from a slightly
  different direction, so overlapping modes interfere differently in each
  ear: the response changes from semitone to semitone and differs left and
  right ("directional tone colour"). At the default place (0°, 30°), 1–8 kHz:
  left and right differ by 6.0 dB RMS on average (the earlier random
  per-channel residues: 7.5) and each has 4.6 dB of fine structure per 1/3
  octave (4.6). Below 600 Hz they differ by 1–2 dB at 250–500 Hz (the high
  modes' skirts; the KB has the 500 Hz octave lateral, not omni). Moving the
  mic re-evaluates the patterns (~80k multiply-adds) at most every 16
  control ticks (~5 ms), about 8 µs per tick natively while a knob moves;
  the residues glide. The mic is always far (1.5 m): distance, mic types and
  the near field come in 7b–7d.
- **Directivity** (`radiation_lab directivity`: one omni at 200 directions,
  re the sphere mean): 250 and 500 Hz omni within ±1 dB; 2 kHz front and up
  strongest (back −4.6, below −6.4 dB); 4 kHz front +2, back −3.2, below −3.5;
  8 kHz front-up +6.7, back −7.2 (KB: "strongly forward, only the front
  within −3 dB"; bottom elevations weaker). The directivity index varies by
  4.9 dB from semitone to semitone over 1–4 kHz (KB: 2.2–8.1 dB for the
  violin's class). 1 kHz is random (the KB's diagonal lobes aren't shaped).
- **Positions** (a phrase, band levels re 200–1000 Hz, change from the
  pre-7a output): default within ±1 dB to 8 kHz; overhead −1 to −2 dB at
  2–8 kHz; the player's left +4 at 1–2 kHz, −2 to −3 above; behind −10 dB at
  2–4 kHz, −6 at 4–8; below −3 dB at 2–8 kHz.
- **The player (Phase 7b, KB §12.3d) [T]:** the head and chin (above the
  violin, toward the player's right) and the torso (behind and below) shade
  the treble in their directions: up to 6 and 8 dB above ~1.5 kHz (fading in
  from 700 Hz), over cones of ~40° and ~50°. Toward the head −4.7 to −6 dB at
  2–8 kHz re the sphere mean, toward the torso −12 to −15 (with the
  directivity there); the default place is unchanged (±0.3 dB per band).
- **Distance (Phase 7b, `Mic Distance`, 0.4–10 m; closer behaves as 0.4 m
  until the near field, 7c):** the pair's directions spread or narrow
  (60 cm apart: ±31° at 0.5 m, ±2° at 8 m), and the direct sound falls as
  1/r from the reference 1.5 m (each mic's own distance). The room doesn't,
  so its share grows 6 dB per doubling. The synth then re-gains the total as
  an engineer would: power × (1 + W m²) / (d² + W m²), d the direct gain re
  1.5 m, m the Room mix, W the space's measured wet/direct power at 100%
  (`tools/room_power.py`: Room 0.315, Chamber 0.139, Hall 0.179, Cathedral
  0.195, Plate 0.204). Loudness stays within 0.3 dB from 1.5 to 10 m (Room 20
  or 60%); at 0.5 m +2.4 dB, as the pair sees the violin from ±31°. In the
  Hall at Room 20% the room is ~30 dB under the direct sound at 0.5 m, 21.5
  at 1.5 m, 13 at 4 m, 7 at 8 m; Room 100% at 1.5 m (−7.5 dB) is what a real
  hall of that size gives (critical distance ~3.6 m, KB §12.3e: −7.6 dB).
  No time of flight (8 m would add 23 ms of latency) and no air absorption
  (under 1 dB at 8 kHz below 10 m). The floor reflection is left for later
  (8.5: optional, not done; docs/PLAN.md "Backlog"): for a standing violinist it is minor,
  and the VSCO calibration already contains the recordings' own floor; the
  cello's Iowa recordings are anechoic.
- **The room's feed (Phase 7b, KB §12.3e):** the reverb hears the violin's
  power response (the sphere average), not the mics' view: two more channels
  from the same modes, each mode at its mean level with a random sign
  (decorrelated left and right). Its treble is lower by the directivity
  index: the reverb at Room 100% is 3.6 dB darker at 1–2 kHz, 7.3 at 2–4,
  7.0 at 4–8, 8 at 8–16 kHz than when it was fed the mics' signal. The
  other outputs still feed the room what they play. Cost: the radiation now
  mixes four channels; the browser page went from 9.3× to 8.8× real time.
- **Low cut:** a 6th-order Chebyshev high-pass (0.5 dB ripple) at 245 Hz.
  The violin radiates little below its A0 air mode (~280 Hz) and is weak at
  the open G (KB §12.7): below A0 the air in the f-holes and the plates move
  in antiphase and cancel, like a vented speaker box, so the fall is steep.
  Until the low-notes PR it was a 4th-order Butterworth at 230 Hz. The
  modes' band-pass skirts fall only 6 dB/oct below them, so the modes just
  above A0 leaked into the open-G region (`radiation_lab`: 198 Hz band 10 dB
  over the target re 250 Hz). Against the VSCO notes (aligned on harmonics
  3–8, mean of p and f) the G3 fundamental was +17 dB and A3's +8 dB, which
  with the Helmholtz sawtooth gave an "electronic" low end; now +2.7 and
  +1.7 dB. C4 and E4 are unchanged (C4's fundamental is ~10 dB weaker than
  the recording's: its A0 region differs from the library curve). The
  fundamental re the strongest harmonic at mf: C3 −29 → −59 dB, E3 −17 →
  −40, G3 −12 → −26, A3 0 → −4. Loudness is unchanged (±0.5 dB, C3–E4).

**Force-dependent brightness (the low-notes PR).** A real string brightens
with bow force: more force sharpens the Helmholtz corner (KB §2 "corner
rounding"; §11.5: log centroid rises linearly with log force). The string
here barely does: at fixed v_b and β, 0.4 → 1.6 N on G3 (all Helmholtz)
raises 4–8 and 8–16 kHz by under 3 dB and doesn't move the centroid
(`string_lab tone`) with the low-pass losses. With the loss shelves it does:
×4 force at fixed v_b and β gives +3 / +8 / +8 dB at 2–4 / 4–8 / 8–16 kHz on
G3, +1 / +3 / +9 on A4 (the bow width barely matters). In the instrument,
with the tilt off and since the long-note change (Gesture layer), the p→f
spread is about half the recordings' (+1.3 / +2.9 / +3.4 dB; VSCO +2.5 /
+6.4 / +8.0), so the tilt does the rest at 5 dB per octave of force (it was
8). The
VSCO notes brighten by +3..+15 dB above 4 kHz from p to f; the synth's p was
up to 12 dB too fizzy at 8–16 kHz on low notes (what read as "bow noise",
though its inter-harmonic noise is below the recordings') and its f a little
dull. So the output (after the bridge, outside the loop: bowing is
untouched) is tilted by 5 dB per octave of bow force re mf [T], half on a
first-order shelf at 2.5 kHz and half at 7 kHz, clamped to ±9 dB. The force
is the players' line from `computeTargets`: f ∝ e^(3.62·dynamic) ×
2^(1.5·pressure) × 2^(2.09·contact), so aftertouch and bowing nearer the
bridge brighten too, as the player doc says they should (§1). It is zero at
dynamics 0.557 (mf, the middle of the p/f pair the radiation was fitted
on), so the radiation target still holds (`radiation_target.py` unchanged
within ~1 dB per band), and neutral when not bowing. Measured over G3–E5
(median f − p, 2–4 / 4–8 / 8–16 kHz): +4.0 / +6.4 / +7.4 dB, VSCO +2.5 /
+6.4 / +8.0 (with no tilt and the old long-note rule the synth was 7–8 dB
short above 4 kHz). G3 and
C4 at p remain ~8 dB bright at 8–16 kHz (at about −47 dB re the total).

**Calibration.** At `prepare`, at the default mic place, the residues are
fitted (30 + 10 iterations, ~5 ms; a mode near a null of its pattern toward
the calibration place moves its band slowly, so the detail pass needs 30) so the channels' mean power, smoothed, follows a target curve: 1/12
octave below 1 kHz, 1/3 octave above. A second fit makes a smoothed low band
for `Body Resonance` 0. The gain matches the Library Mic (Smooth) loudness
from 300 Hz to 5 kHz (×1.19).

**The target** (`data/violin/radiation_target.csv`, from
`tools/combine_target.py`):
- **Below 800 Hz:** the CC0 library-mic curve, 1/6-octave smoothed. My
  bridge force is within 1 dB of 1/n there (`tools/force_tilt.py`).
- **Above 800 Hz:** a direct measurement (`tools/radiation_target.py`). Each
  VSCO-2-CE solo-violin "Arco Vib" note (CC0, G3–C7, p and f) is compared
  with the same note rendered through this synth's Pickup output. Real minus
  synth per harmonic, aligned per note on 0.5–3 kHz, median per band,
  1/3-octave smoothed, with −12 dB/oct above 9 kHz.
- **Why not the library curve alone:** it assumes a 1/n bridge force (KB
  §12.7). Above 2 kHz my force falls below 1/n (−5 dB at 4 kHz, −13 at
  6.3 kHz, −22 at 10 kHz). With the library IR, the output came out ~8 dB
  too dark above 5.6 kHz compared with the real notes. Fully undoing the
  roll-off would overshoot, since real forces roll off too; the direct
  comparison measures where the truth lies.

**Re-measured in Phase 6** for the enhanced friction (its string is 2–4 dB
darker above 4.5 kHz): the same pipeline, after which the per-band residual
(`radiation_target.py … - 3`) matches Phase 5's within ~1 dB.

**Re-measured for the loss shelves** (the string is several dB brighter
above 4 kHz; before, the modelled output came out ~7 dB too bright above
6 kHz). Modelled minus real per half-octave band from 350 Hz to 11 kHz:
−2.0, −2.7, +0.6, +2.5, +2.5, +1.6, −2.9, −2.8, −0.6, −2.8 dB.

**String colour** (String Colour, `body.stringColour`, default 100%). The
target above is fitted to all of an instrument's notes at once, as the body
is one; nothing checked each string on its own. Split by string
(`radiation_target.py … - 3 --by-string`: one value per note and octave band,
the median per string, a bootstrap error), each string's residual less the
mean of the strings' ("rel": its own colour apart from the body's) shows the
same thing on every instrument with string-labelled recordings: the real
strings differ more from each other than the synth's. The low strings are
fuller below 1 kHz, the top string leaner there and brighter around 4 kHz.
Two recordings agree for each instrument: the bass's two Iowa instruments
almost exactly (E +3.7 / +3.7 dB at 125 Hz, G −4.2 / −3.3); the violas' two
(C +2.6 / +3.1 at 500 Hz, A +3.3 / +3.4 at 4 kHz); the cello's Iowa and
Good-sounds (G +1.8 / +4.9 at 250 Hz, +3.1 / +3.2 at 500, A +1.8 / +3.0 at
4 kHz). The violin has VSCO (CC0, 3-6 notes per first-position string) and
the Good-sounds violin (measured only): they agree on the G's 4 kHz (+2.9 /
+1.6) and the D's (−1.1 / −3.0).

`tools/string_colour.py` keeps a band only where the two agree in sign, at the
smaller value (on the violin the Good-sounds notes only gate), into
`InstrumentDef::stringColourDb` (octave bands 125 Hz-8 kHz). The instrument
filters each string's force (`Fv`, or `Sv − z0 u`) through its own peaking
filters (an octave wide; only the bands with a correction) before summing
them for the output; the bridge hears them plain, so the bowing is untouched.
The mean |rel| per instrument and recording falls from 0.75-2.32 dB to
0.55-2.08 (violin VSCO 0.75 → 0.55, Good-sounds 2.32 → 2.08; cello 1.28 →
0.83, 1.38 → 1.04; viola 2.23 → 1.25, 1.54 → 0.76; bass 1.51 → 0.59, 1.28 →
0.65). It costs ~3-6% on a scale. At 0% renders are bit-identical to before.
The C and D strings' residuals on the cello disagree between the
recordings, so they are left alone; the shared parts (all strings −1 to −5 dB
at 4 kHz on the cello) are the body's, for its target.

**Body fit** (Body Fit, `body.fit`: VSCO / Good-sounds, default VSCO; the
violin only, `InstrumentDef::altFit`). Every violin output was fitted to one
recording, VSCO's, so whatever is particular to that violin, its mics or its
room is in all of them. The owner heard an artificial overtone on high double
stops (C5+G5, E5+C6) in every output, Library Mic included, and narrow EQ cuts
at 1.57 and 3.9 kHz took it away; a blind rating of eight variants (wanders,
tuning by ear, notes rendered apart, Body Resonance, both Library Mics)
moved nothing. VSCO's library-mic response has narrow features there, steady
in both halves of its fit: at 1/12 octave a +4.6 dB peak at 1.50 kHz beside a
−4.2 dB dip at 1.59 kHz (where C5's 3rd and G5's 2nd partial meet), and at
1/24 octave a +2.4 dB peak at 3.87 kHz (left +5.1) over its third-octave
level. Body Fit's second body is fitted the same ways to MTG's Good-sounds
violin notes instead: only the 141 that MTG released on Freesound as
[Violin single notes](https://freesound.org/people/MTG/packs/20224/) (CC BY
3.0 per sound; each sound's `good-sounds-id` is the dataset's note number,
and the 141 are exactly the good violin notes on the close Neumann U87:
Raquel's 68 references and Laia's 73). The audio is the dataset's copy of the
same takes (Zenodo 4588740); its side-AKG takes and Laia's iPhone pack are
not on Freesound and are not used.
- **Library Mic:** instrument-research `body_response.py` (pitch range
  180-1700 Hz) on those notes. They have almost no vibrato, so only the
  smoothed curve repeats (split-half r 0.79-1.00 per third-octave band,
  0.17-0.51 in the fine detail): the response is kept at 1/12 octave, on
  both channels (one mic: mono, like the cello's), the smooth IR at 1/6
  (`data/violin/violin_goodsounds_*`, `src/ir/ViolinGsIR.h`, `gen_ir.py
  --goodsounds` with gains so both fits play equally loud: within 0.02 dB at
  300 Hz-5 kHz on a G3-G6 scale).
- **Modelled:** `radiation_target.py --goodsounds … violin` (the Pickup
  output vs the close-mic notes) above 800 Hz and that curve below
  (`combine_target.py`, `data/violin/radiation_target_goodsounds.csv`,
  `model/data/ViolinGsRadiation.h`), its own calibration
  (`radiation_lab calib`: "Violin Good-sounds"), the same body seed and
  shape, gain 1.37 (1.5 dB over its Library Mic (Smooth), as VSCO's).
- **What differs:** Good-sounds' violin has no dip near 400 Hz (VSCO −8.9 dB
  re 0.5-2 kHz; Good-sounds +1.4, and Raquel's side mic, measured only,
  agrees: +2.9), is 3-6 dB darker at 4-8 kHz, and has none of VSCO's narrow
  features at 1.5 or 3.9 kHz. Against the Good-sounds notes
  (`radiation_target.py … - 3 body.fit=1`), the Modelled output is within
  ±3 dB in 27 of 34 sixth-octave bands from 198 Hz to 9 kHz; the rest
  (recordings minus synth): 198 Hz +6.6 (six notes), 445 Hz −5.5, 1.26 kHz
  −3.7, 1.59 kHz +4.3, 4.0 kHz +3.8, 5.04 kHz +4.8, 5.66 kHz +3.6. With the
  VSCO body the same notes are up to 15 dB off below 600 Hz.
- Switching the fit resets the newly chosen radiation (it starts from rest);
  an idle Library Mic convolver may replay up to 85 ms of its old tail. At
  VSCO, renders are bit-identical to before. String Colour, the brightness
  tilt and the other instruments are unchanged.

**Result (before the loss shelves):** Modelled minus real, per half-octave band from 350 Hz to
9.5 kHz: −1.4, −2.9, −0.1, +1.1, +0.8 dB (re-measured after the per-string
HF loss in Phase 4). For the Library Mic (Smooth):
+1.6, −0.9, −0.3, +3.0, +8.1 dB.

**Controls** (on the 120 residues, gliding over ~5 ms):
- **`Bridge Hill`** (1.8–3.4 kHz, default 2.6): the radiation is re-shaped
  by the ratio of the hill shape (Q 2.5) at the new centre to the measured
  one, normalised so frequencies well below don't move. At the same time
  the bridge admittance's dense band follows the hill (`Bridge::setHill`),
  so the string's damping moves too. Measured on a scale: 2.0 kHz gives
  −5 to −6 dB above 2.5 kHz; 3.3 kHz gives +5 to +7 dB at 4–6 kHz.
  Below 1.6 kHz it's unchanged (±0.6 dB).
- **`Mute`** (KB §11.2: the mute's mass on the bridge): the hill moves to
  65% and the admittance's dense band drops to 60%. The radiation gets the
  same hill move plus a −5 dB shelf above ~1.5 kHz [T]. Measured: −12 to
  −13 dB above 2.5 kHz, −1.7 dB at 1.6 kHz, lows unchanged. It goes on
  over ~80 ms. With the mute on, notes still sustain: G6, A6 and C7 slip
  once per period (`LAB_MUTE=1 instrument_lab chord`).
- **`Body Resonance`** (0–1): blends the low band (below 1.2 kHz) between
  the measured peaks and dips and the smoothed fit. At 0, the 700 Hz dip
  fills by +8 dB and the 550 Hz region is trimmed: an even instrument.
- **`Stereo Width`:** mid/side on the per-channel gains (0 = mono).
- **Body character** (KB §5.8). Research on Stradivari and other fine
  violins found no single "Strad sound". It did map which response regions
  listeners and players care about, so these are offsets (dB) from the
  measured violin, applied to the radiation modes by frequency. They are
  cheap, glide, and the default is the measured response, bit for bit.
  - `Air Resonance`: A0 (~280 Hz), a bump of σ 0.2 octave. A0 output is the
    one measured correlate of rated quality (KB ref 109).
  - `Nasality`: 0.8–1.5 kHz (centre 1.1 kHz, σ 0.4 octave). Factory
    violins concentrate their energy here; the most pleasant violin in a
    blind Cremona test was weak here (KB ref 114).
  - `Brilliance`: the bridge hill's level, at Bridge Hill's frequency.
  - `Softness`: a cut above ~4 kHz (4th-order shelf). Negative adds air.
  - `Voice`: moves the modes below 3 kHz (fading out by 4.5 kHz) by ±10%,
    shifting F1–F3 together. Tai et al. measured Stradivari formants ~8/6/4%
    above other old Italians (KB ref 112).

  `radiation_lab character` measures them per third-octave band:
  - Air Resonance +9 gives +6 dB at 250 Hz.
  - Nasality +9 gives +7 to +8 dB from 0.8 to 1.3 kHz.
  - Brilliance +9 gives +6 to +9 dB from 2 to 3.2 kHz.
  - Softness 12 gives −6 dB at 4 kHz and about −10 dB above 6 kHz.
  - Voice ±10% moves the bands around 400–800 Hz by 5–7 dB.
  - Boosting a mid region also lifts the band below 200 Hz by up to ~2 dB,
    through the modes' low tails, where the 230 Hz high-pass already cuts.

  The two Cremonese presets are labelled approximations, not claims about any
  instrument (Modern Soloist and Student Factory Violin went in #111; all are on
  the VSCO body) (KB §5.8: ≥3–6 dB or ~6% steps to be audible). On a test
  phrase, against the default:

  | Preset | 200–350 Hz | 350–700 Hz | 0.8–1.5 kHz | 1.5–2.2 kHz | 2.2–3.5 kHz | 3.5–5 kHz | 5–10 kHz |
  |---|---|---|---|---|---|---|---|
  | Cremonese, Dark & Vocal | +3.7 | −1.9 | −2.2 | +1.3 | −1.9 | −3.1 | −2.6 |
  | Cremonese, Bright & Vocal | +2.4 | +0.6 | −2.7 | +3.6 | +2.8 | +0.3 | +0.4 |
  | Modern Soloist | +1.2 | −0.1 | −0.8 | +2.7 | +4.6 | +2.4 | +2.0 |
  | Student Factory Violin | +0.7 | +0.3 | +4.7 | −1.2 | −4.8 | −3.9 | −4.6 |

  The controls act on the Modelled output only: the Library Mic outputs are
  recordings' responses, and Pickup has no body. They change what the body
  radiates, not how it loads the strings; a body whose stronger, less
  damped low modes also change playability (KB §5.8's "character vs ease")
  is left for later.

**Library Mic / Library Mic (Smooth):** the CC0 library-mic IRs by
convolution (resampled from 48 kHz in `prepare`). They have the library's
mics and room baked in, and are ~8 dB darker than the real notes above
5.6 kHz, as above.

**Pickup:** the raw bridge force (an electric violin).

**Vibrato and life.** On a held vibrato B4, harmonics swing 2–7 dB over
each vibrato cycle in both outputs. Most of that is common to both channels:
it comes from the string itself (vibrato against the bridge and the
sympathetic strings). With the measured default vibrato (±8 cents, KB §11.2),
a partial moves less than the high-band modes' bandwidth, so the left/right
differences in the swing depend on where each harmonic falls: some
decorrelate (r ≈ 0.5), many don't. Wider vibrato decorrelates more.

## Tools

```
./build/string_lab tone <string 0-3> <note> <vb> <F> <beta> [classic] [out.wav]
./build/string_lab sweep <string 0-3> <note> <vb> [classic]          # Schelleng map
LAB_FS=192000 LAB_HEAT=2 ./build/string_lab ...                      # rate, heat calibration
./build/instrument_lab detache [legato]                               # gesture-layer trace
./build/instrument_lab hold <note> <seconds> [vel] [out.wav]         # bow changes, dips, attack time
./build/instrument_lab chord <n1> <n2> [n3 n4]                       # per bowed string: force, slip rate
./build/instrument_lab sympathy <note>                               # each string's level, bowing and after
./build/instrument_lab bridge                                        # |Y| of the bridge
python3 tools/calibrate_force.py                                     # Helmholtz window vs the assistant
./build/radiation_lab [sampleRate]                                   # radiation vs target, L/R difference per band
python3 tools/force_tilt.py                                          # bridge force vs 1/n, per 1/3 octave
python3 tools/radiation_target.py <VSCO Arco Vib dir> [render] [csv|-] [mode]   # real vs synth per band
python3 tools/combine_target.py <library csv> <measured csv|-> <out csv> [--from=HZ]  # the radiation target ("-": the library curve alone)
./build/instrument_lab release <note> <1 lift|2 stop|3 finger off> [relVel]   # decay and the pitch left ringing
  env: LAB_HF=1 (measure above 1 kHz), LAB_DYN, LAB_PRESSURE, LAB_COUPLING, LAB_MUTE, LAB_STRING, LAB_CHANGE, LAB_FLOOR,
       LAB_WIDTH, LAB_MINACC, LAB_AVOIDOPEN=1 (the open-string habit; off in the labs), LAB_TRACE=from,to
python3 tools/analyze.py render.wav [out.png] [--fmin 58]            # spectrogram, level, pitch per note (--fmin: the cello)
SM_INSTRUMENT=cello ./build/<any lab> ...                            # the labs on the cello (default: violin)
./build/string_lab guettler <string> <note> <beta> [classic|enhanced]  # attacks from rest (Guettler plane)
  env: LAB_WIDTH=<samples> LAB_SHARE, LAB_HFLOOR LAB_HSPEED LAB_TDROPE (enhanced friction)
./build/radiation_lab character [a0 nasal brilliance softness voice%] # body controls per band
./build/radiation_lab directivity                                  # one omni around the violin: per octave, per semitone
python3 tools/room_power.py [--instrument cello]                    # each Space's wet/direct power (the distance trim)
python3 tools/calibrate_force.py [--instrument cello]               # the assistant's place in each window (stick test, the string forced)
python3 tools/window_map.py [--vb 0.1,0.25]                          # the cello's coupled windows: beta x force, speed pinned
python3 tools/schelleng_check.py                                     # the cello D's window vs Galluzzo's measurement
python3 tools/wolf_check.py                                          # the wolf's six acceptance tests (cello doc §5)
python3 tools/wolf_check.py --simple [--string 1] [--notes 52-56] [--param body.wolf=0.5]   # the wolf as played: beat, rate, regime
python3 tools/partial_q.py --instrument cello --iowa <Iowa pizz wav dir> [--dyn pp,mf,ff]   # the cello's losses
python3 tools/iowa.py <Iowa wav> ...                                 # the notes found in Iowa MIS files
./build/bowing_lab <metric> [bpm num den] < events                   # bow direction per note, mid-note rebows
  instrument_lab env also: LAB_FRICTION=0|1|2, LAB_BOWWIDTH=<m>, LAB_AVARY
python3 tools/scale_check.py [-v]                                     # every note of a retuned scale at the scale's pitch (CI)
python3 tools/open_strings.py | harmonics_tuning.py | intonation_check.py | vibrato_extent.py
python3 tools/pizz_decay.py <VSCO Pizz dir>                          # two-stage decay vs recordings
python3 tools/note_pitch.py <scenario> [wav]                         # pitch per note, peak below
LAB_HF=1 tools/bow_change_gap.sh [note]                              # automatic bow change gap
python3 tools/partial_q.py --data <phil wav>                          # each partial's decay (Q) after a pluck
python3 tools/harmonic_timbre.py --data <phil wav> [render]           # harmonics vs arco, real vs synth
python3 tools/portamento_glide.py [render]                            # glide times at Portamento 0 / 0.3 / 1
python3 tools/brightness_spread.py --vsco <Arco Vib> [render ...]     # f - p colour, recordings vs synth
python3 tools/force_brightness.py [enhanced classic thermal]          # the string alone: brightness vs force
python3 tools/fundamental_strength.py --data <phil wav> [render]      # 1st partial re 2-4, recordings vs synth
./build/key_tests                                                     # every way a note starts and stops (Keys, Performer)
./build/performer_fuzz [n] [doubled]                                  # key handling: keys up -> bow lifts; one key -> one note (SM_INSTRUMENT=cello)
```

What each check should show, and the latest numbers: [EVALUATION.md](EVALUATION.md).

## Known limits (next phases)

- No snap (Bartók) pizz, ricochet, col legno or left-hand pizz yet. The
  vertical polarisation doesn't touch the bridge solve (no sympathy through
  it) and isn't bowed.
- The enhanced friction's constants are tuned here, not the paper's.
- Spiccato is a fixed thrown stroke; sautillé bounces at the key tempo but
  there's no bow-bounce degree of freedom (ricochet, KB §11.1).
- The bridge has one direction (bowing). Pizzicato's vertical polarisation
  is a separate string on a rigid bridge, straight to the output.
- Body controls change the radiated sound only, not how the body loads the
  strings (KB §5.8 "character vs ease": docs/PLAN.md "Backlog").
- Bowing to the meter can land a downbeat on an up-bow after separate notes
  in odd meters (above). Rules that need the next note (crossing lead,
  phrase timing) aren't possible from a live keyboard without latency.
- Browser and native renders diverge on chaotic passages (last-digit maths
  differences grow); CI compares a well-behaved one (docs/EVALUATION.md).
- The highest notes have few samples per slip even at 96 kHz (KB §6.4); they
  slip longer and flatten more (A6: ~30 cents uncorrected).
- Keys far above any instrument's range (MIDI 123-127, reached by
  Transpose or the kit's Echo climbing) made a period of ~9 samples, and
  the bow-string loop ran away at about −3 dBFS and never stopped (found by
  `--check`'s random patches once synthkit added Echo). A string now plays
  no higher than 16 samples a period (`BowedString::kMinPeriod`: 6 kHz,
  about F♯8, at 96 kHz); every note below that renders bit-identically.
- Cost: all four strings run while the bridge moves (two bow points on a
  bowed string; plucked strings add a vertical copy), plus 45 bridge modes
  at 96 kHz and 120 radiation modes at the host rate. The browser renders
  ~7× faster than realtime with the room (~12× without), measured with the
  kit's `bench-web.cjs` on a Release build. Earlier figures here came from an
  unoptimised local build. The radiation's modes are plain arrays and the
  page uses WebAssembly SIMD; the kit's reverb is ~40% of the browser's cost.
- Start-up: in the browser, `prepare` runs when audio starts. The radiation
  fit takes ~4 ms natively; notes in the first ~300 ms after audio starts
  may be missed (mostly the kit's reverb set-up). Calibration was 24 ms
  until it precomputed its matrices, and the kit's browser test then missed
  its first chord.
- The mics are a spaced omni pair placed by Mic Angle, Elevation and
  Distance (7a, 7b). No placement presets (close,
  overhead, room) or near-field sources yet (KB §12.3b–c).
