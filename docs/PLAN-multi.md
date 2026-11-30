# Phase 9: several players (synthkit multis)

The plan for making String Model a multi: duets (violin and cello, split
or layered), quartets by MIDI channel (once the viola exists), and fuller
unison sounds like a small section. Re-assessed against synthkit 40e6ea3
(#52), with measurements. Status: **M1 done (#44); M2 done (#45); M3 in
#46; M4 #47; M5 in this PR; M6 next**.

## The owner's decisions

- **Keyswitches**: routed by the kit (proposal S3, now in synthkit).
- **Zone fades are plain volume**, not dynamics. A player who should play
  softer is set up that way in their own settings.
- **The room**: one shared room by default (the kit's bus, now in synthkit),
  with a separate room per voice as an option (the kit's **Own**).
- **Players**: synthkit won't tell a part its index (S2 dropped). Telling two
  players of one instrument apart is String Model's job, with a parameter.
- **Order**: the sync first, then the rest in small PRs.
- **Left to Claude** (2026-11-28), decided:
  - the key check's widget stays as the live alert, and its findings also
    go into the kit's report;
  - a shared room at its defaults sounds as wet as a voice's own room at its
    default (Room 20%);
  - a small section is three violins. A Player changes playing habits
    first; a slightly different body waits until two-violin renders show
    habits alone don't separate them.

## What synthkit has now (195ed02 → 40e6ea3)

| Proposal | In synthkit | What it gives String Model |
|---|---|---|
| S6 shared effects bus | #48 | `ctx.bus()` (`shared`, `space`, `levelDb`, `wetGain`, `decay`, `size`) and `ctx.send()`, a buffer for the room's feed. **Own** per voice; off by default |
| S3 keyswitches | #49 | `synth.json` `keyswitches` `{lo, hi, names}`: such keys arrive marked `e.keyswitch`, skip Transpose, Scale and zones, and reach every part on the channel. `defaultZone` and a preset's `"zone"` set the keys a new voice covers |
| S1 zone gain | #50 | Documents that a `processGlobal` synth applies `e.gain` itself, as a level. `--check` fails unless a zone at −12 dB is ≥ 9 dB quieter |
| S4 messages from parts | #51 | `sk.onMessage(id, fn, { parts: "all" })` gets the part's number; `sk.sendTo` |
| S5 the synth's findings | #52 | `ctx.diag(finding, note, value, channel)` puts them into the diagnostics report |
| S2 part index | dropped | — |
| S7 idle parts, S8 lit keys | not done | S7 is done in String Model (M2) |

## Measured (this workspace)

On the latest kit, in a scratch build with `"multi": true` and nothing else
changed. The passage is 22 s: a 64-note scale melody, every part playing
every note. The workspace's cloud core is likely slower than the owner's
computer; the ratios matter more than the absolute numbers.

| Native render | Speed (× real time) |
|---|---|
| 1 part | 8–10× |
| 2 parts (violin, cello) | 5.1× |
| 4 parts (3 violins, cello) | 2.2–2.5× |
| 4 parts, 1 playing, 3 idle | 2.9× |
| 4 parts, room off | 3.1× |
| 4 parts, 1 playing, 3 idle, room off | 4.1× |
| 8 parts | 1.3× |

- **Each part costs the same**, roughly linear in the number of parts.
- **An idle part costs ~60–65% of a playing one.** Its strings, bodies and
  room keep computing. In a split, half the parts are idle at any moment.
- **The room is ~20% of a part.** The shared bus turns four of them into one.
- **The browser**: one part runs at 6.6× real time (bench-web). Four parts
  would be about 1.6×, too tight for an AudioWorklet, which wants real
  headroom (≤ ~50% load). With idle parts sleeping and one shared room, a
  duet or a quartet where not everyone plays at once becomes comfortable.
- **Memory**: 32 MB as a single synth, 106 MB as a multi (the kit prepares
  every part up front, each with both instruments). Fine natively and in
  the browser.
- **`--check` with multis on**: the "one part equals the engine" check
  passes for all 19 presets, sample for sample. That was the worry with
  chaotic bowing. The only failures are the new zone-gain check (19 of
  19), as expected.
- **The sync with multis off** (synthkit 40e6ea3, `features` unchanged):
  `--check` passes, and every render is bit-identical to `main`.

## The PRs

Each one targets `main`, keeps every render bit-identical where the sound
isn't meant to change, and runs the usual checks (`--check`, `key_tests`,
`performer_fuzz` ×4, strict stress).

### M1. Sync synthkit to 40e6ea3; keyswitches and findings the kit's way (done)

Multis still off. All 44 `--check` renders are bit-identical to `main`.

- **Keyswitches** declared in `synth.json` (`lo` 24, `hi` 35, a name per
  key). The page's keyboard tints C1–B1 and names them. `processEvents`
  passes `Keyswitches on && e.keyswitch` to `Keys`, and the Transpose undo
  from #43 is gone. That closes the Scale gap: keyswitches no longer snap.
  `tests/keyswitches-transposed.json` now passes on the kit's mark alone.
  - `key_tests`: `keys_keyswitch_as_marked` (an unmarked key in C1–B1 is a
    note; a marked one is a switch; a Scale's retrigger is a re-press). It
    is registered in `main()`. #43's transpose case never was, so it never
    ran.
- **Findings into the kit's report**: the key check's nine findings, by
  name (MODEL.md "The key check"), with `ctx.diag`. `keys.repress` is
  logged where it happens (in `processEvents`); the others when they first
  break (in `checkKeys`). Checked in Chromium: a lost note-off then a
  re-press shows `keys.repress` right after the second `on`, and
  `counts.synth` has it. That's the case the owner's report of 2026-11-28
  missed.
- The widget stays (decided above).
- Found: non-ASCII text in `synth.json` breaks synthkit's embedding, so
  the names use `\u00e9` escapes (SYNTHKIT-PROPOSALS S9).

### M2. Idle sleep (String Model's own S7) (done)

Done as below, except that nothing is reset on sleep (the residue resumes:
simpler, and no state to get wrong), and the instrument wakes itself on the
sample a string is touched, instead of on any event. MODEL.md "Sleep" has
the details. Measured:

- **Cost**: 4 parts with 1 playing, 2.9× → 6.2× real time; 8 parts with 1
  playing, 1.6× → 5.1×. A sleeping voice costs ~12% of a playing one.
- **Renders**: with `-DSM_NO_SLEEP=ON`, bit-identical to `main`. With sleep,
  14 of 44 renders differ only in a tail below −120 dBFS. One
  (`keys-repeats`) plays after sleeping: its notes are within 0.1 dB, its
  centroid within ~1%.
- **Waking**: both instruments × 4 outputs × bowed and plucked, within 0.3
  dB per note. A sparse random fuzz (60 passages, gaps up to 4 s,
  keyswitches, strict key check): every note sounds.

What was planned:

Done before multis are turned on, because the browser needs it, and because
a single violin left silent also stops costing CPU.

- When no key is down, no event is pending, and the output (strings, both
  bodies, room) has stayed below about −110 dBFS for 0.5 s, `processGlobal`
  skips the per-sample work and leaves `io` silent. Any event, or a
  parameter the instrument reads changing, wakes it, and the strings start
  from rest, as they would have decayed to anyway.
- The test: renders are unchanged while playing, and `--check` hashes are
  compared up to the silence. A new test checks that a note after a sleep
  sounds the same as one from a fresh start (a level and spectrum match,
  not bit-identity, since tails differ at −110 dB).
- Measure again: an idle part should cost close to nothing.

### M3. Turn multis on: zone gain, zones, the key check per voice (this PR)

Done as planned, plus two additions: `multis/octaves.json`, a layer, so CI
stresses both a split and a layer; and the radiation built once per process
(start-up). Measured:

- `--check`: one part equals the engine for every preset, and a −12 dB zone
  is the same render × 0.251, to −96 dB.
- A keyswitch below both zones reaches both instruments
  (`tests/multi-keyswitch-split.json`).
- Strict stress on both multis: clean.
- Renders of the existing tests: bit-identical.
- **Start-up**: at first, the page took 1.0–1.3 s from the first click to
  the first sound (`main`: 0.2–0.35 s), ~93% of it the kit's reverb built
  9 times, and the kit's browser test failed on it. Fixed in String Model:
  the reverb and the library-mic convolvers are built once and copied into
  each voice, as the radiation is. The first sound now comes 250–330 ms
  after the audio starts (was 820–970 ms). That passed here but not on
  GitHub's slower runners, because of the bus's own reverb build. synthkit
  #53 (S10) then shared the reverb's spaces across instances and added
  `wa::Convolver::shareImpulse`. String Model now uses those instead of
  copying, and the first sound comes ~230–285 ms after the audio starts.

What was planned:

- **`"multi": true`.**
- **Zone gain as a plain level.** `processEvents` keeps each note-on's
  `e.gain`. The instrument scales **what that note puts out**, ramped over a
  few ms, never the bow force (the bowing would change: the owner's "plain
  volume" decision).
  - Where exactly: each string's contribution to the radiated output if the
    model keeps that separate from the bridge coupling. Otherwise the summed
    bridge output, with the gain of the louder note being bowed (a double
    stop shares a bow; a ringing string keeps the gain of the note it last
    played).
  - With gain 1 (everything outside multis), multiplying by 1.0f leaves the
    renders bit-identical.
  - `--check`'s −12 dB zone check must pass.
- **Zones**: `defaultZone` in `synth.json` (the violin's), and a `"zone"` in
  every preset by its instrument: violin about [55, 103], cello about
  [36, 88]. The real ranges come from each `InstrumentDef`'s playable notes.
  *Layers and splits* then knows where a split goes, and splits never cut
  through the keyswitches.
- **The key check per voice**: the findings already go to each part's report
  (M1). If the widget stays, it listens with `{ parts: "all" }` and says
  which voice spoke.
- **One factory multi for CI**, a duo (cello up to F♯3, violin above), so
  that `stress.py --multi` runs in CI on the strict build (room off).
- **Plugin**: pluginval and auval with every part's parameters (about
  8 × 70, plus the mixer and the bus), and a project saved before the multi
  loading into part 1 with its automation.
- Each voice still has its own room here (the bus is off by default). M4
  wires the shared room.

### M4. The shared room (this PR)

Done as planned. Measured:

- **Level:** the shared room at its defaults is as wet as Room 20%, within
  0.02 dB for every Space on both instruments. The bus's default level turned
  out to be −6 dB, not the 0 dB API.md's wording suggested (S12), and the bus
  is ~4 dB quieter than String Model's own reverb at the same gain;
  `tools/room_power.py --bus` measures the correction.
- **Distance trim:** loudness matches the voice's own room within 0.15 dB
  from 0.5 m to 6 m.
- **Own:** bit-identical to the single synth.
- **Cost:** 4 voices, 9.1 s → 7.2 s for 22 s.
- **Renders** without the shared room are unchanged. Duo and Octaves now use
  it; CI's strict stress on both is clean with the room on.

What was planned:

- **When `ctx.bus().shared`**, String Model skips its own reverb.
  - The Modelled output writes its room feed (the radiation's power
    response, KB §12.3e) into `ctx.send()`.
  - The other outputs don't call `send()`, so the kit sends what they play,
    as their own room does today.
- **When not shared** (the bus off, or the voice set to **Own**), nothing
  changes. That's the owner's separate-rooms option, with String Model's
  Room panel.
- **Level**: String Model's own room at its default (Room 20%) is far drier
  than the bus at 0 dB (a wet gain of 0.024 vs `kBusWet` 0.25, about 20 dB).
  Scale the feed so that a shared room at its defaults (bus 0 dB, send 0 dB)
  sounds as wet as a voice's own room at its default (question 2).
- **The distance trim** uses the shared room's level, `wetGain`, in place of
  Room %, and the space's measured wet/direct power, `kRoomPower`. That was
  measured at decay 1 and size 1 with String Model's own settings (damping
  50, pre-delay 8 ms, high cut 11 kHz), so `tools/room_power.py` measures it
  again for the bus. The bus has decay and size multipliers; the sound energy
  grows about in proportion to decay, which is to be verified with a small
  grid.
  - The part's send isn't in `BusInfo`, so the trim can't see it. That's
    fine: a send is meant to move the balance. If it matters, it's a
    one-field kit addition.
- The Room panel's controls do nothing while a voice plays into the shared
  room. Their tooltips say so.
- **Tests**: a factory multi with the bus on (the kit's `--check` checks
  it's heard); renders with the bus off are bit-identical; and four parts
  with the bus cost less than four rooms (measured).

### M5. Players, not copies (this PR)

Done, with the controls exposed, as the owner asked: **Player** (1–8),
**Timing Spread** (0–50 ms, default 20), **Tuning Spread** (0–20 cents,
default 4), **Vibrato Variation** and **Habit Variation** (0–100%, default
50%). They're greyed out for Player 1. The research went into instrument-
research's player doc as §4.1 (its PR #7). The body variation (layer 4)
waits: measured, layers 1–3 already decorrelate the players (MODEL.md
"Players").

What was planned:

A **Player** parameter (1–8, default 1), added at the end of
`defineParams`. Player 1 is today's sound, bit-identical. Other numbers seed
what measurably differs between two players of one instrument (per the KB's
player-technique and ensemble sections; cite §§ when building):

- vibrato rate and phase;
- intonation error (the spread of a section in cents);
- the attack's timing within the chord window, a few ms;
- when the bow changes;
- the friction noise's seed;
- optionally a body a little different, within the spread between real
  instruments (KB §5.8): "a different violin".

The kit won't say which part a voice is, so the Player is set by hand:

- presets **Violin II** and **Violin III** (Players 2 and 3), and the factory
  multis, set it;
- *Add voice* with the same preset gives a copy until its Player is changed
  (said in the parameter's tooltip and in MODEL.md).

Judged by ear and with two- and three-violin unison renders: no comb
filtering, the two parts' correlation low, and an ensemble sound without
audible detune.

### M6. Factory multis and docs

- **Duo split** (from M3): cello up to F♯3, violin from G3.
- **Octaves**: a violin over a cello an octave down.
- **Small section**: three violins, Players 1–3, panned slightly apart,
  one shared room.
- **By channel**: ch 1 violin I, ch 2 violin II (Player 2), ch 4 cello. A
  quartet once the viola exists.

Each one goes into CI's `stress.py --multi`. MODEL.md gets a section on
voices, and PLAN.md and CLAUDE.md the commands. Each PR sends before/after
clips.
