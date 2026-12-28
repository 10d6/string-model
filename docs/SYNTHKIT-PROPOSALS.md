# Proposed synthkit changes for String Model's multis

A brief for a session working in **10d6/synthkit**. It stands on its own:
read this, then synthkit's `API.md` and `CLAUDE.md`. Each item is one
synthkit PR (API.md updated with the code, as always). Afterwards String
Model moves its submodule in its own PR (String Model's Phase 9, the
multis, is in its `docs/HISTORY.md`).

All of it is done; the sections below are kept as the record of what was
asked and why.

## Status (checked against synthkit c19fd70, December 2026)

| | | |
|---|---|---|
| S6 shared effects bus | done | synthkit #48; String Model uses it from M4 (#47) |
| S3 keyswitches | done | #49; String Model uses it from M1 |
| S1 zone gain | done | #50; String Model applies it in M3 |
| S4 messages from parts | done | #51 |
| S5 the synth's findings | done | #52; String Model logs its key check from M1 |
| S2 part index | dropped | the owner's call: String Model's Player parameter is set by hand (M5) |
| S7 idle parts | not needed | String Model does it itself (M2) |
| S8 lit keys | done | synthkit #43; its browser test checks it since #93 |
| S9 non-ASCII text in `synth.json` | done | synthkit #53 (UTF-8 as written) |
| S10 `dsp::Reverb::prepare` cost in a multi | done | #53: the spaces built once per process; `wa::Convolver::shareImpulse`. String Model's copy workaround is gone |
| S11 widget `ctx.onMessage` options | done | #53 |
| S12 the bus's defaults in API.md | done | synthkit #93. (A saved multi leaves out the whole bus when all of it is at its defaults, not field by field.) `sendDb` in `BusInfo` not added: not needed |
| S13 the browser test's first chord | done | synthkit #57: the test allows 1.5 s |
| S14 the sequencer's Latch turned off | done | synthkit #85 |
| S15 the scale, as a synth sees it | done | synthkit #95: `ctx.retuned()`, `ctx.scalePitch()`, `VoiceContext::bendOffset()`. Two locked keys could be told apart already (a note-off comes between; in a multi the router puts one before a re-press too, so a part sees neither as a fault): documented in #93. String Model's workarounds are gone |
| S16 the pedal in zones by note | done | synthkit #94: `"sustainPedal": false`; String Model sets it |

## Background: String Model

[10d6/string-model](https://github.com/10d6/string-model) is a physically
modelled violin and cello on synthkit (submodule now at 195ed02, #46, with
`features.multi` still off). It works unlike the kit's other synths:

- **The whole instrument runs in `processGlobal`**: four strings coupled
  through one bridge, a bow, a left hand, a body (modal radiation with a mic
  pair, or a convolved library-mic IR), then the kit's `dsp::Reverb` as the
  room. The kit's voices are **silent key trackers** (for the page's lit
  keys and voice count). `processEvents` routes every key through its own
  `Keys` class and queues events for the instrument at their samples.
- **Bowing is chaotic**: tiny differences (block splitting, smoothing)
  change the notes, so its renders are compared bit for bit.
- **Keyswitches** C1–B1 (24–35) pick the string (C1–E1) and the
  articulation (F1–B1) by `ctx.setParam`. They make no sound.
- **The room is part of the model**: in the Modelled output it's fed by the
  radiation's power response (the sound radiated every way), not by the
  stereo mic signal. A distance trim re-gains direct + room with each
  space's measured wet/direct power and the room level.
- **A key check** (the synth's own diagnostics) posts `keys.check` messages
  to a widget in the page when a rule about keys breaks.

The owner wants String Model as a multi for **duets, quartets and fuller
unison sounds like a small section**. These are the gaps found, in the
order suggested. The owner wants **S6 (a shared effects bus) before String
Model converts**, keeping separate rooms as an option.

## S6. A shared effects bus (first: the owner's next kit step)

**Today:** each part has its own effects; §5b lists "a shared effects bus" as
not here yet. In a quartet, four parts mean four reverbs (four times the
cost) and possibly four different rooms.

**Wanted:**
- The multi has **one shared bus** with its own effects (at least the kit's
  `dsp::Reverb`, `kReverbSpaces`), its own settings (Space, level, …) saved
  in the multi, shown once on the page (e.g. at the top of the rack beside
  *Layers and splits*), and host parameters (`mix.bus.*`).
- **Each part sends to it.** For kit synths, a send level per part
  (post-fader) is enough. **A synth that sounds in `processGlobal` needs to
  write its own send signal**: String Model's room feed isn't its output.
  For example `GlobalContext::send(L, R)` (or a send buffer in `io`) that
  the part fills each block; when the synth doesn't write one, the kit sends
  the part's output at the part's send level.
- **The synth can read the shared bus's settings** (the space and level
  that apply to it) in `processGlobal`, for things like String Model's
  distance trim. Read-only.
