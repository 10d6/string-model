# String Model

A physically modelled bowed string instrument (violin, viola, cello and double
bass, alone or as a multi), built on [synthkit](https://github.com/10d6/synthkit).
It runs in the browser and as a VST3 / AU plugin.

A waveguide string, bowed through a thermal friction model (Woodhouse's,
with the 2025 Woodhouse–Galluzzo refinement for attacks), is driven by a
gesture layer that turns keys into bow speed, force and position, and plays
like a musician: expressive intonation, vibrato by context, bowing and
accents that follow the meter. The physics follows
[10d6/instrument-research](https://github.com/10d6/instrument-research).
How it works: [docs/MODEL.md](docs/MODEL.md). Roadmap: [docs/PLAN.md](docs/PLAN.md).
What's been done and learned: [docs/HISTORY.md](docs/HISTORY.md).

## Playing it from a keyboard

| | |
|---|---|
| Velocity | how hard the note starts, and its dynamic |
| Mod wheel | dynamics (bow speed and distance from the bridge together), up from the knob's setting: a route in the Modulation panel, so it can do anything else |
| CC 11 | dynamics: sets the knob |
| Aftertouch | bow pressure: airy ↔ crunchy |
| CC 74 | contact point: sul tasto ↔ sul ponticello |
| Pitch bend | the finger slides |
| Overlapping keys | slur (same bow) within Slur Range: a finger change, or a shift if the note is out of the hand's reach; separate keys change bow; velocity sets the shift's speed |
| Keys pressed together | double stop (2) or rolled chord (3–4) |
| Key-up speed | Release Auto: a quick release stops the bow on the string, a gentle one lifts it |
| C0, C#0, D0, D#0, E0 | keyswitches: string Auto, then the strings lowest to highest (sul G, sul D…) |
| F0, F#0, G0, G#0, A0, A#0, B0 | keyswitches: articulation Arco, Martelé, Spiccato, Tremolo, Pizzicato, Harmonics, Sautillé |
| Play (page) / DAW transport | the meter: downbeats are lightly accented and taken down-bow, pickups up-bow (Metric Emphasis) |

### Articulations

| | |
|---|---|
| Arco | the normal bowed sound: everything above |
| Martelé | the bow pinches, then a fast accented stroke that stops on the string |
| Spiccato | the bow is thrown and bounces off: short, light notes |
| Tremolo | fast bow changes on one note (Tremolo Rate, ~12 per second) |
| Sautillé | the bow bounces by itself: fast repeated notes, its speed set by how fast you play |
| Pizzicato | plucked, with a long ringing tail; key-up as with the bow (a quick release damps it with the hand) |
| Harmonics | flageolet: a natural harmonic if the note has one, else an artificial one (stopped note + a touch a fourth, a fifth or an octave above); the pure, glassy tone of the recordings |

### The player and the body

| Control | |
|---|---|
| Intonation Style (Left Hand) | equal temperament ↔ expressive: open strings in pure fifths, leading tones higher, double stops pure |
| Vibrato Shaping (Left Hand) | vibrato by context: wider up high, narrower in fast runs, growing on long notes |
| Portamento (Left Hand) | audible slides on slow slurred leaps: the player keeps such leaps on one string and slides (0: clean shifts, string crossings) |
| Avoid Open Strings (Left Hand) | in slower playing with vibrato, D4, A4 and E5 are stopped on the string below so they can vibrate, as players do; fast passages use the open strings |
| Polyphony (Chords) | Solo: one player, as a violinist plays (slurs, double stops, rolled chords). Poly: each key its own player, up to four, so chords sustain like a small section; with all four busy the oldest note is taken |
| Attack Swell (Bow) | bowed notes grow into their level as the Philharmonia player's do, most at soft dynamics |
| Metric Emphasis (Bow) | accents and bowing that follow the meter, while a transport plays |
| Air Resonance, Nasality, Brilliance, Softness, Voice (Body) | the body's character, as offsets from the measured instrument (any instrument); violin presets *Cremonese, Dark & Vocal*, *Cremonese, Bright & Vocal*, *Modern Soloist*, *Student Factory Violin* |
| Instrument | Violin, Cello, Viola, Double Bass; switching stops the notes playing and lets the body ring out |
| Wolf Eliminator (Instrument) | tames the wolf note the cello and viola bodies make (and the *Double Bass, Wolfy* preset's) |
| String Colour, Body Fit (Body) | each string's own colour, fitted to recordings; the violin's body fitted to VSCO or to Good-sounds |
| Tone Wander, Release Ring, Bow Catch (Bow) | a held note's slow life; how freely the strings ring after the bow lifts; the recorded catch at each stroke (cello, viola) |
| Ponticello Style, Bow Tilt (Bow) | near the bridge: ordinario (louder, same colour) ↔ glassy (the fundamental collapses); the hair flat ↔ tilted |
| Arp / Sequencer | plays the keys you hold as an arpeggio, or gives each key its own pattern. Gate up to 100%: a bow stroke per note; over 100%: slurred. The sustain pedal holds it. Presets: *Arpeggio, Détaché*, *Bariolage*, *Cello Arpeggio*, and pizzicato ones for viola and bass |
| Player (Player) | in a multi, which player of a section this voice is: Player 1 is the plain instrument, others vary timing, tuning, vibrato and habits |

## Playing it

- **In the browser:** every PR gets a preview link (posted on the PR), and
  `main` is at the repo's GitHub Pages site. This needs GitHub Pages turned
  on once: Settings → Pages → Deploy from a branch → `gh-pages` / root.
- **In your DAW:** every PR's CI run builds the plugins (~15 min): download
  **plugin-windows**, **plugin-macos** or **plugin-linux** from that run's
  Artifacts. For `main`, run CI by hand (Actions → CI → Run workflow,
  "plugins" ticked), or tag a version (`v0.2.0`), which publishes a release.
  Unzip and follow `INSTALL.md` inside.

## Building

```
git clone --recursive <this repo>
cmake -S . -B build -G Ninja && cmake --build build                    # Release by default
./build/stringmodel_render --check . --out renders     # every check; WAVs into renders/
```

The browser page and the plugins are built the same way as in synthkit: see
[`synthkit/API.md`](synthkit/API.md) §11–12.

## Layout

| | |
|---|---|
| `synth.json` | identity (name, IDs, plugin codes) and kit features |
| `model/` | the physical model (plain C++, no synthkit): string, friction, gesture layer, instrument data |
| `src/` | the synth: parameters, events, output stage; `src/ir/` is generated by `tools/gen_ir.py` |
| `data/` | per-instrument library-mic impulse responses and radiation targets, derived from the recordings in EVALUATION.md "The recordings" (`data/README.md`). The recordings themselves are never committed |
| `tools/` | offline labs (`string_lab`, `instrument_lab`, `radiation_lab`, `bowing_lab`, `performer_fuzz`), calibration and evaluation scripts against the recordings (`perceptual.py`, `partial_q.py`, `brightness_spread.py`, …); CLAUDE.md lists every command |
| `docs/` | `MODEL.md` (how it works), `PLAN.md` (decisions, open questions, backlog), `HISTORY.md` (every PR, what was tried, lessons), `EVALUATION.md` (the recordings, how to check it, reference numbers), `SYNTHKIT-PROPOSALS.md` (what String Model asked of the kit) |
| `presets/` | factory presets (`init.json` is what a new instance starts on) |
| `tests/` | render scenarios checked in CI |
| `ui/layout.json` | the panel layout (and `ui/custom.js` for custom widgets, `ui/style.css` for styles, or `ui/page.js` for a page of the synth's own: API.md §9a) |
| `synthkit/` | the kit, as a pinned submodule |

## Credits

The library-mic responses in `data/` are CC0, derived from
[VSCO-2-CE](https://github.com/sgossner/VSCO-2-CE) (Versilian Studios) by
10d6/instrument-research.

The cello's recorded onsets (`model/data/CelloOnsets.h`: the bow's catch and
scratch, with the notes taken out) are derived from the
[Karoryfer x bigcat cello](https://github.com/sfzinstruments/karoryfer-bigcat.cello)
(CC0 1.0; Karoryfer Lecolds and bigcat instruments, cellist Kamila Borowiak)
by `tools/make_onsets.py`.

The cello's radiation target is fitted in part to the Good-sounds cello notes
(Music Technology Group, Universitat Pompeu Fabra; Romaní Picas, Parra Rodríguez,
Dabiri, Tokuda, Hariya, Oishi and Serra, AES 138th Convention, 2015), released
by MTG on Freesound as [Cello single notes](https://freesound.org/people/MTG/packs/20236/)
under CC BY 3.0.

The violin's second body (Body Fit: Good-sounds; `data/violin/violin_goodsounds_*`,
`data/violin/radiation_*_goodsounds.csv`, `src/ir/ViolinGsIR.h`,
`model/data/ViolinGsRadiation.h`) is fitted to the Good-sounds violin notes (the same
dataset and authors; players Raquel and Laia), only the 141 released by MTG on Freesound
as [Violin single notes](https://freesound.org/people/MTG/packs/20224/) under CC BY 3.0.
The violin's bow noise (`model/data/ViolinBowNoise.h`) is measured on the same notes.

The bow's friction (its contact's heat paths and slip drop, `model/Friction.h`,
`InstrumentDef::hFloor`) is fitted to "A collection of bowed responses of cello strings"
by A. Lampis, V. Chatziioannou and A. Mayer (mdw – University of Music and Performing Arts
Vienna; Zenodo, 2025, [doi:10.5281/zenodo.17749110](https://doi.org/10.5281/zenodo.17749110)),
part 1, string type A, under CC BY 4.0. The string's attacks from rest are measured against
"Bridge force waveforms obtained by systematically bowing various cello G-string models" by
A. Lampis, A. Mayer and V. Chatziioannou (mdw; Zenodo, 2024,
[doi:10.5281/zenodo.13374477](https://doi.org/10.5281/zenodo.13374477)), string model A, under
CC BY 4.0.
