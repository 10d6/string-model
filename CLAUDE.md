# String Model — notes for Claude

String Model is a synth built on synthkit (the `synthkit/` submodule, pinned).
The owner plays it and gives feedback; Claude writes the code and opens PRs.
The owner tests via the PR's GitHub Pages preview, and installs the plugin zips
from CI at milestones.

## Ground rules

1. **`synthkit/API.md` is the contract.** Work in this repo needs only that
   page plus this repo. Don't read synthkit's source to build the synth; if
   the page is missing something, note it and fix the doc in a synthkit PR.
2. **Don't edit `synthkit/` here.** Kit changes go to the synthkit repo; this
   repo then moves the submodule to the new commit in its own PR.
3. **Real-time safety** (API.md §4a): no allocation, locks, I/O or exceptions
   in `start`, `release`, `render`, `processGlobal`, `processEvents`, `tune`,
   `allocateVoice`. Allocate in `prepare`. No `throw`/`catch` anywhere.
4. **Stable identifiers.** Parameter IDs, `synth.json` `id`, `pluginCode`,
   `vendorCode` and `bundleId` never change once released. Patches store real
   units.
5. **Verify by rendering** before every PR: `--check` passes, and listen to
   (or look at) the renders when the change is audible.
6. Escape hatches and custom state (API.md §4, §5a) are the way to do unusual
   things. A feature moves into the kit when a second synth needs it.
7. **Porting a browser sketch?** Use the Web Audio blocks (`sk::wa`, API.md
   §8a), which match the browser's nodes sample for sample, and compare the
   port's renders with the sketch's. Input from the page that isn't a
   parameter is a message (§9b); a look of the synth's own is `ui/page.js`
   (§9a), with `ui/style.css` for styling either page.

## Fresh workspace

A new session starts without the toolchains. Install them first (Ubuntu; the
same script CI uses):

```
git submodule update --init
synthkit/tools/ci/deps.sh native && synthkit/tools/ci/deps.sh web && synthkit/tools/ci/deps.sh plugin
```

Playwright/Chromium for the browser test: usually preinstalled (try
`NODE_PATH=$(npm root -g)`), else `npm install --no-save playwright@1.48.2 &&
npx playwright install --with-deps chromium`. synthkit's CLAUDE.md has more
(pluginval, a local JUCE checkout).

## Commands