- **Separate rooms stay possible:** per part, "shared bus" or "own effects"
  (the default: shared bus). With own effects the part keeps today's
  behaviour exactly (String Model runs its own reverb). A synth needs to
  know which applies (a flag in the context), so it either writes the send
  or runs its own room, never both.
- A plain engine (not a multi), and a multi of one part, sound exactly as
  today: the `--check` "one part equals the engine" comparison must still
  hold sample for sample.
- Real-time rules as everywhere (§4a): the bus is prepared up front, with
  no allocation when parts are added.

**Tests:** a factory multi in `examples/basic` using the bus; `--check`
loudness at block sizes 512 and 37; the bus's tail ends in silence (with
`delay.mix=0`-style controls for stress); state round-trip in the plugin
with automation of the bus's level.

## S3. Keyswitches in multis

**Today:** keyswitches are plain notes to the kit, so in a multi they only
reach parts whose zone covers them, and the voice strip's Transpose and
Scale move them before `processEvents` (§4). String Model undoes
`sk.transpose` itself (§4 allows it), but a Scale other than Chromatic snaps
keyswitch keys to scale notes (C♯1, the G-string switch, plays C1 in C
major), and *Set up… → split* puts the switches in the lowest zone only.
§5b lists keyswitches as not here yet.

**Wanted (the owner chose this):** a synth declares its keyswitch range,
e.g. in `synth.json` `"keyswitches": { "lo": 24, "hi": 35 }` (or per-key
names, so the page's keyboard can label and colour them). Then:
- keys in the range skip zones, `sk.transpose` and `sk.scale`, and reach
  **every part listening on the event's channel** (as CCs do in §5b), with
  their note-offs following the note-on as other notes do;
- in a plain engine they skip Transpose and Scale too;
- the arpeggiator and sequencer don't take them as notes;
- `MidiEvent` marks them (`e.keyswitch`, say), so a synth needn't re-check
  the range.
- Optional: the page's keyboard draws the range differently.

**Tests:** a multi with a split where a keyswitch below the split changes a
parameter in both parts; Transpose ±12 and a Scale leave the switch keys
alone; a held switch survives a layout change.

## S1. `MidiEvent::gain` for synths that sound in `processGlobal`

**Today:** §5b says the engine applies a zone's gain "to the whole voice".
A synth whose voices are silent gets no fade at all, so a crossfaded zone
plays at full level.

**Wanted:** at least document it in §5b: "A synth that makes its sound in
`processGlobal` reads `e.gain` in `processEvents` and applies it itself (a
level, not a velocity: keep the timbre)." Consider a `--check` multi test
that fails when a zone fade has no effect on loudness, so a synth that
forgets is caught. (String Model will scale its strings' output by the
playing note's gain: the owner chose plain volume.)

## S2. The part's index

**Today:** a synth isn't told which part it is (`PrepareInfo`, the
contexts). Two parts with the same patch and the same notes make identical
samples, and a deterministic synth can't decorrelate them.

**Wanted:** `PrepareInfo::part` (0…7; 0 in a plain engine), or a per-part
seed, stable across save/load and kept when a part moves down a place
(which may mean it's the *place*, as with the host parameters, §5b; say
which in API.md). String Model will use it as the default for a "Player"
parameter, so *Add voice* with the same preset gives a second player rather
than a copy.

## S4. Messages from parts

**Today:** §9b doesn't say what happens to `ctx.post` in a multi: whether the
page hears every part's messages or only the selected part's, or how it
tells them apart, and whether `sk.send` goes to the selected part or all.

**Wanted:** documented behaviour, and a way to know the part:
`sk.onMessage(id, (…values, part) => …)` or a `part` field, with `sk.send`
going to the selected part (and an option for all). String Model's key-check
widget would then say "part 2: …".

## S5. A synth's own entries in the diagnostics report

**Today:** §10a's report has the page's MIDI and each part's events, but a
synth can't add its own findings. String Model's key check (bow on with no
key down, a stray held key, more voices shown than presses) posts messages
to its own widget instead.

**Wanted:** a real-time-safe way for a synth to log a finding into its
part's diagnostics ring, e.g. `ctx.diag(code, note, a, b)` with the synth's
own codes and a name table declared in `defineMessages`-style setup, shown
in `engine.parts[i].events` as `["synth", code, …]`, and a count in
`counts`.

A real case (the owner's report, 2026-11-28, a Keystation Mini 32 MK3 in
Chrome): E5's note-off never reached the page, the note bowed on until the
key was pressed again, and the re-press cleared it. String Model's `Keys`
dealt with the re-press first (a note-off to the voices, then the note-on),
so the kit's report said `represses: 0` and nothing in it marked the event.
The finding was only in String Model's own widget. (Done in synthkit #52. String Model kept its widget as the live alert and
sends its findings to the report too.)

