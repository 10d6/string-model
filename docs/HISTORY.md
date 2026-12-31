# History and lessons

What has been built, PR by PR, what was tried and not kept, and what we
learned. What comes next and the standing decisions are in
[PLAN.md](PLAN.md); how the model works now is [MODEL.md](MODEL.md); how to
measure it, and the last numbers, are in [EVALUATION.md](EVALUATION.md).

Sections here are a record: they say what was true when the PR merged. Where a
later PR changed something, the later entry says so; MODEL.md is the current
truth.

## Timeline

All dates 2026. PR numbers link to `https://github.com/10d6/string-model/pull/N`.

### The violin (Phases 0–7, 22–23 November)

| Phase | PR | What |
|---|---|---|
| 0 | — | Scaffold from the synthkit template, CI, Pages |
| 1 | #1 | One bowed string you can hear: waveguide + thermal friction (+ classic for A/B), torsion, gesture layer with playability assistant, slurs/détaché/bow changes, vibrato, intonation, string choice, library-mic output, room |
| 2 | #2, #3 | Four strings on a shared bridge: modal bridge admittance Y(z) solved exactly with the strings, sympathetic ringing, fingers lifting off unused strings, double stops and rolled chords, force calibration against the coupled instrument, string DC-loss fix (#3 landed #2 on `main`) |
| 3 | #4 | Body and output: stereo modal radiation calibrated against real recordings (CC0), bridge hill, mute, body resonance, width; library-mic and pickup kept |
| 4 | #5 | Gesture polish: release types (lift / stop on string / finger off, or by key-up speed), shifts with finger loss and winding noise, velocity-controlled slide speed, string keyswitches |
| 5 | #6, #7 | Articulations: martelé, spiccato and tremolo from Demoucron's measured strokes, pizzicato (force pulse at the pluck point; strummed chords), natural and artificial harmonics (touch junction), articulation keyswitches. #7 rounded the automatic bow change as in tremolo |
| 6 | #8 | Enhanced thermal friction for attacks (Woodhouse–Galluzzo 2025 structure, now the default), two-point bow width, pizzicato's second polarisation (fitted to recordings), sautillé, radiation re-measured, CPU (radiation as arrays, WebAssembly SIMD), a VST3 milestone build |
| 6a | #9 → #10 | Body character (KB §5.8): Air Resonance, Nasality, Brilliance, Softness, Voice, four body presets. #9 merged into the Phase 6 branch by mistake; #10 brought it to `main` (why PRs never stack: CLAUDE.md) |
| 6b | #11 | Player habits (instrument-research `player_technique_and_responsiveness.md`): Intonation Style (Pythagorean from the open strings, key estimated, double stops pure), Vibrato Shaping, double-stop weighting |
| 6c | #12 | Meter and tempo: Metric Emphasis (accents, bowing to the meter with re-takes), bow weight frog/tip, spiccato length from the note rate, Portamento |
| 6d | #13 | Open strings in tune under the bow (allowance only while bowed); evaluation tools moved into `tools/`; `docs/EVALUATION.md` |
| 6e | #14 | Slurs: the left hand's position (finger changes in 2–3 ms with a tap or pluck; B-type shifts on a minimum-jerk curve), Slur Range; Auto Bow Change off by default; info text for every control |
| 6f | #15 | Low notes: a sharp low cut below A0 (G3's fundamental was 17 dB too strong), brightness that follows bow force (p darker, f brighter) |
| 7a | #16 | Directional body: per-mode radiation patterns (random spherical harmonics + the measured front-up beam), a spaced omni pair placed with Mic Angle and Mic Elevation, the default reproducing the earlier sound |
| 7b | #17 | Mic Distance (1/r direct, the room stays, re-gained), the room fed by the power response, player shadowing. Phase 7c (close mics) was put on hold here, at the owner's choice |

### The violin against the Philharmonia (23–24 November)

| PR | What |
|---|---|
| #18 | `tools/perceptual.py`: the perceptual distance to the Philharmonia violin recordings |
| #19 | The attack swell: bowed notes grow into their level (first fix) |
| #20 | Shimmer: a sharper, denser upper body (48/oct, Q 80); vibrato defaults 26 cents after 0.1 s; the vibrato's centre wanders (no more ring). Bow Wander tried and left out |
| #21 | String losses: decay rates by frequency, not by note (loss shelves fitted to the Philharmonia pizzicato's per-partial Q, `tools/partial_q.py`); everything resting on the string recalibrated |
| #22 | Bow brightness: long notes keep their contact point (Demoucron), so the string's own brightening with force survives; the output tilt does only the rest (8 → 5 dB per octave of force) |
| #23 | Attack rise: the swell's depth and length per dynamic, fitted to the recordings' rise per dynamic |
| #24 | Left hand: open-string notes stopped on the string below so they take vibrato (Avoid Open Strings); Portamento keeps the string so slides happen; harmonics' bow position and timbre |
| #25 | A key arriving twice (a doubled MIDI input) is ignored: it restarted sautillé strokes |
| #26 | Wrap-up before the cello: docs, reference numbers, the measurement scripts as tools, the Phase 8 checklist |

The perceptual distance's first list of faults (on the scale before #67),
and where each went:

1. Soft attacks: the attack swell (#19, #23): 53.4 → 41.6, attack 72 → 47.
2. Shimmer (#20): band against band 0.85 → 1.56 dB (recordings 2.55). The rest
   was put down to the recordings' room, players' larger vibrato and their note
   shaping; Tone Wander (#77) later gave held notes their slow life.
3. Vibrato: 26 cents after 0.1 s, a wandering centre (ring 11.7 → 8.3 dB,
   recordings ~7); open-string notes stopped on the string below (#24).
4. The calibration target: VSCO's mics are ~7 dB brighter above 500 Hz than
   the Philharmonia's; the synth follows VSCO. Body Fit (#81) later added a
   second violin body fitted to Good-sounds.
5. Attack rise (#23): per dynamic within ~15 ms of the recordings except mp
   (174 vs 201 ms) and the note-length effect a keyboard can't know.
6. Weak fundamentals at 400–450 Hz (G4–A4 on the D string): open, PLAN.md
   "Backlog".

### Phase 8: the cello (24–26 November)

| Part | PR | What |
|---|---|---|
| 8.1 | #27 | Plumbing: `InstrumentDef` with the instrument's body shape and hand; both instruments prepared, a real-time-safe Instrument switch (fade, ring-out); per-instrument library-mic IR, radiation shape, body-control centres, room power; a first cello from the KB; labs/tools take the instrument; the violin bit-identical |
| 8.2 | #28 | Strings and the bowing window: losses fitted to the Iowa pizzicato; the stick test (KB §7.3) in `instrument_lab` and `calibrate_force.py`; checks against published cello data; force ∝ Z₀, per-string contact limits, a slower pp bow; the wolf on F3 and a **Wolf Eliminator**; `iowa.py`, `wolf_check.py`, `window_map.py`, `schelleng_check.py` |
| 8.3 | #29 | Body and wolf: the measured cello modes (A0 100, T1 140, the wolf mode 185, 209, 281, 433 Hz; hill 1.35 kHz); per-string mode strengths (a 4×4 bridge solve); the six wolf acceptance tests (five pass) |
| 8.4 | #30 | Pizzicato measured against the Iowa pizzicato; the violin's second-polarisation values kept; a Windows VST3 milestone build |
| 8.5 | #31 | Radiation and output: a solo anechoic library-mic response fitted from the Iowa arco; the target within ±3 dB per half octave 125 Hz–9 kHz; the cellist's torso shade; four cello presets |
| 8.6 | #32 | The cellist's hands and attacks: attacks from the air with twice the note's force; the swell fitted to the Iowa onsets; thumb position |
| — | #33 | Portamento (the owner: "sounds very synthy"): slides speed into the note, the vibrato pauses through a shift, the bow eases off 3 dB, and the portamento glides into the note; A/B'd by ear one change at a time, all four kept |
| — | #34 | Legato on one string (the owner: an artificial attack, too much high end): a landing finger is a touch that firms up over 25 ms. Ruled out by measurement or by ear: a high-frequency burst, rough slipping, the tap, a dip at the change, velocity within slurs, the bow's place; a 30 ms pitch glide also cured it but swept on leaps |
| — | #35 | The cello's attacks and sustains measured by register (`tools/attack_sustain.py`): the attack opens like a filter, too clean; the held tone too clean; the C string's fundamental strong and its stopped notes flat. No change to the sound |
| — | #36 | Recorded onsets (Bow Catch): bigcat's onsets (CC0), notes taken out, as bridge force; the C string's treble 141 → 56 ms late; the cello's swell shallower |
| — | #37 | The C string: stopped notes in tune (+8.5 cents while bowed) and its fundamentals 6 dB lower below 85 Hz |
| — | #38 | The held tone's noise (Bow Noise): the measured missing part (125 Hz–2 kHz) as octave-band noise in bursts at each slip; against Iowa and bigcat −10.3 → −0.1 dB median |

8.7 (evaluation and wrap-up) was never a PR of its own: its parts landed in
#35–#38 and later measurement PRs.

### Keys, multis and the viola (27 November – 3 December)

| Part | PR | What |
|---|---|---|
| — | #39 | Keys: one route for every key event (`model/Keys.h`), full key tests; a re-pressed held key ends its earlier press (the lost note-off); plugin builds on for every PR from here; CI on Node 24 |
| — | #40 | The key check quiet by default (a status line in the Model panel); a strict build that aborts on any break, for CI's stress test |
| — | #41 | Sul ponticello: glassy multiple slipping (too little force near the bridge) instead of crunchy pressed Helmholtz; `tools/ponticello.py` |
| — | #42 | *Not merged* (the owner decided against it): Polyphony pared back, a string per note, with chords, meter and seven controls removed. Polyphony came back later as an option that removes nothing (#89) |
| — | #43 | synthkit sync (5c5ffd5 → 195ed02), multis off, renders bit-identical; the voice strip replaces the Output panel; preset categories |
| 9 M1 | #44 | synthkit to 40e6ea3: the kit's keyswitches, the key check's findings in the kit's report |
| 9 M2 | #45 | A silent instrument sleeps |
| 9 M3 | #46 | Multis on: zone gain, zones, the key check per voice |
| 9 M4 | #47 | The shared room: voices play into the multi's bus |
| 9 M5 | #48 | Players: several players of one instrument, not copies |
| 10.1 | #49 | Plumbing and a first viola from the research; the violin and cello bit-identical |
| 10.2 | #50 | Strings and the bowing window: losses fitted to both Iowa violas' pizzicato; the playability assistant calibrated; the C's bow speed capped (`vbMax`) |
| 10.3 | #51 | Body and wolf: a mild wolf (the C's F4 won't speak cleanly at ff), cured by the Wolf Eliminator |
| 10.4 | #52 | Radiation and output: the target from the Iowa 2012 arco, every half octave 250 Hz–8 kHz within ±2.3 dB; Small & Bright and Large & Dark presets |
| 10.5 | #53 | Pizzicato: a longer, weaker second polarisation (4× T60, 0.3): two-stage score 1.50 → 0.92 |
| 10.6 | #54 | The violist's playing: a deeper loud swell, bow noise fitted to both Iowa violas, tremolo 10.3/s, the String Trio multi; evaluated against the Philharmonia viola |
| — | #55 | synthkit to cbf4d1b: the browser test's first chord may take 1.5 s (was 500 ms, which failed on GitHub's runners and blocked the Pages publish) |
| — | #56 | `perceptual.py` takes the viola and cello, by register |

### The bass (3–8 December)

| Part | PR | What |
|---|---|---|
| 10.7 | #57 | The viola's bridge fitted to a measured admittance (Maestre et al. 2013; 2.6 dB rms); `admittance_lab` |
| — | #58 | The Phase 11 plan |
| 11.1 | #59 | Plumbing and a first bass: keyswitches to C0–B0 (every instrument); `Bass.h`; fourths (`stayReach`), `lowestHz`; library-mic IR extended below 55 Hz; the violin, cello and viola bit-identical |
| 11.2 | #60 | Strings and the bowing window: losses within ~20% per band; the E and A capped to slow bows near the bridge; `dynamic_range.py`; a loss-shelf NaN crash found by `performer_fuzz` |
| 11.3 | #61 | Body and wolf: eight modes at low mobilities; no wolf by default; the "Double Bass, Wolfy" preset |
| 11.4 | #62 | Radiation and output: the brightness tilt per instrument (`tiltDb`; the bass 1 dB); the target within ±2 dB per half octave; the low cut at 53 Hz; the bassist's back shade |
| 11.5 | #63 | Pizzicato: the vertical polarisation's treble and finger loss as controls; open strings ring on; stopped notes' late stage matches at every pitch |
| 11.6 | #64 | The bassist's hands and attacks: Simandl shifts; vibrato 5.2 Hz / 19 cents and tremolo 10/s in the presets; the swell fitted to the Krutz runs; bow noise from both Iowa basses |
| 11.6b | #65 | C1–A1 rattle: the radiation's shared residue (`smoothShare` 0.4 → 0.1) made each slip a treble click; `tools/treble_crest.py` |
| — | #66 | A blind listening test (MUSHRA-style, Philharmonia, all four instruments) for the perceptual terms; `tools/earmodel.py` |
| — | #67 | The perceptual score measures the attack against the held note (the viola's attack read 435%); every instrument re-baselined |
| — | #68 | The bass's release and attack against the fittable recordings: the "release boom" was the Philharmonia's faded tails; the Philharmonia bassist is the outlier among four basses. No change to the sound |
| 10.8 | #69 | The viola's recorded onsets from the Iowa violas; the swell by register; perceptual score 36.4 → 33.8 |
| — | #70 | Bass: no more period-doubled attacks on the E and A (Rosin Noise per string, `rosinScale`; the contact limits refitted) |
| — | #71 | Cello: no more click-per-period treble (`smoothShare` 0.1, as the bass) |
| — | #72 | `tools/take_quality.py`: screen the recordings for unsteady takes; refits from the steady takes changed nothing audible |
| — | #73 | Bass: the E gets a window at a fast bow (the slip drop's floor), and the bass plays its own dynamics |

11.7 (the bass's evaluation and wrap-up) was never a PR of its own: the
measurements landed in #64–#73. The C extension and a milestone plugin build
remain (PLAN.md "Open questions").

### Sound and speed (8–20 December)

| PR | What |
|---|---|
| #74 | *Not merged* (the owner: not needed): the violin's recorded onsets from Good-sounds. Inaudible at the level that measured right, too scratchy at the level that matched 40–120 ms in |
| #75 | Cello: a brighter middle (less 100–450 Hz) and quicker attacks, against the Good-sounds cellists |
| #76 | Release Ring: how freely the strings ring after the bow lifts |
| #77 | Tone Wander (held notes' slow life, fitted to the Good-sounds players with vibrato off); double stops tuned by ear |
| #78 | *Not merged*, dropped by the owner (21 December): String Paths, each string its own path to the two ears so double stops don't phase in both ears at once |
| #79 | String Colour: each string's colour fitted to its own recordings |
| #80 | synthkit to 8061b44: spectrum analyser and EQ; keys above every range no longer run away (`BowedString::kMinPeriod`) |
| #81 | Body Fit: a second violin body fitted to the Good-sounds violin notes (CC BY 3.0) |
| #82 | Speed: the body's and bridge's modes run four at a time (`model/Simd.h`), bit-identical; Release by default; 1.3–1.6× faster |
| #83 | Open strings: an unbowed string runs as one merged filter; an open string's junctions hold still; not bit-identical (`-DSM_NO_MERGE=ON` for A/B) |
| #84 | Bow noise through the string: a comb at the note's pitch (0.85, chosen by ear), cello, viola and bass |
| #85 | The violin's bow noise, fitted to the Good-sounds violin notes |
| #86 | synthkit to 81ef731 (convolver 2× faster: renders differ by rounding only); linked controls for multis |
| #87 | synthkit to 8a21ddd: Counter Melody, full-width single voice; bit-identical |
| #88 | Auto Bow Change and Long-Note Bow Speed removed (Tone Wander gives held notes their life); the long-note cap kept |
| #89 | Polyphony: Solo / Poly, a player per key (Solo bit-identical) |
| #90 | Poly: released players sleep sooner, lighter start-up; a bow-noise buffer fix |
| #91 | Poly Load: a bit-identical speed-up, and an optional Light mode |

### Phase 12: sul ponticello (20–21 December)

| Part | PR | What |
|---|---|---|
| 12.1 | #92 | Measure: `ponticello.py --poppy / --goodsounds`, `mdw_window.py` (the model's string at every robot-measured point); no sound changes |
| 12.2 | #93 | Ponticello Style (Ordinario / Glassy); the speed trade; a livelier sul tasto |
| 12.3 | #94 | Glassy unsteadiness: the player's noise as a fast force wobble near the bridge (violin, viola) |
| 12.4 | #95 | The friction fitted to the mdw robot-bowed string (`heatScale`, `moveScale`, `hFloor`); everything resting on it refitted |
| 12.5 | #96 | Bow Tilt |
| 12.6 | #97 | The viola and bass, presets, the KB write-back |

### Phase 13: the robot's other measurements (21 December)

| Part | PR | What |
|---|---|---|
| — | #98 | The Phase 13 plan |
| 13.1 | #99 | The steady string against the robot (`mdw_steady.py`): flattening, brightness, noise; no change to the sound |
| 13.1b | #100 | Flattening that follows the force: Pressure moves an open string's pitch as the real string's does (`flatExcess`) |
| 13.2–13.3 | #101 | Attacks from rest against the robot (`mdw_guettler.py`, `mdw_attack.py`): the model's attacks are too easy. No change to the sound |
| 13.2b | #103 | 12.4 made the attacks too easy (the knobs against both measures); by ear, today's, the old and a compromise friction alike but for the cello's open C, where today's won: 12.4 kept, the string left as it is. No change to the sound |

### Modulation (21 December)

| PR | What |
|---|---|
| #104 | The kit's mod matrix (12 routes, 3 LFOs, 2 shapes), with per-note sources handed from the silent voices to the instrument; the mod wheel becomes a route. Bit-identical without routes |
| #105 | Tape Violins: a Mellotron-like multi and its preset, made with the matrix (tape that runs out, wow and flutter shared by every key) |
| #106 | The kit's arpeggiator and sequencer, heard by the instrument through `ctx.events()` (synthkit #83; synthkit to 1e080f5, which also brings Record); five presets. Off, bit-identical |
| #107 | Output stage speed: the decimator and mic patterns summed eight at a time, String Colour's four strings side by side; 5-21% less CPU natively. Output rounding differs (about -96 dB), the strings' motion doesn't |
| #108 | Retuned scales at their exact pitch on every instrument, the open strings left in their own tuning (synthkit #84-#91; synthkit to ed690ad, which also brings automation curves and fixes the sequencer's Latch); the sequencer's Key Sound and curves on the bend wheel. With no retuned scale, bit-identical |
| #109 | An EQ for each instrument, between its body and the mics (the kit's `dsp::Eq`): high-pass, low-pass, three bells, on every Output and in the room; off by default, bit-identical |
| #110 | Thirteen controls behind their panels' Advanced switches (the owner's list, PLAN.md "Decisions"); Intonation and Intonation Style can be linked across a multi's voices. The sound is unchanged |
| #111 | Presets cut from 35 to 18: Arco, Pizzicato, Spiccato and Tremolo for each instrument, and the two Cremoneses. New defaults (PLAN.md "Decisions"); the factory multis in Poly Light. Tests and tools play the old defaults from `tests/patches/reference.json`, bit-identical |
| #112 | Pizzicato went silent after about 8 minutes with the synth open, until Stop all sound: the performer's clock was a float, which stops counting samples at 512 s. Now a double. It also stopped chord rolls and Stop on String's lift, and ran fast or slow from about 2 minutes. The sound of a fresh synth is the same but for chaotic differences in bits |
| #113 | Zones by note in multis (synthkit to a6bda03): a voice plays the highest key, the lowest or the rest. New multi, Voiced Trio; a note that moved to another voice no longer stays in an arpeggio the pedal holds. Existing renders bit-identical |
| #114 | Lighter strings: String Rate (Half: the strings at 48 kHz, 21-31% less CPU) and Sympathetic Ringing (off: 4-16% less), in the Instrument panel and linked in multis; silent players skip the tick nothing reads (3-5% in Poly and multis). Defaults bit-identical |
| #115 | synthkit to c19fd70, with the last of String Model's proposals. The sustain pedal no longer holds the Voiced Trio's outer voices; the scale and the bend curves come from the kit instead of workarounds. The key check's widget no longer leaves out locked scales (it had no need to). Existing renders bit-identical |
| #116 | Less memory: 192 → 44 MB in the page for one voice, 126 for eight, and the engine ready in ~170 ms instead of ~245. Most of it is synthkit to 00cd786 (a multi prepares a voice only when a layout uses it); here, the radiation's copies share their patterns and a voice's four instruments take turns with two sets of strings' memory (MODEL.md "Voices", Memory). Renders bit-identical |

## Phase notes

The findings and decisions behind the bigger phases. The current behaviour is
in MODEL.md; the decisions still in force are collected in PLAN.md
"Decisions".

### Phase 8: the cello

**Recordings.** VSCO-2-CE has no solo cello, only a section: a poor
reference for losses, vibrato or brightness. The solo sources became the
Iowa MIS cello (fitting), the owner's Philharmonia cello (measuring only),
the bigcat cello (CC0, onsets) and later Good-sounds (EVALUATION.md "The
recordings"). The mdw Vienna datasets were on hold at the owner's request
(licence) during Phase 8, so its checks used published numbers; they were
cleared in Phase 12.

**8.2 Strings and the bowing window.**
- Losses fitted to the Iowa pizzicato (1,400 partials).
- The stick test (stick fraction, slips per period, jitter; KB §7.3) became
  the regime test. A periodicity test of the output (`playability.py`,
  removed) had passed notes that slipped an extra time every few periods.
- Against Galluzzo's D window: the model's centre within 6%, 2.4× too narrow.
  The measured cello rosin (μs 0.65) put the window far too high in this
  friction model, so the cello kept the violin's rosin.
- Force ∝ Z₀ (Beigi & Conneely's F_min ~ Z¹). The contact point stays between
  per-string limits from the coupled windows. A first law (compressed toward
  the bridge) sent the C's ff the wrong way.
- Dynamic range vs the Iowa arco: D/A/G within ~3 dB; the C 4 dB vs 13, the
  model's main cello limit (its narrow windows).

**8.3 Body and wolf.**
- The cello doc's dense band from ~400 Hz made the open strings' partials at
  500 Hz–1 kHz decay twice as fast as the Iowa pizzicato's, so the band starts
  at 800 Hz.
- Per-string strengths (`Bridge::solveWeighted`), checked against the scalar
  solve with unit weights (−111 dB).
- The wolf passes five of six acceptance tests; the worst note does not rise
  as the bow nears the bridge (test 3). Pinned from the first sample the wolf
  note locks into multiple slipping; after the performer's attack it beats at
  5–6 Hz (measured 4–14).
- The assistant's body-force term pressed 2.8× harder on the wolf note and hid
  the G string's wolf. At half the sensitivity the G wolfs at mf and the C at
  every dynamic, and the calibration improved.
- Not done: tailpiece modes (cello doc §3.3).

**8.4 Pizzicato.** With the violin's second polarisation the cello scored
0.69 against the Iowa pizzicato: the first stage slower than the recordings'
(−42 vs −68 dB/s), the second faster (−22 vs −15). A weaker, longer second
polarisation fitted the stages better (0.64) but pulled the per-partial decays
off (1–2 kHz Q 181 vs 293): the loss fit leans on the second polarisation.
Kept. The Iowa pp notes barely decay (noise floor): fitted to mf/ff only.

**8.5 Radiation.** A solo anechoic library-mic response from the Iowa arco
(`body_response.py` on all 24 runs, split-half r 0.86), the upper band
measured with `radiation_target.py --iowa`, the low band corrected by the
output's own residual. Not reached: the 500 Hz octave leans down rather than
forward (one mode's lobe); the maximum directivity's spread across notes is
3.7–5 dB (cello class 1.2–3.2; more smoothing narrows the stereo). Not done:
the stage floor through the endpin (§3.4).

**8.6 Hands and attacks.** Attacks land with twice the note's force,
settling over 50 ms, ±20% per note (Galluzzo's ~4× the sustaining minimum):
median 21 → 13 periods, within 10 periods 3 → 83 of 240. Not done, on purpose:
slow-start stiction (the performer never starts that slowly), a cello vibrato
rate (the literature's rates are the violin's), bow mass (nowhere in the
model), cello bounce strokes (the templates have no gravity to lose),
Intonation Style tables (the logic is generic). The joint refit of losses,
second polarisation and pluck was tried: the second stage then matched (−14 vs
−15 dB/s) but the first stayed too slow (−47 to −51 vs −68) and the Q bands
moved off; a faster first stage needs more low-frequency damping at the
bridge, which would redo the bowing calibration. Kept as it was.

**After 8.6** (the owner: soft attacks, the top and bottom's sustains):
measured first (#35), then a full-band onset under the swell (recorded onsets,
#36), held-tone noise by string and dynamic (#38; Rosin Noise was the wrong
shape), the C string's fundamentals and stopped pitch (#37).

### Phase 9: several players (multis)

Planned in `docs/PLAN-multi.md` (folded into this section in December 2026;
its synthkit side is `docs/SYNTHKIT-PROPOSALS.md`).

**The owner's decisions** (still in force, PLAN.md "Decisions"): keyswitches
routed by the kit; zone fades are plain volume, not dynamics; one shared room
by default with a room per voice as an option (the kit's **Own**); telling two
players of one instrument apart is String Model's job, with a parameter (the
kit won't tell a part its index); a small section is three violins.

**Measured before turning multis on** (synthkit 40e6ea3, a 22 s passage of a
64-note scale with every part playing every note; workspace core, ratios
matter more than absolutes):

| Native render | Speed (× real time) |
|---|---|
| 1 part | 8–10× |
| 2 parts (violin, cello) | 5.1× |
| 4 parts (3 violins, cello) | 2.2–2.5× |
| 4 parts, 1 playing, 3 idle | 2.9× |
| 4 parts, room off | 3.1× |
| 4 parts, 1 playing, 3 idle, room off | 4.1× |
| 8 parts | 1.3× |

Each part costs the same; an idle part cost ~60–65% of a playing one (hence
M2, sleep); the room is ~20% of a part (hence M4, the shared bus). Memory 32 MB
single, 106 MB as a multi. `--check` with multis on: one part equals the
engine sample for sample for every preset. MODEL.md "Sleep" has the cost
after M2.

**The PRs.** M1 (#44) synced the kit and used its keyswitches and report;
non-ASCII in `synth.json` broke the build, worked around with `\u00e9`
escapes (fixed in the kit, S9). M2 (#45) sleep. M3 (#46) zone gain, zones, the
key check per voice. M4 (#47) the shared room, calibrated so its default is as
wet as a voice's own Room 20%. M5 (#48) Players 1–8 with Timing Spread, Tuning
Spread, Vibrato and Habit Variation; a slightly different body per player
waits, since layers 1–3 already decorrelate them. M6 (factory multis) stopped at
Duo, Octaves (both in M3) and String Trio (10.6): the owner wants no more for
now (21 December), so the planned small section, quartet by channel, quintet
and cello-and-bass octaves are not coming. Phase 9 is closed.

### Phase 10: the viola

**Start from the violin, not the cello**: the viola's A, D and G sit at the
violin's impedances; only the C (0.50 kg/s) goes beyond them. Fitted to the
two Iowa violas (they differ by ~5 dB RMS below 1 kHz: the 2012 one is the
target, the gap the spread a preset may cover); measured against the
Philharmonia viola.

**Decisions.** No body-size control: Voice (±10%) already moves every body
resonance below 3 kHz together, and the small and large bodies are presets
built on it (Voice moves the radiation, not the bridge's modes, so the wolf
stays put). The wolf on by default, as on the cello. "Viola" appended as the
Instrument switch's third choice.

**What stayed open after 10.8.** With the measured admittance (10.7) the
viola has no wolf to speak of (its strings are light): a wolfy viola would be a
second body. Pizzicato's envelope against the per-partial decay, as on the
cello. From C5 up the perceptual scores climbed (68.5, 87.9 before #67) with
the sustain's treble 10–13 dB short; 10.8 took the attacks to within ~1–5 dB
from G3 to B5, the C string still ~10 dB clean at pp. From G3 up the
fundamentals are 2–8 dB stronger than the Philharmonia viola's, and the low
strings 3–7 dB louder than the A against one Iowa viola (not the other): the
references disagree; the radiation follows the 2012 viola. The sympathetic-dip
check (viola doc §10.4) needs a lab that damps individual open strings.

### Phase 11: the double bass

**Start from the cello**: the bass G (1.47 kg/s) is about the cello C. The
body is far too small for the tuning (A0 67 Hz, T1 92–101 Hz above the open E
and A), so E1–G1 are heard through partials 2–4: the bass's sound, not
something to equalise away. No measured admittance or modal masses: the masses
came from the pizzicato's excess loss. The violin's rosin kept.

**Decisions.** Sounding pitch, keyswitches at C0–B0 for every instrument (MIDI
from a score is at sounding pitch; not a per-part range in the kit). No wolf
by default (the measured basses have none); a wolfy body as a preset. "Double
Bass" appended as the fourth choice. Four strings: the C extension waits.

**Found on the way.** The friction had never run at bass forces: its window
was sane but narrow on the E (11.1). The full Rosin Noise shrank the E's
window to nothing at players' contact points, and the contact limits had been
fitted to that shrunken window (#70). The slip drop's floor was a guess, and
the E needed a fast bow's window (#73). Askenfelt's/Bissinger's held A0 Q and
C1/N modes were tried for the pizzicato and not kept (11.5). No fuller-low-end
preset: no control reaches the low cut (11.4).

### After the four instruments: Good-sounds, sustain, Poly

- **Good-sounds** (MTG): the owner prefers its players to Iowa's. Only the
  notes MTG released on Freesound (CC BY 3.0) are fitted. The cello's middle
  register and attacks (#75), the violin's second body (#81) and bow noise
  (#85) came from it; the violin's recorded onsets from it were tried and
  dropped (#74).
- **Sustain**: Tone Wander (#77) replaced the need for automatic bow changes,
  which were removed (#88). The bow noise now passes through a comb at the
  note's pitch (#84): it sounded like breath over a tube when added straight
  to the bridge force.
- **Poly** (#89–#91): every key its own player (whole instruments, up to four),
  Solo untouched and bit-identical. #42's approach, which replaced the solo
  player, had been declined.

### Phase 12: sul ponticello

Companion research: instrument-research `docs/bowed_strings/sul_ponticello.md`
("pont doc"). "Sul ponticello" is two sounds: Helmholtz motion near the bridge
inside the narrowed window (louder, nearly the same colour) and the glassy
multiple slipping below its floor (the fundamental collapses).

**12.1's baseline** (EVALUATION.md "Sul ponticello"): the cello at contact
0.85 made the glassy kind at every dynamic, 1–3 dB quieter than middle at mf/f
where the Good-sounds cellist was +3 to +4 dB. Against Poppy Crum's violin at
pp the level and centroid were close, the fundamental twice as deep, and the
harmonic-to-noise ratio −4.7 dB against −11.7. Sul tasto was 8 dB quieter than
middle (the cellist 2–5). The model's floor near the bridge was 2.5× the
robot string's at 5 cm/s, right at 10 and 0.7× at 20: it hardly followed bow
speed.

**12.2** The owner chose a Ponticello Style control (A) over letting the
dynamic choose (B, which loses a loud glassy sound that scores ask for).
**12.3** Run as the synth runs it, the string's glassy noise was already
within 2 dB of the robot's, so three contact points could buy at most that;
the gap was the player's (Poppy Crum's violinist added +6 to +9 dB of noise
between harmonics), given as a fast force wobble (violin, viola; the cellist's
collapse was clean). **12.4** The full refit (the owner's choice): the same
regime as the robot 75–76% of the time (was 61–69%), the floor rising with
speed ×1.66 / ×3.5 (robot ×2.5 / ×6.5). **12.5** Bow Tilt: its brilliance is
an output shelf, since the ribbon is below the waveguide's resolution.
**12.6** Ordinario's open strings retuned near the bridge; the viola's glassy
depth 0.7; presets; the write-back to the pont doc.

**Decisions:** the control is a parameter (A); Bow Tilt yes; the mdw Vienna
data cleared (CC BY 4.0, fitted parameters may ship with credit; raw archives
outside the repo).

### Phase 13: what the robot still offers

**What's saved** in instrument-research `data/mdw_bowed_responses/`: 6,000
points of part 1, type A (β, speed, force, regime, level, harmonic-to-noise,
centroid, partials 1–30, `f0_precise`), each a steady 0.4 s window. Not saved:
the takes themselves (attack, nut force, the bow over time), which need the
archive again (14 GB, ~1 h).

**13.1** (#99; EVALUATION.md "The steady string against the robot"):
- Flattening: the string's cents per newton hardly depend on β (−4 to −7 at
  5 cm/s, −1 to −4 at 10) while the model's grow with β: 2–6× the string's at
  the synth's points. Held notes are in tune (the fitted constants cancel it
  per dynamic); the pitch moved about twice too far with force within a note.
- Brightness: the same colour, half the string's brightening with force
  (partials 11–30: +0.9 vs +1.7 dB per doubling), as MODEL.md assumed; the
  output tilt stays.
- Noise within a few dB at β 0.04–0.1: nothing to change.
- The glassy level is −5.4 dB re Helmholtz (robot −9), not +0.2: 12.1–12.4 had
  read it off WAVs normalised per stroke (`LAB_RAW=1` now).

**13.1b** (#100; the owner chose A, of A refit the pitch from the force, B
refit the friction for flattening too, C leave it): only open strings at slow
bows flattened far more than the real string, so only open strings get
`flatExcess`, on Pressure's share of the force. Swells were already held in
tune by the allowance fitted per dynamic, as players do.

**13.2–13.3** (#101; EVALUATION.md "Attacks from rest against the robot"):
part 1's ramps vary (30 ms to over 2 s), and mdw's purpose-made Guettler set
(Zenodo 13374477) was measured too; the robot's side reproduces the paper's
mean attack time (9.4 vs 10.3 periods). The model's attacks are too easy: 46%
of the grid against 25%, in 2.5 periods against 9.4; in the Schelleng sweep's
starts it settles 4 periods sooner. Enhanced Thermal's h(u) was picked for
attack quality before there were measured attacks. Counting slips from the
bridge and nut forces didn't beat the spectral labels (43% at the nut, 73% at
the bridge), so the labels stay. 13.2b, what to do about it, is the owner's
choice (PLAN.md "Open questions").

**13.2b, first step** (EVALUATION.md "The friction's knobs against both measures"): the friction's
knobs, swept against the Guettler set and the window together, show one trade: before 12.4 the attacks
matched the robot (28% of the grid against 24%); 12.4's slow-bow window is what made them easy, and no
setting of these knobs gets both. Whether the ear prefers today's window or the old attacks is the
listening test's question ("Attacks and sustains by ear"), with a compromise (floor 0.4, heat ×2) as a
third version.

**13.2b, decided** (the owner, 21 December 2026; option C): the listening test (10 trials, attack and
sustain rated apart) found the three alike, except the cello C2 f, where today's was rated 66 / 75
against 52–53 for the others. The friction stays as 12.4 fitted it; the robot's attack finding stays on
record as a known gap that isn't heard in played notes. The test build (`SM_FRICTION_CANDIDATE`) and the
page's attack/sustain ratings stay for a later check.

## Tried and not kept

One list, so a later session doesn't try them again without a new reason.

| What | Where | Why not |
|---|---|---|
| Bow Wander (a drifting bow under the player's corrections) | #20 | matched the recordings' level wobble and the score, but the owner heard an unsteady player; at a steady level, not convincing |
| A periodicity test for the bowing regime (`playability.py`) | 8.2 | passed notes that slipped an extra time every few periods; the stick test replaced it |
| The measured cello rosin (μs 0.65) | 8.2, 10.2, 11.1 | puts this friction model's window far too high; every instrument keeps the violin's rosin |
| A dense band of modes from ~400 Hz on the cello | 8.3 | open strings' partials decayed twice as fast as the recordings'; the band starts at 800 Hz |
| A weaker, longer second polarisation on the cello; the joint refit with losses and pluck | 8.4, 8.6 | fits the two stages but pulls the per-partial Q off; a faster first stage needs more bridge damping and a new bowing calibration |
| A 30 ms pitch glide for legato on one string; a high-frequency burst, rough slipping, the tap, a dip, velocity within slurs | #34 | the glide swept on leaps; the others measured or sounded wrong; a soft-landing finger kept |
| Polyphony that replaces the solo player (#42) | #42 | declined by the owner; Poly as an option (#89) instead |
| A shallower pp swell on the bass | #68 | helped one bass, pushed another 1–5 dB too loud and made pp starts scratchier |
| Askenfelt's/Bissinger's held A0 Q, C1/N modes for the bass pizzicato | 11.5 | not kept (no better fit) |
| The violin's recorded onsets (Good-sounds) | #74 | inaudible at the level that measured right, too scratchy at the level that matched later |
| String Paths (each string its own path to the ears) | #78 | closed unmerged; the owner dropped it (21 December) |
| A later onset detection in the perceptual score | #67 | agreed with the owner's ratings less (59–65% of pairs) |
| Counting slips from the nut force | 13.3 | didn't beat the spectral labels |
| A compromise friction for attacks from rest (slip-drop floor 0.4, heat ×2) and the friction before 12.4 | 13.2b | matched the robot's attacks better, but by ear no better, and worse on the cello's open C (EVALUATION.md "Attacks and sustains by ear") |
| Three contact points for glassy noise | 12.3 | the string was within 2 dB already; the gap was the player's |
| Auto Bow Change, Long-Note Bow Speed | #14, #88 | off by default from 6e, removed once Tone Wander gave held notes life |
| Sample rate as the cause of the cello's late treble | #35 | 192 kHz changed nothing |

## Lessons

What the work taught, in rough order of how often it matters. Read before a
model change (CLAUDE.md).

### Measuring

- **Bowing is chaotic.** Last-digit differences grow on long or unstable
  passages:
  - browser vs native, whose maths libraries differ (`pow`, `exp`, `sin`):
    an 8 s held note ends −9 dB apart; the legato scale drifted from −71 to
    −34 dB as unrelated habits moved its slurred notes. CI compares one
    well-behaved scenario (`tests/crescendo.json` since 12.4, `chord.json`
    before), noted in `ci.yml`;
  - host block size, before parameters were smoothed on the performer's own
    clock (`smoothing(0)`);
  - any A/B: judge over several notes, strings and dynamics (medians, grids),
    not one note; keep margins on test expectations.
- **Measure through the synth, not only the labs** (EVALUATION.md
  "Techniques"): labs isolate, the render is the truth.
- **Split a measure before trusting it.** The synth's sustain shimmered half
  as much as the recordings'. Splitting it showed the bigger gap was bands
  moving against each other (vibrato through the body's peaks), not the whole
  note's level (the bow), and that it wasn't noise between harmonics either.
  A sharper body did most of it. A 0.6–1 s window hides some of a 0.2
  s-correlated drift.
- **Matching a number isn't matching the sound.** The first Bow Wander
  matched the recordings' level wobble (2.28 against 2.26 dB) and improved
  the perceptual score by 2 points, and the owner heard an unsteady player:
  the recordings' wobble is mostly their player shaping notes and vibrato
  through the body, not the bow sagging. Ask what a number is made of before
  fitting to it, and let the owner's ear overrule the score.
- **The perceptual score has a floor that isn't zero.** The synth can be as
  far from the Philharmonia notes as another instrument and studio is. Below
  that, lowering the score fits that player, instrument and room; pick work
  the owner can hear instead.
- **A score's denominator can be the fault.** The viola's attack read 435%
  because many Philharmonia viola notes start almost silent and the attack
  was divided by its own loudness; measured against the held note it read
  sensibly and agreed better with the owner's ratings (#67).
- **Compare differences when the references differ.** Philharmonia's mics
  are much darker than VSCO's, which the radiation follows, so "synth vs
  Philharmonia" made every note look too bright. "Harmonic minus ordinary
  note", real against synth, cancels mics and body.
- **Know what a recording has done to itself.** Most Philharmonia samples are
  faded to silence within ~0.5 s of the release (a "release boom" that wasn't
  there, #68); many Iowa takes drift, slip and wander (screen them, #72); a
  lab's WAVs normalised per stroke made the glassy level look 5 dB louder than
  it was (13.1). When one reference disagrees with three others, it may be the
  outlier (the Philharmonia bassist's quick starts, #68).
- **A listening scale needs a reference and one meaning.** Rough, buzzy and
  real pull apart; rate them separately, hide a real recording among the
  clips, and repeat one clip to see how steady the ratings are.
- **Trust what the owner hears, then find it in the data.** "A ring like
  beating" in the vibrato turned out to be a steady line at each partial's
  centre pitch, twice as prominent as in the recordings; measuring the
  recordings' vibrato showed the cause (their centre wanders). The perceptual
  score couldn't see it (the sustain is averaged): the tool now reports it as
  ring. The cello's buzz and the bass's rattle were clicks per period from the
  radiation's shared residue (#65, #71), found by asking what repeats at the
  note's rate.
- **"Buzzy" can mean the wrong thing is loud, not that there's noise.** The
  low notes sounded like too much bow noise, but their noise between
  harmonics was *below* the recordings'. Two spectral faults did it: a G3
  fundamental 17 dB too strong under a sawtooth, and a top octave that didn't
  darken at p. Compare per harmonic and per band, p and f separately, before
  reaching for the noise knobs. And check a filter in place: the radiation's
  own fit hid how much its band-pass skirts leaked below A0 until
  `radiation_lab` was read relative to the 250 Hz band.
- **Check that a control does something.** Portamento measured 0–12 ms
  glides at every setting (string choice never allowed a shift); harmonics
  were at the right pitch with an ordinary note's timbre. A sweep of the
  control through its range, measuring what it should change
  (`portamento_glide.py`), is cheap and should exist for every habit.
- **Test the whole range.** The stability check stopped at E6; the vibrato
  tool's B6 caught the wander breaking high notes. `--check`'s random patches
  found keys above every instrument's range running away once the kit added
  Echo (#80).
- **Benchmark Release builds.** The CLAUDE.md browser command once had no
  build type: the local page was -O0, and its "1.8× realtime" was wrong
  (CI was optimised all along).

### Modelling

- **Model what players do, not what they say** (player doc §4). The
  "crescendo shouldn't speed up the bow" rule is pedagogy; Demoucron measured
  bow speed rising 10 → 50 cm/s, so it wasn't adopted. Likewise brightness
  near the bridge comes from the extra force, not the position.
- **When a paper's constants aren't available, tune by a measurable
  criterion and tag it [T] — and re-check when measurements arrive.** The
  enhanced friction's h(u) was chosen by attack quality on Guettler grids,
  then checked against the Schelleng map and the force calibration. Measured
  attacks (13.2) later showed it makes attacks too easy.
- **Check a model's limits against the research, not only against itself.**
  The bass's contact-point limits were fitted to windows the full Rosin Noise
  had shrunk; the stick test then passed every row. A window at the players'
  contact point against the research's scaled figure would have caught it
  (EVALUATION.md "Period doubling and slip regularity").
- **Before adding an effect, check whether the physics already does it and
  something cancels it.** The string brightened with force after the loss
  shelves, but the assistant's long-note rule (slow the bow, creep to the
  bridge) evened p and f out; `force_brightness.py` (string alone) against
  `brightness_spread.py` (whole synth) found it. Fixing the rule let the
  output tilt shrink from 8 to 5 dB.
- **When the physics is too fragile, fake it outside the loop and say so.**
  Harmonics need a very light bow; the finger pad's real damping, modelled
  in the string, stopped them speaking. A low-pass on the output while a
  string is touched matches the recordings (harmonic_timbre.py 7.0 → 1.8 dB)
  without touching the bowing. Same reasoning as the brightness tilt and Bow
  Tilt's shelf.
- **Losses per pass are losses per note.** A filter at a termination takes
  the same fraction on every pass, and a high note makes more passes a
  second: the stopped notes' treble died in milliseconds instead of ringing
  ~0.5 s. Specify damping as decay rates per second by frequency and design
  each note's filters from them (`LossShelf`).
- **Less damping raises the minimum bow force** (Schelleng): after the loss
  shelves, ff on the G string double-slipped at the old 3 N cap. Re-run
  `calibrate_force.py` after any loss change and expect to move the caps and
  lifts.
- **Allowances should apply only where they're true.** The open-string
  flattening allowance applied to every open string, so it had to stay at 60%
  to keep unbowed strings ringing in sympathy. Applied only while bowed, it
  can be full. Likewise `flatExcess` applies only to open strings (13.1b).
- **The swell had to pass the physics check as well as the distance.** It
  lowered the score at once, but counting slips per period through the attack
  showed pp notes on the G string turning to multiple slipping 100–200 ms in.
  Lifting the soft-playing force by the momentary dynamic cured it. Check new
  gestures on the string, not only on the recordings.
- **Watch what a rule does to the next note.** The first "bowing to the
  meter" re-took pickups to the tip and forced the downbeat down-bow with 20%
  of the bow left: it ran out mid-note and rebowed (an extra note). A
  harness that logs mid-note reversals (`bowing_lab`) catches this.
- **Recalibrate after spectral changes.** The enhanced friction darkened the
  string 2–4 dB above 4.5 kHz; re-running the radiation pipeline
  (`radiation_target.py` → `radiation_measured.csv` → `combine_target.py` →
  `gen_radiation.py`, MODEL.md "Output") restored the residual.
- **A shared modal residue makes a click per period.** Giving every body mode
  a same-sign share (`smoothShare`) sums into one sharp treble click at each
  slip; on low notes the ear hears the clicks separately, as a rattle or buzz
  (#65, #71). Real bodies ring each slip out over ~10 ms.
- **Noise belongs where the physics puts it.** Bow noise added straight to
  the bridge force sounded like breath over a tube; through the string (a
  comb at the note's pitch) it became the note's grain (#84).

### Keys and robustness

- **The instrument and the voices must hear the same keys.** Two listeners
  that disagree make stuck notes (one hears a press but not its release) or
  early stops (one hears a release another press still holds). Route every
  key event once, in one place (`Keys`), and test the routing on its own.
- **A new rule can open an old path.** Slur Range made "back to the key still
  held" take a new bow when it was a wide leap; in pizzicato that started a
  bowed stroke that never lifted (the stress test caught it at −40 dBFS 5 s
  after release). Run the stress test after any change to the key logic, and
  find the cause with a replay of its passage into the model (`#define private
  public`, print the performer's state).
- **Robust to MIDI quirks.** A keyboard the browser saw as two inputs sent
  every key twice; the synth restarted sautillé strokes on the repeat. A real
  key can't go down twice, so the performer ignores a held key's repeat within
  30 ms; `performer_fuzz doubled` keeps it so.
- **A stuck-note test must check before the next key.** A new key resets most
  stuck state, so a stuck bow would have passed. Check the silence first
  (`key_tests`, `performer_fuzz`).
- **Check rules, not counts.** "Notes sounding = keys down" is false all the
  time (slurs, rolled chords, ringing strings), so a check built on it would
  cry wolf. Rules that hold however the keys are played (`Performer::audit`,
  `Keys::strayHeld`) can be checked constantly: in the tests every
  millisecond, in the synth while the owner plays. Checked constantly, the
  existing fuzz found a stuck note it had been passing.
- **Two listeners have two clocks.** Keys hears an event at the start of a
  host block, the performer at the event's sample: comparing them mid-block
  tripped on every release. Compare once the queue has caught up; and test a
  safety net for false alarms (a build that fails on any trip) before it
  repairs anything.
- **A rule can't catch what the synth can't know.** A lost note-off leaves a
  key that, to the synth, is simply held. What breaks is physics, later: the
  same key pressed again while "down". Make that case recover (the re-press
  ends the old press) and report it, rather than modelling it as something
  valid (a second, overlapping press), which made the stuck note survive the
  player's natural fix.

- **Lengths counted in samples are lengths of string.** At half rate, "at least
  2 samples from the bridge" put the bow in the wrong place on the top notes:
  what looked like the cost of a lower rate was a constant that hadn't moved
  with it. Look for those before masking a difference with a filter.
- **An interpolator inside a loop must not gain anywhere.** 0.6 dB of treble gain in
  one short read ran away only in fast playing at the very top, and not on any
  single held note. Test a string change with random fast passages at the
  extremes, not just scales.

### Working with the owner and the tools

- **Ask before taking features away.** A rework that removed controls and the
  solo player (#42) was declined; the same goal as an option that leaves the
  default bit-identical (#89) was taken.
- **Never stack PRs.** #9 merged into the Phase 6 branch instead of `main` and
  needed #10 (CLAUDE.md "Working with the owner").
- **Plugins:** Linux pluginval once segfaulted in "Fuzz parameters"; it
  didn't reproduce locally (CI's seed, six others, and an ASan/UBSan build
  were all clean) and passed on re-run. Build sanitizer plugins with `-j 2`
  (the compiler runs out of memory otherwise).
- **CodeQL** flags `float * float` converted to `double` in the labs: cast
  one operand first (`static_cast<double>(a) * b`).
