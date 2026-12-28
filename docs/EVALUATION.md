# Evaluation: how to check the model, and the numbers

How each part of String Model is measured, the recordings it is measured
against, the numbers it measured at last (so a change can be compared), and
the findings of each measuring PR. The lessons drawn from them are in
[HISTORY.md](HISTORY.md) "Lessons". Run everything
from the repo root after `cmake --build build` (Release). Python tools take
`RENDER=path/to/stringmodel_render` to measure another build.

The numbers were measured at the settings that were the defaults until #111. The
tools and the tests play those, from `tests/patches/reference.json`
(`evalkit.REFERENCE`), not the synth's defaults, so changing a default moves no
number here. "The defaults" below means that patch.

## The recordings

Nothing recorded is ever committed: decode outside the repo (`~/data/...`).
A fresh workspace has none of it. CLAUDE.md has the fetch and decode
commands for each set.

| Set | Instrument | What | Licence | Use |
|---|---|---|---|---|
| VSCO-2-CE (Versilian; fetch with instrument-research `tools/fetch_vsco.sh`; `<VSCO>` below) | violin (solo: Arco Vib, Pizz, Trem); cello and viola sections; solo contrabass | close and room mics; names an octave low on the sections and bass | CC0 | the violin's library-mic IRs and radiation target (VSCO body), its pizzicato; tremolo rates; a section cross-check |
| Iowa MIS (instrument-research `audio/iowa_mis/`) | cello; violas 2012 (stereo singles, ff) and pre-2012 (runs, pp/mf/ff); basses 2012 Krutz singles (ff) and runs (pp/mf/ff), pre-2012 Wurlitzer | anechoic; runs of notes per file (`tools/iowa.py`); the 2012 bass file names are often wrong: take pitch from measurement | "without restrictions" | fitting: losses, pizzicato, radiation targets, library-mic IRs, bow noise, swells, viola onsets |
| Karoryfer × bigcat cello (`~/data/bigcat`) | cello | close-miked, no vibrato, names an octave low | CC0 | the cello's recorded onsets; attacks, bow noise |
| Good-sounds (MTG/UPF; Zenodo 4588740, range-fetched into `~/data/goodsounds`) | violin, cello | studio, close Neumann + side AKG, A = 442 Hz | the Zenodo record is ambiguous (CC BY / CC BY-NC): **only the notes MTG released on Freesound** (CC BY 3.0: "Cello single notes" 133, "Violin single notes" 141) | the cello's middle register and attacks; the violin's second body (Body Fit), its bow noise; Tone Wander; credit in README |
| Poppy Crum's violin pairs | violin | sul ponticello / normal at pp | CC0 | sul ponticello (`ponticello.py --poppy`) |
| mdw Vienna, "bowed responses of cello strings" part 1 type A; the Guettler set (Zenodo 13374477) | cello G string on a robot | bow force, speed, bridge and nut force at 50 kHz | CC BY 4.0 (cleared by the owner, December 2026) | the friction's fit (12.4), the steady string (13.1), attacks from rest (13.2); credit in README; summaries in instrument-research `data/` |
| Maestre et al. 2013 bridge admittances (digitized in instrument-research) | violin, viola, cello | measured \|Y_hh\| | published data | the viola's bridge (10.7, `admittance_lab`) |
| Philharmonia (the owner's zips: violin, cello 890, viola 974, bass 852 MP3s) | all four | studio, many articulations and lengths; most samples faded within ~0.5 s of the release | free to use, not to share as samples | **measuring only, never fitted or shipped**: the perceptual distance, the listening test, attacks, fundamentals; never commit or publish |

`<VSCO>`: the VSCO-2-CE repository (CC0), fetched with instrument-research's
`tools/fetch_vsco.sh`; for pizzicato, a sparse checkout of
`Strings/Solo Violin/Pizz/`. Never commit the recordings.

## Techniques

- **Measure through the synth, not only the labs.** The harmonics were in
  tune in a lab with fixed bow settings but 40 cents flat in the synth,
  because the performer's force and β were wrong for a touched string. Labs
  isolate; the render is the truth.
- **A/B against the base build.** Build `origin/main` in a worktree and render
  the same scenario with both:
  ```
  git worktree add -f /tmp/base origin/main && cd /tmp/base && rm -rf synthkit \
    && ln -s ~/string-model/synthkit synthkit && cmake -S . -B build -G Ninja \
    -DCMAKE_BUILD_TYPE=Release && cmake --build build --target stringmodel_render
  ```
  `cmp` of the two WAVs proves a "default unchanged" claim (body controls).
  Move the base to the current `main` before each comparison (`git -C
  /tmp/base checkout -f <sha> && git -C /tmp/base submodule update`, then
  rebuild): a stale base once mixed an older PR's change into an A/B.
  `perceptual.py --compare base.json new.json` then shows where a change
  lands, per dynamic (`--by-note` per note name).
- **Long runs:** `calibrate_force.py` takes ~25 min and an environment
  restart kills foreground and background jobs alike. Run it with `nohup …
  > file &` on a frozen copy of the lab (`cp build/instrument_lab /tmp/…`,
  so rebuilding doesn't change it mid-run) and poll the file.
- **Separate the mechanism from the amount.** When a change has a side
  effect, apply the new mechanism with the old numbers. Example: in-tune open
  strings came out 1–2 dB quieter. With the new mechanism and the old amounts
  the level matched `main`; with body coupling off both matched. So the cause
  was coincident partials of in-tune open strings interacting through the
  bridge, a consistent physical result (scenario floor adjusted, with a note).
- **Bisect through scenario parameters.** A scenario's `params` apply to both
  the browser and the native render, so switching features off one at a time
  in the scenario finds which one moves a browser/native difference.
- **Pitch measurement.** Median of zero-padded FFT peaks near harmonics 1–3
  (`tools/evalkit.py`). Avoid windows with an automatic bow change: it shows
  as a 20 ms, +35 cent blip (the labs make them; the synth's bow never runs out). Open
  strings get no vibrato: test vibrato on stopped notes. Since the left-hand
  PR, slow D4/A4/E5 are stopped on the string below by default: tests of
  open strings set `finger.avoidOpen` 0 (`open_strings.py` does; the labs
  turn it off unless `LAB_AVOIDOPEN=1`).
- **Level per region:** long-term spectra (Welch) per band, against a
  reference render.
- **Recordings as ground truth, with care.** The VSCO pizzicato tails decay
  at a near-uniform 25–35 dB/s: that's partly their room, so the synth is
  measured with its own room on. Fit with a single score over several
  measures and notes, not one number.
- **Before/after clips for the owner.** Render the same passage both ways,
  convert with `ffmpeg -b:a 192k`, and send both; say what to listen for.
  The owner judges by ear on the PR's Pages preview.

## Reference numbers

The last measured value of each check, grouped by instrument. Each row says
when it was last measured (a phase or PR number; rows without one date from
the violin wrap-up, #26). Perceptual scores before #67 are on the old scale
("The attack's scale"). Rerun a row after a change it covers and update it.

### Checks and key handling

| What | Command | Last result |
|---|---|---|
| Render checks | `./build/stringmodel_render --check . --out build/renders` | all pass (includes block-size independence, 25 random patches) |
| Stress | `python3 synthkit/tools/stress.py build/stringmodel_render 300 --tail 5` (and `--mode overlap`) | 0 of 300 ring on. With the default 3 s tail, passages that hit the pizzicato keyswitch can fail on open strings still decaying at −78 dBFS: natural, not stuck. Keys PR: 0 of 150 balanced, 0 of 100 overlap |
| Stress, cello | `python3 synthkit/tools/stress.py build/stringmodel_render 60 --tail 5 instrument=1` | 4 of 60 above −80 dBFS 5 s after the last key (main the same): open strings ringing in sympathy after the open C was played, their 2nd partials strongest (C 130.5, G 196, D 147, A 220 Hz), −42 to −56 dB 1 s after the last key, falling 7–9 dB/s. Not stuck (the key logic is clean: key_tests, performer_fuzz on the cello); slower than the real cello's late pizzicato decay (−15 dB/s, Cello pizzicato decay row), a question for the strings' losses |
| Doubled input | the same fast sautillé passage with every event repeated 2 ms later | renders bit-identical to the single passage (main before the fix: difference 3.3 dB above the signal) |
| Key handling | `./build/key_tests` (~45 s) | 571,338 checks pass (the performer's rules audited every millisecond): every way a note starts and stops (MODEL.md "Keys"), chords (window 0 / 20 / 80 ms, the roll's timing on both instruments, letting go mid-roll, too-wide chords, the pizzicato strum, harmonics chords), a router fuzz (random MIDI through Keys and the performer, lost releases cleared by pressing the key again, 15 passages per instrument), and one voice per key in the Keys fuzz; ASan/UBSan clean |
| Key check, while playing | `checkKeys` in a build that fails on any trip, through `synthkit/tools/stress.py` | After the re-press change: 0 trips in 520 balanced passages (violin, cello, tremolo, sautillé, legato off), and none but the expected re-press reports in 230 overlap passages; the tripwire fires on a lost release. Before: 0 trips in 1,310 passages: 300 balanced, 200 overlap, 150 + 100 on the cello, 100 each legato off / martelé / tremolo / sautillé, 80 each Stop release / 80 ms chord window; none in `--check` (presets at 3 rates, 4 block sizes, 25 random patches) or nine live phrases in Chromium (plain, doubled, with main-thread stalls). Before the hand-over fix: stress seed 46 tripped "a note bowed with its key up" |
| Key handling, random | `./build/performer_fuzz [n] [doubled]` (and `SM_INSTRUMENT=cello`) | 0 of 350 passages bad, single and doubled input, violin; the same on the cello. Since the Keys PR it also checks that all keys up lifts the bow (before pressing the next key, which used to hide a stuck bow), with quick and gentle key-ups and the release mode and articulation changing mid-phrase, and the performer's rules every millisecond (`Performer::audit`: before the hand-over fix, tremolo seed 19 and sautillé seed 24 bowed a note with its key up) |
| Key routing, rendered | `tests/keys-repeats.json`, `keys-pedals.json`, `keys-panic.json` (in `--check`) | pass. `keys-repeats`: a release lost, then the key pressed again and let go (silent); a sequencer's overlapping presses (the first release ends the note); the same key on two channels; a note-on with velocity 0. The Keys PR's first version (counting presses) failed it: the lost release left C4 at −13.8 dB to the end. `keys-panic`: on main, Stop all sound left plucked strings at −39 dB |
| Browser, played live | a 40-note legato arco phrase over Web MIDI in headless Chromium (main-thread stalls of 40–200 ms; every message doubled) | no voice or sound left after the last key, either way; doubled input showed 2× voices on main, 1 per key now; bunched presses become double stops only with ≥ 100 ms stalls (8 in 2,217 notes at 200 ms) |
| Browser speed | `node synthkit/web/test/bench-web.cjs build-web/web/stringmodel.html tests/chord.json` (Release build!) | ~7× realtime with the room, ~12× without |
| Browser vs native | CI (`tests/crescendo.json` since 12.4, `chord.json` before; limit −40 dB) | ~−70 dB on `chord.json` |

### Shared by several instruments

| What | Command | Last result |
|---|---|---|
| Playability (stick test) | `python3 tools/calibrate_force.py [--instrument cello]` | Helmholtz at Pressure 0 with margin: violin mean 0.62, worst 0.20; cello mean 0.62, worst 0.0 (every cell straddles 0; the C string the narrowest) |
| Tone wander | `python3 -I tools/sustain_wander.py build/stringmodel_render cello` (and violin; Good-sounds notes, vibrato off) | std over the held part, synth (players): cello level 0.45 dB (0.43), brightness 0.23 (0.33), partials 0.45 (0.48), pitch 0.78 cents (0.34); violin 0.60 (0.54), 0.54 (0.44), 1.00 (0.70), 0.52 (0.85). Main: 0.03-0.08 / 0.03-0.04 / 0.04-0.05 / 0.10-0.14 |
| Double stops | `python3 -I tools/double_stop_beats.py build/stringmodel_render vib.depth=0` | every pair within 0.4 cents of pure; beat depth 3-17 dB at the slowest bin (0.3 Hz: slow phase drift). Main: 6-15 dB at 0.3-6.3 Hz, one rate (fifths 1.4-5 cents wide, thirds 4 cents) |
| String colour | `python3 tools/radiation_target.py <recordings> build/stringmodel_render - 3 --by-string --json x.json` (each instrument's two recordings), then `tools/string_colour.py a.json b.json` (MODEL.md "String colour") | mean \|rel\| (a string's residual less the strings' mean, octave bands) before → after, dB: violin VSCO 0.75 → 0.55 (Good-sounds, check only, 2.32 → 2.08); cello Iowa 1.28 → 0.83, Good-sounds 1.38 → 1.04; viola Iowa 2012 2.23 → 1.25, pre-2012 1.54 → 0.76; bass singles 1.51 → 0.59, runs 1.28 → 0.65 |
| Release Ring | `tests/release-ring.json` (cello, 40%); MODEL.md "Release" | dB re the held note 0.3 s after a key-up at velocity 64, 100% / 50% / 0%: violin −28 / −42 / −89, viola −23 / −40 / −81, cello −7.8 / −23 / −60, bass −14 / −22 / −25. Default 100% bit-identical to before |
| Attacks as played | `./build/instrument_lab attacks 5` (and `SM_INSTRUMENT=cello`) | periods from the first slip to Helmholtz, 240 attacks: violin median 27, 16 within 10 periods; cello median 13, 83 within 10 (8.5: 21, 3), first slip 5 ms after the key |
| Distance trim | render a phrase at 1.5–10 m, Room 20/60% | total level within 0.3 dB (0.5 m: +2.4) |
| Room feed | wet (Room 100% − 0%) band levels re 200–1000 Hz | 3.6/7.3/7.0/8 dB darker at 1–2/2–4/4–8/8–16 kHz than the 7a feed |

### The violin

| What | Command | Last result |
|---|---|---|
| Schelleng map | `./build/string_lab sweep 1 62 0.13 enhanced` (add `LAB_WIDTH=3` for the bow width) | wedge holds Demoucron's pp/mf/ff points, all inside (ff was at the flattened edge); low-force edge higher, less flattening (map in MODEL.md) |
| Attacks (Guettler plane) | `./build/string_lab guettler 1 62 0.1 enhanced` and the grids `1 62 0.06`, `0 55 0.1`, `2 69 0.08`, `3 76 0.1` | over the five grids (210 attacks): 31 perfect, 103 within 50 ms (before the loss shelves 29 / 112; thermal 2003: 0 / 50; classic: 23 / 71) |
| Force window | `python3 tools/calibrate_force.py` (~25 min) | every row straddles 0 (margin ≥ 0.2; B3 ff −0.4..+1.0; the open G at d0 measured with the G pp trim) |
| Radiation residual | `python3 tools/radiation_target.py "<VSCO>/Strings/Solo Violin/Arco Vib" build/stringmodel_render - 3` | target re-measured for the loss shelves; half-octave bands within ±3 dB (MODEL.md). The bands at 1.26, 2, 3.2 and 4 kHz were already off since Phase 3/5 (few notes per band) |
| Body controls | `./build/radiation_lab character` | Air +9 → +6 dB at 250 Hz; Nasality +9 → +7–8 dB at 0.8–1.3 kHz; Brilliance +9 → +6–9 dB at 2–3.2 kHz; Softness 12 → −10 dB above 6 kHz; Voice ±10% moves 400–800 Hz bands 5–7 dB |
| Open strings in tune | `python3 tools/open_strings.py` | D, A, E within ±1.7 cents at every dynamic; G +3.1 / −0.7 / −2.3 at p / mf / ff |
| Harmonics | `python3 tools/harmonics_tuning.py` | within ±3 cents (B6 −1), fundamental 35–68 dB down |
| Harmonic timbre | `python3 tools/harmonic_timbre.py --data <phil wav>` | (synth harmonic − arco) − (real harmonic − arco), partials 2–6: −0.5 / +1.9 / +2.6 / −2.1 / −2.0 dB, mean 1.8 (before the left-hand PR +0.7 / +5.6 / +9.9 / +6.7 / +12.2, 7.0) |
| Same-string slurs | `LAB_SLIPS=1 ./build/instrument_lab slurs 3` (and `SM_INSTRUMENT=cello`) | slips per period once the finger is down: violin 179 of 180 clean, cello 164 (median 1.00): a landing finger leaves clean Helmholtz motion |
| Portamento | `python3 tools/portamento_glide.py` | glide (10–90%) on the leaps that shift: 0–12 ms at 0, 46–74 at 0.3, 130–186 at 1 (gliding into the note, fastest late; before: 78–116 / 178–292 with the finger-drop gap; before the left-hand PR none slid at any setting) |
| Intonation Style | `python3 tools/intonation_check.py` | style 1 vs 0: C# +8, F# +6, B +4, G −4; double stops pure (third −14, sixths +14) |
| Vibrato Shaping | `python3 tools/vibrato_extent.py` | shape 0 / 0.7: B4 26 / 20 cents, B6 27 / 32; B4 after a fast run 15 / 14, then 31 / 28 (vibrato default 26 cents) |
| Pizzicato decay | `python3 tools/pizz_decay.py "<VSCO>/Strings/Solo Violin/Pizz"` | score 0.98 (before the loss shelves 0.92–0.93; 1 polarisation: 1.71) |
| Articulation pitch | `python3 tools/note_pitch.py tests/spiccato.json` (any scenario) | spiccato/sautillé within ~10–15 cents; the first note from rest can read flat in an 80 ms window |
| Bow-change gap | `LAB_HF=1 tools/bow_change_gap.sh 69` | A4 mf: ~15 ms more than 6 dB down |
| Directivity | `./build/radiation_lab directivity` | 250/500 Hz omni ±1.5 dB; 4 kHz front +2.2, front-up +4.4, back −2.1, below −2.1; 8 kHz front-up +5.9, back −1.3 dB; semitone-to-semitone directivity index varies 7.1 dB (KB 2.2–8.1). (Since 8.1 the lab uses the synth's own random seed; before, it measured another draw: front-up +6.7, back −7.2, 4.9 dB.) |
| Directivity, played notes | `./build/radiation_lab directivity` (last two lines) | violin: each note's maximum directivity (its partials per octave band) spreads 4.9 / 7.0 / 6.3 dB across notes at 1 / 2 / 4 kHz over 200 directions, 5.2 / 7.2 / 5.6 over 23 (KB, the violin's class: 2.2–8.1) |
| Perceptual distance | `python3 tools/perceptual.py --data <phil wav>` (2.5 min) | score 37.8 (attack 40.1, early 34.3, sustain 31.1; #22: 40.2 / 45.0 / 34.4 / 31.1; before the attack swell 53.4 / 72.4 / 40.0 / 32.1); rise 96 ms (recordings 84; per dynamic pp–ff 166/166/174/78/52/34 vs 153/176/201/75/50/34); shimmer 1.7 dB (recordings 2.9); ring 8.8 dB (recordings ~7); yardsticks: another take 20.5, another violin 35.4 |
| Shimmer split | held p/mf/f notes, 1–1.5 s, after 0.35 s, 0.5–8 kHz | band against band ~1.6 dB (recordings 2.55; before the shimmer PR 0.85); level wobble 1.54 (2.29), overtone balance 1.36 (2.39) |
| Default mic vs VSCO | `tools/radiation_target.py <Arco Vib> build/stringmodel_render - 3`, half-octave means | within ±4.1 dB, RMS 2.5 dB (pre-7a 2.3; the largest is now 2.2–3.2 kHz, +4.1) |
| Low end vs VSCO | fundamental (h1) re harmonics 3–8, synth − real, mean of p and f | G3 +2.7, A3 +1.7, C4 −10.7, E4 −1.9 dB (was +17.1, +7.9) |
| Brightness vs dynamics | f − p band levels re 0.5–2 kHz, median G3–E5, vel 45/110 (VSCO Arco Vib) | 2–4 / 4–8 / 8–16 kHz: synth +3.4 / +5.9 / +8.4 (#22: +3.3 / +5.9 / +9.0, before D4/A4/E5 were stopped notes), VSCO +2.5 / +6.4 / +8.0 (`tools/brightness_spread.py`). With the tilt off +1.3 / +2.9 / +3.4: about half from the string itself (before the bow-brightness PR +0.5 / +0.6 / −0.2) |
| Partial decay (Q) | `python3 tools/partial_q.py --data <phil wav>` (plucks, initial 25 dB per partial) | median Q real / synth, stopped: 177/182, 260/266, 304/322, 355/412, 651/699 at 0.15–0.5, 0.5–1, 1–2, 2–4, 4–8 kHz; open 444/450, 444/468, 398/407, 273/478, 1420/1038 (before the loss shelves stopped 148, 128, 120, then too fast to measure) |
| Brightness spread | `python3 tools/brightness_spread.py --vsco <Arco Vib> [render …]` | f − p at 2–4 / 4–8 / 8–16 kHz re 0.5–2 kHz, G3–E5: synth +3.4 / +5.9 / +8.4, VSCO +2.5 / +6.4 / +8.0 (same as the Brightness vs dynamics row; this is its tool) |
| String brightness vs force | `python3 tools/force_brightness.py [enhanced classic thermal]` | ×4 force at fixed v_b, β (Helmholtz throughout): G3 +3.0 / +8.8 / +7.7 dB, A4 +0.9 / +2.9 / +9.2 (enhanced, no bow width) |
| Fundamental strength | `python3 tools/fundamental_strength.py --data <phil wav>` | 1st partial re 2–4, synth − real: G3 −2.7, D4 −3.2, A4 −29 (mf/f takes; −15 with mp), E5 −1.3 dB (PLAN Ideas) |
| Slurs | `./build/stringmodel_render tests/slurs.json` + a 1 ms-hop pitch track (12 ms windows) | finger changes 2–4 ms (was 10–14), shifts 5–11 ms in a fast scale; onsets 1–2 dB above `main`'s, no clicks |
| Bowing to the meter | `./build/bowing_lab 0.5 92 3 4 < events` (see the file's header) | pickups up-bow from mid-bow, downbeats down-bow, alternation, no mid-note rebows in phrases |

### The cello

| What | Command | Last result |
|---|---|---|
| Cello pizzicato decay | `python3 tools/pizz_decay.py --iowa ~/data/iowa/cello/wav/pizz` | score 0.71 over 122 notes (mf/ff); median early −44/−68 dB/s, late −21/−15 dB/s, level at 1 s −25.5/−29.7 dB (synth/real; 8.4: 0.69, −42, −22, −28.3) |
| Directivity, cello (8.5) | `SM_INSTRUMENT=cello ./build/radiation_lab directivity` | 250 Hz omni (back −1.9); 500 Hz octave front −2.0, back −11.9, bottom +4.6 (KB: forward; front/back > 10 dB: yes; forward: no, one mode's lobe); 1 kHz front +1.2, back −17; 4 kHz front +3.8, back −19. Played notes spread 3.7 / 5.0 / 4.8 dB (KB, the cello's class 1.2–3.2; before 8.5: 4.4 / 5.0 / 5.2, front/back 1 dB at 500 Hz) |
| Cello radiation residual | `python3 tools/radiation_target.py --iowa ~/data/iowa/cello/wav/arco build/stringmodel_render - 3` | half-octave bands (Modelled − Iowa arco, aligned at 0.5–3 kHz): 125 −2.7, 177 −1.1, 250 −2.0, 354 −0.2, 500 −1.3, 707 −0.6, 1k +0.8, 1.4k 0.0, 2k −0.1, 2.8k −0.3, 4k −1.9, 5.7k −2.7, 8k −1.6 dB |
| Cello D window vs Galluzzo | `python3 tools/schelleng_check.py` | the model's F_min 1.7×, F_max 0.7× his (centre within 6%, 2.4× too narrow); with the measured cello rosin (μs 0.65) 5× and 1.6× |
| Cello dynamic range | held notes, `bow.dynamics` 0.05 vs 0.95 | ff − pp: C 4, G 10, D 11, A 11 dB (Iowa arco: 13 / 13 / 10 / 9; violin ~20 on every string) |
| Flattening, ALFs (cello G) | `SM_INSTRUMENT=cello ./build/string_lab tone 1 43 <vb> <F> <beta> enhanced` | Helmholtz −1 to −30 cents, more at high force and slow speed (measured −6 typical, −60 worst); at 5 cm/s sub-harmonic above 2–4 N, none at 20 cm/s (as measured) |
| Cello losses | `python3 tools/partial_q.py --instrument cello --iowa <Iowa pizz> --dyn pp,mf,ff` | median Q real / synth, open: 60–150 Hz 208/140 (few partials), 150–500 298/297, 0.5–1 kHz 337/265, 1–2 kHz 369/352; stopped: 60–150 94/72, 150–500 160/144, 0.5–1 kHz 226/207, 1–2 kHz 296/312 (2–4 kHz noisy). Remeasured in 10.2: the tool had counted an open string's pitch played on the string below as open (the cello's numbers before: open 150–500 196/208, 0.5–1 kHz 296/212) |
| Cello open strings | `python3 tools/open_strings.py --instrument cello` | p −2.6 / −1.7 / +3.1 / +7.0, mf +3.8 / +5.8 / +3.1 / +2.9, ff −1.0 / −1.7 / −1.9 / −6.0 cents (C G D A) |
| The wolf, as played | `python3 tools/wolf_check.py --simple --string 1` (and `--string 0`) | F#3 only: G string mf raucous with a 1.6 dB beat, pp/ff Helmholtz; C string pp sub-harmonic, mf/ff multiple slipping beating 2.1–2.2 dB at 6–8 Hz; neighbours and the D string Helmholtz. Wolf Eliminator 0.5: G clean, C clean at mf/ff (its pp stays weak even at 1) |
| The wolf's acceptance tests (cello doc §5) | `python3 tools/wolf_check.py` | 1 only within ±25 c of the mode: pass. 2 rate up with speed, down with force: pass (rates 5–6 Hz). 3 worst note rises as beta falls: no (−20 / −10 / −50 c at beta 0.13 / 0.09 / 0.06). 4 the eliminator removes it: pass. 5 odd harmonics beat more: pass (4.7 vs 1.7 dB). 6 Z0 x0.7 shrinks the range: pass (3 pitches → 1) |
| Cello attacks from rest | `SM_INSTRUMENT=cello ./build/string_lab guettler <s> <open> 0.1 enhanced` | the string alone, fixed force and acceleration: within 50 ms of 42: C 6, G 7, D 11, A 15 (violin D 19); within 10 periods C 10, G 13, D 12, A 15 (50 ms is 3 periods on the open C) |
| Cello attack swell | rise per dynamic vs the Iowa arco (MODEL.md "The cello") | within 3 dB after 148 / 210 / 50 ms (Iowa 138 / 218 / 55) at velocities 45 / 80 / 110; first 60 ms 16 / 19 / 10 dB under (Iowa 17 / 22 / 11) |
| Cello hand | `SM_INSTRUMENT=cello ./build/instrument_lab hand 3 24` | two octaves up and down the A string: 10 shifts (12 without thumb position; the violin's E string 9) |

### The viola

| What | Command | Last result |
|---|---|---|
| Viola pizzicato decay | `python3 tools/pizz_decay.py --iowa ~/data/iowa/viola/wav/pizz,~/data/iowa/viola-pre2012/wav/pizz` | score 0.89 over 90 notes (10.5: 0.92; the violin's second polarisation 1.50); median early −111/−107 dB/s, late −44/−29 dB/s, level at 1 s −55.8/−51.3 dB (synth/Iowa). Stopped partials' Q 126/103, 197/164, 278/224, 590/341 at 0.15–0.5, 0.5–1, 1–2, 2–4 kHz (synth/Iowa) |
| Viola bridge admittance | `./build/admittance_lab viola <instrument-research>/data/bridge_admittance/maestre2013_viola.csv` | |Y_hh| third-octave bands 160 Hz–4 kHz, synth − measured: +0.9 +0.1 −1.9 −1.0 −1.5 −3.3 +4.8 +1.7 +0.6 −4.4 +1.0 −3.1 −2.3 +2.1 +4.1 dB, 2.6 dB rms (10.6's guessed body 5.8, up to +10 dB too mobile below 1 kHz). The violin, same rig: 2.8 dB rms (unfitted); the cello 6.8 (another instrument) |
| Viola perceptual distance | `python3 tools/perceptual.py --instrument viola` (~/data/phil-viola/wav, 2 min) | score 58.8 (attack 74.8, early 42.1, sustain 30.9), 396 notes; by register, score: C3–F#3 41.9, G3–B3 40.3, C4–B4 48.4, C5–B5 65.4, C6+ 88.1 (the guessed body: 59.3; 41.8 / 39.7 / 48.8 / 68.5 / 87.9); sustain high −9.6 and −12.8 dB from C5 up (the top register is dull). Yardsticks: another take 48.0 (C string 44.1, C6+ 58.4), a dynamic step 71.3. New scale (#67): 36.4; 10.8: **33.8** (attack 32.1), by register 28.2 / 30.4 / 32.3 / 31.8 / 40.1 |
| Viola attacks (10.6) | `python3 tools/attack_sustain.py --instrument viola --phil ~/data/phil-viola/wav --iowa ~/data/iowa/viola-pre2012/wav/arco` | rise to within 3 dB of the held level (ms, recording/synth), loud: Philharmonia C string 70/96, G3–B3 88/94, C4–B4 83/57, C5–B5 101/57, C6+ 86/42; Iowa 190–300/40–90 (before 10.6's swell the synth's loud rises were 18–67). Soft: Philharmonia 60–80, Iowa 330–440, synth ~150. 10.8 (Philharmonia, synth − recording, loud): C5–B5 −55 → +33 ms, C6+ −48 → +88 ms; the first 60 ms re the held level C5–B5 +4.2 → −0.2, C6+ +6.4 → −1.2 dB (EVALUATION.md "The viola's attacks by register") |
| Viola onsets' level (10.8) | `python3 -I tools/onset_level.py --instrument viola ~/data/iowa/viola-pre2012/wav/arco` | the onset 40–120 ms in re its note, synth − Iowa, median by string (pp / mf / ff): C +5.2 / −5.5 / −7.9, G +7.2 / −2.9 / −1.4, D +1.9 / −5.9 / +2.1, A −0.0 / +4.5 / −2.0 dB; each string 0.0 overall (before the roll-off above C5) |
| Viola bow noise (10.6) | `python3 -I tools/bow_noise.py --instrument viola --iowa ~/data/iowa/viola/wav/arco,~/data/iowa/viola-pre2012/wav/arco` | held tone's noise re its harmonics, synth − Iowa per octave band 250 Hz–8 kHz: +3.5, +2.9, +0.6, −3.2, −3.2, −2.5 dB (before: 1–4 kHz 5–15 dB too clean) |
| Viola fundamentals (10.6) | `python3 tools/fundamental_strength.py --instrument viola --data ~/data/phil-viola/wav` | 1st partial re 2–4 (dB, Philharmonia/synth): C3 −30.4/−31.9, D3 −20.3/−18.6, F3 −12.9/−26.3, G3 −5.6/+0.9, A3 −1.2/+1.6, C4 −9.2/+6.6, D4 −3.7/+3.9, G4 +1.9/+5.9, A4 −1.0/+2.9, C5 +3.9/+5.9, D5 −3.7/−1.5 (1–5 takes per note) |
| Viola radiation residual (10.4) | `python3 tools/radiation_target.py --iowa ~/data/iowa/viola/wav/arco build/stringmodel_render - 3` | half-octave bands (Modelled − Iowa 2012 ff arco, aligned at 0.5–3 kHz): 250 +0.4, 354 −1.2, 500 −0.7, 707 −0.1, 1000 −2.3, 1414 +0.3, 2000 +1.3, 2828 +1.0, 4000 +1.1, 5657 +1.1, 8000 +0.0 dB. Against the pre-2012 viola (cardioid): 250 −10.5, 500 −7.7, 1000 −2.5, 2000 +4.0, 4000 −3.6 (the two violas differ) |
| Directivity, viola (10.4) | `SM_INSTRUMENT=viola ./build/radiation_lab directivity` | 250 and 500 Hz octaves omni (±0.1 dB); 1 kHz DI 2.3, 2 kHz 7.2, 4 kHz 7.5 dB (viola doc §8: omni below the 630 Hz band) |
| Viola losses (10.2) | `python3 tools/partial_q.py --instrument viola --iowa ~/data/iowa/viola/wav/pizz,~/data/iowa/viola-pre2012/wav/pizz --dyn mf,ff` | median Q real / synth (both Iowa violas), stopped: 150–500 Hz 109/119, 0.5–1 kHz 164/159, 1–2 kHz 216/208, 2–4 kHz 331/349 (1,064 real partials); open (few partials: 2, 7, 17, 13): 0.5–1 kHz 652/409, 1–2 kHz 267/418, 2–4 kHz 700/713 |
| Viola playability | `python3 tools/calibrate_force.py --instrument viola` | every cell straddles Pressure 0: mean margin 0.56, worst 0.0 (the open C at pp, G4 and D4 at ff at the window's edge). 10.2's body: 0.53 |
| Viola open strings | `python3 tools/open_strings.py --instrument viola` | p +3.8 / +2.0 / −0.1 / +2.2, mf −1.0 / −0.1 / +0.2 / +1.0, ff −3.4 / −0.7 / +0.6 / −0.7 cents (C G D A), with the measured body's allowance 17.5 / 13.5 / 7.8 / 6.5 (10.2's body: ff C −14.0; the stiffer bridge flattens the open strings less) |
| Viola stopped notes (10.2) | +2, 4, 5, 7, 9 semitones per string, Intonation Style 0, no vibrato, velocities 45/80/110 | G, D, A within ±2.2 cents; C +4..+9: within ±2 at 45/80, up to +6 at 110; D3 (C +2) −6 to −13 (its fundamental is 147 Hz, the lowest stopped notes flatten most) |
| Viola dynamic range (10.2) | held notes per string, velocities 45/80/110, vs the Iowa pre-2012 viola's pp/mf/ff | pp re ff: C −8.5 / −9.6, G −7.8 / −8.9, D −7.7 / −11.3, A −8.0 / −10.4 dB (synth / Iowa); mf re ff −3.4/−4.3, −2.7/−3.3, −2.8/−5.1, −2.9/−3.1. Before the C's bow-speed cap its pp→ff was 2.9 dB, mf louder than ff. String balance at ff (re the A): C +6.9 / −0.5, G +3.6 / −2.1, D +3.0 / −0.5: the low strings too strong, for the radiation (10.4) |
| Viola wolf | `python3 tools/wolf_check.py --instrument viola --simple --string 0 --notes 68-71` (and `--string 1`, `2`) | with the measured body: no beating on the C, G or D around B1+ (A4–B4), every dynamic Helmholtz except one ff A4 high on the C (raucous). 10.3's guessed body: the C's F4 at ff multiple slipping. Pizzicato partials within 4% of 361 Hz vs the rest below 1 kHz: median Q 79 / 137 (Iowa), 123 / 156 (synth) |

### The double bass

| What | Command | Last result |
|---|---|---|
| Bass losses (11.2) | `python3 tools/partial_q.py --instrument bass --iowa ~/data/iowa/bass/wav/pizz,~/data/iowa/bass-runs/wav/pizz --dyn mf,ff --cache c.json` (`--cache` reuses the recordings' side: a refit renders only the synth, ~1 min) | median Q real / synth, Iowa Krutz (singles + runs, 375 notes), stopped: 40–150 Hz 75 / 108, 150–500 212 / 188, 0.5–1 kHz 163 / 190, 1–2 kHz 222 / 195; open 138 / 122, 291 / 257, 197 / 288, 247 / 298. By finer band (damping σ), stopped within ~20% from 40 Hz to 1.4 kHz except near the body modes at 80–150 Hz (synth 0.6–0.7×: 11.3) and 1.4–2 kHz (1.4×). The Wurlitzer, stopped: 87 / 204 / 168 / 228 |
| Bass playability (11.2) | `python3 tools/calibrate_force.py --instrument bass`; `python3 tools/window_map.py --instrument bass --vb 0.05,0.1,0.2` | mean margin 0.17, worst −0.4 (seven cells at pp–mf one or two Pressure steps off 0; 11.1: no window on the E at any dynamic) |
| Bass dynamic range (11.2) | `python3 tools/dynamic_range.py --instrument bass --iowa ~/data/iowa/bass-runs/wav/arco` (8 min) | pp re ff, synth / Iowa Krutz runs: E −4.8 / −8.6, A −1.1 / −7.8, D −4.5 / −9.5, G −5.7 / −9.8 dB; mf re ff −0.6 / −3.5, 0 / −3.9, −0.6 / −3.2, −0.8 / −2.2. ff balance re the G: E +4.6 / +3.1, A +2.0 / +1.9, D +1.7 / +1.0 (11.1: pp −1.7 to −2.0, mf louder than ff, E/A/D +5.8 / +7.1 / +3.5) |
| Bass open and stopped strings (11.2) | `python3 tools/open_strings.py --instrument bass`; stopped: +2/4/6 per string, velocities 45/80/110 | open p −0.2 / −4.1 / −7.0 / −3.9, mf +4.9 / +5.5 / +4.5 / +1.5, ff −15.7 / −2.2 / +3.1 / +1.5 cents (E A D G). Stopped within ±3 cents except the E at velocity 110 (−11: its flattening grows faster with force than a fixed correction) |
| Bass harmonics (11.2) | `python3 tools/harmonics_tuning.py --instrument bass` | E2 A2 D3 G3, B2 E3 A3 D4, G#3 B3 within ±6 cents; the fundamental 24–53 dB down, except B2 (−8) |
| Bass body modes (11.3) | `python3 tools/partial_q.py --instrument bass --cache c.json --json p.json`, stopped partials within 3% of each mode re the rest at 40-220 Hz | recordings: 67 Hz 0.9x, 82 1.4x, 92 1.3x, 107 1.7x, 130 1.1x, 145 1.2x; synth 0.84 / 0.74 / 0.76 / 0.85 / 0.89 / 0.92 (the vertical polarisation carries the measured decay: 11.5) |
| Bass wolf (11.3) | F#2 held 3 s on the A and D strings at velocities 55-115, Body Coupling 1 / 2, Wolf Eliminator 0 / 1 (`wolf_check.modulation`); `python3 tools/wolf_check.py --instrument bass --simple --string 1 --notes 41-43 [--param body.coupling=2]` | Coupling 1: no beating (≤ 1.1 dB). Coupling 2 (the Wolfy preset): A string 2.7-3.0 dB at 2.6-4.4 Hz at every velocity, D 1.0-3.3 dB; with the Eliminator ≤ 1.0 dB |
| Bass pizzicato (11.3) | `python3 tools/pizz_decay.py --iowa ~/data/iowa/bass/wav/pizz,~/data/iowa/bass-runs/wav/pizz` (7 min) | synth / Iowa Krutz, medians: early −43 / −42 dB/s, late −22 / −20 dB/s, level at 1 s −27.6 / −28.9 dB; score 0.63 over 205 notes (main 0.63; the dense band from 200 Hz 0.63) |
| Bass brightness (11.4) | `python3 tools/brightness_spread.py --instrument bass --iowa ~/data/iowa/bass-runs/wav/arco` (5 min) | f − p re 0.5–2 kHz, 79 pairs, recordings / synth: 60–250 Hz −0.5 / −0.3, 250–500 −0.3 / −0.3, 2–4 kHz +1.3 / +1.0, 4–8 kHz +1.4 / +1.6 dB (11.3: +2.5 / +4.4 in the treble) |
| Bass radiation (11.4) | `python3 tools/radiation_target.py --iowa ~/data/iowa/bass/wav/arco build/stringmodel_render - 3` (and `bass-runs`) | per half octave, the mean of the two: 44 Hz +1.6, 63 −0.5, 88 −0.1, 125 +0.2, 177 +0.1, 250 +0.1, 354 +0.6, 500 −0.4, 707 +0.9, 1 k +0.9, 1.4 k +0.7, 2 k +0.6, 2.8 k −1.1, 4 k +2.0, 5.7 k −0.7, 8 k 0.0 dB (singles within ±1.8, runs ±2.8) |
| Bass treble clicks (after 11.6) | `python3 tools/treble_crest.py --data ~/data/phil-bass/wav [render ...]` (crest: peak over RMS above 1 kHz per 100 ms, median per note); the radiation as the row above | crest, synth (vel 80/105 mean, vibrato 19 c) / Philharmonia mf–f: E1 13.5 / 12.3, F1 14.5 / 13.3, G1 12.6 / 12.6, A1 13.4 / 13.4, B1 11.3 / 12.5, D2 11.6 / 12.7, G2 12.0 / 11.4, B2 8.5 / 11.5, D3 10.0 / 11.9, G3 9.7 / 11.0 dB (main: E1–A1 16.2–17.7). Radiation residual per half octave, mean of singles and runs: 63 Hz +3.7, 88 −0.3, 125 −2.2, 177 +1.1, 250 −0.2, 354 −0.3, 500 −2.6, 707 +2.2, 1 k −0.8, 1.4 k −3.6, 2 k +0.3, 2.8 k +2.4, 4 k +2.5, 5.7 k −2.1, 8 k +2.3 dB (RMS 2.3 / 2.4) |
| Bass fundamentals (11.4) | 1st partial re 2–4, steady notes (0.3 s in to 1.5 s), the Krutz singles vs Modelled at velocity 110 on the same string | C1 −0.8, D1 +0.4, D#1 +0.9, E1 +0.8, F1 +1.1, F#1 +11.9, G#1 +9.9, A1 +8.0, A#1 +9.6, B1 +1.1 dB (synth − real); B1–G3 mostly within ±5. `fundamental_strength.py --instrument bass` (the Philharmonia, 0.3–0.8 s after onset): E1 −29, F1 −21 (the attack: 11.6), B1–C2 −11 to −14, B2–E3 +12 to +16 |
| Bass directivity (11.4) | `SM_INSTRUMENT=bass ./build/radiation_lab directivity` | DI 0.9 dB at 250 Hz; 500 Hz front −0.1 / back −1.0; 1–8 kHz front +1.9 to +4.8, back −5.3 to −8.9 dB re the sphere mean |
| Bass pizzicato (11.5) | `python3 tools/pizz_decay.py --iowa ~/data/iowa/bass/wav/pizz,~/data/iowa/bass-runs/wav/pizz --cache ~/data/pizz_krutz.json --quiet` | synth / real, early / late dB/s, level at 1 s: open −25 / −12 / −16.5 vs −32 / −6 / −19.2; stopped <80 Hz −35 / −19 / −24.0 vs −30 / −19 / −25.2; 80–200 Hz −44 / −19 / −27.1 vs −54 / −20 / −31.7; 200–400 Hz −69 / −24 / −36.1 vs −58 / −23 / −31.6; score 0.65 (11.4 0.63). The Wurlitzer (`~/data/iowa/bass-pre2012/wav/pizz`): 0.51 (11.4 0.57) |
| Bass losses (11.5) | as 11.2 | stopped Q real / synth: 75 / 142, 212 / 193, 163 / 199, 222 / 210; open 138 / 202, 291 / 380, 197 / 338, 247 / 329 |
| Bass attacks (11.6) | `python3 tools/attack_sustain.py --instrument bass --phil ~/data/phil-bass/wav --iowa ~/data/iowa/bass-runs/wav/arco` (10 min; `--compare a.json b.json`) | synth − recording by register (E1–G#1, A1–B1, C2–B2, C3–B3, C4+), 11.5 → 11.6. First 60 ms re the sustain, dB: Krutz loud +5.2 / +2.6 / +7.4 / +8.5 / +15.0 → −1.9 / −5.0 / −0.1 / +1.1 / +4.0, soft +7.6 / +9.8 / +11.5 / +10.8 / +13.2 → −3.8 / +0.1 / +1.2 / −0.2 / +1.2; Philharmonia loud +6.9 / +6.3 / +5.9 / +11.2 / +11.4 → +0.7 / +1.3 / −3.3 / +4.1 / −0.2, soft +9.3 / +5.2 / +8.4 / +5.3 / +11.3 → +0.6 / −5.2 / −3.7 / −4.0 / +0.6. Rise (ms): Krutz −54…−277 → −133…+58, Philharmonia −30…−183 → −34…+107. The treble's rise now 50–150 ms slow (it follows the swell). Held-tone aperiodicity: −5.5…−20 → −2…−11 dB (the Philharmonia's thumb position +4 / +5), but the E: loud +9 (Krutz) / +16 (Philharmonia), raucous starts |
| Bass bow noise (11.6) | `python3 -I tools/bow_noise.py --instrument bass --iowa ~/data/iowa/bass/wav/arco,~/data/iowa/bass-runs/wav/arco` (20 min on 2 cores) | noise re the held harmonics per octave band 125 Hz–8 kHz, recordings / synth: A, D, G 10–20 dB too clean before; at trim 22 dB 2–6 under (A loud −52 / −54 to −61 / −66), the trim 25. The E at mf/ff −27 to −46 against the recordings' −50 to −68 (its starts stay raucous into the window) |
| Bass fundamentals (11.6) | `python3 tools/fundamental_strength.py --instrument bass --data ~/data/phil-bass/wav` (0.3–0.8 s after onset) | synth − Philharmonia: E1 −29 → −10, F1 −21 → −7, F#1 +2, G1 +7.5, A1 +7, B1–C2 −13 / −11, D2 +10, B2–C3 +16 / +14, E3 +12 dB |


## Scales (`tools/scale_check.py`, 25 December 2026)

Every note against the scale's own pitch: vibrato and wander off, room off,
velocity 80, about three octaves from the lowest string; rms error in cents
(piano tuning at Intonation Style 0 for comparison):

| | piano | Bayati on D | just C major |
|---|---|---|---|
| violin, bowed | 0.6 | 0.7 | 0.2 |
| viola, bowed | 1.4 | 1.8 | 1.6 |
| cello, bowed | 2.7 | 2.5 | 2.2 |
| bass, bowed | 3.0 | 2.4 | 2.7 |
| pizzicato, all four | 2.1-2.6 | 2.1-2.6 | 2.1-2.5 |

So a retuned scale is as exact as piano tuning; what's left is the low strings'
own spread. 19 equal steps, violin and viola, bowed: 1.0 and 0.9. At
Intonation Style 1, which would move piano-tuned notes by up to 8 cents, the
violin's worst bowed note is 1.4 cents off (the open A); double stops are within 2.5
cents on the violin and 8 on the bass. Notes below 200 Hz are measured from
their upper partials: the fundamental is weak and a ringing neighbour close.

## The perceptual distance (Philharmonia recordings)

`tools/perceptual.py`, ported from 10d6/piano (`docs/TESTING.md` there): how far
the synth sounds from a real violin, from a simple ear model (ERB gammatone
bands, Zwicker loudness, a ~1 dB tolerance), without listeners.

**The data.** The Philharmonia Orchestra's violin samples (1502 MP3s, 96 kbit/s
mono; arco-normal on 49 notes G3–G7 at six dynamics pp–ff in 0.25/0.5/1/1.5 s,
plus most articulations). Free to use, including commercially, but **not to be
shared as samples**: never commit them, as with VSCO; only measured numbers go
in the repo. The owner supplies the zip; decode once with ffmpeg to WAV (e.g.
`~/data/phil/wav`, or `--data` / `$PHIL_WAV`). Their top octave is cut at
16–20 kHz by the encoder: the measure stops at 15 kHz.

**How notes are compared.** Each recording sets the synth note's length (its
held part); the dynamics map to velocity pp 20, p 40, mp 60, mf 80, f 100,
ff 120; the synth is mono (L+R), level-matched per note over the held part, at
the default settings (Room 20%). Windows, each aligned on its own signal's onset:
attack 0–80 ms and early 80–250 ms frame by frame; the sustain as each band's
mean (vibrato won't line up frame by frame); the release (0.3 s from where the
level falls 10 dB) frame by frame, reported but **not scored**. Beside the
score: **rise** (ms to within 3 dB of the sustain) and **shimmer** (the
sustain's per-band level fluctuation, dB, 1–8 kHz), which the averaged sustain
can't see.

**Yardsticks** (`--yardstick`; score = mean of attack, early, sustain):

| Pair | score | attack | early | sustain | release |
|---|---|---|---|---|---|
| another take (the 0.5 s vs the 1 s recording, same note and dynamic) | 20.5 | 23.4 | 19.3 | 10.4 | 52.6 |
| one dynamic step up | 26.5 | 34.2 | 24.3 | 10.9 | 53.9 |
| another violin and studio (VSCO vs Philharmonia, 26 notes p/f) | 35.4 | 42.5 | 35.1 | 25.5 | 85.9 |

The release differs by ~50 % between two takes (a player ends a 0.5 s and a
1 s note differently), so it can't tell a fault from a habit.

**Validation.**
- The low-notes PR (#15), G3–C4: after it, 37 of 58 notes nearer (median −1.1
  points); the low-band errors it fixed shrink (early +6.6 → +0.3, release
  +14.4 → +2.5). ✓
- Anchor, the Pickup output (no body): 53.0 against the Modelled 53.2; on the
  26 VSCO notes 53.9 against 49.8. **A blind spot:** the averaged sustain
  (Pickup 25.1, Modelled 29.0, another violin 25.5) can't hear the body. The
  ERB bands are wider than the body's fine peaks (the piano found the same for
  its body's ring). Judge body changes with `radiation_lab` and by ear.
- Calibration: VSCO is brighter than Philharmonia in the sustain (+6.9 mid,
  +6.8 high); the synth (calibrated on VSCO) is off by about the same
  (+7.8, +6.0). Much of the sustain distance is the two libraries' mics.

**Baseline (Phase 7b main, 448 notes, 0.5 and 1 s):** score 53.4 (attack 72.4,
early 40.0, sustain 32.1; release 74.3; 7a: 53.2, the same within noise). Rise: recordings 84 ms, synth 26 ms
(median); by dynamic, pp–mp 153–186 ms against 31–34 ms (the player swells
soft notes: their first 100 ms peak 5–7 dB under the sustain; the synth's is
+0.5 to +1.6 dB over), mf–ff 34–65 ms against 20–28. Shimmer: recordings
2.9 dB, synth 1.6 (a single dry mic 1.3; with the Philharmonia player's 31-cent
vibrato from the onset 1.6; the Pickup 1.9). Vibrato: this player ~31 cents
p-p (5–95 %), from the onset; the synth 17 (VSCO's calmer player), after
0.25 s, none on open strings. Signed: the attack is too loud in the mids
(+41) and highs (+15) for its sustain.

## Attacks and sustains by register (the cello, `tools/attack_sustain.py`)

The owner, after 8.6: the cello's attacks sound soft, and its sustains at the top and bottom
of the range aren't quite there. `tools/attack_sustain.py` matches every recording with a
synth note (pitch, length, dynamic) and measures both the same way: the level's rise and the
treble's rise (above 2 kHz), the first 60 ms re the sustain, how aperiodic the first 80 ms
are (each period against the next: noise re periodic power), the attack's treble re the
sustain's, the sustain's aperiodicity, its spectrum by harmonic number, its pitch. The
references (measured only, never committed):
- the Philharmonia cello, 1 and 1.5 s arco-normal, pp–ff (373 notes), at
  `~/data/phil-cello/wav` (vibrato from the onset, a studio)
- the Iowa arco (`--iowa ~/data/iowa/cello/wav/arco`, from 10d6/instrument-research
  `audio/iowa_mis/cello`), added after the onsets: anechoic, the best reference below
  ~150 Hz
- the Karoryfer × bigcat cello (CC0, `github.com/sfzinstruments/karoryfer-bigcat.cello`, at
  `~/data/bigcat`), down-bow sustains p–f every minor third (68 notes), played by the synth
  without vibrato (the samples have none). Close-miked and cut mid-bow.

The two cellists differ in style (bigcat's attacks start ~6 dB under the held level, the
Philharmonia's ~14), and the mics differ in spectrum (bigcat close and bright). So read what
both agree on, and relative measures (the rises, the attack against its own sustain) over
absolute spectra. The aperiodicity reads known noise within ~1 dB down to a floor of −26 to
−30 dB (a 65 Hz note with vibrato −26).

**Baseline** (main after #34, 48 kHz, defaults, Room 20%). Each cell is synth / recording,
the median over the register; soft = pp–mp, loud = f–ff for the Philharmonia, p–mp and mf–f
for bigcat:

| Register | Treble rise, ms (Phil soft) | (Phil loud) | (bigcat soft) | Attack aperiodicity, dB (Phil soft) | Attack treble re sustain, dB (Phil soft) | Sustain aperiodicity, dB (Phil soft) | (bigcat soft) | h1 re all harmonics, dB (Phil loud) | (bigcat loud) | Pitch, cents (Phil, all) | (bigcat, all) |
|---|---|---|---|---|---|---|---|---|---|---|---|
| C2–F#2 C string | 182 / 18 | 43 / 6 | 173 / 61 | -11.7 / -5.0 | 3.0 / 13.2 | -36.7 / -25.9 | -41.0 / -21.8 | -15.0 / -27.9 | -15.3 / -20.7 | -8.4 / -1.6 | -7.1 / -0.4 |
| G2–B2 | 180 / 40 | 50 / 22 | 173 / 91 | -14.8 / -5.3 | 2.4 / 9.4 | -40.1 / -26.3 | -45.0 / -27.8 | -1.8 / -6.9 | -1.2 / -4.1 | -4.2 / -1.3 | -3.2 / -4.1 |
| C3–B3 | 154 / 96 | 60 / 74 | 131 / 119 | -19.5 / -8.6 | 3.0 / 7.5 | -40.5 / -30.3 | -43.5 / -29.2 | -1.1 / -5.0 | -1.2 / -8.5 | -2.6 / -7.5 | -2.9 / 0.3 |
| C4–B4 | 168 / 168 | 60 / 120 | 158 / 118 | -22.3 / -14.5 | 0.2 / 1.5 | -36.3 / -33.5 | -40.0 / -25.7 | -1.1 / -0.9 | -1.2 / -8.2 | -0.7 / -8.4 | -2.4 / 2.1 |
| C5–C6 thumb | 182 / 96 | 78 / 54 | 164 / 72 | -17.8 / -16.2 | 0.2 / -0.9 | -25.9 / -28.5 | -28.1 / -23.1 | -1.4 / -2.0 | -1.1 / -5.5 | -4.7 / 1.6 | -3.7 / 0.9 |

What both references agree on:
1. **The attack opens like a filter.** On the C and G strings the recordings' treble (above
   2 kHz) is in place 6–40 ms after the onset (bigcat 60–90 at soft dynamics), even when
   their level takes 180–270 ms to swell; the synth's treble arrives with its swell, 170–180
   ms at soft dynamics. Spectrograms show it: the synth's bandwidth fans out over ~150 ms,
   the recordings are full-band from the first ~20 ms. This, more than the level, is the soft
   attack: the synth's level rises *faster* than the Philharmonia cellist's on every string
   but the top (soft: 137–158 ms against 179–270).
2. **The attack is too clean.** At soft dynamics the first 80 ms are 6–11 dB less aperiodic
   than the Philharmonia's from C2 to B3 (8 dB at C4–B4), and the recordings' attack carries
   7–13 dB more treble than their own sustain on the C and G strings, the synth's 2–3.
3. **The held tone is too clean**: from C2 to B3, 10–14 dB less aperiodic than the
   Philharmonia at soft dynamics (its vibrato and room add some) and 14–19 dB less than
   bigcat (no vibrato on either side); C4–B4 3 and 14 dB; in thumb position about even with
   the Philharmonia, 5 dB under bigcat.
4. **The C string's fundamental is too strong**: re all harmonics, 13 dB over the
   Philharmonia and 5 over bigcat (the radiation's fit is checked from 125 Hz, above these
   fundamentals); G2–B3 4–5 dB (Philharmonia) and 3–7 (bigcat). Air Resonance −9 dB takes
   3 dB off.
5. **The C string's stopped notes are flat**: C#2–F#2 6–16 cents under equal temperament
   (median −8; the open C −2), the recordings within a few cents. Not Intonation Style (0:
   unchanged) and not the force (Pressure −0.6: 1–3 cents flatter still).
6. **The top is slow and a little flat.** In thumb position the soft notes' treble arrives
   80–90 ms later than in either recording and the level 50–80 ms later; the pitch sits 5–6
   cents under the recordings' (which are 1–2 cents sharp). Intonation Style accounts for
   2–3 cents (style 0: −1 to −3 under).

Ruled out or measured:
- **The junction's sampling** (KB §6.4: f_s ≥ 20 f₀/β is ~720 Hz at 96 kHz, β 0.15): the
  top register rendered at 192 kHz (strings at 192 kHz) changes pitch by under 0.5 cent and
  the spectrum by under 1 dB. Not the top's problem.
- **Rosin Noise 0.4** (default 0.12) closes the low strings' sustain noise (Phil C string
  soft −11 → −6 dB; bigcat −20 → −12) and the attack's treble deficit (−9 → −1 dB), but
  leaves the attack's aperiodicity, and overshoots the treble noise in the sustain (6–8 dB
  more than the default) and the top's noise (+10). Its noise is the wrong shape (too high),
  and it can't be the same amount on every string.
- **Attack Bite 1**: within ~1–2 dB / 10 ms of the default everywhere.
- **Attack Swell 0**: the first 60 ms come 10–14 dB over the Philharmonia's (13–21 at the
  top) and 2–6 over bigcat's, and the attack's aperiodicity overshoots both by up to 20–30
  dB: the swell (or most of it) is needed; what's missing is the treble and grit under it.
- **Pressure −0.6** on the top: the pitch moves the wrong way (−1 to −2 cents).

What this points at: a full-band onset (the catch and scratch) independent of the bow's
swelling force (a recorded onset residual from bigcat, CC0, or a modelled bow-noise source),
noise in the held tone that grows toward the low strings and soft dynamics, a low cut on
the C string's fundamentals, and the C string's stopped pitch. Re-run after a change and compare:

    python3 tools/attack_sustain.py --phil ~/data/phil-cello/wav --bigcat ~/data/bigcat --json after.json
    python3 tools/attack_sustain.py --compare before.json after.json

(~1.5 min on two cores. `--clips DIR` writes one recording-then-synth pair per register and
dynamic for listening; `--sr 192000` renders with the strings at 192 kHz.)

### After the recorded onsets (Bow Catch 1)

`model/Onsets.h` (MODEL.md "The cello": Recorded onsets). Median synth − recording, before →
after, soft / loud:

| Register | treble rise (ms), Phil | treble rise, bigcat | attack aperiodicity (dB), Phil | attack treble re sustain (dB), Phil |
|---|---|---|---|---|
| C2–F#2 | +141 → +56 / +26 → +8 | +105 → +57 / +23 → +23 | −7 → −3 / +1 → +6 | −9 → −4 / −6 → −3 |
| G2–B2 | +150 → +136 / +20 → +20 | +82 → +82 / −13 → −12 | −10 → −9 / −3 → −2 | −7 → −3 / −4 → −4 |
| C3–B3 | +58 → +10 / −36 → −36 | +51 → +20 / +71 → +70 | −9 → −6 / −6 → −4 | −5 → −2 / −4 → −3 |
| C4–B4 | −8 → −4 / −64 → −64 | +38 → +39 / −47 → −47 | −8 → −1 / −7 → −7 | −1 → 0 / −2 → −2 |
| C5–C6 | +85 → +91 / −12 → −12 | +75 → +77 / +27 → +27 | −2 → +6 / +3 → +6 | +2 → +1 / +1 → +1 |

The level's rise and the first 60 ms move little (within ~8 ms and 3 dB) except in thumb
position (soft rise +48 → +3 ms against the Philharmonia), so the onset rides the note
rather than preceding it. `python3 -I tools/onset_level.py ~/data/bigcat`: the onset against
the note 40-120 ms after it starts, synth − recording, median −0.1 dB (per string and
dynamic within ±5 dB but the D string's f, −10). The violin: bit-identical.

**Then a shallower swell** (the owner, on the onsets alone: "very subtle"). The onset at Bow
Catch 2 was as loud as the tone over the first 80 ms, but those 80 ms sat 15-20 dB under the
note (the Iowa-fitted swell), so the following note masked it. The cello's swell depths are
now scaled by 0.35 / 0.75 (the owner preferred Attack Swell 0.35 of the old table by ear).
Median synth − recording, main → onsets and this swell, soft / loud:

| Register | treble rise (ms), Phil | first 60 ms (dB), Phil | first 60 ms, bigcat | attack aperiodicity (dB), Phil | aperiodicity, bigcat |
|---|---|---|---|---|---|
| C2–F#2 | +141 → −17 / +26 → −2 | 0 → +4 / −1 → +2 | −6 → −6 / −5 → −4 | −7 → +4 / +1 → +13 | −6 → +11 / −7 → +6 |
| G2–B2 | +150 → +16 / +20 → 0 | 0 → +7 / +4 → +7 | −6 → −2 / −9 → −5 | −10 → −2 / −3 → −1 | +11 → +19 / +9 → +20 |
| C3–B3 | +58 → −50 / −36 → −42 | +1 → +6 / +5 → +9 | −7 → −1 / −7 → −5 | −9 → −2 / −6 → −1 | 0 → +4 / −8 → +2 |
| C4–B4 | −8 → −54 / −64 → −72 | +3 → +8 / +5 → +8 | −7 → −3 / −6 → −2 | −8 → −1 / −7 → +2 | −4 → +5 / −1 → +4 |
| C5–C6 | +85 → +26 / −12 → −27 | 0 → +7 / +4 → +9 | −8 → −1 / −9 → −2 | −2 → +4 / +3 → +13 | −3 → +5 / +2 → +9 |

The treble no longer lags on any string (G2–B2 too, which the onsets alone didn't reach);
the first 60 ms sit between the two cellists. The cost: the attacks' aperiodicity now runs
over the recordings, most on loud notes on the C string and at the top (+13 dB over the
Philharmonia) and on G2–B2 against bigcat: the model's own attack is rougher when it starts
nearer its level (Attack Swell 0 overshot by 20-30 dB). `onset_level.py`: median −1.0 dB.

**Stopped notes in tune, the C string's fundamentals** (MODEL.md). `attack_sustain.py` now
takes the Iowa arco too (`--iowa`; anechoic, no vibrato, each note on its run's string,
Room 0). Main → this change, synth − recording by register:
- held pitch (cents): Philharmonia C2–F#2 −7.9 → −1.0 (G2 up within ±1 of before);
  bigcat C2–F#2 −5.7 → −4.3 (its F#2 wolf-pulled). Iowa's pitch sits 10-20 cents off on
  every register (its tuning), so not read. Against equal temperament (no vibrato,
  Intonation Style 0) the C string's stopped notes are within ±2.5 cents but F#2 from mf.
- the fundamental re all harmonics (dB): Iowa C2–F#2 +5.6 → +2.9, G2 up +0.2 to +1.7
  (unchanged); bigcat +4.7 → +4.1 (its three C-string notes, two in the 78-92 Hz band
  that doesn't follow); Philharmonia +15.4 → +13.4.
- the wolf: `wolf_check.py` (all six) and `--simple` on both strings unchanged.

**The held tone's noise** (MODEL.md; `python3 -I tools/bow_noise.py --iowa <Iowa arco>
--bigcat <bigcat>`, ~7 min): the noise left once a held note's harmonics are taken out, re
the harmonics, per string, dynamic and octave band, synth − recordings (mean of the Iowa and
bigcat medians): median −10.3 → −0.1 dB (C and D at 1-2 kHz −4 to −6, the A string up to
+2). `attack_sustain.py`'s held-tone aperiodicity (it also counts cycle-to-cycle jitter,
which isn't modelled), synth − recording soft notes, main → this: Iowa C string −24 → −14,
G2–B2 −27 → −18, C3–B3 −21 → −12; bigcat −18 → −10, −15 → −6, −14 → −6; Philharmonia
−11 → −3, −14 → −5, −10 → −2. The harmonic spectra and the attacks unchanged.

Lesson: scaling a recorded onset by the held level (the first version) put the scratch
20-40 ms before the synth's note, which starts ~20 dB under its level where bigcat's starts
near it, and the aperiodicity read 7-18 dB over both recordings. Transplant the ratio of
noise to tone moment by moment, not the level.

## Listening test (the perceptual terms against the owner's ears)

The perceptual score averages the sustain's spectrum, so it can't hear how the
sound moves: the body (the Pickup scored as close as Modelled), shimmer and ring
are its known blind spots. `tools/earmodel.py` (a copy of 10d6/instrument-research
`tools/evaluation/earmodel.py`; its `docs/evaluation/README.md` has the survey and
the checks) adds three sustain terms that don't depend on where the vibrato
happens to be:
- **common**: how much the whole note's loudness fluctuates (dB, synth re recording);
- **diff**: how much bands fluctuate against each other (dB). Vibrato through the
  body's peaks lands here;
- **rate**: at what rates they fluctuate (%).

On the Philharmonia 1.5 s notes (main at 6e94042), diff puts the Pickup further
than Modelled on 93 % of violin notes, 95 % of viola, 73 % of cello and 86 % of
bass. The averaged spectrum does so on 61, 62, 90 and 66 %. Whether the ear
agrees is what this test asks, before any of these terms goes into a score.

`tools/listen/make_test.py` builds a MUSHRA-style page. Each trial has:
- a reference: a Philharmonia 1.5 s note, by default 4 violin, 3 viola, 2 cello
  and 3 bass, from each instrument's lowest 2½ octaves, with a held part ≥ 1 s;
- the same note, hidden;
- an anchor: the note low-passed at 1 kHz;
- the synth as Modelled, Pickup, Library Mic, and Modelled with Vibrato Depth
  45 ct.

Every version is level-matched to the reference over the held part.
`tools/listen/analyze.py` then reports, per term, how well the ratings agree. It
also answers the three questions trial by trial: is the Pickup heard as further
than Modelled? Library Mic? Deeper vibrato? **The page holds Philharmonia samples:
it is written outside the repo (the script refuses otherwise) and goes to the
listener directly, never to a public page.**

    python3 -I tools/listen/make_test.py --out ~/listen/strings.html     # 1.5 min
    python3 -I tools/listen/analyze.py ~/listen/strings.json results.json

**First test** (seed 1, main at 45d393e; the owner, 5 December 2026). The hidden
recording was found in 12 of 12 trials and the anchor rated 40 on average. The
one exception was the bass F#1 anchor, rated 89: a 1 kHz low-pass barely touches
a low bass note, so the bass's anchor is now 400 Hz. 64 of 72 versions were rated;
the page let a trial pass with untouched sliders, and now it doesn't. Mean ratings:

| version | rating | score | sustain | common dB | diff dB |
|---|---:|---:|---:|---:|---:|
| recording (hidden) | 99.9 | 0 | 0 | 0 | 0 |
| Modelled | **77.4** | 54.3 | 21.6 | 6.3 | 4.9 |
| Vibrato 45 ct | 73.2 | 51.0 | 22.6 | 5.3 | 2.6 |
| Library Mic | 60.4 | 60.7 | 20.0 | 8.6 | 6.7 |
| Pickup | 43.1 | 68.5 | 33.8 | 10.5 | 7.5 |
| anchor | 39.8 | 38.0 | 35.5 | 2.1 | 2.1 |

Among the synth's versions, the pairs in one trial each term orders as the owner
did (50 pairs):
- the score 64 %, attack 70 %, early 64 %, sustain 66 %;
- common 61 %, diff 66 %, rate 33 %.

Rank correlations run from −0.15 to −0.33; rate's is +0.33, the wrong way. With
one listener and 50 pairs, ±7 % is noise, so none of the scored terms beats the
others. The three questions:
- **Pickup vs Modelled:** the Pickup was rated lower in all 8 trials with both
  rated, by 7–71 points: the body is clearly heard. In this draw the averaged
  sustain got 7 of 8 too; diff got 6 of 8.
  - Where the two disagreed, the owner sided with the sustain on two bass notes
    (F#1, A2: diff called the Pickup closer) and with diff on the viola E4.
  - So the blind spot found on the violin, viola and bass over all notes wasn't
    in these trials, and on the bass diff was the one that missed.
- **Library Mic vs Modelled:** Library Mic was rated lower in 5 of 6 (−2 to
  −62; the bass F#1 the exception, +14). Sustain and diff both got 4 of 6.
- **Vibrato 45 ct vs 26:** within ±4 points in 8 of 9 trials (the viola E4: −34).
  The owner heard no difference, while diff called the deeper vibrato much closer
  (2.6 against 4.9 dB).
  - **diff is far more sensitive to vibrato depth than the ear.** So the synth's
    "5 dB too steady" sustain against the recordings isn't, by this test, a
    reason to deepen the vibrato.

**What follows.** The score stays as it is. common and diff are diagnostics: they
say *how* a sustain moves, and they separate the body when it is missing. They
don't go into the score, and nothing is fitted to them. rate is dropped. The
attack term ordered the most pairs (70 %), even with the viola E4's attack score
inflated (280 %) while the owner rated that Modelled at 85. That suggests the
ratings follow the gross differences (body, Library Mic's colour), and this test
can't separate the terms more finely. A second test would need:
- more trials where the sustain and diff disagree (chosen from `phil_check`'s
  per-note results);
- a few same-build pairs that differ only in body sharpness;
- every version rated.


**Second test** (seed 2, `--select disagree --versions modelled,pickup,smooth`; the
owner, 5 December 2026). The trials were 12 notes where the averaged sustain and
diff disagree about the Pickup: the sustain called it further on 5, diff on 7. A
new version, **smooth**, is Modelled with Body Resonance 0. The hidden recording
was found in 12 of 12 trials, and the anchor rated 26. Mean ratings: smooth 82,
Modelled 80, Pickup 43, anchor 26.
- **Pickup vs Modelled:** the Pickup was lower in all 12 trials (−5 to −65). On
  these notes, where the two disagree, the averaged sustain got 5 of 12 and diff
  7 of 12: both about chance. The attack term got 9 of 12.
- **smooth vs Modelled:** tied in 6 trials, and smooth higher by 2–9 points in
  the other 6 (never lower). Smoothing the body's low peaks and dips is barely
  audible against these recordings, if anything slightly closer to them. One
  listener's +2 to +9 is a hint, not a reason to change Body Resonance's default.

**Both tests pooled** (80 pairs of synth versions; the pairs ordered as the owner
did, and the binomial p against chance):

| term | pairs | p | Pickup vs Modelled |
|---|---:|---:|---:|
| score | 64 % | 0.02 | 15/20 |
| attack | **71 %** | < 0.001 | **16/20** |
| early | 62 % | 0.03 | 13/20 |
| sustain | 60 % | 0.09 | 12/20 |
| common | 61 % | 0.07 | 13/20 |
| diff | 61 % | 0.06 | 13/20 |
| rate | 42 % | 0.18 | 12/20 |

**What follows.**
- **The body is always heard** (Pickup lower in 20 of 20 trials), yet **no
  sustain term finds it reliably note by note**: neither the averaged spectrum
  nor the fluctuation terms. diff's 86–95 % separation over all the Philharmonia
  notes is a fact about the signals, not about what the ear uses.
- **The attack term is the best single predictor** of the owner's ratings. That
  is so even on the viola, where its values are implausibly large (above 400 %).
  The body seems to be heard most in the note's first 80 ms.
- The score stays as it is. common, diff and rate are dropped as candidates for
  it; `tools/earmodel.py` remains for diagnostics.
- Measurement work worth doing next:
  - fix the viola's attack term;
  - weight the attack more in the score, which these 80 ratings can check;
  - look for what in the attack carries the body: the onset's noise colouring,
    the first periods' spectrum.

## The attack's scale (December 2026)

From PR "attack-scale" on, `tools/perceptual.py` scores the **attack and early
windows against the held note's loudness**, not their own window's:
- **Why.** The Philharmonia violas often start softly: in the first 80 ms after
  the onset their loudness is 3–40 % of the sustain's, and many take 150–210 ms
  to rise. The violin's mostly start at 60–120 %. Divided by a near-silent
  window, any synth sound there came out as hundreds of percent: the viola's
  attack median was 435 % on the listening tests' clips, against the violin's
  32 %.
- **Effect on the ratings.** Within one note, every version shares the
  denominator, so the order of versions doesn't change: the attack still orders
  71 % of the 80 rated pairs as the owner did. Across notes the rank correlation
  improves a little (−0.27 → −0.35).
- **What was rejected.** Moving the onset later (20, 15, 10 dB below the peak
  instead of 25) was worse: 65, 61 and 59 % of pairs. The soft start is part of
  what is heard.

**Numbers before this change in this document are on the old scale.**
Re-baselined at main 268b862 (0.5 and 1 s notes, as before):

| | score | attack | early | sustain | old score (attack) | another take | a dynamic step |
|---|---:|---:|---:|---:|---|---:|---:|
| violin (448 notes) | 31.1 | 26.2 | 34.7 | 31.5 | 37.8 (40.1) | 18.0 | 21.6 |
| viola (396) | 36.4 | 35.1 | 38.6 | 30.9 | 58.8 (74.8) | 26.1 | 31.9 |
| cello (367) | 29.9 | 32.4 | 29.8 | 25.5 | 37.8 (55.8) | 16.6 | 16.4 |
| bass (384) | 29.1 | 27.7 | 32.6 | 24.1 | 34.2 (42.5) | 15.3 | 17.6 |

The sustain and release are unchanged. The viola's own take-to-take yardstick
is still the largest (26 against 15–18): its recorded starts vary most.

Viola by register:

| | C3–F#3 | G3–B3 | C4–B4 | C5–B5 | C6+ |
|---|---:|---:|---:|---:|---:|
| score | 27.8 | 31.3 | 32.9 | 34.7 | 45.6 |
| attack | 32.8 | 30.2 | 32.8 | 34.1 | 44.9 |

Before, the score ran 41.9 / 40.3 / 48.4 / 65.4 / 88.1. The top register is
still the furthest, now for its dull sustain (−12.8 high) more than its attack.

**The viola's attacks by register (10.8).** On the new scale the high notes'
attacks stood out: C6+ loud got within 3 dB of the held level in 45 ms against
the violist's 108, and the attack window was too loud in the mids (C5–B5
+7 % loud and +20 % soft, C6+ +14 % and +30 %). Above C4 the swell now grows
longer and deeper per octave (`InstrumentDef::swellTPerOct` 0.35,
`swellDbPerOct` 0.8, at most ×2), and mp's swell is 14 dB, not 23 (the
violist's mp notes rise in 84 ms, faster than their p's 195):

| | C3–F#3 | G3–B3 | C4–B4 | C5–B5 | C6+ | all |
|---|---:|---:|---:|---:|---:|---:|
| score | 28.1 | 31.2 | 31.8 | 32.0 | 40.2 | **33.7** (36.4) |
| attack | 33.0 | 28.9 | 30.1 | 30.6 | 37.0 | **32.2** (35.1) |
| notes nearer | 13/56 | 14/41 | 50/95 | 53/100 | 81/104 | 211/396 |

- By dynamic, on the changed notes (C4 up): pp nearer on 57 of 74 (score −1.9
  to −6.5 per register); C6+ nearer at every dynamic (−6 to −10) but mp; C4–B5
  at p, f and ff about even; mp from C5 up still a little further (+1.0, +3.6;
  14 notes).
- Tried and rejected (score, C6+): shorter below C4 as well (34.6–35.3; the C
  string's attack 32.8 → 34.4–35.6); deeper only (34.2, 42.4); shorter and
  deeper, the shape `attack_sustain.py`'s rise asks for (35.6–36.8, 46.7–48.7,
  all of it in the 80–250 ms window); mp at 10 dB (the mp notes 29.5, against
  30.5 at 16 dB and at main; a table dipping at mp would fit one player's habit).
- **The two measures disagree about the swell's tail.** `attack_sustain.py`
  (Philharmonia, synth − recording): the first 60 ms re the held level, loud
  C5–B5 +4.2 → −0.2 dB, C6+ +6.4 → −1.2; but the time to within 3 dB now
  overshoots, loud C5–B5 −55 → +33 ms, C6+ −48 → +88, soft C6+ +90 → +295.
  The recordings' level arrives early and their treble late (above 2 kHz
  within 3 dB after 122–126 ms loud, 217–296 soft), and the frame-by-frame
  score follows that slow opening. The owner's ears decide which matters.

**Then recorded onsets (10.8, the owner: "I can't hear much of a difference").**
The Iowa violas' onsets (MODEL.md "The viola"), on top of the swell above:

| | score | attack | C3–F#3 | G3–B3 | C4–B4 | C5–B5 | C6+ |
|---|---:|---:|---:|---:|---:|---:|---:|
| main (36.4) → swell only | 33.7 | 32.2 | 28.1 | 31.2 | 31.8 | 32.0 | 40.2 |
| + onsets, full level everywhere | 34.4 | 32.4 | 28.2 | 30.4 | 32.3 | 31.7 | 41.9 |
| + onsets, −12 dB/oct above C5 | **33.8** | **32.1** | 28.2 | 30.4 | 32.3 | 31.8 | 40.1 |
| + onsets, Attack Swell 0.35 | 37.0 | 37.2 | 27.3 | 31.0 | 34.2 | 34.7 | 47.3 |
| + onsets, Bow Catch 0.5 | 34.1 | 32.2 | 28.0 | 31.0 | 31.7 | 32.0 | 40.4 |

The score barely hears the onsets (their grit sits ~25–35 dB under the note, and
the attack term is a loudness spectrum). `attack_sustain.py` does: the attack's
aperiodicity (`scratch`, full band / above 2 kHz, synth − recording, dB):

| | Philharmonia, before → after | Iowa pre-2012, before → after |
|---|---|---|
| C3–F#3 soft | −12.6 → −9.8 / −3.4 → −4.3 | −9.3 → −6.0 / +6.4 → +4.1 |
| G3–B3 soft | −12.7 → −3.6 / −7.7 → −2.9 | −8.3 → −4.6 / −0.3 → +4.2 |
| C4–B4 loud | −9.7 → −3.6 / −19.5 → −8.9 | −4.2 → +1.8 / −0.7 → +4.9 |
| C4–B4 soft | −6.9 → −1.3 / −14.5 → −6.6 | −8.1 → −0.7 / +1.2 → +8.3 |
| C5–B5 loud | −14.1 → −5.2 / −28.7 → −15.1 | −4.3 → +5.7 / −1.1 → +2.1 |

(at full level above C5; the roll-off then took C6+ loud from +6.9 to −2.0 against
the Philharmonia, +14.9 → +4.1 against Iowa; C6+ soft stays 6–9 dB over both, as
it was before the onsets.) The two players differ: the synth now sits between them
or near the Philharmonia in most registers, where it was far cleaner than both.

A click on every other loud note (the owner, around G4): onset level re the held
note per stroke, four strokes at velocity 110, before → after the fixes to the
bank (MODEL.md "The viola"): F4–G4 −20 / +2 dB alternating (a 23 dB swing, the
onset over the note) → −21 to −16 dB, within 1.6 dB; G#4–C#5 swings of 7–9 dB →
≤ 2.5 dB. No 1 ms burst over 5.7 dB above its surroundings at 105/115/127, F4–G4
or F5–G5, the same as main. Perceptual score unchanged (33.8).

## The bass against the new scale (December 2026)

`tools/perceptual.py --instrument bass` at main 7055a1a (384 Philharmonia notes):
score 29.1, attack 27.7, early 32.6, sustain 24.1. Two things stood out.

**The release** (not in the score) read +19 to +38 dB in the low band on the E
and A strings and C2–B2, as if the low notes boomed on after the bow left.
They don't. Most Philharmonia samples are faded to digital silence within ~0.5 s
of the release, so the window reads the fade. Against the Iowa singles, whose
tails are untrimmed, the synth dies as fast as the real bass
(`tools/release_decay.py`, 31 notes; dB re the held level, 0.1/0.2/0.3/0.5 s
after the release):

| | below 250 Hz | above 250 Hz |
|---|---|---|
| Iowa singles | −11 / −16 / −21 / −25 | −15 / −21 / −25 / −34 |
| synth | −12 / −17 / −22 / −32 | −19 / −26 / −32 / −44 |

The synth's treble dies a little faster. Not changed.

**The attack**, scored against the held note, is soft and slow from pp to f
against the Philharmonia: the first 80 ms 5–11 dB under in the mid band, the
rise 130–245 ms against the recordings' 90–150 (ff: 39 ms against 78, the E's
raucous start). The Philharmonia is measuring-only, so the swell was checked
against the three fittable recordings (`attack_sustain.py`, early window re the
sustain, synth / recording):

| | pp | mf | ff |
|---|---|---|---|
| Krutz singles (ff only) | | | A −9.2 / −11.0, D −9.6 / −12.5, G+ −9.7 / −10.3 |
| Krutz runs (11.6's fit) | A −16.7 / −16.8, D −19.0 / −17.4, G+ −15.8 / −17.7 | A −17.7 / −10.4, D −17.1 / −17.1, G+ −14.9 / −16.3 | within ~3 dB |
| Wurlitzer runs (pre-2012) | A −16.7 / −13.7, D −19.4 / −12.3, G+ −15.7 / −13.6 | A −18.4 / −10.5, D −17.2 / −18.0, G+ −14.8 / −18.2 | within ~1 dB |

All three agree with the swell within a few dB, and at ff the Krutz singles
start slightly *softer* than the synth. The Philharmonia player, starting loud
and fast at every dynamic, is the outlier among the four basses. A pp swell
3 dB shallower brought the Wurlitzer within 0–3 dB but put the Krutz runs 1–5 dB
over and made pp starts 3–8 dB scratchier against both (mean error 2.6 → 2.2
dB): not kept. The swell stays as 11.6 fitted it. Whether the Philharmonia's
quicker start is the better one to play is an ear question (the attack term
predicts the owner's ratings best), not one the fittable data can settle.

## Period doubling and slip regularity (December 2026)

The owner heard the violin, viola and bass as rough in their low ranges, the
bass "as if volume-modulated at 15–25 Hz", and turning Pressure down helped
without sounding right. None of the perceptual tools had flagged it.

**What it was, on the bass.** The E-string notes' attacks spent 0.3–0.5 s
period-doubled: half-harmonic energy ((n + ½) f0) as strong as the harmonics,
a flutter at f0/2 (20.6 Hz on the E, 23 on the F♯). The Iowa basses keep it
20–40 dB under the harmonics from the first 0.1 s. Two causes, both needed:

- Rosin Noise at 0.12 broke the open E's Helmholtz motion where bassists bow
  (β ≈ 1/7, bass doc §4): raucous at every force from 1.4 to 16 N at
  0.1 m/s. At 0.06 the window there is 1.4–5.6 N, as the bass doc's scaled
  figure (2.8–10.6 N at 0.1 m/s). The same noise gave 9–30 % slip jitter on
  the held bass E, A and D (`instrument_lab hold`), the viola C at ff and the
  cello C and F.
- The bass's contact-point limits (11.2) were fitted to windows measured with
  that noise, so the E was played at β 0.03 and the 40 N clamp, and its
  attacks swept through settings with no window.

The fix (Rosin Noise ×0.5 on the E and A, their contact point 0.07 / 0.06 to
0.15, and a level law on the output because the model's E has no window at a
fast bow to get louder with: docs/MODEL.md "The double bass") was judged in
blind listening rounds 4 (velocity 110 and 75; rough / buzzy / real, 0–10):

| | now | Rosin Noise 0.06 only | both | Iowa recording |
|---|---|---|---|---|
| loud | 8 / 5 / 4 | 8 / 6 / 4 | 4 / 3 / 7 | 3 / 3 / 8 |
| medium | 8 / 4 / 4 | 9 / 2 / 3 | 5 / 3 / 6 | 3 / 2 / 8 |

`tools/attack_doubling.py` against the Krutz runs (median per string and
dynamic, dB; half-harmonics in the worse of 0.1–0.35 / 0.3–0.55 s after the
onset, recording / main / this change):

| | pp | mf | ff |
|---|---|---|---|
| E | −28.3 / −35.5 / −35.6 | −27.1 / **−3.0** / −42.5 | −30.2 / **−1.1** / −35.8 |
| A | −26.4 / −39.2 / −40.4 | −26.4 / −35.3 / −38.6 | −35.0 / −47.1 / −48.2 |

Period-doubled notes (above −15 dB): 9 of 42 on main, none after. The D and G
were clean at the full noise (0 of 46) and are unchanged. The cello has none
(0 of 49 on its C and G) and its numbers don't move with Rosin Noise 0.06 or
0.03, so it is unchanged too.

`tools/dynamic_range.py` (Krutz runs; synth / recordings, dB): E pp −9.1 / −8.6,
mf −4.2 / −3.5; A pp −7.7 / −7.8, mf −3.6 / −3.9; ff balance re the G: E +3.0 /
+3.1, A +1.5 / +1.9 (main: E pp −4.7, mf −0.8, balance +3.9; A pp −1.1, mf
+0.0, +1.2; the D, unchanged, still has half the recordings' range: pp −4.4 /
−9.5).

Away from the bridge the string's low end is fuller: the radiation residual
below 800 Hz was moved by −4.2 dB (data/README.md), after which it is within
~±3 dB per half octave on both Iowa sets (main: ±2.8). Plucks share the
radiation, so the bass's pizzicato is 4.2 dB lighter below 800 Hz too.
`calibrate_force.py --instrument bass`: mean margin 0.35 (main 0.15), every E
and A cell straddling 0. `open_strings.py --instrument bass`: within 8 cents
(the E at d 0.85 −7.9, was −0.2).

Still open: every held bass note is ~10 dB more periodic than the Iowa basses'
(aperiodicity −34 to −43 dB against −25 to −30): their noise between the
harmonics is more than the friction and Bow Noise make.

**Why the tools missed it.**

- `calibrate_force.py` checks the force law against the model's own window,
  and that window had been measured with the noise that shrank it: every row
  passed because the limits had been fitted to it. Nothing compared the window
  with the research's (the bass doc's 1.4–5.3 N at β 1/7, 5 cm/s).
- Its stick test counts a note as Helmholtz up to 25 % period-to-period jitter
  and doesn't look at flattening.
- `instrument_lab attacks` showed the E never reaching Helmholtz within 0.5 s
  at d 0.9, but with no recording to judge it against.
- `perceptual.py` compares averaged ERB spectra: on a 41 Hz note the
  half-harmonics sit 20 Hz from the harmonics, below its resolution there, and
  the doubling lasts only the attack. Its time terms smooth at 20 ms.
- Standard roughness models (ECMA-418-2, Daniel & Weber, via `mosqito`) on
  held notes put the synth's low notes level with the recordings: they are
  fitted to steady amplitude-modulated tones.

**The listening rounds that found it** (private pages, not in the repo): one
knockout per clip (each candidate mechanism removed in turn) and a Pressure
ladder; then separate rough / buzzy / real scales with a real recording hidden
on each page. A single "rough" scale without a reference didn't work: the
owner read it as "toward most real" at first, and the smoothest clips were
often the least real ("buzzy instead of rough"). With the hidden recording the
violin's G string and the viola's C string rated at or above the Iowa and VSCO
recordings (violin 5/1/7 vs 4/1/7; viola 4/2/8 vs 7/5/6) and the bass clearly
below (7/3/5 vs 3/2/9), which pointed at the bass. On shared pitches the synth's
cello (C3–F3) rated buzzier than the real cello (6 vs 2): its harmonics 16–40
are 7.6 dB stronger there. Not yet looked at.

## The cello's buzz (December 2026)

On shared pitches the owner rated the synth's cello on C3–F3 buzzier than the
Iowa cello (round 4: buzzy 6 against 2). Round 5 tested two suspects, a held
tone that repeats too exactly (a 5 % bow-force wobble, KB §3.5) and a treble
3–8 dB brighter than the Iowa cello (Brilliance −4 dB): the owner heard no
difference between any of them (buzzy 6 throughout). The bigcat cello is
brighter than the synth, so brightness was the two recordings' disagreement,
not the synth's error.

The two cellos agree on the treble's shape: a sharp click per period in the
synth, a burst in both recordings. Crest above 1 kHz (dB, median; recording /
smoothShare 0.4 / 0.2 / 0.1):

| | C2–B2 | C3–B3 | C4–B4 |
|---|---|---|---|
| Iowa | 10.0 / 14.9 / 12.9 / 10.9 | 9.2 / 12.2 / 10.7 / 10.0 | 7.7 / 10.7 / 9.5 / 8.9 |
| bigcat | 10.9 / 15.6 / 13.9 / 12.3 | 8.5 / 13.5 / 12.1 / 10.5 | 8.0 / 10.0 / 9.0 / 8.2 |

Round 6 (rough / buzzy / real; both cellos hidden among the clips):

| | now (0.4) | 0.2 | 0.1 | Iowa | bigcat |
|---|---|---|---|---|---|
| C3 E♭3 F♯3 A3 | 4 / 6 / 5 | 4 / 6 / 5 | **4 / 3 / 7** | 6 / 4 / 6 | 7 / 7 / 5 |
| C2 E♭2 F♯2 A2 | 5 / 6 / 5 | 5 / 6 / 5 | 5 / 6 / 4 | 7 / 4 / 6 | 6 / 4 / 6 |

So smoothShare 0.1 (as the bass's in 11.6). The C string's notes didn't move
and both recordings beat every version there: still open. The owner finds
neither recorded cello convincing as "real"; they serve as references for
buzz and roughness, not for realism.

Costs: `radiation_target.py --iowa` worst half octave −5.5 dB (main −4.4; the
bands at 70–400 Hz ~1 dB lower); `radiation_lab directivity` spread across
played notes at 2 / 4 kHz 6.0 / 5.6 dB (5.0 / 4.8), the KB's cello 1.2–3.2;
a wider treble stereo (`radiation_lab`: L/R difference above 4 kHz 6–7.5 dB,
was 2–4).

## Unsteady takes (December 2026, `tools/take_quality.py`)

The owner heard Iowa takes drift in pitch, slip, and wander between ponticello and tasto.
`take_quality.py` measures each take's held part (pitch tracked, 20 ms frames): its pitch re
the label, drift (the pitch smoothed over 250 ms, max − min), wobble, glitches (sudden level
drops or 2–8 kHz bursts) and wander (sd of the treble tilt, 2–6 kHz re 0.2–1 kHz). A take is
flagged at |pitch| > 60 cents, drift > 25 cents, glitch > 1/s or wander > 3 dB.

| source | takes | drift median / p90 (cents) | wander median / p90 (dB) | flagged |
|---|---|---|---|---|
| bigcat cello (curated) | 136 | 5.3 / 13.0 | 1.4 / 2.3 | 6 % |
| Iowa cello | 201 | 10.4 / 22.6 | 1.5 / 2.6 | 11 % |
| Iowa viola 2012 / pre-2012 | 83 / 135 | 8.4 / 16.6, 5.1 / 17.6 | 1.1 / 2.4, 0.9 / 2.1 | 13 % / 9 % |
| Iowa bass 2012 / runs | 100 / 273 | 7.8 / 22.1, 10.3 / 24.4 | 1.8 / 2.9 | 16 % / 21 % |

The synth's own wander is ~0.3 dB: far steadier than any recording (a performer's habit
still to model). The Iowa players drift about twice as much as bigcat's; their tone colour
wanders no more once a note is cut where its bow comes off (the treble falls first: the
first version, cutting on level alone, read 3.3 dB and flagged 69 % of the Iowa cello).

What it changed:
- `tools/iowa.py`: a 2012 bass single is labelled by its held pitch, not its first frames
  (an attack settling a semitone above where it starts was named low: sulA.A2 read as G2,
  sulA.Ab3 as F#3; 12 of 100 notes moved).
- `bow_noise.py --screen` (with `--rows` to reuse a run's measurements) and
  `make_onsets_iowa.py --screen` skip flagged takes. Refitted from screened takes: the noise
  tables' audible cells (above −60 dB) moved by a median of −0.3 to −0.4 dB (cello, viola,
  bass; at most 2.2, 4.0 and 10.6 dB, the last the bass G's soft 125 Hz band, −68 → −57); the
  viola onsets changed five clips (C#6–Bb6 on the A string), the per-string onset levels
  unchanged (`onset_level.py`). Renders change 41–58 dB under the signal: the fits were
  already robust (medians over many takes, harmonics tracked along the drifting pitch).
  The violin bit-identical.

Lesson: unsteady references mostly cost in listening, not in fits made of medians. Prefer
curated takes (bigcat, VSCO, Philharmonia for measuring) as the sound to aim at; keep Iowa
for what only an anechoic recording gives (the body, plucks' decays), screened.

## The bass E at a fast bow (December 2026)

The E had no Helmholtz window at a fast bow (string_lab, beta 0.09: multiple
slipping at 0.25-0.3 m/s up to 80 N), so its bow was capped at 0.12 m/s and the
bass played the violin's dynamics law near the bridge, its range made up by an
output level law. Measured, base (`main`) → this:

- string_lab, the E alone at beta 0.09, 0.3 m/s: enhanced friction (the synth's)
  multiple slipping up to 80 N, Helmholtz at 115 N; the classic curve Helmholtz
  at 29-40 N with a slip fraction of 0.087-0.090 (= beta); the thermal model
  runs away (T 40-52 K, continuous slip). Contact 35-55 K, past the enhanced
  model's 30 K drop: the slip drop h(u) alone separates sticking from sliding.
- What else was tried (all string_lab and calibrate_force.py): a contact radius
  growing with the string's diameter (x1.93 on the E: fast window 20-40 N, but
  pp gone on most strings); a rosin softening at 50 K (fast window 8-28 N, pp
  slip jitter 0.15 → 0.25-0.34, raucous); a thicker rosin layer (no change);
  speed-dependent cooling x4-8 (works, but no physical basis). hFloor 0.6: the
  fast window at 27-60 N in string_lab (beta 0.09), 2-14 N up at beta 0.11-0.2
  in the coupled instrument; slow windows a little wider.
- The bass's own law (bass doc §6.5): velocities 45 / 80 / 110 → v_b 0.11 /
  0.16 / 0.22 m/s, beta ~0.15 / 0.13 / 0.11.
- `calibrate_force.py --instrument bass`: mean margin 0.35 → 0.57 over all
  cells; d 0.3-0.9 every cell straddles 0 (base: five misses, the D at mf and
  ff); d 0 five one-step misses (base three).
- `dynamic_range.py` (Krutz runs, synth / recordings): pp re ff E −9.1 → −9.0
  (−8.6), A −7.7 → −8.9 (−7.8), D −4.4 → −7.8 (−9.5), G −5.7 → −9.0 (−9.8);
  mf re ff −0.4 to −4.2 → −4.1 to −4.2 (−2.2 to −3.9); ff balance re the G E
  +3.0 → +2.9 (+3.1), A +1.5 → +1.9 (+1.9), D +0.7 → +1.1 (+1.0). ff as loud as
  before (levelTrimDb +4.2 dB on all strings; pizzicato untouched).
- `brightness_spread.py --instrument bass`: f − p at 2-4 / 4-8 kHz −0.1 / 0.0 →
  +1.1 / +1.7 dB (recordings +1.3 / +1.4; tiltDb 1 → 0.5); below 0.5 kHz +0.1 /
  −0.1 → −2.1 / −1.3 (−0.5 / −0.3).
- `attack_doubling.py`: no period-doubled attack (0 of 42, as before); every
  cell still more periodic than the recordings, by a little less.
- Pitch under the bow (Intonation Style 0, no vibrato): the E flattens ~10
  cents less; allowances refitted (open 26/22/17/14 → 15/12/14/11, stopped E
  14 → 4, A 4.5 → 3, D 3 → 2): every note within −6 to +7.5 cents (base −4 to
  +8).
- `radiation_target.py --iowa` (2012 singles), half-octave residual: within ±3
  dB but 450-640 Hz (+3.1, was +1.0); 40-57 Hz −6.6 → −5.0.
- `bow_noise.py --instrument bass`: synth − recordings median −0.1 → +1.3 dB
  (1-2 kHz +5): bowNoiseTrimDb 25 → 23.7.
- The violin, cello and viola renders bit-identical; key_tests, performer_fuzz
  (bass, single and doubled), the stress test pass.

Lesson: a friction law's guessed constant can masquerade as a physical limit.
The research's own Schelleng table (scaled from a cello D with the cello's
bridge resistance) predicted a narrow E window, and the model agreed, so the
missing window looked like physics; the classic curve showed the string could
hold Helmholtz there, which pointed at the friction.

## Good-sounds: the cello (December 2026)

The owner found the Iowa players' tone wandering without purpose and their attacks not useful
on their own, and the cello less pleasing than the violin: a dull middle register, buzz on
C3–F3 (as rated before), attacks slow to speak. Good-sounds (MTG, Universitat Pompeu Fabra;
Zenodo 4588740; `tools/goodsounds.py`) is a third cello reference: single notes by
professional teachers in the UPF/Phonos studio, close Neumann (some also an AKG to the side),
48 kHz, A = 442 Hz, rated good or deliberately bad. Cello takes used: Margarita's reference
notes (mf, C2–A4) and Nico's good notes (`cello_margarita_reference`,
`cello_nico_improvement_recordings`, the Neumann; 133 notes).

**Fetching:** the workspace reaches Zenodo; the zip is 14 GB, so read members by HTTP range
requests (Python's `zipfile` over a seekable reader that sends `Range` headers). Metadata
(`sounds.json`, `takes.json`, `packs.json`) and `good-sounds/sound_files/<pack>/<mic>/*.wav`
go into `~/data/goodsounds/`.

**Licence:** the Zenodo record is ambiguous (its rights field and UPF's 2025 CORA re-release,
10.34810/DATA2314, say CC BY 4.0; its description says CC BY-NC 4.0). But MTG itself
published the cello notes used here on Freesound under CC BY 3.0, each sound separately:
the pack "Cello single notes" (freesound.org/people/MTG/packs/20236, 133 sounds, both
players' good notes; e.g. good-sounds-id 1961 = freesound 247488, 4595 = 358232), with
"other cello recordings" (pack 20430, the open strings) and "played badly". The same
recordings (48 kHz, 24-bit, close Neumann U87) as the Zenodo copies used here. CC BY asks
only for credit (README). Use the Freesound packs' notes, not other Zenodo-only packs, for
anything that ships.

**Against Iowa** (reference notes, the held part's middle): level wobble 0.43 dB (Iowa pp /
mf / ff 2.64 / 2.29 / 0.99), almost no vibrato; noise floor ~40 dB under the note (a studio);
the same performance on two mics differs by more than the ±3 dB radiation tolerance above
1.3 kHz (AKG to the side re the close Neumann: −2.6 dB at 4 kHz, −7.8 at 8 kHz, interquartile
range across notes 4.6–6.9 dB).

**The dull middle.** `radiation_target.py` (now `--goodsounds DIR cello`), the Modelled
output's residual per half octave (recording − synth, re 0.5–3 kHz):

| | 100 | 141 | 200 | 283 | 400 | 566 | 800 | 1131 | 1600 | 2263 | 3200 | 4525 | 6400 Hz |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| Iowa, main | −2.7 | −3.3 | −3.1 | −2.9 | −1.6 | −1.4 | −1.2 | +3.1 | −0.8 | +1.9 | +0.6 | +0.4 | −3.2 |
| Good-sounds, main | −5.8 | −6.7 | −7.4 | −5.6 | −4.4 | −2.7 | −2.8 | −0.4 | −1.7 | +2.1 | +0.9 | −2.0 | −2.2 |
| Iowa, now | +1.4 | +2.2 | +1.2 | +1.1 | +1.9 | +1.5 | −0.6 | +2.6 | −1.1 | +1.5 | +0.1 | +0.1 | −3.5 |
| Good-sounds, now | −1.1 | −2.0 | −3.4 | −1.8 | −0.2 | −0.1 | −2.2 | −0.9 | −1.6 | +1.8 | +0.6 | −2.3 | −2.6 |

Both cellos had less 100–450 Hz than the synth re the mid band (Iowa 3 dB, Good-sounds
5–7). `tools/shift_target.py` moved the target by their mean, octave-smoothed, below 1 kHz
(−5.1 / −4.8 / −3.3 / −2.3 / −0.7 dB at 100 / 200 / 400 / 566 / 800 Hz). Held notes'
partials 4–15 re the note (`attack_sustain.py --goodsounds`): C3–B3 −5.6 / −7.9 dB → −1.8 /
−3.8, C4–B4 −7.3 / −5.0 → −4.5 / −2.2. The calibration matches power, which the low-mids
dominate, so the cello came out 2.4 LU quieter; `radiationGain` 1.21 → 1.60 puts it back
(EBU R128 within 0.2 LU on four phrases). `room_power.py --instrument cello` refitted
(Room / Chamber / Hall 0.191 / 0.200 / 0.226 → 0.231 / 0.247 / 0.288); the shared room
within 0.11 dB.

**The buzz (C3–F#3)**, against Good-sounds: the treble's crest above 1 kHz 9.8 dB on main,
8.8 now, the cellists' 9.4 (smoothShare 0.1 had already closed it); partials 16–40 re 1–8
−30.0 / −25.5 dB (main / now), theirs −26.4; how uneven the partials are (the sd of h1–40
round a 7-harmonic running median) 5.5 / 5.4 dB, Good-sounds 5.0, Iowa 4.1. None of these is
off any more; the low-mid excess was the one measure that was. For the owner's ears.

**Attacks slow to speak.** `attack_sustain.py --goodsounds` (synth − recording, median by
register; rise = within 3 dB of the held level, rise_hf the same above 2 kHz; the cellists'
own in brackets):

| | rise | rise_hf | early | scratch / >2 kHz |
|---|---|---|---|---|
| main C2–F#2 | +94 (72) | 0 (6) | −3.5 | +1.2 / +2.3 |
| main G2–B2 | +58 (124) | +184 (23) | −0.9 | +0.6 / +4.7 |
| main C3–B3 | +31 (123) | +84 (41) | −1.5 | −11.0 / −5.2 |
| main C4–B4 | +8 (148) | +8 (116) | −0.6 | −12.0 / −9.6 |
| Attack Swell 0.4 C3–B3 | −47 | −13 | +1.3 | −4.8 / −0.7 |
| Bite 0.7 C3–B3 | +44 | +90 | −1.3 | −5.9 / −4.0 |
| now C2–F#2 | +42 | −3 | −1.1 | +5.7 / +2.4 |
| now G2–B2 | −9 | +75 | +2.0 | +3.4 / +5.1 |
| now C3–B3 | −23 | +36 | +1.1 | −7.5 / −0.6 |
| now C4–B4 | −22 | +44 | +1.5 | −11.3 / −9.0 |

The swell held the treble back: a note starting quieter starts duller. The cello's swell
depths are now 2/3 of what they were (as Attack Swell 0.5 would give; the control stays
shared by the four instruments). Bite hardly moves it. The C3–C4 starts stay cleaner than
these cellists' (bigcat's and Iowa's are cleaner than the synth's: the three disagree, so
the onsets were left).

Every violin, viola and bass render is bit-identical; the cello's change.

**Only open licences** (the owner: no non-commercial strings, even with no commercial plans).
The two other cellos: Iowa (free of restrictions) and Karoryfer × bigcat (CC0). Main's
Modelled output against bigcat (`radiation_target.py --bigcat ~/data/bigcat`): 100 / 141 /
200 / 283 / 400 / 566 / 800 Hz −14.4 / −18.7 / −19.6 / −18.0 / −5.1 / −11.8 / −2.6 dB, but on
4-12 harmonics a band, swinging −7 to −29 dB band to band: bigcat's close mic takes little
low end, too unsteady to fit a low-mid balance. It and Iowa bracket the shift (Iowa alone
−3, bigcat far more). On attacks the three disagree: against Iowa's and bigcat's players
main's treble already arrived as early or earlier (the swell change rests on Good-sounds
and the owner's ear). So the fit stays on Iowa and the Good-sounds cellists, whose notes
are MTG's CC BY 3.0 Freesound release (above).

## Sul ponticello (`tools/ponticello.py`)

Held notes at Contact Point 0 / 0.5 / 0.85 (the preset) / 1, no vibrato, no
room, at dynamics 0.25 / 0.55 / 0.85. Since the ponticello force law
(docs/MODEL.md "Playability assistant"):

- **Violin, contact 0.85:** multiple slipping on G3–B5 at p (1st partial
  −16 to −32 dB re the tone, the 2nd–3rd strongest), and on G3, D4 and E5 at
  mf–f (−5 to −41 dB); A4 slips unevenly with the 4th on top, B5 stays in
  Helmholtz at mf–f. Harmonic-to-noise ratio 25–44 dB (ordinario: 25–37).
  Held level −1 to +6 dB re ordinario; short notes come out ~5 dB under it
  (the lighter bow's attack builds up over ~150–300 ms). Open strings within
  ±3 cents.
- **Violin, contact 1:** multiple slipping but B5 at mf–f; HNR ≥ 17.7 dB
  (D4 f; 26–43 elsewhere).
- **Violin, contact 0.5:** Helmholtz, +4 dB, brighter; HNR 27–40 but G3 f
  (14.8; 12.6 before).
- **Before** (force on the players' line): Helmholtz at +5 to +10 dB, the
  1st or 2nd partial strongest; B5 at mf–f and contact ≥ 0.5 raucous (HNR
  ~2 dB, +30 cents); open strings up to +10 cents.
- **Cello, contact 0.85:** multiple slipping on most notes (1st partial
  −7 to −50 dB, the 2nd–9th strongest; D3 mf and A3 f stay in Helmholtz),
  HNR 22–36 dB, +3 to −13 dB re ordinario, pitch within ±4.5 cents. Before:
  Helmholtz at +5 to +10 dB, open strings up to 15 cents sharp, the G at mf
  HNR 21. At 0.5, mf, the C and G strings already slip twice per period (the
  cello's window near the bridge is narrower, `tools/window_map.py`).
- Every contact ≤ 0 renders bit-identical to before (all `--check` renders
  but `presets/sul-ponticello`).

### Against recordings and a robot (Phase 12.1, December 2026)

instrument-research's sul ponticello companion (`sul_ponticello.md`, "pont doc")
measured two recordings and a robot-bowed string; `tools/ponticello.py
--poppy / --goodsounds` measures the synth with the same maths, and
`tools/mdw_window.py` replays the robot's points on the model's string. This is
Phase 12's baseline (docs/HISTORY.md "Phase 12"); no sound changed.

**Violin at pp** (`--poppy`; dynamics 0.24, velocity sensitivity off; the 12
sounding pitches of Poppy Crum's pairs, notes 72-83), sul pont − normal, mean
± sd:

| | recordings (pont doc §3.2) | synth, contact 0.85 | synth, contact 1 |
|---|---|---|---|
| level | −4.9 ± 5.3 dB | −5.1 ± 6.3 | −4.8 ± 6.5 |
| fundamental re total | −9.9 ± 4.8 dB | **−18.0 ± 7.0** | −20.4 ± 6.9 |
| partials 5–10 re total | +6.7 ± 4.0 dB | +4.7 ± 5.2 | +5.7 ± 8.2 |
| partials 15–30 (n = 4) | +9.2 ± 2.6 dB | +14.6 ± 6.6 | +13.2 ± 2.2 |
| centroid | +1.44 ± 0.54 harmonics | +1.65 ± 1.04 | +2.12 ± 1.53 |
| harmonic-to-noise | **−11.7 ± 5.0 dB** | **−4.7 ± 6.2** | −3.7 ± 6.7 |

The level and colour are right; the fundamental drops twice as far and the
noise hardly rises.

**Cello open strings** (`--goodsounds`; p / mf / f = dynamics 0.35 / 0.571 /
0.681; contact −0.85 / 0 / 0.85 as tasto / middle / ponticello; the
recordings' three bow speeds pooled), means over the four strings, recording /
synth:

| ponticello − middle | level | fundamental | partials 5–10 | centroid | HNR |
|---|---|---|---|---|---|
| p | +2.4 / −2.0 | −10.1 / −9.7 | −1.1 / +4.8 | +0.5 / +1.8 | −0.7 / +1.1 |
| mf | +3.1 / **−3.2** | −0.7 / **−14.8** | −0.1 / +5.0 | +0.1 / **+2.7** | +2.1 / 0.0 |
| f | +4.3 / **−1.4** | −0.8 / **−12.6** | −0.1 / +4.0 | +0.2 / **+1.7** | +1.9 / +1.4 |

The cellist played Helmholtz near the bridge at mf and f (louder, the same
colour) and collapsed only at p, deepest on the C (−29 dB; the synth −13). The
synth collapses at every dynamic and gets quieter. Sul tasto: the synth is
7.5–10 dB under middle and loses 3–9 dB above the 15th partial; the cellist was
2–5 dB under with the same colour.

**Correction (12.3): this table ran a bare string.** `string_lab`'s
defaults are one contact point, no rosin noise and plain Thermal friction;
the synth's string has two points (6 mm, 80% / 20%), Rosin Noise 0.12 and
Enhanced Thermal. `mdw_window.py` now runs the synth's string by default
(`--bare` for the table below); the corrected numbers are under "Glassy
unsteadiness" (12.3). The bare string's glassy motion was too clean (+1.7 dB);
the synth's is within 2 dB of the robot's.

**The open cello G string against the mdw robot** (`mdw_window.py`; mdw part 1,
string type A, 5079 points with β ≤ 0.2 and force > 0.05 N; the model's string
alone, a 3.2 s stroke, the last 0.4 s; both bridge forces classed H / M / A by
the same spectral test):

| bow speed | same regime | measured floor (F_min β²) | model floor | model / measured |
|---|---|---|---|---|
| 0.05 m/s | 54% | 0.00068 | 0.00173 | 2.5 |
| 0.10 m/s | 68% | 0.00167 | 0.00185 | 1.1 |
| 0.20 m/s | 70% | 0.00440 | 0.00315 | 0.7 |

- The string's floor rises with bow speed (× 2.5, × 6.5); the model's hardly
  does (× 1.1, × 1.8).
- At the lightest forces the model is aperiodic where the string slips several
  times per period (226 / 246 / 218 points measured M, model A, per speed), and
  it holds a short Helmholtz island below its multiple slipping that the string
  doesn't have (`--rows`).
- Multiple slipping re Helmholtz at β ≤ 0.05, measured / model: fundamental
  −16.8 / −15.7 dB, centroid +2.36 / +2.08 harmonics, harmonic-to-noise −4.4 /
  **+1.7 dB**, bridge-force level −9.0 / **+0.7 dB**: the right spectrum, too
  clean and too loud. (13.1: the model's level was measured on WAVs that
  string_lab normalises to each stroke's peak, so it didn't compare between
  points; in newtons, after 12.4, it is −5.4 dB. "The steady string against the
  robot" below.)
- The floor estimate depends on the test: with narrower partial bands (±3 Hz in
  a 0.4 s window) or "the first four Helmholtz points in a row", the model's
  floor moved by up to 4×; the measured one by under 20%. Compare only through
  this tool.
- With a 1.5 s stroke (the lab's default) the model's floor came out ~2× higher
  still: light-force notes take seconds to settle. `LAB_SECONDS` sets the
  stroke.

### Ponticello Style and the speed trade (Phase 12.2, December 2026)

`tools/ponticello.py --goodsounds --style 0` (Ordinario) against the
Good-sounds cellist, means over the four open strings, recording / synth:

| ponticello − middle | level | fundamental | partials 5–10 | partials 15–30 | centroid |
|---|---|---|---|---|---|
| p | +2.4 / +4.0 | −10.1 / −0.9 | −1.1 / +0.2 | +3.2 / +2.1 | +0.5 / +0.2 |
| mf | +3.1 / +4.0 | −0.7 / −0.8 | −0.1 / +0.2 | −0.2 / +2.6 | +0.1 / +0.3 |
| f | +4.3 / +3.9 | −0.8 / −0.7 | −0.1 / +0.2 | +2.1 / +2.3 | +0.2 / +0.3 |

(Before 12.2, at mf: level −3.2, fundamental −14.8, centroid +2.7.) At p the
cellist collapsed (the glassy kind) and Ordinario doesn't, by design: that is
Glassy's p.

Tasto − middle, the same recordings (since 12.2 for every Style):

| | level | partials 15–30 | centroid |
|---|---|---|---|
| p | −2.2 / −4.3 | −0.2 / −3.9 | −0.1 / −0.2 |
| mf | −2.7 / −4.1 | 0.0 / −4.6 | 0.0 / −0.2 |
| f | −4.7 / −4.4 | +1.8 / −3.8 | +0.1 / −0.2 |

(Before 12.2: level −7.5 to −10, partials 15–30 −3 to −9.) The remaining
dullness on top is the string's own at the larger β.

Ordinario on four open strings and one note above, per instrument, at
dynamics 0.25 / 0.55 / 0.85 (`ponticello.py --style 0 --instrument ...`):
no note slips twice per period (the fundamental within 3 dB of contact 0's)
or turns raucous (harmonic-to-noise under 12 dB) with the per-string shares
in MODEL.md, except the viola C at ff (3.5 dB; its middle is already rough
there, 9.7). Level re the middle +2 to +4.4 dB, but the violin E at ff
(−0.6, −3.5: its share is the smallest) and the viola A's upper note at ff
(−0.5). Tasto, every instrument: −2.4 to −5.1 dB, none raucous (the bass at
pp less, +0.1 to −3).

Glassy (the default) is unchanged bit for bit, so its 12.1 numbers stand
(violin pp: the fundamental too deep, too little noise; the cello C at p
too shallow). Its depth waits on 12.3 (the string's noise near the bridge)
and 12.4 (the string's floor, which doesn't follow bow speed): fitting the
performer to the model's wrong floor first would have to be undone.

`--check`: only the two tasto presets differ from the base (Dark and Warm,
Sul Tasto); `tests/ponticello-ordinario{,-cello}.json` play Ordinario across
each instrument's strings at three velocities. Stress (40 passages per
instrument, Ordinario at contact 0.9; Style 0.5 at 0.7): every note stops.

### Glassy unsteadiness (Phase 12.3, December 2026)

**The synth's string against the robot** (`mdw_window.py`, now as the synth:
Enhanced Thermal, two points, Rosin Noise 0.12):

| bow speed | same regime | measured floor | model floor | model / measured |
|---|---|---|---|---|
| 0.05 m/s | 61% | 0.00068 | 0.00140 | 2.1 |
| 0.10 m/s | 69% | 0.00167 | 0.00198 | 1.2 |
| 0.20 m/s | 69% | 0.00440 | 0.00353 | 0.8 |

The floor follows bow speed better than the bare string's (× 1.4, × 2.5;
measured × 2.5, × 6.5). Multiple slipping re Helmholtz at β ≤ 0.05,
measured / model: fundamental −16.8 / −18.6 dB, centroid +2.36 / +2.81,
harmonic-to-noise **−4.4 / −2.6 dB**, level −9.0 / −0.1 dB. At the lightest
forces the model is still aperiodic where the string slips periodically
(276 / 314 / 347 points measured M, model A).

**The noise is the player's, not the string's.** Poppy Crum's 12 violin
pairs (pp), noise between the harmonics (±0.12 f0 masks), absolute, sul pont −
normal, per octave band, mean (sd):

| | 250–500 | 500–1k | 1–2k | 2–4k | 4–8k | 8–16k Hz |
|---|---|---|---|---|---|---|
| players | +7.0 (2.0) | +8.6 (1.4) | +7.8 (1.9) | +6.2 (2.3) | −0.1 (2.8) | −0.5 (4.2) |
| synth before | −2.3 | −0.4 | −0.7 | −3.0 | −6.3 | −8.6 |
| synth, glassy unsteadiness | +9.9 (1.2) | +8.7 (2.0) | +7.0 (1.5) | +4.0 (1.6) | −1.3 (2.0) | −5.4 (2.9) |

The robot's steady bow lowers the absolute noise at the bridge (−4.4 dB
re a level 9 dB down); the players raise it 6–9 dB inside the tone's band.
What didn't move it (sul pont − normal harmonic-to-noise stayed −3 to −5 dB):
Rosin Noise 0.24 and 0.4, Bow Noise 2, Tone Wander 100%. A fast force wobble
everywhere made the normal notes noisier still (the synth's pp at contact 0
is near its own floor), and at the string it made the robot match worse
(10%: more light-force points aperiodic). Near the bridge only, it gives the
players' shape: 10% at 20 Hz +6.3 / +5.6 / +4.3 / +1.4 / −3.5 / −7.2, 20%
+12.4 / +11.1 / +9.2 / +5.8 / +0.3 / −3.9 (80 Hz: too much low noise). 15%
at 20 Hz (`InstrumentDef::glassyJitSd`, violin and viola):

| violin pp, sul pont − normal | recordings | before | contact 0.85 | contact 1 |
|---|---|---|---|---|
| level | −4.9 ± 5.3 | −5.1 | −4.2 ± 5.6 | −5.4 ± 6.2 |
| fundamental | −9.9 ± 4.8 | −18.0 | −13.5 ± 7.4 | −15.4 ± 6.5 |
| partials 5–10 | +6.7 ± 4.0 | +4.7 | +5.7 ± 4.6 | +7.5 ± 6.5 |
| centroid | +1.44 ± 0.54 | +1.65 | +1.44 ± 0.80 | +2.00 ± 1.31 |
| harmonic-to-noise | −11.7 ± 5.0 | −4.7 | **−11.2 ± 5.3** | −11.6 ± 5.9 |

**Not on the cello.** The Good-sounds cellist's near-bridge notes at p got
cleaner, not noisier (harmonic-to-noise −0.7 dB re middle; the C, whose
fundamental collapsed 29 dB, +4.7), as the robot's did; the same wobble made
the synth's cello 8–10 dB noisier there. One player each, so the instrument
or the player: the cello and bass keep 0, the viola takes the violin's (no
data).

`--check`: only `presets/sul-ponticello` differs from the base. Stress (40
passages per instrument, Glassy at contact 0.9; Style 0.6 at 0.75): every
note stops.

### The string's window: friction against the robot (Phase 12.4, December 2026)

**The change** (docs/MODEL.md "Friction"): the contact's heat paths into the string
and the bow at rest ×1.5 (`heatScale`, was ×3), the moving hair's ×4 (`moveScale`,
was ×3, the same scale), the slip drop's floor 0.6 on every instrument (`hFloor`,
was 0.8; the bass's already 0.6).

**How it was found** (`tools/mdw_window.py --beta-max 0.1`, string_lab's knobs on
both contact points; rise = the model's floor at 0.1 and 0.2 m/s re 0.05 m/s; the
robot ×2.88, ×7.23):

| setting | floor ÷ robot's (0.05 / 0.1 / 0.2) | rise | same regime | robot M, model A |
|---|---|---|---|---|
| before | 2.31 / 1.17 / 0.94 | ×1.46, ×2.94 | 57 / 65 / 67% | 262 / 299 / 332 |
| h speed 0.2 / 2 | 2.60 / 1.39 / 1.09; 2.50 / 1.24 / 0.92 | ×1.54, ×3.04; ×1.43, ×2.67 | 61–69%; 51–62% | |
| h floor 0.6 / 0.9 | 2.40 / 1.38 / 1.02; 2.50 / 1.15 / 0.89 | ×1.66, ×3.06; ×1.33, ×2.58 | 62–69%; 53–63% | 188 / 229 / 279; |
| heat ×1.5 / ×6 | 1.81 / 1.06 / 1.28; 4.35 / 1.79 / 0.99 | ×1.69, ×5.12; ×1.19, ×1.65 | 66–73%; 38–58% | 171 / 165 / 253; |
| temperature drop 15 K | as heat ×1.5 (the same knob) | | | |
| heat ×1.0 | 1.56 / 1.12 / 6.00 | the fast bow loses Helmholtz | | |
| heat ×1.5, h 0.6 | 1.85 / 1.23 / 2.01 | ×1.92, ×7.86 | 73 / 74 / 69% | 126 / 140 / 225 |
| heat ×1.5, hair ×4, h 0.6 | 1.85 / 1.17 / 1.31 | ×1.82, ×5.15 | 74 / 75 / 74% | 139 / 153 / 189 |

Over the full range (β ≤ 0.2), main → this: the same regime 61 / 69 / 69% →
**75 / 76 / 75%**; the model's floor 2.1 / 1.2 / 0.8× the robot's → 1.5 / 1.04 /
0.84×; robot multiple slipping turned aperiodic 276 / 314 / 347 → 149 / 160 / 190.
Still off: the glassy bridge force doesn't drop in level (+0.2 dB, robot −9). (13.1:
a measuring artefact, the lab's peak-normalised WAVs; in newtons it drops −5.4 dB.)

**Why the hair is separate.** Heat ×1.5 on every path overheated the synth's ff bow
(0.3–0.4 m/s, past the robot's 0.2): `calibrate_force.py` found no window at ff on 9
of 12 violin rows. The moving hair's cooling grows with bow speed; keeping it (×4)
holds ff: ×3 left the G at ff without a window, ×5 put several ff windows under the
assistant.

**Checks, main → this.**
- `calibrate_force.py`, mean / worst margin: violin 0.54 / 0.00 → 0.35 / −0.20 (A
  C#5 and E B5 at ff: a narrow window 0.2 under); cello 0.52 / −0.20 → 0.42 / −0.20
  (the C at f and ff); viola 0.36 / −0.20 → 0.42 / −0.40 (ff windows just under the
  assistant); bass 0.46 / −2.00 → 0.46 / −0.20 (the low E's pp window is back).
- Attacks from rest (`string_lab guettler`, the synth's string: two points, rosin
  noise; five grids): 28 perfect / 102 within 50 ms → 28 / 99.
- Demoucron's points: all three in Helmholtz motion; flattening −5 → −2 cents.
  Contact temperatures 3.5–33 K (Woodhouse 17–31).
- Open strings (`open_strings.py`): the bow flattens less, so every instrument's
  allowance was refitted (violin 15.5 / 10.3 / 11 / 9.2 → 8.8 / 4.0 / 6.2 / 7.0;
  cello 13 / 16 / 12 / 11 → 5.6 / 6.2 / 5.4 / 3.5; viola 17.5 / 13.5 / 7.8 / 6.5 →
  11.75 / 5.9 / 2.5 / 3.1; bass 15 / 12 / 14 / 11 → 17.7 / 13.2 / 20 / 15): within
  about ±5 cents p–ff, as main, except the cello G at pp (−8.2, main −2.8), the bass
  E at pp (−7.9, −2.8) and the viola C at ff (−23, −15.6: raucous there already).
- Stopped notes and harmonics (`intonation_check.py`, `harmonics_tuning.py`): within
  1–2 cents of main. The cello's stopped C 8.5 → 4.7 cents, D 1 → 0
  (`attack_sustain.py`: ~4 and ~1 cents sharper).
- Attacks: notes start 1.5–3 dB stronger in their first 60 ms (all three cellists;
  the violin 1–2 dB against the Philharmonia): the swell ×1.25 on the cello and the
  violin.
- Colour: the cello 1–2.5 dB too quiet at 200–800 Hz and 1–2.4 dB too loud above
  2.5 kHz (residual vs the Iowa arco); the violin 0.5–3 dB too loud from 4 kHz (vs
  VSCO). Each radiation target moved by that change (smoothed over three half-octave
  bands; data/README.md): the cello's residual within ±0.6 dB of main's in every
  band. The viola and bass didn't move.
- `brightness_spread.py` (violin f − p vs VSCO): 2–4 / 4–8 / 8–16 kHz +2.3 / +5.3 /
  +8.2 (VSCO +2.5 / +6.4 / +8.0; main +2.6 / +5.9 / +8.2).
- `room_power.py`: within 0.6 dB of main's measurement (main already differs from
  the committed `kRoomPower` by up to 1.2 dB; left as committed); the bus trim ~0.
- **Against the Philharmonia** (`perceptual.py`, median score, lower is nearer):
  violin 32.5 → 33.4 (attack 26.7 → 26.2; sustain 32.1 → 35.1: the mid band, which
  VSCO doesn't show, so not fitted); cello 37.5 → **36.6** (nearer on 229 of 367);
  viola 32.1 → 32.4; bass 28.6 → 28.3.
- The ponticello fits (12.2, 12.3) refitted: the glassy bow ×1.75, at most 1.75
  octaves under (`kGlassyGain`, `kGlassyMax`); the wobble 0.25 (violin, viola);
  Ordinario's shares: the violin's E 0.3 (B5 at ff is rough near the bridge at any
  share, 0.2–0.6), the viola's A 0.55, the cello's A 0.7. Violin pp, sul pont −
  normal (Poppy's pairs, recordings / this): level −4.9 / −3.9, fundamental −9.9 /
  −16.6, centroid +1.44 / +1.23, harmonic-to-noise −11.7 / −11.3. Cello Ordinario
  (mf / f): level +3.1 / +4.3 against +4.1 / +4.0, fundamental and centroid within
  0.3. Tasto −4.3 to −4.6 dB (cellist −2.2 to −4.7).

### Bow tilt (Phase 12.5, December 2026, `tools/bow_tilt.py`)

**The research** (pont doc §1.3): near the bridge (4 mm, β ≈ 1/40–1/80, 1.5 N,
10 cm/s), tilting the bow 45° raised partials from the 6th by 1 dB, rising to
more than 5 dB at the 50th (SP5); a wide ribbon is less brilliant and noisier
from partial slipping, most of all near the bridge (SP3); tilting makes the hair
more compliant (SP4).

**The ribbon alone does almost nothing here.** Moving the two contact points
(9.6 mm and 60/40 flat, 2.4 mm and 95/5 tilted) changed the held tone by
±1 dB with no steady sign (violin and cello, three contacts, two dynamics): one
sample is ~3 mm of string on the violin's A at 96 kHz, and the width is at
least 2 samples. In `string_lab` at β 0.04 the same change moved partials
6–35 by up to 10 dB, but with the sign flipping between β 0.04 and 0.06:
chaos, not the corner. So the brilliance is an output shelf fitted to SP5
(docs/MODEL.md "Bow Tilt"), with the noise and the bounce as the other two
effects.

**Flat → tilted** (tilt 0 → 1; partials re 1–5, median over 7 notes;
`bow_tilt.py` prints each against the default, so the table adds its two rows):

| | dyn | 6–10 | 11–20 | 21–35 | 36–50 |
|---|---|---|---|---|---|
| research (SP5, violin, near the bridge) | | +1 | | | > +5 at the 50th |
| violin, Ordinario 0.85 | 0.35 / 0.7 | +1.1 / +1.1 | +1.9 / +2.0 | +2.8 / +3.0 | +6.0 / +3.7 |
| cello, Ordinario 0.85 | 0.35 / 0.7 | +1.2 / +0.6 | +2.4 / +2.2 | +2.4 / +3.0 | +4.6 / +3.6 |
| viola, Ordinario 0.85 | 0.35 / 0.7 | +1.1 / +1.2 | +1.8 / +2.3 | +1.6 / +3.1 | +4.2 / +1.8 |
| bass, Ordinario 0.85 | 0.35 / 0.7 | +1.5 / +1.7 | +3.0 / +3.3 | +4.5 / +5.4 | +3.3 / +6.6 |
| violin, middle | 0.35 / 0.7 | +0.0 / +0.0 | +1.0 / −0.2 | +0.7 / +1.4 | +2.4 / +1.1 |

Glassy (contact 0.85, Style 1) moves by about as much but with an unsteady sign
(its multiple slipping is chaotic). **Helmholtz holds** at both ends
(`ponticello.py --style 0 --param bow.tilt=…`, violin, contact 0.85 and 1):
flat is 1–4 dB lower in harmonic-to-noise at pp and mf (the partial slipping)
and up to 1 dB quieter; tilted is 1–2 dB cleaner. The default renders are
bit-identical with `main` (69 `--check` renders); key tests, both fuzzers,
`reprepare_tests` and the strict stress at tilt 0 and 1 (violin; cello at
contact 0.9) pass.

### The viola and bass, presets (Phase 12.6, December 2026)

`ponticello.py --instrument viola|bass --style 0|1` and a level sweep of the
glassy kind over 12 notes (contact 0.85 re 0, vibrato off):

- **Ordinario** held on both: +2 to +4 dB re the middle, the fundamental within
  1–2 dB, Helmholtz motion (harmonic-to-noise as the middle's or better). Its
  **open strings ran sharp** on every instrument but the cello (violin +3 to +8
  cents at pp and mf, viola C and G +4 to +10, bass D and G +7 to +9). The bass E
  ran flat (−11 / −25 at pp / mf) and rough at mf (harmonic-to-noise 18 dB).
  The Good-sounds cellist: +0.7 cents (pont doc §3.1, from instrument-research's
  per-take f0). Now (`pontOrdTuneCents`, the bass E's share 0.8): open strings at
  contact 0.85 re 0, pp / mf / ff:

  | | lowest | 2nd | 3rd | highest |
  |---|---|---|---|---|
  | violin | +2 / +1 / 0 | +2 / 0 / −3 | +3 / 0 / −1 | +1 / −1 / −1 |
  | viola | +4 / −1 / (ref. rough) | +3 / 0 / −1 | +2 / −1 / 0 | +2 / +1 / 0 |
  | cello | +1 / +1 / −1 | +3 / +1 / +2 | +1 / +3 / +3 | +2 / +2 / +5 |
  | bass | +4 / −1 / −4 | −2 / +1 / −1 | +2 / +1 / −3 | +1 / +2 / +8 |

  The viola C at ff is rough in the middle itself (12.4's limit: −23 cents
  there). The bass G at ff stays +8.
- **Glassy**: the viola fell 10–12 dB (median) below the middle, the violin 2–4;
  `glassyDepth` 0.7 brings it to −5.4 / −9.0 / −7.6 (pp / mf / ff; 0.55:
  −4.5 / −6.6 / −4.9, but more notes back in Helmholtz). The bass's −6 to −11 is
  the robot's −9 (cello G): left as is.
- **Presets**: Sul Ponticello Ordinario (violin: contact 0.85, Style 0, Tilt
  0.75) beside the glassy Sul Ponticello, and Cello Sul Ponticello (glassy, as the
  violin's). `--check`: only the two Ordinario test scenarios differ from `main`
  (their open strings), plus the new presets.

## The steady string against the robot (Phase 13.1, December 2026, `tools/mdw_steady.py`)

Every point the robot (mdw Vienna part 1, cello G, type A; CC BY 4.0) held in
Helmholtz motion is replayed on the model's open G as `mdw_window.py` does (as the
synth runs the string: Enhanced Thermal, two contact points, rosin noise), and both
bridge forces are measured over the same 0.4 s window: pitch from partials 1–8
(instrument-research `mdw_pitch.py`'s maths), partial bands re the total, centroid,
harmonic-to-noise, level. Of 2,208 measured Helmholtz points, 1,649 are compared:
those the model also holds in Helmholtz motion with both pitches clean (partials
1–8 within 1 cent). Slopes are taken within each sweep (one bow speed, one β; the
robot steps the force down stroke by stroke), so drift between sweeps cancels.
1 minute. `string_lab` takes `LAB_RAW=1` (a float WAV of the bridge force in N);
`mdw_window.py` now reads that too, which changes none of its regimes, only its
glassy level (below).

**Where the synth plays** (cello G, `instrument_lab chord 43`, dynamic 0 / 0.3 /
0.6 / 0.9): β 0.111 / 0.079 / 0.065 / 0.076, 1.6 / 2.7 / 4.3 / 4.1 N, 0.1 → ~0.33
m/s. So the rows β ≥ 0.07 at 10 and 20 cm/s matter most.

**Flattening** (cents per newton within a sweep, robot / model; median over n sweeps):

| β | 5 cm/s | 10 cm/s | 20 cm/s |
|---|---|---|---|
| 0.02–0.04 | −4.3 / −2.0 (10) | −0.7 / −0.1 (5) | — |
| 0.04–0.07 | −5.0 / −6.4 (10) | −1.2 / −1.9 (10) | +0.6 / +0.5 (3) |
| 0.07–0.10 | −6.5 / **−10.5** (6) | −3.0 / **−6.6** (6) | −0.3 / −0.6 (6) |
| 0.10–0.21 | −5.5 / **−17.0** (12) | −3.6 / **−12.3** (11) | −1.0 / **−6.5** (11) |

- Both flatten with force, and less with a faster bow (at 20 cm/s the robot's
  pitch sometimes rises, as Lampis et al. report: cello doc §4.4).
- **The string's flattening per newton hardly depends on β; the model's grows
  about in proportion to β.** At the synth's points it flattens 2–6× the string's
  per newton: from pp to f on the G (1.6 → 4.3 N at β ~0.07–0.1, 10 cm/s), about
  −18 cents where the string gives −8.
- `--bare` (one contact point, plain Thermal, no rosin noise) flattens 2–6× more
  again (β 0.07–0.10 at 10 cm/s: −14.6): Enhanced Thermal and the bow width already
  take out half; the growth with β stays.
- In the synth the fitted pitch constants (the open-string allowance per dynamic,
  `stoppedTuneCents`) cancel the flattening at each dynamic, so held notes are in
  tune. What's left is the pitch moving with force *within* a note (Pressure,
  accents, swells): about twice the string's.
- The robot's sweeps run from heavy to light over ~100 strokes, so a slow drift
  within a sweep would read as a slope; the model has none. The robot's slopes at
  20 cm/s (near zero, sometimes sharp) bound that drift to about a cent per newton.

**Brightness** (per doubling of force within a sweep):
- The top band (partials 11–30, 1–3 kHz on the G): the string +0.8 to +2.5 dB, the
  model +0.4 to +2.1, lower in 8 of 11 cells (higher only at 20 cm/s near the
  bridge). Over all points at β < 0.1 (a joint fit): **+1.7 dB re +0.9**; the
  centroid +0.13 re +0.03 harmonics. Partials 1–10 move under 0.6 dB in either.
- The absolute colour agrees: the median centroid within 0.15 harmonics and the top
  band within ~1.2 dB in every cell (both darker away from the bridge: −15 to −20 dB).
- So the model's string brightens with force about half as much as the real one,
  as MODEL.md "Force-dependent brightness" found for the synth's p → f. The robot
  covers only partials ≤ 30 (3 kHz on the G), so it can't size the output tilt's
  7 kHz half; at 1–3 kHz the string's missing ~0.8 dB per doubling is about what
  the tilt's 2.5 kHz shelf adds there. No change follows from this alone.

**Noise** (harmonic-to-noise; the noise's own level = level − HNR):
- At β 0.04–0.10 the median HNR is 1–6 dB apart (string 24–29 dB, model 26–30).
  Nearer the bridge (β < 0.04) the model is 3–4 dB noisier; past β 0.1 it is 4–13
  dB cleaner.
- Per doubling of force the model's noise rises faster: +4.3 dB (string +2.5); per
  doubling of β it falls −5.5 (string −1.3). The robot's noise looks partly like a
  floor of the rig (it hardly follows β or speed while the tone does), so the
  string's own noise past β 0.1 may be lower than measured. The held tone's noise
  in the synth is the Bow Noise layer, fitted to recordings, so nothing to change.

**Level** (joint fit, per doubling of force / speed / β): the string +0.8 / +5.9 /
−4.8 dB, the model +0.5 / +5.5 / −5.0. Both follow Helmholtz motion's v_b/β.

**The glassy level, corrected.** `mdw_window.py`'s multiple slipping re Helmholtz
(β ≤ 0.05) had the model at +0.2 dB (12.4) against the robot's −9.0: the lab wrote
each stroke normalised to its own peak. In newtons it is **−5.4 dB**; every regime
count is unchanged.

**What this suggests** (nothing changes in the sound in 13.1):
1. The flattening's growth with β is the friction model's (the string's per-newton
   flattening is nearly flat in β). Fixing it in the friction would redo 12.4's fit
   and everything refitted with it. A cheaper route outside the loop: the pitch
   correction follows the force (the finger takes back the model's excess, about
   (model − string) cents per newton at the note's β and speed), so Pressure and
   swells move the pitch as the string does.
2. The force brightening: half the string's, as assumed; leave the tilt.
3. The noise: nothing for the synth (the Bow Noise layer carries it).
4. 13.2 (attacks) and 13.3 (the nut force) need the archive.

### Flattening that follows the force (Phase 13.1b, December 2026, `tools/pressure_pitch.py`)

The owner chose A (13.1's suggestion 1): Pressure moves the pitch as the real string's
does, outside the loop. docs/MODEL.md "Flattening that follows the force" has the law.

**The robot's law** (`mdw_steady.py --json`, its sweeps at β 0.035–0.16, soft-L1):
0.32 (1/v_b − 1/0.25) cents per newton (rms 1.9 cents/N): −5.1 at 5 cm/s, −1.9 at 10,
−0.3 at 20, none past 0.25 m/s; β adds little (exponent 0.33 when fitted).

**Where the synth stood** (each open string and a stopped note a major third up, the
whole instrument, 4 s notes, the median pitch from 1 s): at pp, Pressure +0.25 flattened
open strings 5–11 cents (the law: ~1); at mf 0–7; at ff little. Per newton at pp, the
violin's open strings −40 to −80 cents (the law −6 to −10), the viola's −27 to −48, the
cello's −4 to −24, the bass's −3 to −12. Stopped notes: no more than the law, on every
instrument. At mf–ff the bow is fast (0.17–0.3 m/s) and neither flattens much.

**Two shapes that didn't hold.**
- One curve a·xⁿ, x = Fβ/(v_b Z₀), a per string: this model's flattening collapses on x
  at slow bows (−16 to −22 cents at x ≈ 2.2 at every β and speed on the cello G), but at
  mf a fast bow hardly flattens at any force, so the correction ran 3–20 cents sharp in
  played notes (the violin E +6, the viola C +5 at half aftertouch). The bass's flattening
  rises and falls again with the dynamic: off on the bass even in the fit.
- The same with free exponents on β and v_b: 1.6 cents rms in-sample, 22 on a held-out
  dynamic.
- Measuring each note over one 0.5 s window was too noisy: a held note's pitch wanders ±5
  cents (Tone Wander, the bow's weight frog to tip, bow changes).

**The table** (`InstrumentDef::flatExcess`: open strings, nine dynamics; the slope from
Pressure ±0.15, `--fit`). Synth − the law, cents, rms (worst), before → after:

| | fit's grid (dynamics 0.15 / 0.5 / 0.85, Pressure −0.3 / +0.25 / +0.5) | held out (0.3 / 0.7, −0.15 / +0.15 / +0.4) |
|---|---|---|
| violin | 5.1 (20.7) → **2.8** (9.5) | 3.5 (11.5) → **1.9** (6.8) |
| viola | 4.7 (15.2) → **3.9** (17.8) | 3.4 (14.0) → **2.7** (14.0) |
| cello | 3.7 (12.6) → **2.8** (9.8) | 2.9 (15.6) → **2.6** (15.6) |
| bass | 5.9 (27.9) → **2.1** (6.9) | 3.3 (13.5) → **1.7** (6.0) |

The viola's worst after is a note that wasn't in Helmholtz motion before (so not counted):
the C at mf, Pressure +0.5, −19 cents just under the window's top, where a slope from small
steps under-corrects. The worst rows that stay are stopped notes at the window's edge
(the viola's C at ff +13 cents sharp, the cello's), the same in both builds.

**Played notes** (`instrument_lab hold`, velocity 0.63, 4 s, the median pitch from 1 s):
the violin E at Pressure +0.25 / +0.5: −2.6 / −8.7 → +0.6 / +1.2 cents; the viola C −2.5 /
−16.0 → −0.5 / −8.8; the cello G 0 / −0.8 (no excess at that dynamic, unchanged).
**Renders, pp** (bow.dynamics 0.3, velocity 40, aftertouch swelling to 80–100% and back;
open strings): the sag at the top of the swell violin A −18.7 → −10.9 cents, viola D −10.3
→ −5.9, cello D −11.9 → −8.1, bass D −15.4 → −6.7; before and after the swell unchanged. At
full aftertouch at mf the violin E and viola C turn raucous in both builds (their pitch
jumps by ±50 cents), so nothing there is a tuning question.

**Checks.** Every `--check` render bit-identical to `main` (71; the two presets with
Pressure play stopped notes only); `key_tests`, `reprepare_tests`, `performer_fuzz` single
and doubled on all four.

## Attacks from rest against the robot (Phase 13.2–13.3, December 2026)

Two mdw Vienna measurements of the cello G string (CC BY 4.0), the model driven with the same
strokes and measured by the same code, its bridge force at 50 kHz with the robot's rest noise added.
The model is the open G as the synth runs the string (`mdw_window.py`'s settings; `--bare` the plain
string); `string_lab drive` replays a bow (force and speed at 5 kHz).

### The Guettler diagram (`tools/mdw_guettler.py`, 1 min)

Lampis, Mayer, Chatziioannou, Zenodo 13374477 (JASA Express Lett. 4, 113201, 2024): the robot bows
from rest at a constant acceleration (0.15–3.35 m/s²) and force (0.28–4 N) at β 0.0786; string model
A (D'Addario Prelude, Z 1.09; the synth's cello G has 1.00), sample 2, six sessions of ~987 attacks.
instrument-research `data/mdw_guettler/model_A_2.csv` holds the robot's per attack (range-fetched,
500 MB of the 3 GB zip). The measure: from the first slip (the first sharp drop of the bridge force)
to stable Helmholtz motion (per period, the shape matches the recording's last period, correlation
≥ 0.95 over 5 periods, to the end; the last 10 periods one dominant drop each). It reproduces the
paper: the robot's successful attacks (≤ 20 periods) take 9.4 periods here, 10.26 ± 0.3 in its Table 2.
On the model it agrees with the model's own slips on success or not for 95% of attacks (its times run
3 periods short of the slip count's).

Share reaching stable Helmholtz within 20 periods, robot / model:

| a (m/s²) \ F (N) | 0.25–0.75 | 0.75–1.25 | 1.25–1.75 | 1.75–2.25 | 2.25–2.75 | 2.75–3.25 | 3.25–4 |
|---|---|---|---|---|---|---|---|
| 0.1–0.6 | 3 / 15% | 22 / 68% | 61 / 92% | 86 / 95% | 84 / 89% | 65 / 86% | 52 / 74% |
| 0.6–1.1 | 2 / 0% | 1 / 2% | 7 / 18% | 43 / 68% | 83 / 99% | 88 / 100% | 87 / 97% |
| 1.1–1.6 | 0 / 0% | 0 / 0% | 0 / 0% | 0 / 6% | 23 / 79% | 61 / 100% | 74 / 99% |
| 1.6–2.1 | 0 / 0% | 0 / 0% | 0 / 0% | 0 / 0% | 2 / 18% | 11 / 98% | 35 / 100% |
| 2.1–2.6 | 0 / 0% | 0 / 0% | 0 / 0% | 0 / 0% | 1 / 0% | 0 / 39% | 9 / 100% |
| 2.6–3.4 | 0 / 0% | 0 / 0% | 0 / 0% | 0 / 0% | 0 / 0% | 0 / 1% | 1 / 41% |

- Both make the Guettler wedge (a faster bow needs more force), but **the model's is far wider**: 46%
  of the grid against 25%, and above 1.1 m/s² it succeeds where the string almost never does.
- **And quicker**: its successful attacks take 2.5 periods (5.4 by its own slips; 89% under 10), the
  string's 9.4 (46% under 10). Where both succeed (1,442 attacks) the model is quicker in 75%, by a
  median 8 periods.
- `--bare` (one contact point, plain Thermal): 56% of the grid, 2.8 periods. The synth's friction
  and the bow's width already move it part of the way.
- Why: Enhanced Thermal's h(u) was picked for attack quality (MODEL.md "Friction": the most attacks
  within 50 ms on `string_lab guettler`), with no measured attacks to aim at. Now there are.

### Attacks in the Schelleng sweep (`tools/mdw_attack.py`, 6 min)

Every take of mdw part 1 (type A, sample 1) starts from rest too: the bow rests on the string at its
force (~0.9 s), then ramps to its speed, at an acceleration that falls with β and rises with force
(30 ms at β 0.2 and a light force, over 2 s at β 0.07). instrument-research `mdw_attacks.py` keeps
each take's attack (the bridge and nut forces, the bow) in a 2.5 GB store outside the repos. Each is
replayed on the model with the take's own measured bow, and both are measured from the bow moving
to the forces settling into their steady waveform (bridge and nut, correlation ≥ 0.9 over 5 periods,
to the end of the authors' steady window); only takes Helmholtz in that window count (the robot's
regime from the summary, the model's by the same test). Both settle gradually here, so the times
depend on the threshold; the same take's two times compare.

- The share of takes in Helmholtz agrees (12.4's fit), except heavy bowing (2.5–5 N at β ≥ 0.07):
  at 10 cm/s the string 70% and 39%, the model 23% and 4% (its window's ceiling).
- Where both settle (1,700 takes), the model is quicker by a median 4 periods: −8 at 5 cm/s, 0 at 10,
  −5 at 20. At light forces (under 0.3 N) the string takes 70–180 periods from the bow moving, the
  model 50–100. Milder than the Guettler set (most of the time here is the bow's own slow ramp), the
  same direction.

### Slips counted from both ends (13.3)

The idea: a slip's step reaches the bridge and, half a period later, the nut; the ripples trapped
between bow and bridge never reach the nut, so the nut force would count slips per period and
sharpen the regime labels. Checked on the model, whose own slips are known (`string_lab drive` now
writes its nut force: `BowedString::nutWave`, no effect on the sound), with its forces made the
robot's (50 kHz, the robot's noise): over steady windows, slips per period from dominant steps agreed
with the truth 43% of the time at the nut and 73% at the bridge (mostly Helmholtz). The bridge read
double slipping as single (18 of ~26: the second slip is weak there); the nut miscounted both ways. Not better than the
spectral labels, so they stay. A per-period window test (one dominant drop at the bridge and the
nut, the period repeating) found 42–69% of the model's Helmholtz periods during attacks. The store
keeps the nut force for another try (e.g. matched pairs of bridge and nut events).

### What this suggests (nothing changes in the sound here)

1. **Refit the friction to the attacks as well as the window**: h(u) and the heat paths against the
   Guettler set and 12.4's window together. The principled fix; it redoes 12.4's refits (force
   calibration on all four instruments, open strings, the flattening table, `perceptual.py`).
2. **Leave the string**: the synth's attacks are played by the performer (a = k F, at least 2.5 m/s²,
   force landing over 8 ms) and dressed by recorded onsets, so how clean they sound may already be
   right; listen first.
3. Parts 7–8 (to 12 N) for the window's ceiling, where the model gives up too early.

### The friction's knobs against both measures (13.2b, December 2026)

`mdw_guettler.py` on one attack in six of the Guettler set (987, the six sessions; it gives today's 45% /
2.3 periods against the robot's 24% / 8.8, as the full set's 46% / 2.5 against 25% / 9.4) and
`mdw_window.py` in full, string_lab's knobs on both contact points. Cell error: the mean over the grid's
cells, weighted by attacks, of |model − robot| share.

| setting | share (robot 24%) | periods (robot 8.8) | cell error | same regime 0.05 / 0.1 / 0.2 m/s |
|---|---|---|---|---|
| today (heat ×1.5, hair ×4, floor 0.6) | 45% | 2.3 | 0.20 | 75 / 76 / 75% |
| floor 0.4 | 36% | 2.8 | 0.12 | 73 / 77 / 75% |
| heat ×2 | 38% | 3.2 | 0.14 | 72 / 75 / 74% |
| **floor 0.4, heat ×2** (the candidate) | 32% | 3.5 | 0.09 | 70 / 77 / 75% |
| heat ×2.25 | 35% | 4.0 | 0.11 | 69 / 73 / 73% |
| temperature drop 60 K | 29% | 7.4 | 0.08 | 63 / 73 / 73% |
| heat ×3 | 26% | 6.5 | 0.09 | 64 / 72 / 72% |
| before 12.4 (heat ×3, hair ×3, floor 0.8) | 28% | 5.7 | 0.07 | 61 / 69 / 69% |

- **12.4 made the attacks too easy.** Before it, the model's Guettler diagram was close to the robot's;
  12.4's own check (`string_lab guettler`, within 50 ms) was too coarse to see the change.
- **One trade, not two fixes.** Every knob that makes attacks harder (more cooling, a hotter temperature
  drop) raises the window's floor at 0.05 m/s, which 12.4 had brought down: attacks from rest and slow
  light bowing are both low-speed. h(u)'s speed barely matters (42–47% over 0.1–5 m/s); its floor
  lowers the share almost for free but not the time: no setting here gets ~9 periods and today's window.
- **At the synth's accelerations** (the performer's a = k F ≥ 2.5 m/s²): today's model reaches Helmholtz
  in 29–100% of the grid's fast rows (2.1–3.4 m/s², 2.75–4 N) where the robot's string does in 0–8%;
  the build before 12.4 matches them (0–8%), the candidate nearly (0–21%).

## Attacks and sustains by ear (13.2b, `tools/listen/`)

Is 12.4 worth keeping? The robot says its window is better and its attacks worse; the ear decides
which matters. `make_test.py --preset attacks` builds a blind page (as "Listening test": the Philharmonia
note as the reference, hidden, with a low-passed anchor) where each version gets two ratings, **attack**
(the note's start) and **sustain** (its held part); "from the start" makes every version play from its
beginning. Three synths:
- **modelled**: today's;
- **old**: main just before 12.4 (#94, 8228d15): its friction and everything 12.4 refitted with it (the
  open-string allowances, the swell, the radiation targets);
- **candidate**: today's with the friction above (floor 0.4, heat ×2; `-DSM_FRICTION_CANDIDATE=ON`, a
  test build only), its open-string allowance refitted for the violin and cello (`open_strings.py` within
  about ±5 cents p–ff, as today's, except the violin's G at ff, −10). Nothing else refitted for it.

Ten trials: cello C2 f, A2 p, E3 f, A3 mp, D4 f; violin G3 f, D4 p, A4 ff, C4 f, B5 f (the Philharmonia sets have these at 1.5 s, held ≥ 1 s: its soft violin notes mostly aren't; a missing
recording takes the nearest dynamic, then semitone), the instruments taking turns. On these notes the
three builds are within 3 cents of each other, except the old cello's open A3 (+6.5, today's +0.7).
About 20 minutes.

    tools/listen/build_versions.sh       # build-old/ (a worktree at 8228d15) and build-cand/: a few minutes, once
    python3 -I tools/listen/make_test.py --out ~/listen/attacks.html --preset attacks   # 1 min
    python3 -I tools/listen/analyze.py ~/listen/attacks.json results.json

`analyze.py` starts with the three: mean rating per instrument and aspect, and trial by trial which was
rated highest; then, per aspect, the usual report (the perceptual terms against the ratings). The
pipeline was checked end to end with stand-in recordings and simulated ratings (no real ones here).

**First test** (seed 1, the owner, 21 December 2026; main at f9616da). The hidden recording was found in 10
of 10 trials and the anchor rated 31 on average (the cello D4's sustain anchor at 92 looks like a slider
left high). Mean ratings, today / old / candidate:

| | today | old (before 12.4) | candidate |
|---|---:|---:|---:|
| attack, cello | 82.0 | 81.6 | 80.6 |
| attack, violin | 87.4 | 88.4 | 87.4 |
| sustain, cello | 86.2 | 81.6 | 82.2 |
| sustain, violin | 87.8 | 88.0 | 86.8 |

- **Mostly no difference by ear**: in 7 of 10 trials for the attack and 6 of 10 for the sustain, all three
  were rated within a point of each other.
- **The one clear difference is the cello's open C at f, and it favours today's**: attack 66 against 53
  (old) and 52 (candidate), sustain 75 against 52 and 52. 12.4's window helps the C string (its narrow
  window, PLAN.md), and the candidate gives that back.
- The old build's attacks were rated higher on two loud stopped notes (cello D4 f 95 against 84, violin C4 f
  88 against 83); the candidate's on the cello E3 f (92 against 84).
- So the robot's finding (the model's attacks too easy from rest) doesn't show in played notes, where the
  performer's attack and the recorded onsets shape the start. One listener and ten trials, most of the
  violin's loud.

## String Rate: half against full

(2026-12-28; MODEL.md "Lighter strings".) Notes of 1.2 s, every 3 semitones over
each instrument's range at velocity 40, 80 and 115, room and vibrato off, as shipped;
half against full, note by note over 0.7 s of the held tone. "Chaos" is full against
full at one velocity step more: what a hair's difference in the playing does.

| | level, 90% within | most | chaos, 90% / most |
|---|---:|---:|---:|
| Violin to B5 | 0.2 dB | 0.6 | 0.2 / 0.2 |
| Violin from C6 | 4.4 | 6.8 | 0.3 / 0.7 |
| Viola to D#5 | 0.1 | 0.1 | 0.1 / 0.2 |
| Viola from E5 | 0.4 | 1.1 | 0.2 / 0.4 |
| Cello | 0.6 | 0.9 | 0.4 / 1.6 |
| Double bass | 0.2 | 0.3 | 0.2 / 0.3 |

The violin's largest differences are from about A#6 up, where the full rate's own notes are
often irregular at mf and louder (no steady pitch to measure).

Spectrum, median over notes, third octaves 2.8-18 kHz: arco within 0.5 dB (bass 0.7),
pizzicato within 0.7, spiccato within 1.2 (the cello's top band -1.9). Before the
remedies: arco -4.3, pizzicato -11, spiccato -6.2.

Open strings (`open_strings.py` with `string.rate` 1): within 2 cents of full, except the
violin's E, 3-4 flatter at mf and f, and the viola's C at 0.85, where full is itself 23 flat (half 13).
Harmonics (`harmonics_tuning.py`): within 3 cents of full on the violin, viola and cello (the cello's B6,
which doesn't speak at full rate, aside), the fundamental below them a few dB less far down.

Fast random playing (notes, bends, 44.1 and 48 kHz; at the bridge, over the fingerboard,
plucked, harmonics, and up to an octave and a half past the top): the loudest 50 ms never more than
0.4 dB above full's, and every passage falls silent as at full.