## S7. Idle parts (optional, after measuring)

**Today:** every part in use runs `processGlobal` every block. For String
Model each part is a full physical model, whose body and room ring after the
last note, so idle parts may cost nearly as much as playing ones (to be
measured in String Model's 9.2).

**Possible:** the synth tells the kit it's silent (`ctx.idle()` from
`processGlobal`, or a `Synth::silent()` query), and the kit skips its
`processGlobal` until the next event or parameter change. String Model can
also do this inside `processGlobal` itself, so this is only worth doing if
another synth wants it.

## S8. The page's lit keys after a stuck note (cosmetic)

From String Model's stuck-note hunt (its PR #39): a stuck note cleared by
pressing its key again on the on-screen keyboard stays lit until a MIDI
release for that key arrives (the page keeps its own record of incoming
MIDI). Not mentioned in API.md as fixed; check whether it still happens, and
if so, let a page key press/release clear its lit state.

## S9. Non-ASCII text in `synth.json` breaks the build (a bug, found in M1)

At synthkit 40e6ea3, a `synth.json` with any non-ASCII character fails to
compile: the generated `<name>_embedded.cpp` writes the file's bytes into a
`char` array as ints, and bytes above 127 are narrowing errors
(`narrowing conversion of '195' from 'int' to 'char' [-Wnarrowing]`).
String Model's keyswitch names ("Martelé", "Sautillé") hit it. The
workaround is JSON escapes (`"Martel\u00e9"`), which the page and the
engine decode correctly. Fix: write the bytes as `unsigned char` (or cast
each, or use a string literal with `\x` escapes), and add a non-ASCII name to
`examples/basic`'s `synth.json` (and a preset) so `--check` covers it.

## S10. `dsp::Reverb::prepare` builds every space in every instance

**Found in String Model's M3** (turning `features.multi` on). A multi
prepares all 8 parts up front, plus the bus. Each part's synth prepares its
own `dsp::Reverb`, and `Reverb::prepare` builds all five spaces' image-source
early reflections and levels them. In a String Model multi that is 9 reverbs,
and callgrind puts `Reverb::prepare` at **~93% of the multi's start-up**
(after String Model cached its own expensive part, the radiation's
calibration).

- **Natively**: a String Model multi starts in ~0.57 s against ~0.1 s for one
  part.
- **In the page**: from the first click to the first sound, `main` (one
  part) takes 0.2–0.35 s and the multi 1.0–1.3 s.
- That makes the kit's `browser-test.cjs` fail ("computer keyboard didn't
  start voices": the first chord is checked 500 ms after the audio starts,
  before the parts are ready). It also means a second's silence at the first
  click.

**Wanted**: the spaces depend only on `(sampleRate, weightHz)` and are
read-only once built. Build them **once per process** for each pair and
share them across every `dsp::Reverb` (a static cache, guarded by a mutex
natively; the page's engine is single-threaded, and wasm32-wasi has no
`std::mutex`). Each instance keeps only its own delay lines and convolver
state. Then a multi costs one reverb's build, not nine.

- **Measure**: `examples/basic` as a multi of 8 parts, start-up before and
  after, native and in the page.
- **Test**: a reverb's renders bit-identical before and after.

(Building the spaces lazily, at a part's first use, would also work, but it
would allocate outside `prepare`.)