```
cmake -S . -B build -G Ninja && cmake --build build   # Release by default (-DCMAKE_BUILD_TYPE=Debug for a debug build)
./build/stringmodel_render --check . --out build/renders
./build/stringmodel_render tests/chord.json --out x.wav
./build/stringmodel_render --params
python3 synthkit/tools/stress.py build/stringmodel_render 300 --tail 5   # random playing: every note must stop (API.md §10); plucked open strings ring > 3 s
cmake -S . -B build-strict -G Ninja -DSM_KEYCHECK_STRICT=ON && cmake --build build-strict --target stringmodel_render   # the key check aborts on any break (test builds only)
python3 synthkit/tools/stress.py build-strict/stringmodel_render 40 --tail 5   # stress with the key check as a tripwire (CI; the cello: --tail 8 instrument=1)
python3 synthkit/tools/stress.py build-strict/stringmodel_render 20 --tail 8 --multi multis/duo.json room.mix=0   # a multi (CI: duo, octaves, trio)

# the model, offline (docs/MODEL.md)
./build/string_lab sweep 1 62 0.13                 # Schelleng map, open D
./build/string_lab tone 2 71 0.3 1.2 0.05 x.wav    # one stroke: pitch, slips/period, temperature
./build/instrument_lab hold 69 12 0.7              # held note: bow changes, dips, attack time
./build/instrument_lab attacks 5                   # attacks as played: periods from the first slip to Helmholtz
./build/instrument_lab hand 3 24                   # the left hand: a two-octave scale on one string, its shifts
LAB_SLIPS=1 ./build/instrument_lab slurs 3         # same-string slurs: slips per period once the finger is down
./build/instrument_lab chord 62 69                 # double stop: force and slip rate per string
./build/instrument_lab sympathy 67                 # each string's level: sympathetic ringing
python3 tools/calibrate_force.py [--instrument cello]   # Helmholtz window (stick test) vs the playability assistant
./build/radiation_lab                              # radiation vs its target, stereo difference per band
./build/radiation_lab calib > model/data/RadiationCalib.h   # after changing the radiation, a radiation target or a body shape (CI: calib-check)
python3 tools/analyze.py build/renders/legato-scale.wav   # spectrogram, level, pitch per note
python3 tools/partial_q.py --data ~/data/phil/wav         # each partial's decay (Q) after a pluck vs the Philharmonia: the string's losses
./build/string_lab guettler 1 62 0.1 enhanced     # attacks from rest: perfect / within 50 ms
./build/radiation_lab character                    # body controls per third-octave band
./build/radiation_lab directivity                  # radiation patterns: per octave band, semitone to semitone
python3 tools/room_power.py [--instrument cello]    # each Space's wet/direct power (after changing the room or radiation level)
python3 tools/room_power.py --bus [--instrument cello]   # the shared room at its defaults vs Room 20% (kBusTrimDb; should print ~0)
SM_INSTRUMENT=cello ./build/instrument_lab hold 50 4 0.7   # any lab on the cello (default: the violin)
python3 tools/analyze.py x.wav --fmin 58           # the cello's low notes need the lower pitch floor
python3 tools/window_map.py                          # the cello's coupled windows: contact point x force, speed pinned
python3 tools/schelleng_check.py                     # the cello D string's window vs Galluzzo's measurement
python3 tools/wolf_check.py                         # the cello's wolf: the six acceptance tests (cello doc §5)
python3 tools/wolf_check.py --simple --string 1     # the wolf as played: beat, rate, regime per note and dynamic
python3 tools/partial_q.py --instrument cello --iowa ~/data/iowa/cello/wav/pizz --dyn pp,mf,ff   # cello losses vs Iowa
python3 tools/open_strings.py --instrument cello    # cello open strings under the bow
python3 tools/pizz_decay.py --iowa ~/data/iowa/cello/wav/pizz   # cello pizzicato's two-stage decay vs Iowa
printf '2.5 69 1 .6\n2.95 69 0 .5\n3 74 1 .6\n4 74 0 .5\n' | ./build/bowing_lab 0.5 92 3 4   # bow direction, rebows

# evaluation scripts (docs/EVALUATION.md has the reference numbers)
python3 tools/open_strings.py                      # open strings in tune under the bow
python3 tools/harmonics_tuning.py                  # natural/artificial harmonics
python3 tools/harmonic_timbre.py --data ~/data/phil/wav   # harmonics' timbre vs the Philharmonia (harmonic vs arco, partials 2-6)
python3 tools/mod_check.py                         # the mod matrix: every source and destination, Solo and Poly (CI; 45 s)
python3 tools/arp_check.py                         # the arpeggiator: every step on every instrument, bit for bit the notes played by hand (CI; 1 min); --presets: how evenly the arpeggio presets speak
python3 tools/scale_check.py [-v]                  # retuned scales: every note at the scale's own pitch, every instrument; Key Sound, bend curves (CI; 30 s)
python3 tools/eq_check.py                          # the instrument's EQ: its curve on every Output, Solo, Poly and room; nothing when off or flat (CI; 10 s)
python3 tools/voices_check.py                      # a multi's highest / lowest / rest zones: which voice plays which note, and the pedal under an arpeggio (CI; 20 s)
python3 tools/portamento_glide.py                  # Portamento: glide times on slow slurred leaps
python3 tools/brightness_spread.py --vsco "<VSCO>/Strings/Solo Violin/Arco Vib" [render ...]   # f - p colour vs the recordings
python3 tools/force_brightness.py                  # the string alone (string_lab): brightness vs bow force
python3 tools/fundamental_strength.py --data ~/data/phil/wav   # 1st partial re 2-4 per note vs the recordings
./build/key_tests                                  # every way a note starts and stops (model/Keys.h, the performer; docs/MODEL.md "Keys")
./build/performer_fuzz 50 && ./build/performer_fuzz 50 doubled  # key handling: random fast playing; all keys up -> the bow lifts; one key -> one note (SM_INSTRUMENT=cello too)
python3 tools/intonation_check.py                  # Intonation Style: scale, double stops
python3 tools/vibrato_extent.py                    # Vibrato Shaping
python3 tools/pizz_decay.py "<VSCO>/Strings/Solo Violin/Pizz"   # two-stage decay vs recordings
python3 tools/note_pitch.py tests/spiccato.json    # pitch per note of any scenario
LAB_HF=1 tools/bow_change_gap.sh 69                # automatic bow change gap
python3 tools/perceptual.py --data ~/data/phil/wav [--json out.json]   # perceptual distance to the Philharmonia recordings (2.5 min)
python3 tools/perceptual.py --compare a.json b.json [--by-note] # two builds: note by note, per dynamic
python3 tools/perceptual.py --yardstick             # recording vs recording
python3 -I tools/listen/make_test.py --out ~/listen/strings.html   # blind listening test vs the Philharmonia notes, all four instruments (private: never commit or publish the page)
python3 -I tools/listen/analyze.py ~/listen/strings.json results.json   # ratings vs each perceptual term (docs/EVALUATION.md "Listening test")
tools/listen/build_versions.sh && python3 -I tools/listen/make_test.py --out ~/listen/attacks.html --preset attacks   # 13.2b: today's, pre-12.4 and the compromise friction, attack and sustain rated apart (EVALUATION.md "Attacks and sustains by ear")
python3 tools/attack_sustain.py --phil ~/data/phil-cello/wav --bigcat ~/data/bigcat --iowa ~/data/iowa/cello/wav/arco --json a.json   # cello attacks and sustains by register (3.5 min)
python3 tools/attack_sustain.py --compare a.json b.json        # two builds: what moved, per register and dynamic
python3 -I tools/make_onsets.py ~/data/bigcat model/data/CelloOnsets.h   # the cello's recorded onsets (bigcat, CC0)
python3 -I tools/onset_level.py ~/data/bigcat      # the onsets' noise-to-tone ratio vs the recordings (fits InstrumentDef::onsetGain)
python3 tools/take_quality.py --instrument cello --iowa ~/data/iowa/cello/wav/arco --bigcat ~/data/bigcat --list   # each take's steadiness: pitch, drift, slips, wandering tone (EVALUATION.md "Unsteady takes"; the fitting tools' --screen skips flagged takes)
python3 -I tools/bow_noise.py --iowa ~/data/iowa/cello/wav/arco --bigcat ~/data/bigcat --screen   # the held tone's noise per string/dynamic/band vs the recordings (7 min; --header regenerates data/CelloBowNoise.h, then refit bowNoiseTrimDb)
python3 tools/attack_sustain.py --instrument viola --phil ~/data/phil-viola/wav --iowa ~/data/iowa/viola-pre2012/wav/arco --json a.json   # viola attacks and sustains (2.5 min)
python3 -I tools/make_onsets_iowa.py ~/data/iowa/viola-pre2012/wav/arco model/data/ViolaOnsets.h --single ~/data/iowa/viola/wav/arco --screen   # the viola's recorded onsets (the Iowa violas)
python3 -I tools/onset_level.py --instrument viola ~/data/iowa/viola-pre2012/wav/arco   # the viola onsets' level vs the Iowa runs (fits onsetGain, onsetTrimDb; 20 s)
python3 -I tools/bow_noise.py --instrument viola --iowa ~/data/iowa/viola/wav/arco,~/data/iowa/viola-pre2012/wav/arco --screen   # viola held-tone noise (--header model/data/ViolaBowNoise.h)
python3 -I tools/bow_noise.py --instrument violin --goodsounds ~/data/goodsounds --fill --screen   # violin held-tone noise vs the Good-sounds notes (mf only; 1 min; --header model/data/ViolinBowNoise.h)
python3 tools/partial_q.py --instrument viola --iowa ~/data/iowa/viola/wav/pizz,~/data/iowa/viola-pre2012/wav/pizz --dyn mf,ff   # viola losses vs both Iowa violas
python3 tools/pizz_decay.py --iowa ~/data/iowa/viola/wav/pizz,~/data/iowa/viola-pre2012/wav/pizz   # viola pizzicato's two-stage decay
python3 tools/radiation_target.py --iowa ~/data/iowa/viola/wav/arco build/stringmodel_render - 3   # viola radiation residual (every half octave within ~±3 dB)
python3 tools/wolf_check.py --instrument viola --simple --string 0 --notes 63-67   # the viola's (mild) wolf
python3 tools/perceptual.py --instrument viola [--json v.json]   # perceptual distance to the Philharmonia viola, by register (2 min; --yardstick, --compare a.json b.json)
./build/admittance_lab viola ../instrument-research/data/bridge_admittance/maestre2013_viola.csv   # the bridge's |Y_hh| vs Maestre et al.'s measured viola (violin, cello too): third-octave bands
SM_INSTRUMENT=bass ./build/string_lab sweep 0 28 0.2  # the bass E's window (labs and tools take bass / --instrument bass)
python3 tools/analyze.py x.wav --fmin 28           # the bass's low notes
python3 tools/fundamental_strength.py --instrument bass --data ~/data/phil-bass/wav   # E1-G1's weak fundamentals vs the Philharmonia bass
python3 tools/iowa.py ~/data/iowa/bass/wav/arco/*.wav   # the Iowa bass layouts (2012 singles: labelled by pitch, not name)
python3 tools/partial_q.py --instrument bass --iowa ~/data/iowa/bass/wav/pizz,~/data/iowa/bass-runs/wav/pizz --dyn mf,ff --cache ~/data/pq_krutz.json   # bass losses (refits reuse the cache: ~1 min)
python3 tools/calibrate_force.py --instrument bass; python3 tools/window_map.py --instrument bass --vb 0.05,0.1,0.2   # the bass's windows
python3 tools/dynamic_range.py --instrument bass --iowa ~/data/iowa/bass-runs/wav/arco --cache ~/data/dr_bass_runs.json   # pp/mf re ff per string, string balance (8 min; ~1 min once cached)
python3 tools/attack_doubling.py --instrument bass --iowa ~/data/iowa/bass-runs/wav/arco [--json a.json]   # period-doubled attacks and the held tone's regularity per string/dynamic vs the Iowa runs (6 min the first time, then ~10 s; --compare a.json b.json; cello: --iowa ~/data/iowa/cello/wav/arco)
python3 tools/wolf_check.py --instrument bass --simple --string 1 --notes 41-43 --param body.coupling=2   # the bass's wolf (none at coupling 1)
python3 tools/pizz_decay.py --iowa ~/data/iowa/bass/wav/pizz,~/data/iowa/bass-runs/wav/pizz --cache ~/data/pizz_krutz.json --quiet   # bass pizzicato's two-stage decay: open and stopped by pitch (7 min, then ~1 min cached)
python3 tools/radiation_target.py --iowa ~/data/iowa/bass/wav/arco build/stringmodel_render - 3   # bass radiation residual (and bass-runs; data/README.md has the target's recipe)
python3 tools/brightness_spread.py --instrument bass --iowa ~/data/iowa/bass-runs/wav/arco   # the bass's pp->ff colour vs the Krutz runs (InstrumentDef::tiltDb)
python3 tools/attack_sustain.py --instrument bass --phil ~/data/phil-bass/wav --iowa ~/data/iowa/bass-runs/wav/arco --json a.json   # bass attacks and sustains by register (10 min; the swell)
python3 -I tools/bow_noise.py --instrument bass --iowa ~/data/iowa/bass/wav/arco,~/data/iowa/bass-runs/wav/arco --screen   # bass held-tone noise (20 min; --header model/data/BassBowNoise.h, then refit bowNoiseTrimDb)
python3 tools/treble_crest.py --data ~/data/phil-bass/wav [render ...]   # how click-like the bass's treble is per note vs the Philharmonia (after changing the radiation's patterns)
python3 tools/release_decay.py [render ...]   # how fast a bass note dies after the release vs the Iowa singles' untrimmed tails (the Philharmonia's are faded)
python3 -I tools/sustain_wander.py build/stringmodel_render cello   # the held tone's slow life (level, brightness, partials, pitch) vs the Good-sounds players, vibrato off (Tone Wander; violin too)
python3 -I tools/double_stop_beats.py build/stringmodel_render vib.depth=0   # beats in held double stops: depth, regularity, rate (the double-stop ear)
python3 -I tools/double_stop_interval.py build/stringmodel_render   # how much a double stop's interval and shared partials move (frozen: a comb)
python3 tools/radiation_target.py --iowa ~/data/iowa/cello/wav/arco build/stringmodel_render - 3 --by-string --json a.json   # each string's own colour residual (any source; VSCO by first-position string)
python3 tools/string_colour.py a.json b.json   # two such measurements -> InstrumentDef::stringColourDb (String Colour; --gate for measuring-only data)
python3 tools/goodsounds.py ~/data/goodsounds cello   # the Good-sounds takes present: pack, mic, class, dynamic (docs/EVALUATION.md "Good-sounds: the cello")
python3 tools/radiation_target.py --goodsounds ~/data/goodsounds cello build/stringmodel_render - 3   # the cello's output vs the Good-sounds cellists, per band
python3 tools/shift_target.py data/cello/radiation_target.csv iowa.txt gs.txt   # move a target by the mean residual below 1 kHz (then gen_radiation.py, radiation_lab calib, room_power.py)
python3 tools/attack_sustain.py --instrument cello --goodsounds ~/data/goodsounds --json a.json   # cello attacks vs the Good-sounds cellists (4 min)
python3 tools/ponticello.py --poppy                # violin pp: sul pont - normal vs Poppy Crum's pairs (pont doc §3.2; 10 s)
python3 tools/ponticello.py --goodsounds           # cello open strings: ponticello/tasto - middle vs the Good-sounds cellist (pont doc §3.1)
python3 tools/mdw_window.py [--rows] [--bare]      # the cello G string's window at every robot-measured point, run as the synth runs it (mdw part 1; 3 min; --bare: string_lab's defaults)
python3 tools/mdw_steady.py [--bare] [--json a.json]   # the steady Helmholtz string vs the robot: flattening, brightness, noise, level by force/speed/beta (13.1; 1 min)
python3 tools/pressure_pitch.py [--instrument cello] [--holdout] [--off]   # how far Pressure moves a held note's pitch vs the robot's law (13.1b; 40 s; --off: without the correction; --fit: InstrumentDef::flatExcess, after changing friction, string, the allowance or the dynamics law)
python3 tools/mdw_guettler.py [--truth] [--bare]   # attacks from rest vs mdw's Guettler set (6,000 robot attacks, beta 0.0786): share and periods to Helmholtz (13.2; 1 min; reads instrument-research data/mdw_guettler/)
python3 tools/mdw_attack.py [--bare]               # the part-1 takes' own attacks, each replayed with its measured bow (13.2; 6 min; needs ~/data/mdw/attacks_TypeA_sample1, instrument-research mdw_attacks.py)

# browser page (API.md §11)
cmake -S . -B build-web -G Ninja -DCMAKE_TOOLCHAIN_FILE=synthkit/cmake/wasm32-wasi.cmake && cmake --build build-web   # Release by default, like every build here (CMakeLists.txt)
node synthkit/web/test/browser-test.cjs build-web/web/stringmodel.html build-web/test tests/crescendo.json   # the scenario CI compares against native (ci.yml SCENARIO)
node synthkit/web/test/bench-web.cjs build-web/web/stringmodel.html tests/chord.json   # browser speed

# plugins (API.md §12)
cmake -S . -B build-plugin -G Ninja -DSYNTHKIT_PLUGIN=ON -DSYNTHKIT_WEB_UI_DIR=$PWD/build-web/web && cmake --build build-plugin
```

