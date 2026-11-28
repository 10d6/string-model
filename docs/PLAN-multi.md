# Phase 9: several players (synthkit multis)

Research and plan. Status: **9.1 (the synthkit sync) done; the rest waits on
synthkit** (`docs/SYNTHKIT-PROPOSALS.md`, the kit-side list, to be done in
the synthkit repo first).

## What it's for (the owner's answers)

- **Duets and quartets, and fuller unison sounds like a small section**:
  violin and cello together (a split, a layer, a channel each), a quartet
  from a DAW (once the viola exists), and two or three of the same
  instrument that don't sound like one player copied.
- **Keyswitches** are routed by the kit (proposal S3): a keyswitch reaches
  every part listening on its channel, whatever the zones, Transpose or Scale.
- **Zone fades are plain volume** (the kit's `MidiEvent::gain`), not
  dynamics. Players who should play softer get it from their own settings.
- **The room**: a shared effects bus comes to the kit before String Model
  becomes a multi (proposal S6). One shared room is the default; a separate
  room per part stays possible as an option.
- **Order**: the sync first (9.1), then the kit changes, then the multi.

## What the kit has

synthkit `main` at 195ed02 (#37–#46), now String Model's submodule:

- **Multis** (API.md §5b): up to 8 parts, each a whole engine of this synth
  running its own patch. Zones (key and velocity ranges, fades, a MIDI
  channel, a transpose, a gain) send notes to parts. Each note-off follows
  its note-on, a re-pressed key is dealt with by the router before any part
  sees it, and there's one limiter for the mix. Factory multis live in
  `multis/*.json`, and `--check` renders every preset as the only part of a
  multi and requires an exact match with the engine.
- **The voice strip** (§9): each voice's name, volume, pan, transpose, scale
  and tune (`master`, `sk.pan`, `sk.transpose`, `sk.scale`, `sk.scaleKey`,
  `sk.a4`), in the patch. It replaces the Output panel. Transpose and Scale
  move keys *before* `processEvents` (§4).
- **A key pressed again while held** lets its earlier voice go, in the engine
  (§4) and in a multi's router (§5b).
- **Diagnostics** (§10a): the page's last 1000 MIDI messages and each part's
  last 512 events, in a report made at *Stop all sound*.
- **Preset categories** (§5), the plugin with every part's parameters
  (`p<n>.<id>`, state v2), the sound bar, *Add voice*, *Layers and splits*,
  *Save as new voice*.

## How String Model fits

Each part is a whole `StringModel`, so each part has its own instrument in
`processGlobal`, its own Keys, performer, key check, body, mic and room.
Nothing in `model/` needs to know about parts, and each part keeps its own
Instrument switch. Where it doesn't fit, and what each needs:

1. **Zone gain.** The kit applies `MidiEvent::gain` to voices, and ours are
   silent, so a crossfaded zone would play every note at full level. Plain
   volume (the owner's choice) must not touch the bow: bowing is nonlinear,
   so less bow force would change the tone, which is the "softer" option the
   owner turned down. Instead `processEvents` keeps each note-on's gain, and
   the strings' output (the bridge force, before the body) is scaled by the
   gain of the note being played, smoothed over a few ms. The strings share
   one bridge, so a double stop takes its louder note's gain. Ringing
   strings keep the gain of the note they last played until the next one.
   Proposal S1 asks the kit to document this case.
2. **Keyswitches and zones.** Keyswitches (C1–B1) are notes to the kit, so
   only parts whose zone covers C1–B1 hear them, and Transpose and Scale move
   them. 9.1 keeps them on the keys as played under Transpose (`Keys`
   undoes `sk.transpose`). Scale still snaps them, and zones still filter
   them, until the kit routes keyswitches itself (S3).
3. **Re-presses.** In a multi the router lets a re-pressed key's earlier
   route go before the part sees it, so `Keys`' `Repress` is no longer
   reached and the key check's "pressed again" report goes quiet. The kit's
   diagnostics report counts them instead (`engine.router`). The key check's
   other rules still work per part. Its widget needs to know which part a
   report came from (S4), or the reports move into the kit's diagnostics (S5).
4. **Cost.** Each part runs a full instrument every block, even when idle
   (the body and room ring): four coupled strings with friction, the
   radiation filter bank or a convolver. Each part also prepares *both*
   instruments. Before the multi is turned on (9.2), measure CPU and memory
   with 1–4 parts, natively and in the browser. If needed, let silent parts
   sleep (9.3), which is String Model's own change, or the kit's (S7).
5. **The room** (S6). Our room isn't a plain post-fader send. In the Modelled
   output it's fed by the radiation's power response (the sound radiated
   every way), not by the mic signal. The distance trim re-gains direct +
   room using the space's measured wet/direct power (`kRoomPower`) and the
   room level. So a shared bus must take a send signal the synth writes, and
   the synth must be able to read the shared room's Space and level for the
   trim. A part's "own room" option keeps today's reverb in `processGlobal`.
6. **Two of the same instrument.** Two violin parts with the same patch and
   notes produce the same samples, 6 dB louder. A synth isn't told its part
   index, so the kit needs to provide one (S2). Then a **Player** parameter
   (9.6) seeds what differs between two players: vibrato rate and phase,
   intonation error, timing within the chord window, bow changes, the
   friction noise seed, and perhaps a slightly different body (KB §5.8, the
   spread between instruments). Player 1 keeps today's sound bit-identical.
7. **Host parameters.** About 55 of ours plus the kit's, per part: roughly
   8 × 70, plus mute and solo. pluginval and auval must pass with that many,
   and a v0.1 project must load into part 1 with its automation.
8. **Bit-identity.** Bowing is chaotic, so the "one part equals the engine"
   check would catch any difference in how a part's blocks are split. It
   should pass. Factory multis must keep "the same loudness at block sizes
   512 and 37", which chaotic passages may need margin for.

## The PRs

### 9.1 Sync synthkit, no multi (done)

Submodule 5c5ffd5 → 195ed02, `features` unchanged.

- All 43 `--check` renders are **bit-identical** to the old pin.
- The `master` panel is out of `ui/layout.json` (the voice strip has level,
  pan, transpose, scale and A4).
- Keyswitches stay on C1–B1 under the strip's Transpose (`Keys::press`
  takes the transpose; `key_tests` case `keys_keyswitch_under_transpose`;
  render test `tests/keyswitches-transposed.json`). Under a Scale, a
  re-press is handled but not reported (two keys snapped onto one note
  retrigger it on purpose).
- Presets carry a category (Violin, Cello). `synth.json` lists the
  categories, and *Start from Init* in Cello falls back to `init.json`
  (violin) until there's a cello Init.
- `--check` warns that 1 of 25 random patches peaks above +12 dB before the
  limiter: the kit's new parameters shift its random draws, so it tries a
  different set of 25 patches. No real render changed.
- The kit's diagnostics are on for every synth. The key-check widget stays
  until the synth can add to the report (S5).

### 9.2 Measure the cost (a gate)

In a branch with `multi` on, measure natively and in the browser
(`bench-web.cjs`):

- one part (violin and cello, each output);
- 2, 3 and 4 parts playing;
- an idle part;
- memory with 1, 4 and 8 parts (the wasm heap too).

This decides the supported part count, whether 9.3 is needed, and whether a
part should prepare only its instrument. That would need preparing outside
the audio thread on an Instrument switch, so it's a kit question.

### 9.3 Idle parts sleep (if 9.2 says so)

No key down and the output under about −110 dBFS for a while: skip the
per-sample work and output silence; any event wakes the part. Renders are
unchanged while playing, and `--check` hashes are compared up to silence.

### 9.4 Turn on multis (after S1–S4 and S6)

- `"multi": true`. `--check` must pass the one-part-equals-engine check for
  every preset.
- Zone gain as plain volume (issue 1).
- Keyswitches through the kit's routing (S3). `Keys`' own transpose undo
  goes once the kit sends keyswitches untransposed.
- The key check per part (S4/S5). The strict build aborts in any part.
- The room through the shared bus (S6), with a per-part "own room" option.
- CI: `stress.py --multi` on a split and a layer (violin + cello), strict
  build, room off.
- Plugin: pluginval and auval with every part's parameters, and a v0.1
  project loading into part 1.
- `tests/multi-*.json`: split, layer, channels, keyswitches in a split, a
  crossfaded zone (plain volume), and a part removed while notes are held.

### 9.5 Seating

Place players with the strip's Pan plus Mic Distance; Mic Angle is the
player's rotation relative to the mics, not their position (KB §12.3).
Factory multis seat a duet and a quartet the usual way.

### 9.6 Players, not copies (after S2)

The **Player** parameter (issue 6), added at the end of `defineParams`.
Part *n* defaults to player *n* when the kit gives the part index, so *Add
voice* with the same preset gives a second player, not a copy. Judge by ear
and with two-violin renders: no comb filtering, and a chorus-like ensemble
without audible detune.

### 9.7 Factory multis and docs

`multis/*.json`:

- **Duo split**: cello up to F♯3, violin from G3.
- **Octaves**: violin over a cello an octave down.
- **Small section**: three violins, players 1–3, slightly spread.
- **By channel**: ch 1 violin I, ch 2 violin II, ch 4 cello. A quartet once
  the viola exists.

Then MODEL.md gets a section on parts, and PLAN.md and CLAUDE.md are
updated. Each PR sends before/after clips.