**The workaround in String Model (M3, #46), and the doc it needs.** String
Model builds one `dsp::Reverb` (and its library-mic `wa::Convolver`s) per
process and **copies** the prepared object into each voice. In the page,
the first sound now comes 250–330 ms after the audio starts, against
820–970 ms before, so the browser test passes. This relies on a copy of a
prepared `dsp::Reverb` or `wa::Convolver` being a deep, independent copy
(no pointers into the original). The renders show it is: bit-identical,
with two voices running their rooms and convolvers at once. But API.md
doesn't say so. **Please document it** (§8a, §8b: "copyable; a copy is
independent and needs no `prepare`"), or say it isn't safe, and String
Model will go back to preparing each one.

**Why the shared spaces are still needed (M3 still fails CI).** After the
workaround a String Model multi starts in 1.61G instructions (callgrind),
against ~1.0G for one voice on `main`. The difference is the bus's own
`Reverb::prepare` (0.62G), which String Model can't reach. String Model's
own prototype is another 0.62G, and its radiation 0.25G. This workspace
passes the browser test at 250–330 ms after the audio starts, but GitHub's
runners are slower and fail it (CI run 46301050069). With the spaces shared,
the bus and String Model's room cost one build together, and a multi
starts in about what one voice does today.

## S11. A widget's `ctx.onMessage` and `{ parts: "all" }` (doc)

§9b documents `sk.onMessage(id, fn, { parts: "all" })`, and §9 lists a
widget's `ctx.onMessage(messageId, fn)` without the options. String Model's
key-check widget (a `sk.widget`) passes `{ parts: "all" }` so it can name
the voice. Say whether the widget's version takes it too. If it doesn't,
the widget hears only the selected voice, which still works, but without
the voice's number.

## S12. The shared bus's defaults (doc)

Found in String Model's M4. §5b says what the bus's level means ("0 dB is a
wet gain of `kBusWet`, 0.25") and lists `BusSettings`, but not their
defaults. In use, a bus written as `{ "on": true }` reports `levelDb` −6
(`wetGain` 0.125), and the page shows Damping 50% and Pre-delay 0 ms, where
the JSON example has `"level": 0`, 55 and 12. A synth calibrating its send
(String Model matches its own room at the bus's defaults) has to measure
this. Please list the defaults with `BusSettings`, and say that a saved
multi leaves out the fields at them.

Nice to have: the part's `sendDb` in `BusInfo`, so a synth's distance trim
can include it (String Model takes a Send as moving the balance, which is
fine).

## S13. The browser test's first chord sits at the edge on CI (the reverb's build)

**Found in String Model's Phase 10** (a third instrument). `browser-test.cjs`
checks for voices 500 ms after the first keys. Timed on GitHub's runners
(Chromium at 44.1 kHz, first key to the first voice; a temporary CI step):
`main` takes **510–525 ms**, so the check already fails some runs on `main`.
The viola first made it 560–580 ms. String Model then took its own
start-up down by 40% (the radiation's calibration computed ahead, the
library-mic IRs resampled by phase, the radiation's sphere loop hoisted;
all bit-identical). That brought it back to about `main`'s 520–550 ms, but no
lower: in the page, String Model's share no longer decides it.

Natively at 44.1 kHz (callgrind, one part), `dsp::Reverb::prepare`'s
`buildReverbSpace` is now **80%** of String Model's start-up (577M of 724M
instructions). It is built once per process, but that one build is most of
the page's wait for the first note.

**Wanted** (either):
- A cheaper first build: build the space in use at `prepare` and the
  others in the first few blocks after it (or precompute the image sources
  per rate at build time).
- A browser test that waits for the engine's first processed block before
  it starts the 500 ms (or polls up to a second), so it measures the keys,
  not the reverb's build.

## S14. Turning the sequencer's Latch off leaves its lanes playing (a bug)

**Found with the arpeggiator (#106).** With `arp.on` Sequencer and Latch on, let
the keys go (the lanes play on, as they should), then turn Latch off: they
never stop, short of Stop all sound or turning the sequencer off. The
arpeggiator does stop (`Arp::unlatch`); `Seq` has no counterpart. The same in
`examples/basic`. **Wanted:** when Latch goes off, release every lane whose key
isn't down or held by the pedal.

## S15. What a synth that sounds in `processGlobal` can learn about scales and bend curves

**Found with the scales (synthkit #84) and automation (#88).** Three things such a
synth needs and the contract doesn't give:

1. **Whether the scale is a retuned one.** `MidiEvent::pitch` says where one note
   goes, but the root of Bayati is at the piano's pitch, so it can't tell a
   player to stop shading its intonation. String Model sends twelve events on keys
   -13..-2 and reads their pitches (key -1 doesn't work: it's `pitchNote`'s "not
   set"). **Wanted:** in both contexts, say, `ctx.scalePitch(key)` and `ctx.retuned()`.
2. **Whether two keys were locked onto one note** or one was pressed again: both
   are a second note-on for a note that's down. The old `sk.scale` parameter
   told. **Wanted:** a mark on the event, or `ctx.scaleLocked()`.
3. **A curve in the bend wheel's place** moves no event; only `VoiceContext::bend()`
   has it, mixed with the wheel. String Model compares the two. **Wanted:**
   `GlobalContext::bend(note)`, or a line in API.md §4b on how to read it.

## S16. A synth without a sustain pedal, in zones by note

**Found with Highest and Lowest zones (synthkit a6bda03).** A bowed string has no pedal,
so String Model keeps CC64 from its voices. But with the pedal down the multi itself
holds a Highest or Lowest zone's note after its key is let go, and the synth never
gets the note-off. In the Voiced Trio the outer voices then ring on while the middle
one (Rest) stops with its keys. **Wanted:** a `synth.json` feature, say
`"sustainPedal": false`, that makes these zones ignore CC64 (or a setting on the zone).

## Already done in the kit (no action)

From String Model's old "Waiting on synthkit" list: diagnostics on *Stop all
sound* (#43), a re-pressed held key letting its earlier voice go (#43), and
the workflow template's Node 24 actions, timeouts and preview push (#43).