## This synth

- Read `docs/MODEL.md` before changing the model, `docs/PLAN.md` for the
  standing decisions, the owner's open questions and the backlog, and
  `docs/HISTORY.md` for what each PR did, what was tried and dropped, and
  the lessons (read them before a model change). Physics claims come from
  10d6/instrument-research's KB (cite §). Keep the docs in their lanes: a PR
  adds its line to HISTORY.md's timeline, moves anything it settles out of
  PLAN.md, and puts measurements in EVALUATION.md.
- `model/` stays free of synthkit (plain C++20) so the labs can test it.
- The instrument runs in `processGlobal`; the kit's voices are silent key
  trackers. Don't move sound into voices: the strings will share a bridge.
- Parameters the instrument reads use `smoothing(0)` and are smoothed in the
  performer on its own clock: bowing is chaotic, so kit smoothing (per
  control block) makes renders depend on the host block size.
- The radiation target was measured against VSCO-2-CE recordings (CC0;
  fetch with 10d6/instrument-research `tools/fetch_vsco.sh`, never commit
  them). After changing the string's spectrum, rerun
  `tools/radiation_target.py <Arco Vib dir> build/stringmodel_render - 3`:
  every half-octave band should stay within about ±3 dB. The cello's was
  measured against the Iowa arco: `radiation_target.py --iowa
  ~/data/iowa/cello/wav/arco build/stringmodel_render - 3` (MODEL.md "The
  cello" has how its target and Library Mic IRs were made).
- After changing the string or friction, rerun `string_lab sweep` and check
  the Schelleng map still holds Demoucron's pp/mf/ff points, and update
  MODEL.md. After changing the string, bridge or assistant, rerun
  `tools/calibrate_force.py`: every row should straddle 0 with margin.
- After changing the string's losses, the bridge or the body, rerun
  `tools/partial_q.py`: the stopped/open median Q per band should stay near
  the recordings' (docs/EVALUATION.md).
- After changing the string, friction, the brightness tilt or the
  performer's dynamics law, rerun `tools/brightness_spread.py` (f − p within
  ~1 dB of VSCO per band). After changing the key logic (`model/Keys.h`,
  the performer's keys, `processEvents`), run `key_tests`, `performer_fuzz`
  (single and doubled, violin, cello, viola and bass) and the stress test (both modes),
  and add a case to `tests/key_tests.cpp` for each bug found. Every key
  event is routed once, in `Keys`: the instrument and the kit's voices must
  hear the same notes. The key check (`Performer::audit`, `checkKeys`,
  docs/MODEL.md "The key check") runs in the tests every millisecond and
  in the synth while the owner plays, quietly (a status line in the Model
  panel, the console, a toast only if "Alert me" is ticked): a report (the
  owner sends the console details) is a path no test reaches: reproduce it,
  fix it, add the case. The key check's findings also go into the kit's
  diagnostics report (API.md §10a; `ctx.diag`, names in MODEL.md "The key
  check"), so a report the owner sends shows them among the events; the
  widget stays as the live alert. A test in `tests/key_tests.cpp` runs
  only if `main()` has its `RUN(...)` line.
- Keyswitches are the kit's (`synth.json` `keyswitches`, API.md §4): check
  `e.keyswitch`, never the note number (the voice strip's Transpose and Scale
  move other keys before `processEvents`).
- **Phase 9 (multis)** is done (docs/HISTORY.md "Phase 9" has the measured
  costs: each part is a whole instrument, so idle parts sleep). The factory
  multis are Duo, Octaves, String Trio, Voiced Trio and Tape Violins (docs/MODEL.md "Voices").
- **Multis are on** (docs/MODEL.md "Voices"): each voice is a whole
  instrument. A zone's gain is plain volume on the output (`noteGain`),
  never the bow. New presets need a `"zone"` (violin [55, 103], cello
  [36, 88], viola [48, 96], bass [28, 79]). A scenario's `"multi": "duo"` is looked up next to the scenario
  file, so put a multi inline in a scenario outside `tests/`. What every
  voice builds the same way is built once per process in `prepare`
  (`preparedRadiation`, copied; `preparedIrs`, shared with
  `wa::Convolver::shareImpulse`; the kit shares the reverb's spaces; no
  `std::mutex` on wasm32-wasi): a voice is prepared when a
  layout first uses it (synthkit #98), and the kit's browser test wants voices within 1.5 s of the first keys
  (start-up included; 500 ms before synthkit #57: `main` sat at 510-525 ms on
  GitHub's runners, most of it the kit reverb's first build). In the
  shared room (`ctx.bus().shared`) a voice sends its room feed with
  `ctx.send()` and its own reverb only rings out; its level is calibrated to
  the bus's actual default, −6 dB (`kSend`, `kBusTrimDb`). Linked controls
  are `synth.json` `links` (docs/MODEL.md "Voices"): each entry is a plugin
  host parameter (`mix.link.<id>`), so add to the end and never remove one.
- **Poly** (docs/MODEL.md "Poly"): `Polyphony` Poly gives each key a
  player of its own (`kPoly` 4: `body_` plus `extra_`, whole instruments,
  one each of the current type, re-set on the audio thread at an Instrument
  switch: keep `Instrument::prepare` allocation-free once sized,
  `reprepare_tests`).
  Solo must stay bit-identical (its loop is untouched; Poly's runs in
  `polyLoop`). After changing it, replay the test scenarios with
  `chord.poly=1` on the strict build and run the Poly stress lines in CI.
  Poly Load (`chord.polyLoad`) Full must stay bit-identical too; Light
  (one shared radiation, no sympathy in players 1-3) is replayed with
  `chord.polyLoad=1` as well.
- **Players** (docs/MODEL.md "Players"): Player 1 must stay bit-identical
  (every Player effect is skipped for it). Others are seeded by their number
  and may be late: the instrument's queue holds absolute due times (`due_`)
  and markers for keyswitches, and nothing overtakes. After changing it, run
  `tests/player-keyswitch-order.json` and the strict stress as a late player
  (CI does: `player.number=3 player.timing=50`). The player doc's §4.1
  (instrument-research) has the research.
- **Modulation** (docs/MODEL.md "Modulation"): per-note sources reach the
  instrument only through `modulated(note, kD_…)`, never a bare `ctx.get`. A new
  continuous parameter gets `.modulatable()`, a line in the `Dst` enum and in
  `kDst` (same order, its range), and a place in `tools/mod_check.py`. New
  presets carry `"patchVersion": 2` and the mod wheel's route.
- **The arpeggiator** (docs/MODEL.md "The arpeggiator"): the instrument takes its
  notes from `ctx.events()` in `processGlobal` (`hear()`), never from
  `processEvents`, which sees only the keys. `Keys` knows the keys down,
  `Sounding` the notes sounding: ask the right one. After changing either, run
  `tools/arp_check.py` and the strict stress with `arp.on=1 arp.gate=150` and
  `arp.on=2` (CI does). A kit control that acts on voices does nothing here
  unless the synth applies it.
- **Scales** (docs/MODEL.md "Scales"): in the performer a key only names a note; how
  high it is comes from `pitchOf(note)`, never from the number (string choice, slur
  distances, chords, harmonics). `exact(note)` (a retuned scale) means no
  shading of its pitch. The open strings stay in their own tuning (the owner's
  choice). After changing any of it, run `tools/scale_check.py`, `key_tests` and the
  stress with `--patch tests/patches/scale-*.json` (CI does); piano-tuned
  renders stay bit-identical.
- **EQ** (docs/MODEL.md "EQ"): belongs between the body and the mics; it runs on
  the mics' output and the room's feed, which is the same sound. Anything new that
  hears the body must go through it (`instrumentEq`); check with `tools/eq_check.py`.
- **Memory** (docs/MODEL.md "Voices", Memory): a voice's four instruments take turns
  with two sets of strings' memory (`strings_`), so only `body_[cur_]` and `body_[old_]`
  may ever run or be reset; radiation copies share their patterns (`coef_`: never
  written once built). Anything big that only the sounding instrument needs belongs
  with these, not once per type. `reprepare_tests` checks both.
- **Sleep** (docs/MODEL.md "Sleep"): a silent instrument (under −110 dBFS
  for 0.5 s, no key, no bow) runs only its performer until a string is
  touched. Renders' silent tails and notes after a long silence therefore
  differ in bits (not in sound) from a build without sleep: for
  bit-identical A/B through silences, build both with `-DSM_NO_SLEEP=ON`.
- After changing friction, string, bridge or the open-string allowance, also
  run `tools/open_strings.py` and `tools/harmonics_tuning.py`; after changing
  the performer's bowing rules, `bowing_lab` (no mid-note rebows); after
  pizzicato or string changes, `tools/pizz_decay.py`. Compare with the
  reference numbers in `docs/EVALUATION.md` and update them.
- The Philharmonia violin samples (the owner supplies the zip) are free to
  use but must not be shared as samples: never commit them. Decode to WAV
  outside the repo; `tools/perceptual.py` (docs/EVALUATION.md) measures
  against them. Run it before and after an audible change and compare
  (`--compare`); mind its blind spot (the body's fine structure).
- The performer's player habits (Intonation Style, Vibrato Shaping, Metric
  Emphasis, Portamento) follow instrument-research's
  `player_technique_and_responsiveness.md` (cite §). Model what players
  measurably do, not what they say (docs/HISTORY.md "Lessons").
- **Speed** (docs/MODEL.md "Speed"): the body's and bridge's mode banks use
  `F4` (`model/Simd.h`) so they vectorise on every compiler; keep each sum's
  order when touching them, and check a speed change is bit-identical
  (`--check` renders' hashes against `main`). The one exception is `dot`
  (the decimator, the mic patterns; #107): output only, never in the strings' loop. Open strings merge their
  segments (docs/MODEL.md "Open strings"; their junctions hold still while
  open): for bit-identical A/B of a string change, build both with
  `-DSM_NO_MERGE=ON` (as `-DSM_NO_SLEEP=ON`);
  String Rate Half (`string.rate`, docs/MODEL.md "Lighter strings") reads its
  delays differently (`Delay::readPair`, `kernel`), and has its own shelf and
  tuning (`halfTrebleDb`, `kHalfLate`): after changing the string or friction,
  compare it with Full (EVALUATION.md "String Rate"; `LAB_HALF=1` in
  `instrument_lab`). Full stays bit-identical when Half changes.
  A change to `BowedString::step`'s junctions must keep `stepMerged`
  and `unmerge` in step with it. `bench-web.cjs` and timing
  renders are noisy in the workspace (2 cores): take the best of several runs.
- **Tests and tools play `tests/patches/reference.json`** (the defaults until #111, which
  every reference number was measured at), never `init`: the defaults are the
  owner's taste and may move. A new test or tool does the same; the presets and
  multis cover the defaults (`--check`, CI's "as they ship" stress).
- Bowing is chaotic: judge changes over several notes/strings/dynamics,
  A/B against a base build in a worktree (at the current `main`), and keep
  margins in test expectations. docs/EVALUATION.md has the techniques,
  docs/HISTORY.md the lessons; read them before a model change.
- **Data outside the repo** (never commit it): the Philharmonia violin WAVs
  (the owner's zip, decoded to e.g. `~/data/phil/wav`; the tools take
  `--data`), VSCO-2-CE (`fetch_vsco.sh` from instrument-research: Arco Vib,
  Pizz and Trem for the solo violin), the KB (clone 10d6/instrument-research
  next to this repo). A fresh session has none of it: fetch VSCO, ask the
  owner for the Philharmonia zip. docs/EVALUATION.md "The recordings" has
  every set's licence and what it may be used for.
- **Phase 8 (cello)** is done (docs/HISTORY.md "Phase 8"; the constants
  still shared by every instrument are in docs/PLAN.md). Each instrument is
  an `InstrumentDef` (`model/defs/`); the synth prepares them all and
  switches without allocating. A change meant for one instrument must leave the other's renders unchanged: compare
  `--check` renders' hashes with a base build (8.1 kept the violin
  bit-identical). On the cello, check the bowing window with
  `tools/calibrate_force.py --instrument cello` (the stick test; a
  periodicity test of the output passes irregular slipping, KB §7.3), and
  the wolf with `tools/wolf_check.py`. The cello's companion research is
  instrument-research `docs/cello_modelling_data.md`. The mdw Vienna
  (Zenodo) datasets were on hold for Phase 8 and are cleared since Phase 12.
- **Phase 10 (viola)** is done (docs/HISTORY.md "Phase 10"), built from
  the violin (the viola's A, D, G carry the violin's impedances; only the C
  is heavier). Companion research: instrument-research
  `docs/bowed_strings/viola_modelling_data.md` ("viola doc"). Labs and tools
  take `SM_INSTRUMENT=viola` / `--instrument viola` (`tools/evalkit.py`
  `instrument_arg`). The violin and cello stay bit-identical.
- **Phase 11 (double bass)** is done through 11.6b and #73
  (docs/HISTORY.md "Phase 11"), built from the cello; the C extension and a
  release are open (docs/PLAN.md). Companion research:
  instrument-research `docs/bowed_strings/double_bass_modelling_data.md`
  ("bass doc"). Keyswitches moved to C0-B0 for every instrument in 11.1 (the
  bass plays at sounding pitch). The violin, cello and viola stay
  bit-identical.
- **Phase 12 (sul ponticello)** is done (docs/HISTORY.md "Phase 12").
  Companion research: instrument-research
  `docs/bowed_strings/sul_ponticello.md` ("pont doc"). Two kinds: Helmholtz
  near the bridge (louder, same colour) and the glassy multiple slipping below
  the window's floor. Measure with `tools/ponticello.py --poppy` (violin pp vs
  Poppy Crum, CC0) and `--goodsounds` (cello open strings vs the Good-sounds
  cellist), and the string's window with `tools/mdw_window.py` (the robot).
  `Ponticello Style` (`bow.pontStyle`, 12.2): 1 Glassy, the default, is the
  law before Phase 12 bit for bit; 0 Ordinario (`InstrumentDef::pontOrdLine`
  per string; check with `ponticello.py --style 0 --instrument ...`). Since
  12.2 tasto is louder and brighter (the speed trade); contact 0 stays
  bit-identical. Glassy unsteadiness (12.3, `InstrumentDef::glassyJitSd`:
  violin, viola) touches only the glassy kind past contact 0.58. `string_lab`
  runs a bare string by default (one point, no rosin noise, plain Thermal):
  `LAB_WIDTH`, `LAB_SHARE`, `LAB_NOISE` and `enhanced` make it the synth's
  (`mdw_window.py` sets them); `LAB_FJIT`/`LAB_FJITHZ` wobble the force;
  `LAB_HEAT`, `LAB_MOVE`, `LAB_HFLOOR`, `LAB_HSPEED`, `LAB_TDROPE` set the
  friction on both contact points. Since 12.4 the friction is fitted to the
  robot (`heatScale` 1.5 on the slow heat paths, `moveScale` 4 on the moving
  hair's, `hFloor` 0.6): after changing it, rerun `mdw_window.py`, the force
  calibration on all four instruments, `open_strings.py` and `perceptual.py`
  (EVALUATION.md "The string's window" has 12.4's numbers). `Bow Tilt`
  (`bow.tilt`, 12.5): 0.5 is the bow before bit for bit; its brilliance is an
  output shelf (the ribbon is below the waveguide's resolution); measure with
  `tools/bow_tilt.py [--instrument ...]`. 12.6: Ordinario's open strings carry
  `InstrumentDef::pontOrdTuneCents` (fitted to the cellist's +0.7 cents near the
  bridge) and the viola's glassy kind `glassyDepth` 0.7; Phase 12 is done.
- **Phase 13 (the robot's other measurements)** (docs/HISTORY.md "Phase 13";
  13.2b settled: the friction stays as 12.4 fitted it, docs/PLAN.md "Decisions"):
  13.1 (flattening, brightness, noise of the steady string: `tools/mdw_steady.py`,
  EVALUATION.md "The steady string against the robot") works from the saved
  summary in instrument-research (`f0_precise` there, #57); 13.2 (attacks) and
  13.3 (the nut force) need the mdw archive fetched again (~1 h). `string_lab`
  writes its WAV normalised to the stroke's peak: compare levels between strokes
  only with `LAB_RAW=1` (float, N), as the mdw tools do. 13.1b: Pressure moves an open
  string's pitch as the robot's string does (`Performer::flatCents`,
  `InstrumentDef::flatExcess`; 0 at Pressure 0, so renders without Pressure stay
  bit-identical); after changing the friction, the string, the open-string
  allowance or the dynamics law, refit with `tools/pressure_pitch.py --fit` (the
  lab's `LAB_FLAT=0` turns it off) and check `--holdout`. 13.2–13.3: attacks from rest
  against the robot (EVALUATION.md "Attacks from rest against the robot"):
  `string_lab drive` replays a measured bow (and writes the nut force,
  `BowedString::nutWave`); the Guettler set (Zenodo 13374477, CC BY 4.0) is
  range-fetched by instrument-research `tools/fetch_mdw_guettler.py` (500 MB per string
  sample) and summarised in `data/mdw_guettler/`. After changing the friction, rerun
  `mdw_guettler.py`: the model's attacks were too easy (46% of the grid vs 25%), but
  not by ear (13.2b's listening test; `-DSM_FRICTION_CANDIDATE=ON` is its compromise
  friction, a test build only).
- **mdw Vienna (outside the repo, never commit the archives):** Lampis,
  Chatziioannou, Mayer, "A collection of bowed responses of cello strings",
  parts 1–8, Zenodo, **CC BY 4.0, cleared by the owner (December 2026)**: may
  be fitted, credit it (README). Robot-bowed cello G strings on a rigid
  monochord: bow force, speed, bridge and nut force at 50 kHz over Schelleng
  grids (β 0.02–0.2, 0.1–4 N at 0.05 / 0.1 / 0.2 m/s; parts 7–8 to 12 N). Each
  archive is one solid 7z block (14–29 GB, ~1 h at 3–4 MB/s): fetch whole with
  instrument-research `tools/fetch_mdw_cello.py 17749111 TypeA ~/data/mdw`,
  read it as a stream (`tools/analysis/mdw_stream.py`, no extraction: 74 GB of
  CSV), summarise with `mdw_summarise.py` then `mdw_regimes.py`. The per-point
  summary is committed there (`data/mdw_bowed_responses/`); `mdw_window.py`
  reads it from the clone next to this repo.
- **Good-sounds (outside the repo, never commit):** MTG/UPF's single notes (violin, cello and
  others; studio, close Neumann + side AKG, A = 442 Hz, rated good or deliberately bad; cello
  open strings labelled by bow speed and contact point), fetched from Zenodo 4588740 by HTTP
  range requests into `~/data/goodsounds/` (docs/EVALUATION.md "Good-sounds: the cello" has
  the packs and the layout). The owner prefers its players to Iowa's. Licence: the Zenodo
  record is ambiguous (CC BY 4.0 / CC BY-NC 4.0), and the owner wants no non-commercial
  strings; the cello notes in MTG's own Freesound packs ("Cello single notes", 133 sounds:
  the good notes the cello's target is fitted to; "other cello recordings"; "played
  badly") are CC BY 3.0 per sound. Fit only to notes MTG released there, and credit it
  (README). The violin's are in MTG's Freesound pack "Violin single notes" (141 sounds,
  CC BY 3.0, close Neumann only; each sound's `good-sounds-id` is the dataset's note id):
  the violin's second body (Body Fit: Good-sounds, docs/MODEL.md "Body fit") is fitted to
  exactly those.
- **Bass data (outside the repo, never commit):** the two Iowa MIS basses in
  10d6/instrument-research `audio/iowa_mis/double_bass{,_runs,_pre2012}/`
  (free of restrictions, may be fitted; take pitch from measurement, the
  2012 file names are often wrong), decoded to
  `~/data/iowa/bass{,-runs,-pre2012}/wav/{arco,pizz}`; the owner's
  Philharmonia double bass zip (852 MP3s; measuring only, never fitted or
  shared) decoded to `~/data/phil-bass/wav`; a fresh session asks for it
  again.
- **Viola data (outside the repo, never commit):** the two Iowa MIS violas,
  in 10d6/instrument-research `audio/iowa_mis/viola/` (2012: anechoic,
  stereo single notes, ff only) and `viola_pre2012/` (runs, pp/mf/ff),
  decoded to `~/data/iowa/viola/wav/{arco,pizz}` and
  `~/data/iowa/viola-pre2012/wav/{arco,pizz}` (its `audio/README.md` has
  the loops): free of restrictions, so they may be fitted. The owner's
  Philharmonia viola zip (974 MP3s; measuring only, never fitted or
  shared) decoded to `~/data/phil-viola/wav`; a fresh session asks for it
  again.
- **Cello data (outside the repo, never commit):** the Iowa MIS cello
  (anechoic; arco and pizzicato pp/mf/ff, a run of notes per file; free of
  restrictions, so it may be fitted for shipped parameters) decoded to
  `~/data/iowa/cello/wav/{arco,pizz}`, and the owner's Philharmonia cello
  zip decoded to `~/data/phil-cello/wav`, and the Karoryfer × bigcat cello (CC0,
  `git clone --depth 1 https://github.com/sfzinstruments/karoryfer-bigcat.cello ~/data/bigcat`:
  the one cello the workspace can download; no vibrato, close-miked, names an octave low).
  After changing the attack, the bow's noise, the cello's spectrum or its pitch, run
  `tools/attack_sustain.py` before and after; after changing the swell, the output chain or
  the onsets, `tools/onset_level.py` too; after changing the friction's noise or the held tone,
  `tools/bow_noise.py` (EVALUATION.md "Attacks and sustains by register"). VSCO-2-CE has only a cello section
  (its library-mic curve, replaced in 8.5, is kept in `data/cello/` for
  reference). `pip install librosa` for instrument-research's
  `body_response.py`. A fresh session: ask the
  owner for the Philharmonia zips again (the workspace can't download them). The Iowa
  cello is in 10d6/instrument-research `audio/iowa_mis/cello/{arco,pizz}` (FLAC; its
  `audio/README.md` has the decode command).

## Working with the owner

- **Branch from `origin/main` and open each PR against `main`.** Never stack
  a PR on another unmerged branch: GitHub retargets a stacked PR only if the
  branch below is deleted on merge, so #9 once merged into the Phase 6
  branch instead of `main` and needed #10. If work depends on an open PR,
  branch from it but target `main` (the PR then carries both commits).
- A plain `git fetch origin` may not update `origin/main` in this clone:
  use `git fetch origin main:refs/remotes/origin/main`.
- GitHub through `gh api` (REST; GraphQL is blocked):
  - open a PR: `gh api repos/10d6/string-model/pulls -f title=… -f head=BRANCH -f base=main -F body=@file`
  - edit its text: `gh api -X PATCH repos/10d6/string-model/pulls/N -F body=@file`
  - CI status: `gh api "repos/10d6/string-model/actions/runs?branch=BRANCH&per_page=1"`
  - a job's log: `gh api repos/10d6/string-model/actions/jobs/ID/logs`
  - re-run failed jobs: `gh api -X POST repos/10d6/string-model/actions/runs/ID/rerun-failed-jobs`
  - plugin build by hand (PRs build them anyway): `gh api -X POST repos/10d6/string-model/actions/workflows/ci.yml/dispatches -f ref=BRANCH -F 'inputs[plugins]=true'` (zips in the run's Artifacts)
- The owner merges PRs, plays the Pages preview
  (`https://10d6.github.io/string-model/pr/N/`), and listens to before/after
  clips sent with each change. Describe changes in plain terms: what to
  listen for, what was measured.
- The owner's standing choices are in docs/PLAN.md "Decisions" (among them:
  plugin builds on for every PR since #39; player habits on at moderate
  defaults; an endless bow). Questions left to the owner are in its "Open
  questions": don't start one until the owner chooses.
- New parameters go at the end of `defineParams` (API.md doesn't say whether
  hosts key parameters by position); `ui/layout.json` places them on screen.

## CI

Every PR: native checks (`--check`, `key_tests`, `reprepare_tests`, `performer_fuzz` single and doubled on all four instruments, and the stress test on a strict build where the key check aborts on any break: every instrument, the three multis, a late Player, Counter, Poly and the arpeggiator), the browser page (Chromium test + browser-vs-native
comparison on `tests/crescendo.json` (`chord.json` until 12.4); chaotic passages diverge between the two
builds, see `ci.yml`), a Pages preview linked on the PR, and plugin builds for Windows,
macOS and Linux (plugin check, pluginval, auval; a zip per OS in the run's
Artifacts, ~15 min). Plugins also build for `v*` tags (which publish a release)
and when CI is run by hand (Actions → CI → Run workflow, "plugins" ticked), not
for pushes to `main`. The steps live in `synthkit/tools/ci/`.
