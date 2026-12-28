# Plan

A physically modelled bowed string synth: violin, viola, cello and double
bass behind one Instrument switch, playable from a keyboard, alone or as a
multi. Physics: [10d6/instrument-research](https://github.com/10d6/instrument-research)
(the KB). Platform: [synthkit](https://github.com/10d6/synthkit).

This page is what comes next and the decisions that stand. What was done,
what was tried and dropped, and the lessons are in [HISTORY.md](HISTORY.md);
how the model works is [MODEL.md](MODEL.md); how to measure it is
[EVALUATION.md](EVALUATION.md).

## Where it stands (December 2026, after #101)

| | State | Main known gaps |
|---|---|---|
| Violin | done (Phases 1–7, then against the Philharmonia and Good-sounds) | weak fundamentals at 400–450 Hz; open strings' treble rings long; two bodies (VSCO, Good-sounds) that disagree in brightness |
| Cello | done (Phase 8 and after) | the C string's narrow windows and small dynamic range; pizzicato's first stage too slow; one wolf test fails (test 3) |
| Viola | done (Phase 10, 10.7–10.8) | the top register's sustain treble; the C string clean at pp; the two Iowa violas disagree at the low end |
| Double bass | done (Phase 11 through 11.6b, then #70, #73); four strings | the C extension; the E at ff still starts raucous; dynamic range below the recordings' |
| Playing | keys, slurs, shifts, articulations, habits, meter, Poly, Players, sul ponticello (two kinds), Bow Tilt | attacks from rest easier than the robot's string (13.2; kept: not heard in played notes, 13.2b) |
| Output | modelled radiation with mic angle, elevation and distance; Library Mic; Pickup; shared room | close mics (Phase 7c, on hold) |
| Multis | on (Phase 9); factory multis Duo, Octaves, String Trio | — |

Per-area limits of the model itself are in MODEL.md "Known limits".

## Decisions

The owner's standing choices and the design rules they led to. Where a
decision came from is in HISTORY.md.

**The product**
- **One plugin** (`string-model`, plugin code `Stmd`, vendor `Tend`) with an
  `Instrument` switch: Violin, Cello, Viola, Double Bass. Each instrument is
  an `InstrumentDef` (`model/defs/`). Choices are released, so a new one is
  appended, never inserted.
- **Plugin builds run on every PR** (since #39), for `v*` tags (which publish
  a release) and when CI is run by hand. Not for pushes to `main`.
- **Parameters**: IDs never change once released; new ones go at the end of
  `defineParams`. Patches store real units. A preset without `instrument` is
  a violin preset; presets are whole instruments.

**Playing from a keyboard**
- The mod wheel's job is a route in the mod matrix, not a fixed mapping:
  Dynamics in every preset, free to change (21 December 2026).
- Velocity sets the attack and per-note dynamics; CC 11 the
  dynamics; aftertouch the bow pressure; CC 74 the contact point (tasto ↔
  ponticello); pitch bend moves the finger; overlapping keys slur.
- **Keys at sounding pitch** for every instrument (MIDI from a score is at
  sounding pitch). **Keyswitches at C0–B0** for every instrument (moved from
  C1–B1 in 11.1 for the bass): string C0–E0 (Auto, lowest … highest),
  articulation F0–B0. Keyswitches are the kit's (`synth.json`).
- **Presets** (26 December 2026): each instrument's Arco, Pizzicato, Spiccato and
  Tremolo, and the two Cremoneses; nothing else unless the owner asks. Each is
  the defaults plus its articulation (and the instrument's own vibrato and tremolo rates).
- **Defaults** (26 December 2026, the owner's by ear): Legato Slurs off, Vibrato Delay
  200 ms, Bow Noise 0.2, Pitch Wander 6%, Tone Wander 25%, Attack Swell 0.22, Body Fit
  Good-sounds, Mic Distance 3 m. The factory multis: Poly, Poly Load Light. The
  settings the model was measured at are `tests/patches/reference.json`.
- **Advanced controls** (26 December 2026; `ui/layout.json` `advanced`), behind each
  panel's switch: Body Coupling; Bridge Hill, Brilliance, Body Resonance, String
  Colour; Aftertouch, Attack Bite, Bow Change; Chord Roll; Avoid Open Strings,
  Slide Noise, String, Keyswitches. Ask before moving others there.
- **The instrument's EQ sits before the mics** (26 December 2026), so the room hears it
  too; off by default (MODEL.md "EQ").
- **Retuned scales at their exact pitch** (25 December 2026): fingered notes go to
  the scale's own pitch, with no Intonation Style or pure double stops on top; the
  open strings stay in their own tuning for now, so a note they don't have is
  fingered on the string below (MODEL.md "Scales"). Old patches' Scale
  settings aren't converted.
- A playing transport gives the meter; without one, Metric Emphasis is off.
- **Player habits on by default, at moderate settings**: Intonation Style
  0.7, Vibrato Shaping 0.7, Metric Emphasis 0.5, Portamento 0.3, Avoid Open
  Strings on. Each can be turned down.
- **An endless bow**: long notes never change bow on their own (Auto Bow
  Change and Long-Note Bow Speed removed in #88; Tone Wander gives held notes
  their life).
- **Polyphony Solo by default** (one player: slurs, double stops, rolled
  chords); Poly gives each key a player of its own. Solo, and Poly Load Full,
  stay bit-identical when Poly changes.
- **Sul ponticello is two sounds**, chosen with Ponticello Style (Glassy, the
  default, is the law before Phase 12). Bow Tilt at 0.5 is the bow before it.

**Instruments**
- **Switching instruments stops the notes playing**: the old instrument
  fades over 30 ms and its body rings out. No allocation: every instrument is
  prepared in `prepare`.
- **The wolf**: on by default on the cello and viola (Wolf Eliminator 0), as
  the body makes it; none by default on the bass (the measured basses have
  none), unless Body Coupling is turned up to 2.
- **No body-size control**: Voice (±10%) moves the body's resonances
  together.
- **Bridge Hill** keeps the violin's frequency range; other instruments scale
  it to their own hill.
- **Four-string bass** until the C extension is done.
- **The friction stays as 12.4 fitted it** (13.2b, 21 December 2026). Its
  attacks from rest are easier than the robot's string, but by ear today's,
  the friction before 12.4 and a compromise were alike except the cello's
  open C at f, where today's was clearly preferred (EVALUATION.md "Attacks
  and sustains by ear"). Revisit only if attacks are heard as too clean.
- **Every instrument keeps the violin's rosin**: the measured cello rosin puts
  this friction model's window far too high.

**Architecture**
- **The whole instrument runs in `processGlobal`**, so the strings share a
  bridge. The kit's voices only track keys.
- `model/` is plain C++20 with no synthkit dependency, so it can be tested
  offline (the labs).
- A change meant for one instrument leaves the others bit-identical (compare
  `--check` hashes with a base build).

**Multis** (Phase 9)
- Keyswitches routed by the kit; zone fades are plain volume, not dynamics.
- One shared room by default; a room per voice is the kit's **Own**.
- Players are set by hand (the kit won't tell a part its index): Player 1 is
  the sound before, others are seeded by their number.
- A small section is three violins (Players 1–3).
- Tape Violins, a Mellotron-like multi, tried at the owner's suggestion
  (21 December 2026), beside Duo, Octaves and String Trio.
- Factory multis carry no body, mic or room modulation yet (its cost adds up
  over the voices).

**Data**: what may be fitted, measured or shipped, per recording set, is in
EVALUATION.md "The recordings". In short: fit only to recordings free of
restrictions or under CC0/CC BY (Iowa MIS, VSCO-2-CE, bigcat, the
Freesound-released Good-sounds notes, mdw Vienna); the Philharmonia sets are
for measuring only; nothing recorded is ever committed.

## Open questions for the owner

Left open by the owner (21 December 2026); nothing below is started until
one is chosen.

1. **What comes after Phase 13.** The candidates, with what each involves:
   - **The bass's wrap-up and a first release** (what 11.7 planned): the C
     extension (the E string with a longer delay line, checked against the
     Krutz and Philharmonia basses, both of which have one), a milestone
     plugin build, and a first `v*` tag (none exists; `synth.json` version
     0.1.0).
   - **The robot's heavier bowing** (mdw parts 7–8, to 12 N near the bridge:
     the window's upper edge, the raucous ceiling at ff, the top of Pressure;
     14–29 GB each), then string types B and C and other samples of type A
     (how strings of one type vary).
   - **Phase 7c, close mics** (on hold since 7b): the near field (equivalent
     sources), the bow-noise source, mic types with proximity effect,
     placement presets (close / studio / overhead / room, KB §12.3–12.4). The
     Good-sounds two-mic pairs (close Neumann, side AKG) are the reference.
   - **Extended techniques**: snap (Bartók) and left-hand pizzicato, col
     legno, ricochet with a real bow-bounce degree of freedom (KB §11.1).
   - **Good-sounds, further**: its repeated takes as yardsticks; the cello's
     open strings (labelled by bow speed and contact point) against the
     model's.

Settled the same day: no more factory multis for now (Duo, Octaves and
String Trio are the set; Phase 9 is closed), and String Paths (#78) is
dropped.

## Backlog

Ideas with a reason to do them and none yet to do them first. Dropped ideas
are in HISTORY.md "Tried and not kept".

**The string and friction**
- The model's flattening grows with β where the string's doesn't (13.1);
  13.1b corrects open strings under Pressure only.
- The model's floor near the bridge follows bow speed less than the string's
  (×1.66 / ×3.5 against ×2.5 / ×6.5 at 10 / 20 cm/s, 12.4); its lightest forces
  slip irregularly where the string slips several times per period.
- The glassy bridge force's level: −5.4 dB re Helmholtz, the robot −9 (13.1).
- The string brightens with force half as much as the real one (13.1); the
  output tilt gives the rest. The other half may be in the slip pulse's width.
- The cello C's narrow windows and dynamic range (4 dB against the Iowa
  cello's 13).
- A third contact point near the bridge, if the string's last 2 dB of glassy
  noise matter (12.3).
- A rosin control; string-type presets (four measured G strings, a steel G;
  cello doc §2.1–2.2); a "new strings" preset.
- "Character vs ease" (KB §5.8): a body whose stronger, less damped low modes
  also make it harder to play. The body controls change only the radiated
  sound today.

**The violin**
- Fundamentals at 400–450 Hz (G4–A4 on the D string) weak: A4's 15–29 dB under
  the Philharmonia's re partials 2–4 (`fundamental_strength.py`). Body
  radiation below B1−, and the open A loading the bridge at 440 Hz.
- Open strings' treble (2–4 kHz) rings longer than in the measured plucks (Q
  478 vs 273): open and stopped strings share the string's own rates.
- The open G at the softest dynamics sits at the edge of its window (a pp trim
  keeps it clean). Not rechecked since 12.4's refit.
- The violin's held mid band against the Philharmonia (12.4).

**The cello**
- Pizzicato's first stage too slow (−44 vs −68 dB/s): needs more
  low-frequency bridge damping and a new bowing calibration (8.6).
- Wolf test 3 (the worst note doesn't rise as the bow nears the bridge).
- Tailpiece modes (cello doc §3.3); the stage floor through the endpin
  (§3.4); Mansour's body-aware minimum force in the assistant (§4.2).
- Whether to fit an eliminator by default, as most cellists have (~0.5 cures
  the G string, 1 the C).

**The viola**
- The top register: the sustain's treble short from C5 up.
- The C string ~10 dB too clean in its attacks at pp.
- A wolfy second body (a more mobile B1+), if wanted.
- The sympathetic-dip check (viola doc §10.4) needs a lab that damps single
  open strings.
- Pizzicato's envelope against the per-partial decay.

**The double bass**
- The C extension (Open questions); a five-string bass (B0).
- The E at ff still starts raucous.
- Planned in 11.2 and 11.6 and not done: the string's torsional impedance
  against Wollman et al.'s 7–11× f0 on the E (bass doc §2.2); tremolo's strong
  down/up asymmetry (1.74, §6), if the stroke template allows.
- The stage floor (bass doc §3.4: +3–6 dB below ~60 Hz with more low-mode
  damping); a flat-back body (§3.5: brace modes near 240 Hz).
- Jazz pizzicato (low action, side of the finger) and snap pizzicato.
- The BYU directivity set, once its licence is confirmed (§1).

**Playing**
- Odd-meter bowing: separate quarters through a 3/4 bar can land the next
  downbeat on an up-bow. Players hook two up-bows or re-take there.
- Attack style (player doc §2.1): choked/articulate vs loose/soft as a control.
- A "window width" control (player doc §6.3): from fully assisted to raw
  physics, for expressive controllers; MPE and breath profiles.
- String-crossing lead, bow/finger asynchrony, KTH phrase timing: they need the
  next note, which a live keyboard can't give without latency. (The arpeggiator
  knows its next note, but the kit doesn't tell the synth.)
- The arpeggiator's controls as linked controls in a multi (each voice has its own
  now): permanent host parameters once added, so not until wanted.

**Output**
- The floor reflection (8.5): minor for a standing violinist, and the VSCO
  calibration already holds the recordings' own floor.

**Modulation**
- Presets that use the matrix (a drift toward the bridge, velocity → Attack Bite).
- A cheaper moving body and mic (+40–65% today): update the modes less often.

**Platform**
- Bit-identical browser and native builds: own `pow`/`exp`/`sin` in
  `model/`, so the browser-vs-native check can cover chaotic passages (CI
  compares one well-behaved scenario, `tests/crescendo.json`).
- The kit's reverb is ~40% of the browser's CPU (measured before #82): a
  synthkit PR (wasm SIMD for its FFT convolution).

## Constants still shared by every instrument

Moved into `InstrumentDef` when an instrument needs a different value, as the
swell table, the brightness tilt, the hand, the radiation's shape and shades,
fourths (`stayReach`) and the dynamics law's soft end were.

| Where | What | Fitted on |
|---|---|---|
| `Performer::computeTargets` | the dynamics law's shape: v_b/β ∝ e^{3d}, v_b ∝ e^{1.4d}; the soft-playing margin 0.1 + 0.8 (1 − d)² | Demoucron, violin |
| `Performer` | `kLongVb` 0.22 m/s (the long-note bow cap) | Demoucron's half notes |
| `Performer` | spiccato/sautillé β 0.18 − 0.1 d; harmonics' touch `kTouchR` | Demoucron / violin players |
| `Performer` | the open-string allowance falls to 70% at ff; Intonation Style tables | violin |
| `Instrument` | `kHarmLP` 3 (harmonics' low-pass) | Philharmonia violin harmonics |

## Waiting on synthkit

The kit work String Model asked for is in
[SYNTHKIT-PROPOSALS.md](SYNTHKIT-PROPOSALS.md); still open there: S8 (the
page's lit keys after a stuck note, cosmetic), S12 (the shared bus's
defaults in API.md, a doc) S15 (what a synth can learn about the scale)
and S16 (the pedal in zones by note).

## How each change is checked

- On every PR (CI): render `--check`, `key_tests`, `reprepare_tests`,
  `performer_fuzz` on all four instruments, the stress test on the strict
  build (instruments, multis, Players, Counter, Poly), the browser test and
  browser-vs-native, a Pages preview, plugin builds.
- The evaluation recipes and reference numbers: [EVALUATION.md](EVALUATION.md);
  which tool to rerun after which change: CLAUDE.md "This synth".
- Model checks: `string_lab sweep` (Demoucron's pp/mf/ff points inside the
  Schelleng wedge); `calibrate_force.py` (every row straddles 0); pitch per
  note within a few cents; attack transients within the KB's limits (≤ 90 ms
  multiple slipping, ≤ 50 ms creak); the radiation residual within ~±3 dB per
  half octave.
- Listening on the PR's Pages preview, with before/after clips.
