# Plan

A physically modelled bowed string synth, violin first, then cello, then
possibly viola and bass. Physics: [10d6/instrument-research](https://github.com/10d6/instrument-research)
(the KB). Platform: [synthkit](https://github.com/10d6/synthkit). Model
details: [MODEL.md](MODEL.md).

## Decisions

- **One plugin** (`string-model`, plugin code `Stmd`, vendor `Tend`) with an
  `Instrument` switch. Violin now; cello, viola and bass are added as
  choices, each an `InstrumentDef` (strings, losses, body, bow) in
  `model/defs/`.
- **A regular keyboard** is the main controller:
  - velocity sets the attack and per-note dynamics
  - the mod wheel / CC 11 sets dynamics
  - aftertouch sets bow pressure
  - CC 74 sets the contact point (tasto ↔ ponticello)
  - pitch bend moves the finger
  - overlapping keys slur
  - keyswitches choose the string (C1–E1) and the articulation (F1–B1)
  - a playing transport (DAW, or the page's Play) gives the meter: accents
    and bowing follow it; without one, those rules are off.
- **Player habits on by default, at moderate settings** (the owner's choice):
  Intonation Style 0.7, Vibrato Shaping 0.7, Metric Emphasis 0.5,
  Portamento 0.3. Each has a control to turn it down.
- **An endless bow** (the owner's choice): long notes never change bow on
  their own. Auto Bow Change was off by default from 6e and removed, with
  Long-Note Bow Speed, once Tone Wander gave held notes their life.
- **Plugin builds are off for PRs** (the owner's request). They run for `v*`
  tags (which publish a release) and when CI is run by hand with "plugins"
  ticked, for milestones.
- **The whole instrument runs in `processGlobal`**, so the strings can share
  a bridge. The kit's voices only track keys.
- `model/` is plain C++20 with no synthkit dependency, so it can be tested
  offline (`tools/string_lab`, `tools/instrument_lab`).

## Phases

| # | What | Status |
|---|---|---|
| 0 | Scaffold from the synthkit template, CI, Pages | done |
| 1 | One bowed string you can hear: waveguide + thermal friction (+ classic for A/B), torsion, gesture layer with playability assistant, slurs/détaché/bow changes, vibrato, intonation, string choice, library-mic output, room | done (#1) |
| 2 | Four strings on a shared bridge: modal bridge admittance Y(z) solved exactly with the strings, sympathetic ringing, fingers lifting off unused strings, double stops and rolled chords, force calibration against the coupled instrument, string DC-loss fix | done (#2, #3) |
| 3 | Body and output: stereo modal radiation calibrated against real recordings (CC0), bridge hill, mute, body resonance, width; library-mic and pickup kept | done (#4) |
| 4 | Gesture polish: release types (lift / stop on string / finger off, or by key-up speed), shifts with finger loss and winding noise, velocity-controlled slide speed, string keyswitches | done (#5) |
| 5 | Articulations: martelé, spiccato and tremolo from Demoucron's measured strokes, pizzicato (force pulse at the pluck point; strummed chords), natural and artificial harmonics (touch junction), articulation keyswitches | done (#6) |
| 6 | Refinement: enhanced thermal friction for attacks (Woodhouse–Galluzzo 2025 structure, now the default), two-point bow width, pizzicato's second polarisation (fitted to recordings), sautillé, radiation re-measured, CPU (radiation as arrays, WebAssembly SIMD), a VST3 milestone build (CI run by hand) | done (#8) |
| 6a | Body character (KB §5.8): Air Resonance, Nasality, Brilliance, Softness, Voice, four body presets | done (#9 → #10) |
| 6b | Player habits (instrument-research `player_technique_and_responsiveness.md`): Intonation Style (Pythagorean from the open strings, key estimated, double stops pure), Vibrato Shaping, double-stop weighting | done (#11) |
| 6c | Meter and tempo: Metric Emphasis (accents, bowing to the meter with re-takes), bow weight frog/tip, spiccato length from the note rate, Portamento | done (#12) |
| 6d | Open strings in tune under the bow (allowance only while bowed); evaluation tools moved into `tools/`; docs and lessons (`docs/EVALUATION.md`) | done (#13) |
| 6e | Slurs: the left hand's position (finger changes in 2–3 ms with a tap or pluck; B-type shifts on a minimum-jerk curve), Slur Range; Auto Bow Change off by default; info text for every control | done (#14) |
| 6f | Low notes: a sharp low cut below A0 (G3's fundamental was 17 dB too strong), brightness that follows bow force (p darker, f brighter, as in the recordings) | done (#15) |
| 7a | Directional body: per-mode radiation patterns (random spherical harmonics + the measured front-up beam), a spaced omni pair you place with Mic Angle and Mic Elevation, the default reproducing the earlier sound | done (#16) |
| 7b | Distance and the room: Mic Distance (1/r direct, the room stays, re-gained), the room fed by the power response, player shadowing | done (#17) |
| — | The perceptual distance to the Philharmonia recordings (tools, #18); the attack swell, its first fix (#19) | done |
| — | Shimmer: a sharper, denser upper body (48/oct, Q 80), vibrato defaults 26 cents after 0.1 s, the vibrato's centre wanders (no more ring) (Bow Wander tried and left out) | done (#20) |
| — | String losses: decay rates by frequency, not by note (loss shelves fitted to the Philharmonia pizzicato's per-partial Q, `tools/partial_q.py`); stopped notes' treble rings as long as the recordings'; everything that rests on the string recalibrated | done (#21) |
| — | Bow brightness: long notes keep their contact point (Demoucron), so the string's own brightening with force survives; the output tilt does only the rest (8 → 5 dB per octave of force) | done (#22) |
| — | Attack rise: the swell's depth and length per dynamic, fitted to the recordings' rise per dynamic | done (#23) |
| — | Left hand: open-string notes stopped on the string below so they take vibrato (Avoid Open Strings); Portamento keeps the string so slides happen; harmonics' bow position and timbre | done (#24) |
| — | A key arriving twice (a doubled MIDI input) is ignored: it restarted sautillé strokes | done (#25) |
| — | Wrap-up before the cello: docs, reference numbers, the measurement scripts as tools (brightness spread, string brightness vs force, fundamental strength, perceptual breakdown, performer fuzz), the Phase 8 checklist | done (#26) |
| — | Portamento (the owner: "sounds very synthy"): slides speed into the note (Yang & Chew: violinists' inflection after the midpoint), the vibrato pauses through a shift, the bow eases off 3 dB, and a portamento glides into the note (the new finger takes over part-way) instead of stopping a third short; A/B'd by ear one change at a time, all four kept | done (#33) |
| — | Legato on one string (the owner: an artificial attack, too much high end): a landing finger is a touch that firms up over 25 ms (a lift-off frees the string over 20), the string re-laid out around it; measured first, ruled out by measurement or by ear: a high-frequency burst, rough slipping, the tap, a dip at the change, velocity within slurs, the bow's place; a 30 ms pitch glide also cured it but swept on leaps | done (#34) |
| — | The cello's attacks and sustains measured by register against the Philharmonia cello and bigcat (`tools/attack_sustain.py`, EVALUATION.md): the attack opens like a filter (treble 170–180 ms late on the low strings) and is too clean, the held tone too clean, the C string's fundamental strong and its stopped notes flat, the top slow; the junction's sampling ruled out (192 kHz changes nothing). No change to the sound | done (#35) |
| — | Recorded onsets on the cello (Bow Catch): each stroke adds bigcat's onset (CC0) with the note taken out, equalised into bridge force, following the synth's own build-up (the recording's noise-to-tone ratio); the C string's treble arrives 141 → 56 ms late (Philharmonia, soft), C3–B3 58 → 10; then the cello's swell made shallower (×0.35/0.75, by ear): the treble's lag gone on every string; the violin unchanged | done (#36) |
| — | The C string: its stopped notes in tune (the finger corrects the bow's flattening, +8.5 cents while bowed; 6-12 cents flat → within ±2.5, F#2 still wolf-pulled from mf; the G string left for the wolf) and its fundamentals 6 dB lower below 85 Hz (against Iowa +5.6 → +2.9 dB; D#2-F#2 don't follow: the A0 mode's skirt) | done (#37) |
| — | The held tone's noise (Bow Noise): the measured missing part (125 Hz-2 kHz, 10-25 dB) added as octave-band noise in bursts at each slip, re the note's own level; against Iowa and bigcat −10.3 → −0.1 dB median | done (#38) |
| 7c | On hold (the owner's choice, after 7b): close mics: the near field (equivalent sources) and the bow-noise source, mic types with proximity effect, presets. (Swapped with the old 7b: at 1.5 m a cardioid's proximity boost starts ~20 Hz, so mic types only matter close.) | |
| 7 | Mic placement and room: close / studio / overhead / room positions (KB §12.3–12.4), near-field sources and bow noise for close mics, the room fed by the body's power response (darker, smoother), the room's level per output | |
| 8 | Cello: Kaplan string data, body with a strong ~175 Hz mode (the wolf note should appear by itself, plus a "wolf eliminator"), heavier bow. Then viola/bass. Seven PRs, below ("Phase 8: the cello") | in progress |
| 8.1 | Plumbing: `InstrumentDef` with the instrument's body shape and hand; both instruments prepared, a real-time-safe Instrument switch (fade, ring-out); per-instrument library-mic IR (the cello section's, CC0), radiation shape, body-control centres, room power; a first cello from the KB; labs/tools take the instrument; the violin bit-identical | done (#27) |
| 8.2 | Strings and the bowing window: losses fitted to the Iowa pizzicato; the stick test (KB §7.3) in `instrument_lab` and `calibrate_force.py`; checks against the published cello data (Galluzzo's D window, flattening, ALFs); the measured cello rosin tried and not kept; force ∝ Z₀, per-string contact limits from the coupled windows, a slower pp bow; the wolf on F3 and a **Wolf Eliminator**; open strings; `iowa.py`, `wolf_check.py`, `window_map.py`, `schelleng_check.py`; the violin bit-identical | done (#28) |
| 8.3 | Body and wolf: the measured cello modes (A0 100, T1 140, the wolf mode 185, 209, 281, 433 Hz; hill 1.35 kHz); **per-string mode strengths** (a 4×4 bridge solve; the violin keeps the scalar one); `wolf_check.py` with the six acceptance tests (five pass); a gentler body-force term so the G string's wolf shows; losses, playability, open strings rechecked; the violin bit-identical | done (#29) |
| 8.4 | Pizzicato: `pizz_decay.py --iowa` measures the cello against the Iowa pizzicato; the violin's second-polarisation values kept (the best compromise with the per-partial losses); no change to the sound; a Windows VST3 milestone build from this branch (**this PR**) | |
| — | synthkit sync (5c5ffd5 → 195ed02, #37–#46), multis off: renders bit-identical; the voice strip replaces the Output panel; keyswitches stay put under its Transpose; preset categories (Violin, Cello) | #43 |
| 9 | Several players (synthkit multis): duets, quartets, small sections. Plan and measurements: `docs/PLAN-multi.md` (M1–M6) | M1 #44; M2 #45; M3 #46; M4 #47; M5 (Players): this PR |
| 10 | Viola: the third `InstrumentDef`, from instrument-research `viola_modelling_data.md` and the two Iowa violas. Six PRs, below ("Phase 10: the viola") | done (#49-#54) |
| 10.1 | Plumbing and a first viola from the research: `Viola.h`, the Iowa 2012 library-mic IR (stereo) and a first radiation target from it, the switch, tools and CI; the violin and cello bit-identical | #49 |
| 10.2 | Strings and the bowing window: losses fitted to both Iowa violas' pizzicato (stopped Q within 10% per band); the playability assistant calibrated (every cell straddles 0); the C's bow speed capped (`vbMax`) so ff is louder than mf; open-string allowance; `iowa.py` reads both viola layouts; `partial_q.py` counts open strings by string | #50 |
| 10.3 | Body and wolf: B1− stronger and weighted toward the C, the gentle body-force term; a mild wolf (the C's F4 won't speak cleanly at ff; no beating: the viola's strings are too light), the Wolf Eliminator cures it; `wolf_check.py --instrument viola` | #51 |
| 10.4 | Radiation and output: the target measured against the Iowa 2012 arco and corrected by its own residual (every half octave 250 Hz-8 kHz within ±2.3 dB); directivity checked (omni to 500 Hz); room power; Small & Bright and Large & Dark presets (Voice ±7%) | #52 |
| 10.5 | Pizzicato: a longer, weaker second polarisation (4x T60, 0.3): the two-stage decay vs both Iowa violas 1.50 → 0.92, partials ~30% long; `pizz_decay.py` takes the viola and several folders | #53 |
| 10.6 | The violist's playing and wrap-up: a deeper loud swell, the held tone's bow noise (fitted to both Iowa violas; no longer tied to recorded onsets), tremolo 10.3/s in the viola presets, a String Trio multi; evaluated against the Philharmonia viola (attacks, fundamentals) | this PR |
| 10.7 | The measured bridge (Maestre et al., SMAC 2013, digitized in instrument-research): the viola's modes and hill fitted to a measured viola admittance (2.6 dB rms; hill 1.7 → 2.2 kHz, B1+ the more mobile mode and the wolf mode); open-string allowance refitted; `admittance_lab` | #57 |
| 10.8 | The viola's attacks: recorded onsets from the Iowa violas (`make_onsets_iowa.py`, `ViolaOnsets.h`, 0.61 MB; level fitted per string, −12 dB/oct above C5), after the owner heard little from the first step alone; the swell longer and deeper above C4 (`swellTPerOct`, `swellDbPerOct`) and mp's 23 → 14 dB. The attacks' aperiodicity vs the Philharmonia from 7-14 dB too clean to within ~1-5 dB from G3 to B5 (the C string still ~10 dB clean at pp); perceptual score 36.4 → 33.8 (attack 35.1 → 32.1); the violin, cello and bass bit-identical | this PR |
| 11 | Double bass: the fourth `InstrumentDef`, from instrument-research `double_bass_modelling_data.md`, the two Iowa basses and the Philharmonia bass. Seven PRs, below ("Phase 11: the double bass") | in progress |
| 11.6 | The bassist's hands and attacks: Simandl shifts (a two-octave scale 14 → 8 shifts); vibrato 5.2 Hz / 19 cents and tremolo 10/s in the bass presets; the swell fitted to the Krutz runs (the first 60 ms within ~5 dB of both basses, was 5–15 dB too loud) and `swellLift` (the E's mf start no longer raucous); the held tone's bow noise from both Iowa basses (`BassBowNoise.h`); E1–F1's fundamentals build up sooner (−29/−21 → −10/−7 dB at 0.3–0.8 s); the E at ff still starts raucous | #64 |
| 11.6b | The owner: C1–A1 rattle. The radiation's shared residue (`smoothShare` 0.4 → 0.1) made each slip a sharp treble click; target refitted, room trims remeasured | this PR |
| 11.5 | Pizzicato: the vertical polarisation's treble and finger loss as their own controls (default: unchanged); the bass's open strings ring on (late -12 dB/s, was -20; recordings -6) and stopped notes' late stage matches at every pitch; the Wurlitzer's score 0.57 -> 0.51; Askenfelt's/Bissinger's held A0 Q and C1/N modes tried, not kept | #63 |
| 11.4 | Radiation and output: the brightness tilt per instrument (the bass 1 dB, fitted to the Krutz pp/ff pairs); the radiation target from the Krutz singles and runs (every half octave within ±2 dB); the low cut at 53 Hz (E1-F1's fundamentals within ~1 dB); the bassist's back shade from Brown's directivity; per-string colour measured (the E too bright: left); no fuller-low-end preset (no control reaches the low cut) | #62 |
| 11.3 | The body and the wolf: eight modes (A0, five where the Iowa bass's pizzicato partials lose more, 177, 414 Hz) at low mobilities (the bowing window decides; the measured excess waits for 11.5's vertical polarisation); no wolf by default; the "Double Bass, Wolfy" preset (Body Coupling 2: F#2 on the A beats ~3 dB at every velocity, the Eliminator removes it); the dense band's start doesn't move the pizzicato | #61 |
| 11.2 | Strings and the bowing window: losses fitted to both Iowa Krutz pizzicato sets (within ~20% per band, 40 Hz-1.4 kHz, off the body modes); the E and A capped to slow bows near the bridge (their windows), vbMax over the beta floor's speed; the window from none on the E to mean margin 0.17; dynamic range doubled but half the recordings' (kLongVb; the model's limit); open and stopped tuning; `dynamic_range.py`; a loss-shelf NaN crash found by `performer_fuzz` | #60 |
| 11.1 | Plumbing and a first bass from the research: keyswitches to C0-B0 (every instrument); `Bass.h`; fourths (`stayReach`), `lowestHz`; the friction checked at bass forces first (sane; the E's window narrow); library-mic IR and first target from the Iowa 2012 bass, extended below 55 Hz (`extend_low.py`); room power, bus trims, loudness; tools and CI take the bass; the violin, cello and viola bit-identical | #59 |
| — | Speed, no change to the sound (2026-12-13): the body's and bridge's modes run four at a time on every compiler (`model/Simd.h`; GCC had left the body scalar natively, ~30% of a voice), cheaper delay reads; every `--check` render and the browser's bit-identical to `main` before it; 1.3-1.6× faster natively, 1.2-1.6× in the browser. A plain `cmake` configure builds Release (it was -O0 locally). Undo: revert the PR; nothing else depends on it but #83 (docs/MODEL.md "Speed") | #82 |
| — | Open strings (2026-12-13): an unbowed string with nothing on it runs as one merged filter (2 delay reads a sample instead of 6), back to the full model the moment the bow, a pluck or a finger arrives; and an open string's junctions hold still (the bow on one string no longer modulates the others, ~−30 dB). Not bit-identical: against `main`, level and brightness move ~2× what rounding alone does, with no direction; the strings that ring match within 0.3 dB. 6-22% faster than #82 alone. A/B: `-DSM_NO_MERGE=ON` (merging off, junctions still held); undo: revert the PR (docs/MODEL.md "Open strings") | #83 |
| 13.1 | The steady string against the robot (`tools/mdw_steady.py`; no change to the sound): the model flattens 2–6× the string per newton where the synth plays (its flattening grows with β, the string's doesn't); it brightens with force half as much (partials 11–30 +0.9 vs +1.7 dB per doubling); colour, level and the playing range's noise agree; the glassy level corrected to −5.4 dB (was read off peak-normalised WAVs) | #99 |
| 13.1b | Flattening that follows the force (the owner chose A): Pressure and aftertouch move an open string's pitch as the robot-measured string's does (`InstrumentDef::flatExcess`, `tools/pressure_pitch.py`); at pp an aftertouch swell sagged 10–19 cents, now 6–11; stopped notes already flattened no more than the real string; every `--check` render bit-identical | #100 |
| 13.2–13.3 | Attacks from rest against the robot (`tools/mdw_guettler.py`, `tools/mdw_attack.py`; no change to the sound): on mdw's Guettler set (6,000 attacks) the model succeeds on 46% of the grid against 25% and settles in 2.5 periods against 9.4; in the Schelleng sweep's starts 4 periods sooner. Counting slips at both ends didn't beat the spectral labels | this PR |

## Next

1. **Phase 13: what the robot still offers** (below; the owner, December 2026):
   13.1 measured (#99); 13.1b (flattening that follows the force: #100);
   13.2–13.3 measured (this PR); 13.2b (the attacks) waits on the owner's choice. Phase 12 (sul ponticello: 12.1 measures, 12.2 Ponticello Style, 12.3
   glassy unsteadiness, 12.4 the friction against the robot, 12.5 Bow Tilt, 12.6
   the viola and bass, presets and the KB write-back) is done.
2. **Phase 11: the double bass**, PR by PR (below). The violin, cello
   (Phase 8) and viola (Phase 10) are done.
3. **Phase 9: several players** (`docs/PLAN-multi.md`): factory multis (M6)
   next.
4. Phase 7c (close mics: near field, bow-noise source, mic types and
   proximity, presets) when the owner asks for it.
5. **Good-sounds** (docs/EVALUATION.md "Good-sounds: the cello"; the owner
   prefers its players to Iowa's): the cello's middle register and attack
   swell (done); then its two-mic pairs as Phase 7c's close/side reference,
   its repeated takes as yardsticks, and the cello's open strings (bow speed
   x contact point) against the model's. The violin's recorded onsets from
   it were tried and dropped (inaudible at the level that measured right).

## Waiting on synthkit

The synthkit sync (5c5ffd5 → 195ed02) is done, with multis off. What the
stuck-note hunt (#39) asked of the kit:

1. **Diagnostics and logging**: in the kit (#43, API.md §10a; a report at
   *Stop all sound*). A synth can't add its own findings to the report yet,
   so the key check keeps its widget (`ui/custom.js`) until it can
   (`docs/SYNTHKIT-PROPOSALS.md` S5).
2. **The kit's voices and a lost note-off**: in the kit (#43, API.md §4). A
   re-pressed held key lets its earlier voice go. `Keys` still does the same
   first, so voices and instrument agree as before.
3. **The page's lit keys** after a stuck note: not mentioned as fixed
   (S8).
4. **The workflow template**: in the kit (#43); String Model's `ci.yml`
   already had it.

Kit work for the multi is listed in `docs/SYNTHKIT-PROPOSALS.md`.

## Phase 8: the cello

### The recordings

**VSCO-2-CE has no solo cello**, only a cello section (`Strings/Cello
Section/`: susvib, pizzT, spic, trem). A section's chorus and distant mics
make it a poor reference for losses, vibrato or brightness, so the solo
sources are (all outside the repo, never committed):

| Set | What | Licence | Use |
|---|---|---|---|
| University of Iowa MIS, cello (2012 edit), mono | anechoic, close mic; arco pp/mf/ff and pizzicato pp/mf/ff, every string, chromatic runs in one file per string/range | "without any restrictions" | fitting (losses, pizzicato, radiation's upper band) |
| Philharmonia cello (the owner's zip) | 890 MP3s: arco-normal pp/mp/p/f/ff with lengths, harmonics, col legno, trills, spiccato, staccato, tremolo; only 2 pizzicato | free to use, not to share as samples; KB tier C ("unclear for fitted artefacts") | listening and measuring only (the perceptual distance, attacks, vibrato), never fitted |
| VSCO-2-CE cello section | susvib, pizzT, spic, trem | CC0 | the library-mic IR and the first radiation target (KB §12.7); tremolo rates |

Decoded to WAV in `~/data/iowa/cello/wav/{arco,pizz}` and
`~/data/phil-cello/wav` (the Iowa files hold a run of notes each:
`tools/iowa.py` finds them).

The cello's research is instrument-research's
`docs/cello_modelling_data.md` (Nov 2026): measured body modes, rosin,
Galluzzo's D-string window, flattening and ALFs, wolf acceptance tests,
cellists' bowing. The mdw Vienna datasets (CC BY, Zenodo) were on hold at
the owner's request (licence questions) during Phase 8, so its checks used the
published numbers; they were cleared in December 2026 (Phase 12).

### The PRs

1. **Plumbing** (8.1, done): the violin renders bit-identical to before.
2. **Strings and the bowing window** (8.2, PR #28; MODEL.md "The cello",
   EVALUATION.md). Revised after the cello research:
   - Losses fitted to the Iowa pizzicato (1,400 partials).
   - The stick test (stick fraction, slips per period, jitter; KB §7.3) is
     the regime test in `instrument_lab` and `calibrate_force.py`. A
     periodicity test of the synth's output (`playability.py`, removed)
     passed notes that slipped an extra time every few periods.
   - Checked against the published cello data: Galluzzo's D window (the
     model's centre within 6%, 2.4x too narrow), flattening and ALFs (as
     measured). The measured cello rosin (mu_s 0.65) put the window far too
     high in this friction model, so the cello keeps the violin's rosin.
   - Force ∝ Z₀ (supported: Beigi & Conneely's F_min ~ Z^1). The contact
     point stays between per-string limits from the coupled windows (a
     floor rising with bow speed, a ceiling where windows break up); a 5
     cm/s pp bow on the D and A. My first law (compressed toward the
     bridge) sent the C's ff the wrong way.
   - Dynamic range vs the Iowa arco: D/A/G within ~3 dB; the C 4 dB vs 13,
     the model's main cello limit (its narrow windows).
   - The wolf (175 Hz, 0.13 s/kg), the Wolf Eliminator, open strings.
3. **Body and wolf** (8.3, done; MODEL.md "The cello"). What it found:
   - The measured modes went in (A0 100, T1 140, the wolf mode 185 Hz at
     0.17 s/kg, 209, 281, 433 Hz; the hill at 1.35 kHz). The cello doc's
     dense band from ~400 Hz ([D]) didn't: it made the open strings'
     partials at 500 Hz-1 kHz decay twice as fast as the Iowa pizzicato's,
     so the band starts at 800 Hz as before.
   - Per-string strengths for the wolf and 209 Hz modes: a 4×4 bridge
     solve (`Bridge::solveWeighted`), checked against the scalar one with
     unit weights (-111 dB). The cello runs at 10x real time natively
     (14x), 5.9x in the browser (6.6x).
   - The wolf passes five of the six acceptance tests; the worst note does
     not rise as the bow nears the bridge (test 3). Bowing pinned from the
     first sample locks the wolf note into multiple slipping; pinned after
     the performer's attack it beats at 5-6 Hz (measured 4-14).
   - The assistant's body-force term pressed 2.8x harder on the wolf note
     and hid the G string's wolf (a cellist leaning into it); at half the
     sensitivity the G wolfs at mf and the C at every dynamic, and the
     calibration improved (mean margin 0.62, every cell clean).
   - Not done: tailpiece modes (optional, cello doc §3.3).
4. **Pizzicato** (8.4, done). `pizz_decay.py --iowa`: with the violin's
   second-polarisation values the cello scores 0.69 against the Iowa
   pizzicato (mf/ff, 122 notes; the violin vs VSCO 0.98): the first stage
   slower than the recordings' (-42 vs -68 dB/s), the second faster (-22 vs
   -15). A weaker, longer second polarisation fits the two stages better
   (0.64) but pulls the per-partial decays off the recordings (1-2 kHz Q 181
   vs 293): the 8.2 loss fit leans on the second polarisation. Kept the
   violin's values; a joint refit (losses, second polarisation, the pluck's
   shape) goes with 8.6. The Iowa pp notes barely decay (the recordings'
   noise floor): fitted to mf/ff only. The Philharmonia's cello pizzicato is
   two C2 phrases: listening only.
5. **Radiation and output** (8.5, done; MODEL.md "The cello"). A solo,
   anechoic library-mic response fitted from the Iowa arco
   (`body_response.py` on all 24 runs, tracked frame by frame: no need to
   segment; split-half fine detail r 0.86) replaces the cello section's for
   the Library Mic outputs (mono: the recordings are) and the target's low
   band; the upper band measured against the Iowa arco
   (`radiation_target.py --iowa`), the low band corrected by the Modelled
   output's own residual (`combine_target.py --residual`): every half
   octave 125 Hz-9 kHz within ±3 dB. Directivity: omni below ~300 Hz, the
   cellist's torso as a shelf on each mic (front/back 10 dB in the 500 Hz
   octave, 17 at 1 kHz), the beam from 300 Hz. Not reached: the 500 Hz
   octave leans down rather than forward (one mode's lobe), and the
   maximum directivity's spread across notes is 3.7-5 dB (cello class
   1.2-3.2; more smoothing narrows the stereo). `room_power.py`, four cello
   presets (Old & Open, New & Tight, Close Mic, Wolf Tamed; `"instrument":
   1`). Not done (optional): the stage floor through the endpin (§3.4).
6. **The cellist's hands and attacks** (8.6, done; MODEL.md "The cello").
   Attacks from the air land with twice the note's force, settling over
   50 ms, ±20% per note (Galluzzo's ~4x the sustaining minimum): judged in
   periods with `instrument_lab attacks`, median 21 → 13, within 10 periods
   3 → 83 of 240. The attack swell gets a cello table fitted to the Iowa
   arco's onsets (cellists start mf-f much softer). Thumb position from the
   octave. Not done, on purpose: slow-start stiction (the performer never
   starts that slowly), a cello vibrato rate (the literature's rates are the
   violin's), bow mass (nowhere in the model), cello bounce strokes (the
   templates have no gravity to lose), Intonation Style tables (the logic
   is generic). The joint refit of losses, second polarisation and pluck:
   tried (vertical 0.5 at 4x T60, losses 0.85x-1.3x): the second stage
   then matches (−14 vs −15 dB/s) but the first stays too slow (−47 to −51
   vs −68 dB/s) and the per-partial Q bands move off the recordings; a
   faster first stage needs more low-frequency damping at the bridge, which
   would mean redoing the bowing calibration. Kept as it was.
7. **Evaluation and wrap-up.** `open_strings`, `harmonics_tuning`,
   `brightness_spread`, `fundamental_strength`, `perceptual.py` against the
   Philharmonia cello (measuring only; yardstick Iowa vs Philharmonia);
   cello reference numbers; presets and info text; a milestone plugin
   build.

**After 8.6 (the owner: soft attacks, the top and bottom's sustains):** measured first
(EVALUATION.md "Attacks and sustains by register"). Candidates, beyond the physics too, in
order: ~~a full-band onset under the swell~~ (done: recorded onsets; what's left on G2–B2 is the model's
own harmonics darkening through the swell) (the residual of bigcat's recorded onsets, CC0,
harmonics removed, added as bridge force so it goes through the body, mics and room; or a
modelled bow-noise source); held-tone noise by string and dynamic (Rosin Noise is the wrong
shape); the C string's fundamentals and stopped pitch; a pitch-tracking spectral correction
from the recordings' source × body (10d6/strings) if the extremes still fall short. The
Philharmonia recordings are for measuring only; nothing from them ships.

Later, beyond Phase 8: the C string's narrow windows and dynamic range
(friction-model work: the mdw data is the test, cleared in Phase 12); string-type presets (four measured G strings, a steel G; cello
doc §2.1-2.2); a rosin control; a "new strings" preset; Mansour's
body-aware minimum force in the assistant (cello doc §4.2).

### Decisions

- **Switching instruments stops the notes playing** (the owner left it to
  Claude): the old instrument fades over 30 ms and its body rings out; a
  switch mid-fade waits for it. No allocation: every instrument is prepared
  in `prepare`.
- **Presets are whole instruments.** A patch stores only what differs from
  the defaults, so a preset without `instrument` is a violin preset: the four
  body presets stay violin presets, and the cello gets its own (PR 4). The
  body controls themselves are offsets that work on either instrument.
- **The wolf is on by default** (Wolf Eliminator 0), as the body makes it:
  F3 on the G string won't speak at pp, and beats at mf-ff (worse on the C).
  The owner may prefer an eliminator fitted by default, as most cellists
  have; ~0.5 cures the G string, 1 the C.
- **Bridge Hill** stays the violin's frequency (its range and default are
  released); other instruments scale it to their own hill (cello ×0.62).
- **String** and its keyswitches name strings lowest to highest
  ("G / C" … "E / A"). The keyswitches (C1–B1) sit just below the cello's
  C2; the bass will need them moved.

### Violin-specific constants still hard-coded

(Move them into `InstrumentDef` when the cello needs a different value, as
`ffLift`, the hand and the radiation shape were.) Already per instrument:
the hand's reach and shift landing (`HandDef`), chord span, vibrato's
register centre; the radiation's size, monopole band, treble beam and body
controls' centres (`RadiationShape`); library-mic IR, room power.

| Where | What | Violin fit |
|---|---|---|
| `Performer::computeTargets` | the dynamics law: v_b/β = 0.6 e^{3d}, v_b = 0.1 e^{1.4d}; the soft-playing margin 0.1 + 0.8 (1 − d)² | Demoucron, violin |
| `Performer` | `kLongVb` 0.22 m/s (long-note bow), sustain law | Demoucron's half notes |
| `Performer::swellDepth/Length` | the attack swell table per dynamic | Philharmonia violin rise times |
| `Performer::chooseString` | slurs stay within a fifth; Avoid Open Strings stops the note 7 semitones up the string below; Portamento keeps the string up to an octave | violin fingering (a cellist reaches a fifth up the string with a shift to fourth position) |
| `Performer` | spiccato/sautillé β 0.18 − 0.1 d; harmonics force ×0.3/0.15, `kTouchR`; vibrato depth 26 cents | Demoucron / violin players |
| `Performer` | open-string allowance falls to 70% at ff; Intonation Style tables | violin |
| `Instrument` | `kTiltDb` 5 (brightness tilt, its drive 5.23 (d − 0.557) + 1.5 p + 2.09 c), `kHarmLP` 3 | VSCO violin p/f; Philharmonia harmonics |
| `Radiation` | the head and torso shadows, the floor cut, the beam's strength | the violinist's posture |

## Phase 10: the viola

The research is instrument-research's `docs/bowed_strings/viola_modelling_data.md`
(Dec 2026; "viola doc" below, cite §). Its §9 is a first preset; its §0 says
what differs from the violin. In short: strings like a violin's a fifth lower
plus a heavy C; a body too small for its tuning (A0 ~230 Hz, B1 ~360/455 Hz,
3-4 semitones above the open G and D), so the C string has little
fundamental; stopped notes more damped than either other instrument; a wolf
near E-F#4.

**Start from the violin, not the cello.** The viola's A, D and G (Z₀ 0.18 /
0.23 / 0.33 kg/s) sit where the violin's D, A and G do (0.24 / 0.20 / 0.33),
and the violin's force law, attacks and swell were measured in that range.
Only the C string (0.50 kg/s, 1.5x the violin G, half the cello G) goes
beyond it: it gets the cello's per-string tools (contact limits, force ∝ Z₀)
if it needs them.

### The recordings

| Set | What | Licence | Use |
|---|---|---|---|
| Iowa MIS viola 2012 (instrument-research `audio/iowa_mis/viola/`) | anechoic, Krutz viola, two Earthworks omnis (stereo), single notes, **ff only**, arco and pizz, 25 semitones per string | "without restrictions" | library-mic IR (stereo, done in the research: `viola_solo/`), radiation target, losses |
| Iowa MIS viola pre-2012 (`audio/iowa_mis/viola_pre2012/`) | anechoic, a second viola and player, one cardioid, runs per string, **pp/mf/ff**, arco and pizz | as above | dynamics: range per string, attack swell, bow noise, brightness by dynamic; losses |
| VSCO-2-CE viola section | susvib (2 dynamics), trem, pizz, spic; file names an octave low | CC0 | tremolo rate (10.3/s), a section check only |
| Philharmonia viola (if the owner has the zip) | as the violin/cello zips | measure only, never fit | the perceptual distance, attacks with vibrato |

None of it is committed here: decode to `~/data/iowa/viola/wav/{arco,pizz}`
and `~/data/iowa/viola-pre2012/wav/{arco,pizz}` (instrument-research
`audio/README.md` has the loops). The two violas differ by ~5 dB RMS below
1 kHz (viola doc §7.4): fit to the 2012 one, and treat the gap as the spread
a body preset may cover. Their shared features (the 361 Hz peak, the bump
near 221 Hz, a peak near 1.4 kHz, almost nothing below ~190 Hz) are the
acceptance tests.

### The PRs

Each keeps the violin and cello bit-identical (compare `--check` hashes with
a base build, as 8.1 did).

1. **Plumbing and a first viola from the research** (10.1).
   - `model/defs/Viola.h` from the viola doc §9: Dominant strings at 0.37 m
     (C3 48 / G3 55 / D4 62 / A4 69; Z₀ 0.496 / 0.325 / 0.226 / 0.181;
     Z_R ~3.5 Z₀ as the violin's [T]); the measured pizzicato loss shelf as
     the starting point (stopped 6.6 → 38/s at 1.3 kHz, finger as the
     violin's); modes A0 230, CBR 320 (weak), B1− 360, A1 400 (weak), B1+
     455 Hz, Q ~40, m_eff 1.2-1.5x the violin's [T]; bridge hill 1.7 kHz,
     Q 3; the violin's force law, swell and hand to begin with.
   - The library-mic IR from instrument-research `viola_solo/` (Iowa 2012,
     stereo) through `tools/gen_ir.py`; a first radiation target from the
     same response (`gen_radiation.py`) with a low cut near 190 Hz.
   - `RadiationShape`: monopole to ~630 Hz (viola doc §8), radius between
     the violin's and cello's, the violinist's posture (head/torso shadows
     as the violin's), Air Resonance at 230 Hz, Nasality at ~0.8x the
     violin's [T].
   - The Instrument switch gets "Viola" **appended** (index 2: choices are
     released); `kInstrumentCount` 3; rows in `kLibraryIr`, `kBusTrimDb`,
     `kRoomPower` (`room_power.py --instrument viola`); a "Viola" preset
     category; a `viola.json` preset with zone [48, 96]; `tests/viola.json`.
   - Tools: `SM_INSTRUMENT=viola` in `LabInstrument.h`; `--instrument
     viola` everywhere `--instrument cello` is taken today (several parse
     the word "cello" literally); `iowa.py` reads both Iowa viola layouts
     (2012 single stereo notes, pre-2012 runs).
   - CI: `performer_fuzz` and the strict stress on `instrument=2` too.
   - **Measure the cost first:** every voice prepares every instrument, and
     a multi prepares 8 voices; the browser test wants sound 500 ms after
     the audio starts. Time `prepare` with three instruments; if it's too
     slow, build the viola's shared parts once per process
     (`preparedRadiation`, `preparedIrs`) like the others.
2. **Strings and the bowing window** (10.2).
   - Losses: `partial_q.py --iowa` on both Iowa violas' pizzicato, against
     the doc's table (stopped Q 112 / 159 / 193 / 247 per band; open ~210-480).
     Iterate on the totals: the body adds losses in the synth (as for the
     violin and cello).
   - Playability: `calibrate_force.py --instrument viola` (stick test); the
     force law's Z₀ exponent (violin 1.39, cello 1.0; the doc's Z₀² for
     F_min, §4.2): pick by `string_lab sweep` on the C. Contact limits
     (`limitBeta`) only if the C needs them.
   - Dynamic range per string against the pre-2012 runs (pp/mf/ff).
   - Open strings (`openTuneCents`) and stopped tuning on the C
     (`stoppedTuneCents`): the 2012 C string's high notes are 29-45 cents
     flat at ff (intonation or the bow's flattening; viola doc §7.3).
   - Keep the violin's rosin: the doc's μs 0.65 is the cello's measured
     rosin, which put this model's window far too high (8.2).
3. **Body and wolf** (10.3).
   - Tune the modes against the 2012 response (361 / 454 Hz peaks, 221 Hz
     bump, the 0.99 kHz notch) and recheck `partial_q.py`: the dense band's
     start ~500 Hz [T], but the cello's from ~400 Hz doubled the open
     strings' decay rates, so let the pizzicato decide.
   - The C string's weak fundamental is the viola's sound: C3-F#3 radiate
     15-20 dB under the notes above G3. Check with
     `fundamental_strength.py`; don't equalise it away.
   - The wolf: `wolf_check.py --instrument viola`, the cello's six tests at
     350-370 Hz on the G and the high C, weaker on the D (viola doc §5);
     `wolfMode` on B1− so the Wolf Eliminator works. The cello's lesson:
     keep `bodyForceK` gentle or the assistant hides the wolf.
   - Sympathetic dips (viola doc §10.4, Fredin): the A string's level dips
     at the open C, G and D strings' harmonics (587, 1173, 1564, 2347 Hz),
     less with those strings damped: a cheap check of the shared bridge.
   - Optional: per-string mode weights (`BridgeMode::w`) if the strings need
     them.
4. **Radiation and output** (10.4).
   - `radiation_target.py --iowa` against the 2012 ff arco (stereo),
     `combine_target.py --residual` for the low band: every half octave
     within ±3 dB.
   - Per-string brightness (viola doc §7.3-7.4, both violas agree): A +2.0,
     D +0.7, G −1.1, C −1.8 dB per octave of harmonic number. Measure what
     the model gives before adding anything.
   - Directivity (`radiation_lab directivity`): omni below the 630 Hz band.
   - `room_power.py` and `--bus`; viola presets (a bright, small 39 cm body;
     a dark, large 43 cm one).
5. **Pizzicato** (10.5). `pizz_decay.py --iowa` against the two-stage
   targets (stopped early −127 / late −28 dB/s, −54 dB at 1 s; open −51 /
   −17, −26): `vertT60`, `vertGain`. The viola's first stage is twice the
   cello's; the cello's refit found the first stage hard to speed up without
   more damping at the bridge, so expect the same trade-off.
6. **The violist's hands and attacks, evaluation, wrap-up** (10.6).
   - Attack swell per dynamic and `attackLift` fitted to the pre-2012
     onsets (`attack_sustain.py` with the viola sets).
   - Bow noise: `bow_noise.py` on the Iowa violas → `ViolaBowNoise.h`, a
     trim.
   - Onsets: no CC0 viola onset recordings exist in the workspace (bigcat
     is a cello). Leave them off, as the violin does, unless the owner
     wants the cello's onsets tried.
   - Hand: violin-like, a slightly wider reach (`HandDef`), vibrato a
     little slower [T]; tremolo's default rate 10.3/s on the viola (VSCO
     section; KB §11.2).
   - Evaluation: `open_strings`, `harmonics_tuning`, `brightness_spread`,
     `fundamental_strength`, the perceptual distance if a Philharmonia viola
     exists; reference numbers in EVALUATION.md; MODEL.md "The viola";
     a string-trio factory multi (violin, viola, cello); a milestone plugin
     build.

### Decisions

- **Body size: no new control** (the owner left it to Claude). The Voice
  control (±10%) already moves every body resonance below 3 kHz together,
  the viola doc's "body size" macro (±8% for 38-44 cm bodies, §3.1). The
  viola's small and large bodies are presets (10.4) built on it. Voice moves
  the radiation only, not the bridge's modes, so the wolf stays put.
- **The wolf is on by default** (the owner's choice; Wolf Eliminator 0), as
  on the cello. The Wolf Eliminator is enabled for the viola.
- **The Philharmonia viola** (the owner's zip, 974 MP3s: arco-normal pp-ff
  at four lengths, 39 pizzicato, harmonics, tremolo, trills, ...) is for
  measuring only, never fitted or shared: the perceptual distance, attacks
  with vibrato, `fundamental_strength.py`.
- **"Viola" is the Instrument switch's third choice** (index 2: choices are
  released, so it is appended), its preset category "Viola", its zone
  [48, 96] (C3-C7). The keyswitch names ("G / C string" ...) already fit.

### Left for later (after 10.6)

- The viola's wolf: with the measured admittance (10.7) there is none to
  speak of, as the physics predicts for its light strings. A wolfy viola
  would be a second body (a more mobile B1+), if the owner wants one.
- Pizzicato: the envelope against the per-partial decay (10.5), as on the
  cello.
- The perceptual distance now takes `--instrument viola` (and cello), with a
  per-register summary. Its first reading (EVALUATION.md): the C string
  is the viola's nearest register (41.8, inside another take's 44.1);
  from C5 up the scores climb (68.5, 87.9) with the sustain's treble 10-13
  dB short and the attacks far off. That is the next place to look; the
  owner's "rough low notes" is a fine-structure fault this measure is blind
  to (EVALUATION.md "The perceptual distance").
- The sympathetic-dip check (viola doc §10.4) needs a lab that damps
  individual open strings.
- From G3 up the fundamentals are 2-8 dB stronger than the Philharmonia
  viola's, and the low strings 3-7 dB louder than the A against one Iowa
  viola (not the other): the two references disagree; the radiation follows
  the 2012 Iowa viola.

### Not in the research yet (would help later)

Viola friction or
bow-force data, viola vibrato (MacLeod 2008). Until then those are scaled
from the violin and cello ([T]).

## Phase 11: the double bass

The research is instrument-research's
`docs/bowed_strings/double_bass_modelling_data.md` (Dec 2026; "bass doc"
below, cite §). Its §9 is a first preset; its §0 says what differs. In
short:
- **A body far too small for its tuning.** A0 67 Hz and T1 92-101 Hz sit
  above the open E (41 Hz) and A (55 Hz), so E1-G1's fundamentals radiate
  26-32 dB under their second harmonics on one Iowa bass and 15-19 dB on the
  other (§7.4, §7.9). The low register is heard through partials 2-4: that
  is the bass's sound, not something to equalise away.
- **Heavy strings.** Z₀ 1.47 / 1.99 / 2.74 / 3.78 kg/s on G/D/A/E (§2.1).
  The bass E needs ~6.7x the cello C's force (§4.2): far beyond what the
  friction model has been run at.
- **Measured losses** close to the cello's: stopped 2.7 → 32/s around 0.9
  kHz, the finger adding little (§7.5), on two basses.
- **No measured bridge admittance and no modal masses** (§10): the masses
  are guesses until the pizzicato's excess loss at T1 and A0 (§7.5) fixes
  them.
- **Tuned in fourths**, which the performer doesn't yet know (below).

**Start from the cello**, not the violin: the bass G (1.47 kg/s) is about
the cello C (1.46), and the cello brought the per-string tools (force ∝
Z₀, contact limits, attack lift, the wolf's acceptance tests). Keep the
violin's rosin until a test says otherwise: the measured cello rosin put
this model's window far too high (8.2), and the bass doc's "stickier bass
rosin" (§4.1) has no numbers.

### The recordings

| Set | What | Licence | Use |
|---|---|---|---|
| Iowa MIS bass 2012, singles (instrument-research `audio/iowa_mis/double_bass/`) | anechoic, Krutz bass with a C extension, two Earthworks omnis (stereo), single notes C1-G4, **ff only**, arco and pizz; ~20% of file names wrong by up to 3.4 semitones (§7.8) | "without restrictions" | library-mic IR (stereo; `double_bass_solo/` in the research), radiation target, the lowest notes' fundamentals (§7.4), losses |
| Iowa MIS bass 2012, runs (`double_bass_runs/`) | same bass, player and session, other takes: chromatic runs **pp/mf/ff**, stereo | as above | dynamics per string, attack swell, bow noise, losses, two-stage decay |
| Iowa MIS bass pre-2012 (`double_bass_pre2012/`) | anechoic, a Wurlitzer bass, another player, one cardioid (mono), runs pp/mf/ff | as above | the second bass: the spread a preset may cover (fuller low end, T1 101 Hz) |
| VSCO-2-CE Solo Contrabass | SusVib, SusNV, pizz, spic, trem, in a room; names an octave low | CC0 | tremolo (10.0/s, §6), a CC0 cross-check; SusNV as a possible onset bank (11.6) |
| Philharmonia double bass (the owner's zip) | 852 MP3s, names match the pitches (checked: E1 41.8 Hz, C1 33.3 Hz; a C extension): arco-normal from molto-pianissimo to fortissimo at four lengths and phrases, C1-G4; 13 single pizzicato notes plus phrases (incl. snap and pizz glissando); harmonics, tremolo, col legno, sul tasto/ponticello, articulations at mf | free to use, not to share as samples | **measure only, never fit or ship**: the perceptual distance, attacks and sustains with vibrato, fundamentals |

None of it is committed here. Decode to `~/data/iowa/bass/wav/{arco,pizz}`,
`~/data/iowa/bass-runs/wav/{arco,pizz}`, `~/data/iowa/bass-pre2012/wav/{arco,pizz}`
(instrument-research `audio/README.md` has the loops) and
`~/data/phil-bass/wav` (the owner's zip; a fresh session asks for it again).
Take every note's pitch from measurement, never from an Iowa file name.

### The PRs

Each keeps the violin, cello and viola bit-identical, except where a PR says
otherwise (11.1's keyswitch move changes which keys switch, not any sound):
compare `--check` hashes with a base build.

1. **Plumbing and a first bass from the research** (11.1).
   - **Keyswitches move down an octave, to C0-B0 (keys 12-23), for every
     instrument** (the owner's choice). The bass plays at sounding pitch, and
     its E1 (key 28) sat on the old range. `synth.json` `keyswitches`,
     `Keys::kKeyswitchLow`, `processEvents`, the scenarios that press
     switches (`tests/keyswitches.json`, `player-keyswitch-order.json`, ...),
     the info text and README. Check that the page's keyboard and the zone
     editor show C0. The PR text tells the owner that projects using C1-B1
     switches need their switches moved. The switch names go by position
     ("Lowest string" ... "Highest string"): "G / C" no longer covers a third
     tuning.
   - `model/defs/Bass.h` from bass doc §9: Spirocore Orchestra ¾ at 1.04 m
     (E1 28 / A1 33 / D2 38 / G2 43; Z₀ 3.78 / 2.74 / 1.99 / 1.47); the
     measured loss shelves to start (stopped 2.7 → 32/s, open 1.2 → 30/s at
     0.9 kHz); modes A0 67, T1 92, 130, 177, 414 Hz, a weak neck mode
     (50-100 Hz), masses the cello's x3-5 [T]; bridge hill 0.9 kHz, Q 2-3;
     the cello's force law (`forceZExp` 1.0), attack lift and swell to begin
     with.
   - The lowest string pitch per instrument (`Instrument` prepares every
     string for 40 Hz; the bass needs ~30 Hz with vibrato, bends and the
     extension): buffer sizes only, no change to the others' sound.
   - **Fourths, not fifths:** per instrument, the open strings' pure
     intervals (`openPureCents`), how far a slur stays on a string
     (`chooseString`'s `open + 7`), the note Avoid Open Strings stops on the
     string below (7 semitones up it; 5 on the bass) and the lowest note's
     floor (`openNote - 7`).
   - The library-mic IR from instrument-research `double_bass_solo/`
     (stereo, 16,384 taps) with a steep low cut near 55 Hz: the exported
     IR's −12 dB/oct below 54 Hz leaves ~20 dB too much E1 (bass doc §7.4).
     A first radiation target from the same response.
   - `RadiationShape`: monopole to ~200 Hz (§8), radius above the cello's,
     the bassist standing behind and left of the bass (shades from the
     cello's), Air Resonance at 67 Hz.
   - The Instrument switch gets "Double Bass" **appended** (index 3);
     `kInstrumentCount` 4; rows in `kLibraryIr`, `kBusTrimDb`, `kRoomPower`;
     a "Double Bass" preset category; `bass.json` with zone [28, 79]
     (E1-G5) [T]; `tests/bass.json`.
   - Tools: `SM_INSTRUMENT=bass`, `--instrument bass`; `iowa.py` reads the
     three Iowa bass layouts and labels notes by measured pitch; the tools'
     pitch floors reach ~28 Hz (`analyze.py --fmin`), and the per-partial
     tools take longer windows on low notes (as the research's `--low`).
   - **Before any tuning:** `string_lab sweep` on the bass E and G. The
     thermal friction has never run at these forces; if the window is
     nonsense there, that is the first problem, ahead of everything below.
   - **Cost:** time `prepare` with four instruments (8 voices in a multi;
     the browser test wants voices within 1.5 s) and the 16k-tap IR in the
     browser; share the bass's parts per process like the others.
   - CI: `performer_fuzz` and the strict stress on `instrument=3`, with a
     longer `--tail` (open plucks ring for seconds).
2. **Strings and the bowing window** (11.2).
   - Losses: `partial_q.py --iowa` on both basses' pizzicato against bass
     doc §7.5 (stopped Q 69 / 201 / 157 / 181 per band; open 144 / 248 /
     183 / 192), iterating on the totals as before.
   - Playability: `calibrate_force.py --instrument bass` (the stick test);
     `forceZExp` by `string_lab sweep` across the four strings; contact
     limits (`limitBeta`) within the playable β 1/26-1/6 (§6).
   - Dynamic range per string against the Krutz runs (pp/mf/ff); `vbPP`
     and `vbMax` per string.
   - Open strings (`openTuneCents`) and stopped tuning
     (`stoppedTuneCents`): the heavy strings flatten most.
   - Torsion: the string's torsional impedance against Wollman et al.'s
     7-11x f0 on the E (§2.2) [T].
3. **Body and wolf** (11.3).
   - Tune the modes against both Iowa responses (Krutz 67 / 92 / 130 /
     177 Hz with dips at 82 / 107 / 155; Wurlitzer 67 / 101 / 190).
   - The masses from the pizzicato: the synth's stopped partials near T1
     should decay ~1.9x faster than the shelf predicts and near A0 ~0.7x
     (§7.5): `partial_q.py` with a per-mode excess column. This stands in
     for the missing admittance.
   - The dense band's start: let the pizzicato decide (the cello's lesson).
   - **The default body is clean** (the owner's choice): no wolf by default,
     as neither Iowa bass has one (§5). `wolfMode` on T1 so the Wolf
     Eliminator works, and a wolfy body as a preset (T1 more mobile):
     `wolf_check.py --instrument bass` at 90-105 Hz on the E, A and D
     strings for that preset.
4. **Radiation and output** (11.4).
   - `radiation_target.py --iowa` against the Krutz ff singles (stereo),
     `combine_target.py --residual` for the low band: every half octave
     within ±3 dB.
   - **The lowest fundamentals** (a new acceptance test): E1-G1's first
     partial 26-32 dB under the second (Krutz; `fundamental_strength.py`
     on the bass, against the Iowa singles and the Philharmonia).
   - Per-string brightness (§7.1-7.2, both basses agree): G +1.1, D +0.2,
     A −0.5, E −0.7 dB per octave of harmonic number. Measure what the
     model gives before adding anything.
   - **The brightness tilt per instrument:** the Krutz bass gets no brighter
     from pp to ff (§7.2), the Wurlitzer a little at ff; the violin's 5 dB
     per octave of force (`kTiltDb`) moves into `InstrumentDef` and the bass
     gets its own, from `brightness_spread.py` on the runs.
   - Directivity (`radiation_lab directivity`): omni below ~200 Hz,
     front-back near 500 Hz (§8); add a dipole term only if the random
     patterns can't give it.
   - `room_power.py` and `--bus`; presets: the Krutz bass (default), a
     fuller low end (the Wurlitzer: T1 101 Hz, a gentler cut below A0), the
     wolfy body (11.3).
5. **Pizzicato** (11.5). More of the bass's playing than any other
   instrument's, so its own PR. `pizz_decay.py --iowa` against the
   two-stage targets (stopped early −55 / late −21 dB/s, −32 dB at 1 s;
   open −24 / −6, −18; the Wurlitzer −51 / −15): `vertT60`, `vertGain`.
   The early rate depends on pitch (−35 dB/s below 80 Hz, −64 above,
   §7.5); the cello's refit found the first stage hard to move without
   more damping at the bridge. The Philharmonia's 13 single plucks and
   phrases for listening and measuring.
6. **The bassist's hands and attacks** (11.6).
   - Hand (`HandDef`): Simandl fingering (a whole tone under the hand in
     the low positions, 1-2-4), so far more shifts; thumb position from the
     octave; a narrow chord span.
   - Vibrato per instrument (the depth is hard-coded at 26 cents): 5.2 Hz,
     19 cents, wider and faster up the neck (§6). Tremolo 10.0/s; its
     strong down/up asymmetry (1.74) if the stroke template allows.
   - Attacks: `attackLift` as the cello's, the swell fitted to the Krutz
     runs' onsets (`attack_sustain.py --instrument bass`, the Philharmonia
     bass measuring only). A clean start matters most here: three periods
     of E1 take 71 ms (§4.3).
   - Bow noise: `bow_noise.py` on both Iowa basses → `BassBowNoise.h`, a
     trim.
   - Onsets: none by default. VSCO's SusNV (CC0, non-vibrato, in a room)
     could become a bass onset bank as bigcat's is the cello's; try it only
     if the attacks still sound too clean.
7. **Evaluation and wrap-up** (11.7). `open_strings`, `harmonics_tuning`,
   `brightness_spread`, `fundamental_strength`, `perceptual.py --instrument
   bass` against the Philharmonia bass (by register; `--yardstick` Iowa vs
   Philharmonia); reference numbers in EVALUATION.md; MODEL.md "The double
   bass"; factory multis (a string quintet; cello and bass in octaves); a
   milestone plugin build.

### Decisions

- **Keys: sounding pitch; keyswitches at C0-B0 for every instrument** (the
  owner's choice, 11.1). Not a transposed bass (MIDI from a score is at
  sounding pitch), not a per-part range in the kit.
- **The default bass has no wolf** (the owner's choice): the measured
  basses have none. The Wolf Eliminator works on it, and a wolfy body is a
  preset.
- **The Philharmonia bass** (the owner's zip) is for measuring only, never
  fitted or shared, as the other Philharmonia sets.
- **"Double Bass" is the Instrument switch's fourth choice** (index 3:
  choices are released, so it is appended), its preset category "Double
  Bass", its zone [28, 79].
- **Four strings.** The C extension (the E string with a longer delay line,
  §2.1) waits until after 11.7: the keys below E1 are free once the
  keyswitches move, and both the Krutz and the Philharmonia basses have it,
  so it can be checked against them then.

### Left for later

- The C extension (above); a five-string bass (B0).
- The stage floor (§3.4): +3-6 dB below ~60 Hz with more low-mode damping.
- A flat-back body (§3.5): brace modes near 240 Hz, 180-200 Hz cut.
- Jazz pizzicato (low action, side of the finger) and snap pizzicato.
- The BYU directivity set, once its licence is confirmed (§1).

## Phase 13: what the robot still offers

Phase 12 used the robot-bowed cello G string (mdw Vienna part 1, type A, CC BY 4.0;
CLAUDE.md has the licence and the fetch) for one thing: the regime at each force,
speed and β. It holds more. The owner chose this order (December 2026); 13.1 needs
no download.

**What's saved** (instrument-research `data/mdw_bowed_responses/part1_TypeA_sample1.csv`,
6,000 points, read by `tools/mdw_window.py` from the clone next to this repo): per
point β, measured bow speed, mean force, the regime (H / M / A), level,
harmonic-to-noise, centroid, partials 1–30 re the total, and `f0_precise` (the
bridge force's pitch from partials 1–8; the partials agree to 0.03 cents on the
Helmholtz points; instrument-research #57). Each point is a steady 0.4 s window of
the bridge force. **Not saved:** the takes themselves (the attack before the window,
the nut force, the bow's own force and speed over time): those need the archive
again (14 GB, ~1 h: `tools/fetch_mdw_cello.py 17749111 TypeA ~/data/mdw`, then
stream it with `tools/analysis/mdw_stream.py`; the README there has each take's
layout).

- **13.1 Pitch, brightness and noise of the steady string** (done, #99:
  `tools/mdw_steady.py`; EVALUATION.md "The steady string against the robot"). One
  measurement PR, from the saved summary; replay on `string_lab tone` as
  `mdw_window.py` does. The plan was:
  - **Flattening**: the string's own pitch drop with force and β at each speed
    (Helmholtz points; cents re each run's lightest Helmholtz point, since the
    string's tuning may drift between runs). A first look: at β 0.025 and 5 cm/s,
    0 → −10 cents from 0.8 to 3.8 N. Then the model's string at the same points.
    If they agree, the fitted pitch constants (`openTuneCents`,
    `stoppedTuneCents`, `pontOrdTuneCents`, the allowance's dynamic and contact
    factors) could follow from the force instead; if not, the friction's
    flattening is the thing to fix.
  - **Brightness**: partials and centroid vs force and speed in Helmholtz
    motion (KB §2 corner rounding, §11.5). The synth's p → f brightening is about
    half the string's and half an output tilt (`InstrumentDef::tiltDb`, MODEL.md
    "Force-dependent brightness"): does the real string give more or less?
  - **Noise**: harmonic-to-noise of the steady string vs force and β (the
    string's share of the bow noise; the held tone's noise is fitted to
    recordings that include the player and the room).
- **13.1 found** (the cello G as the synth runs it, 1,649 points both hold in
  Helmholtz motion):
  - **Flattening**: both flatten with force and less with a faster bow, but the
    string's cents per newton hardly depend on β (−4 to −7 at 5 cm/s, −1 to −4 at
    10) while the model's grow with β: 2–6× the string's at the synth's points
    (β 0.065–0.11). Held notes are in tune (the fitted constants cancel it per
    dynamic); the pitch moves about twice too far with force within a note.
  - **Brightness**: the same colour at every point, but half the string's
    brightening with force (partials 11–30: +0.9 vs +1.7 dB per doubling), as
    MODEL.md assumed; the tilt stays.
  - **Noise**: within a few dB at β 0.04–0.1; nothing to change (Bow Noise).
  - **The glassy level**: −5.4 dB re Helmholtz (robot −9), not +0.2: 12.1–12.4 read
    it off WAVs normalised per stroke (`string_lab` `LAB_RAW=1` now).
- **13.1b Flattening that follows the force** (the owner chose A, December 2026; #100;
  EVALUATION.md "Flattening that follows the force"): Pressure (aftertouch) moves an
  open string's pitch as the real string's does. The open-string allowance takes back
  this model's excess flattening per newton on Pressure's share of the force
  (`InstrumentDef::flatExcess`, per string at nine dynamics, measured with
  `tools/pressure_pitch.py --fit`). Found on the way: this model's open strings flatten
  far more than the real one only at slow bows (pp), and its stopped notes no more than
  the real string, so only open strings get it. Swells (the dynamic) were already held in
  tune by the allowance fitted per dynamic, as players do (13.1's "swells" was loose).
  Not taken: B, refit the friction for flattening as well as the window; C, leave it.
- **13.2 Attacks from rest** (done, this PR; EVALUATION.md "Attacks from rest against
  the robot"). The plan was: each part-1 take starts from rest; extract the attacks
  outside the repos and measure a Guettler diagram. Found on the way: part 1's ramp
  isn't ~0.25 s everywhere (30 ms to over 2 s, with β and force), and mdw has a
  purpose-made Guettler set (Zenodo 13374477: β 0.0786, 0.15–3.35 m/s² × 0.28–4 N,
  four string types, six sessions each), now measured too (`tools/mdw_guettler.py`;
  the robot's side reproduces the paper's mean attack time, 9.4 vs 10.3 periods).
  **The model's attacks are too easy**: on the Guettler grid it succeeds on 46% against
  the string's 25%, in 2.5 periods against 9.4; in the Schelleng sweep's own starts
  (`tools/mdw_attack.py`, each take's own bow) it settles 4 periods sooner (median).
  Enhanced Thermal's h(u) was picked for attack quality before there were measured
  attacks.
- **13.3 The nut force** (done, this PR): counting slips from the bridge and nut forces
  didn't beat the spectral labels on the model's known slips (43% at the nut, 73% at the
  bridge; double slipping read as single), so the labels stay. The store keeps the nut
  force; `string_lab drive` writes the model's.
- **13.2b (the owner's choice) The attacks**: A, refit the friction (h(u), the heat paths)
  to the Guettler set and 12.4's window together (redoes 12.4's refits); B, leave the
  string and judge by ear first (the performer plays the attacks and recorded onsets
  dress them); C, leave it.
- **Later**: parts 7–8 (to 12 N near the bridge: the window's upper edge, the
  raucous ceiling at ff, the top of Pressure; 14–29 GB each), then types B and C
  and other samples of type A (how strings of one type vary).

## Phase 12: sul ponticello

Companion research: instrument-research `docs/bowed_strings/sul_ponticello.md`
("pont doc", December 2026). It found that "sul ponticello" is two sounds, and
measured both on recordings and on a robot-bowed string. The synth has had one
Contact Point control since Phase 5 (KB §11.2; MODEL.md "Playability
assistant"): past c = 0.58 the force falls below the players' line, so near the
bridge the string drops into multiple slipping (the glassy kind).

### What the research says, and where the synth stands (12.1's baseline)

- **Two kinds** (pont doc §1, §3.1). Inside the narrowed window the string stays
  in Helmholtz motion: louder (v_b/β), nearly the same colour. Below its floor
  (F_min ∝ v_b/β²) it slips several times per period: the fundamental collapses
  (the glassy *sul pont*). One cellist (Good-sounds, CC BY) played the first at
  mf and f (+3 to +4 dB re middle, the fundamental within 1 dB, the centroid
  +0.1 to +0.2 harmonics) and the second at p (the C string's fundamental 19–37
  dB down, more with a faster bow). **The synth's cello at contact 0.85 makes the
  glassy kind at every dynamic**: at mf and f it is 1–3 dB *quieter* than
  middle, its fundamental 13–15 dB down, its centroid +1.7 to +2.7 harmonics
  (`tools/ponticello.py --goodsounds`).
- **Noise is the glassy kind's clearest marker** (pont doc §3.2). Poppy Crum's
  violin at pp (CC0), sul pont − normal: level −4.9, fundamental −9.9, partials
  5–10 +6.7, centroid +1.44 harmonics, **harmonic-to-noise −11.7 dB**. The
  synth's violin (pp, contact 0.85): level −5.1, centroid +1.65 (both close),
  fundamental −18.0 (twice as deep), harmonic-to-noise **−4.7** (`--poppy`).
- **Sul tasto** (the same recordings): the synth at contact −0.85 is 8 dB
  quieter than middle and loses 5–8 dB above the 15th partial; the cellist was
  2–5 dB quieter with the same colour.
- **The robot-bowed string** (mdw Vienna part 1, string type A, CC BY 4.0; pont
  doc §3.3): the measured window's floor near the bridge, and how a light bow
  there splits into multiple slipping (slow bow) or irregular motion (fast bow).
  The string's floor fits F_min ≈ 0.00068/β² N at 5 cm/s and rises with bow
  speed (× 2.5 at 10 cm/s, × 6.5 at 20). `tools/mdw_window.py` replays every
  measured point on the model's open G string (string_lab, no body, as the
  robot's rigid monochord) and classifies both bridge forces the same way: the
  model's floor is 2.5× the string's at 5 cm/s, right at 10 and 0.7× at 20 (it
  hardly follows bow speed); at the lightest forces it is irregular where the
  string slips several times per period; its glassy motion has the measured
  fundamental and centroid but no added noise (+1.7 dB, measured −4.4) and no
  drop in level (+0.7 dB, measured −9; 13.1: a measuring artefact, −5.4 after
  12.4). EVALUATION.md "Sul ponticello".
- **Bow width matters most near the bridge** (pont doc §1.3): the ribbon spans a
  large part of the bow–bridge distance there. The synth's two contact points
  merge into one close to the bridge (MODEL.md "Bow width"), the reverse.
- **Where the noise comes from.** The robot's glassy bridge force is only 4.4 dB
  noisier than its Helmholtz; the violin recordings' 11.7 dB includes the player
  (a steady robot leaves out the hand's own fluctuations). So part of the gap is
  the string's (the model: +1.7 dB) and part the player's.

### The PRs

Each keeps contact ≤ 0 bit-identical unless it says otherwise (12.2 changes
tasto too), and every instrument's ordinario: compare `--check` hashes with a
base build.

- **12.1 Measure** (done, #92): `tools/ponticello.py --poppy / --goodsounds`
  (instrument-research's measures, the same maths), `tools/mdw_window.py`
  (the model's string at every robot-measured point), `string_lab`'s
  `LAB_SECONDS`; the baseline in EVALUATION.md "Sul ponticello". No sound
  changes.
- **12.2 Two kinds of ponticello** (done; the owner chose A):
  - A: a **Ponticello Style** parameter (Ordinario ↔ Glassy), at the end of
    `defineParams`, linkable in multis.
  - B: no new control: the dynamic chooses, as the cellist did: the force stays
    inside the narrowed window at mf–f (pont ordinario: force near the geometric
    mean of F_min and F_max at that β) and drops below its floor at p and pp.
    Loses a loud glassy sound, which scores ask for.
  - Done: **Ponticello Style** (`bow.pontStyle`, 0 Ordinario .. 1 Glassy,
    default 1 = the old law bit for bit); Ordinario's force a share of the
    players' line per string (`InstrumentDef::pontOrdLine`); the speed trade
    (the bow slower near the bridge in Ordinario, faster over the fingerboard
    always) and a tilt that no longer follows the contact (tasto louder and
    brighter). Hysteresis is left to the string (pont doc §1.4).
  - Moved to 12.3/12.4: Glassy's depth (violin pp too deep, cello C at p too
    shallow) and its force not rising with bow speed. The model's own floor
    doesn't follow bow speed (`mdw_window.py`), so 12.4 comes first for that.
  - Targets: cello mf/f +3 dB, fundamental within 2 dB, centroid within 0.5
    harmonics; cello C at p fundamental 20–35 dB down; violin pp to Poppy's
    numbers within their spread. Check `calibrate_force.py`, `window_map.py`,
    `open_strings.py`, `brightness_spread.py` (ordinario untouched).
- **12.3 Glassy unsteadiness** (done; was "bow width near the bridge"). The
  plan was three contact points and partial-slip noise at the string. Run as
  the synth runs it (12.1 had measured a bare string: one point, no rosin
  noise, plain Thermal), the string's glassy noise is already within 2 dB of
  the robot's (−2.6 / −4.4 dB), so more points could buy at most that. The gap
  is the player's: Poppy Crum's violinist added +6 to +9 dB of noise between
  the harmonics at 250 Hz–4 kHz; the synth's fell. No existing noise control
  moved it; a fast force wobble near the bridge only (15% rms at 20 Hz) gives
  the players' shape and level (`InstrumentDef::glassyJitSd`: violin, viola;
  the cellist's collapse was clean, so not the cello or bass). A third contact
  point stays an idea if the string's last 2 dB matter.
- **12.4 The string's window against the robot** (done; the owner chose the full
  change, December 2026). The contact's heat sensitivity doubled on the slow paths
  (`heatScale` 1.5), the moving hair's cooling kept (`moveScale` 4), the slip drop's
  floor 0.6 everywhere: the same regime as the robot 75–76% (was 61–69%), the floor
  rising with speed ×1.66 / ×3.5 (robot ×2.5 / ×6.5; was ×1.4 / ×2.5). Refitted with
  it: open-string allowances, the cello's stopped C and D, the cello's and violin's
  attack swell and radiation targets, the ponticello fits. EVALUATION.md "The
  string's window". Still open: the glassy bridge force's level (robot −9 dB, model
  −5.4; 13.1: was read as 0 off peak-normalised WAVs), the violin's held mid band against the Philharmonia. Before: make the
  model's floor follow bow speed as the string's does (as the synth runs it:
  2.1× the string's at 5 cm/s, 1.2× at 10, 0.8× at 20), and its lightest forces
  slip periodically rather than irregularly (`mdw_window.py`), keeping
  Demoucron's points (`string_lab sweep`) and the calibration. The ceiling near
  the bridge needs part 7 (part 1 stops at 4 N). Then the other string types in part 1 (B, C) and part 7 (4–12 N
  at β 0.02–0.07) if needed.
- **12.5 Bow tilt** (the owner: yes; done): `bow.tilt`, 0 flat .. 1 tilted,
  0.5 the bow before. The ribbon's width and share, an output shelf for the
  brilliance (pont doc §1.3: a 45° tilt +1 to +5 dB on partials 6–50 near the
  bridge; the waveguide's points are too coarse to give it), the partial-slip
  noise, and the bounce's compliance (docs/MODEL.md "Bow Tilt",
  EVALUATION.md "Bow tilt").
- **12.6 Viola, bass, presets, docs** (done): Ordinario's open strings retuned
  near the bridge on all four (`pontOrdTuneCents`, to the cellist's +0.7 cents;
  the bass E's share 0.8); the viola's glassy depth 0.7 (`glassyDepth`); presets
  Sul Ponticello Ordinario and Cello Sul Ponticello; MODEL.md; the write-back in
  instrument-research's sul_ponticello.md §3.1 and §4.1 (EVALUATION.md "The viola
  and bass, presets").

### Decisions

- **The control: A**, a Ponticello Style parameter (the owner, December 2026).
- **Bow tilt: yes** (12.5).
- **The mdw Vienna data is cleared** (the owner, December 2026): CC BY 4.0, so
  it may be fitted and fitted parameters shipped, with credit (README). Raw
  archives stay outside the repo (`~/data/mdw/`); the per-point summary is in
  instrument-research `data/mdw_bowed_responses/`.

## Ideas not done yet (with why)

- **From the perceptual distance (Philharmonia, docs/EVALUATION.md), by size:**
  1. ~~Soft attacks~~: done (the attack swell): 53.4 → 41.6, attack 72 → 47.
  2. ~~Shimmer~~: mostly done (the shimmer PR): band against band 0.85 → 1.56 dB
     (recordings 2.55). Bow Wander (a drifting bow under the player's
     corrections) was tried and left out: the level sagged, and at a steady
     level the owner wasn't convinced. The rest: rooms (the recordings'
     studio adds some), players' larger vibrato, their note shaping.
  3. Vibrato: defaults moved to 26 cents after 0.1 s; its centre now
     wanders, so it no longer rings (ring 11.7 → 8.3 dB, recordings ~7).
     Notes that would be open strings are now stopped on the string below
     (left-hand PR).
  6. Fundamentals around 400–450 Hz (G4–A4 on the D string) are weak: A4's
     is 15–29 dB under the recordings' re partials 2–4
     (`tools/fundamental_strength.py`; mp included / mf–f only). Body
     radiation below B1−, and the open A loading the bridge at 440 Hz.
  4. The calibration target: VSCO's mics are ~7 dB brighter above 500 Hz than
     Philharmonia's; the synth follows VSCO. Choose (or average) deliberately.
  5. ~~Attack rise~~: per dynamic now within ~15 ms of the recordings except
     mp (174 vs 201) and the note-length effect a keyboard can't know.

- **Brightness from the bow, not the output:** the string now gives about
  half of the recordings' p→f brightening; the tilt (5 dB per octave of
  force) does the rest. The other half may be in the friction (slip-pulse
  width) or the dynamics mapping (VSCO's p/f may span more than vel 45/110).
- **The open G at the softest dynamics** sits at the edge of its window (a
  pp trim on the G keeps it clean); its allowance spans 5 cents p→ff.
- **Open strings' treble** (2–4 kHz) still rings longer than in the few
  measured plucks (Q 478 vs 273): open and stopped strings share the
  string's own rates.

- **"Character vs ease"** (KB §5.8): a body whose stronger, less damped low
  modes also make it harder to play. The body controls change only the
  radiated sound today.
- **Bit-identical browser and native builds**: own `pow`/`exp`/`sin` in
  `model/`, so the browser-vs-native check can cover chaotic passages again
  (it uses `tests/chord.json` because of chaos; `docs/EVALUATION.md`).
- **Odd-meter bowing**: separate quarters through a 3/4 bar can land the next
  downbeat on an up-bow (the bow is just past the 40% rule). Players hook
  two up-bows or re-take there.
- **Attack style** (player doc §2.1): the direction of attack imperfection
  (choked/articulate vs loose/soft) as a style control.
- **Hair tilt** as a colour/onset control (player doc §1.2), via the bow
  width's force split; overlaps Softness.
- **String-crossing lead, bow/finger asynchrony, KTH phrase timing**: they
  need the next note, which a live keyboard can't give without latency.
- **A "window width" control** (player doc §6.3): from fully assisted to raw
  physics, for expressive controllers; MPE and breath profiles.
- **Ricochet** and a real bow-bounce degree of freedom (KB §11.1); snap
  (Bartók) and left-hand pizzicato; col legno.
- **The kit's reverb** is ~40% of the browser's CPU: a synthkit PR (wasm SIMD
  for its FFT convolution).

## How each phase is checked

- synthkit's checks on every PR: render `--check`, the stress test,
  browser-vs-native (plugin builds only at milestones).
- The evaluation recipes and reference numbers are in
  [EVALUATION.md](EVALUATION.md).
- Model checks:
  - `string_lab sweep` (a Schelleng wedge; Demoucron's pp/mf/ff points inside)
  - pitch per note within a few cents on stopped notes (`tools/analyze.py`)
  - attack transients within the KB's limits (≤ 90 ms multiple slipping,
    ≤ 50 ms creak)
  - spectral comparison against the VSCO-measured response
- Listening on the PR's Pages preview.
