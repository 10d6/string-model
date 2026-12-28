// Double bass data (Phase 11). A first bass from the research alone
// (instrument-research docs/bowed_strings/double_bass_modelling_data.md, "bass
// doc" below; its §9 is the preset this follows): Thomastik Spirocore
// Orchestra ¾ strings at 1.04 m, the measured pizzicato losses of two Iowa
// basses, the body modes the Iowa Krutz bass radiates, the bridge hill
// Askenfelt reports, and the library-mic response fitted from the Iowa MIS 2012
// bass (anechoic, stereo), extended below 55 Hz by the measured weakness of
// its lowest fundamentals (bass doc §7.4; tools/extend_low.py). Everything a
// player does (the force law, attack lift) is the cello's, the swell and bow
// noise fitted to the Iowa basses (11.6): the bass
// G (1.47 kg/s) is about the cello C (1.46), and the cello brought the
// per-string tools (docs/HISTORY.md "Phase 11"). [T] marks tuning guesses.
#pragma once

#include "../InstrumentDef.h"
#include "../data/BassBowNoise.h"
#include "../data/BassRadiation.h"

namespace sm {

// The held tone's missing bow noise (tools/bow_noise.py --instrument bass:
// both Iowa basses' arco against this synth, 11.6).
inline const BowNoiseTable& bassBowNoise() {
  static const BowNoiseTable t{data::bass::kBowNoiseHz, data::bass::kBowNoiseVel, &data::bass::kBowNoiseDb[0][0][0],
                               data::bass::kBowNoiseBands};
  return t;
}

inline const InstrumentDef& bass() {
  static const InstrumentDef d = [] {
    InstrumentDef b{
        "Double Bass",
        {
            // name, open note, Z0 (Spirocore Orchestra medium ¾ at 1.04 m, bass
            // doc §2.1: within Guettler's ranges), ZR ~3.3 Z0 as the cello's
            // [T], HF loss scale: all four wound, as the cello's C [T]
            {"E", 28, 3.78f, 12.5f, 0.80f},
            {"A", 33, 2.74f, 9.0f, 0.80f},
            {"D", 38, 1.99f, 6.6f, 0.80f},
            {"G", 43, 1.47f, 4.85f, 0.80f},
        },
        // String damping (1/s): low, high, transition Hz; finger low, high;
        // bridge share. Fitted to every partial's decay in both Iowa Krutz
        // pizzicato sets (singles and runs, mf/ff, 375 notes, 5,500 stopped
        // partials; tools/partial_q.py --instrument bass, 11.2): the synth's
        // stopped damping per partial within ~20% of the recordings' from 40 Hz
        // to 1.4 kHz, except near the body modes at 80-150 Hz (0.6-0.7x: the
        // body's job, 11.3) and 1.4-2 kHz (1.4x: the recordings' damping levels
        // off there, a shelf can't); open strings within ~30%. The measured
        // totals (bass doc §7.5: stopped 2.7 -> 32/s at 0.9 kHz) start the rise
        // too early for this model, whose second polarisation carries part of
        // every decay (the cello's and viola's lesson): a later, steeper rise,
        // and the finger takes ~45% of the treble's loss (on the recordings,
        // open strings lose ~60% of what stopped notes do at 0.5-1.4 kHz).
        // The Wurlitzer bass agrees (stopped Q per band 87 / 204 / 168 / 228,
        // the synth 108 / 188 / 191 / 196). 11.5: low 4.5 -> 3.0 with the
        // vertical polarisation below (stopped notes under 80 Hz started at
        // -46 dB/s, the recordings -30).
        {3.0f, 52.f, 1450.f, 0.8f, 46.f, 0.1f},
        0.55f,  // hair length: a French bass bow's stick is ~66-70 cm (bass doc §4.2) [T]
        // The cello's force law (the violin's Demoucron law scaled by Z0,
        // forceZExp 1): 2.6x the cello C's force on the E. Schelleng's F_min
        // grows as Z0^2 (6.7x, bass doc §4.2): string_lab sweep decides (11.2).
        0.22f,
        0.35f, 0.13f, 0.07f,
        40.0f,  // [T]: twice the cello's clamp
        // Bridge force -> output: set so tests/bass.json through the Library Mic
        // (Smooth) is as loud (60 Hz-8 kHz) as the violin's
        // tests/legato-scale.json [T].
        0.034f,
        // The body at the bridge (11.3). No bass admittance has been measured
        // (bass doc §10); the modes are where the Iowa Krutz bass's pizzicato
        // partials lose more than their neighbours (tools/partial_q.py, stopped
        // partials within 3%: 82 Hz 1.4x, 92 (T1) 1.3x, 107 1.7x, 130 1.1x,
        // 145 1.2x; A0 0.9x), which includes 82 and 107 Hz, where the
        // radiation dips (bass doc §3.1, §7.1): modes that load the strings
        // but radiate little. The mobilities can't be fitted from those
        // ratios: in this model a mode damps the horizontal polarisation, and
        // the slow vertical one carries the decay the tool measures (11.5 fits
        // it). A fundamental right on T1 now decays 3x faster than its
        // neighbours; at 0.06 the string and body modes split and the tracked
        // partial decays slower. More mobile modes also cost bowing windows
        // near them (at 0.015-0.02 the 82 Hz mode took the open E's at mp:
        // tools/calibrate_force.py). So: low mobilities, broad modes (Q 20), T1
        // the most mobile, and no wolf at Body Coupling 1 (the owner's choice;
        // neither Iowa bass has one, §5; F#2 held at velocities 55-115 on the A
        // and D strings: no beating). T1 is set by the wolf it gives at Body
        // Coupling 2 (the "Double Bass, Wolfy" preset): F#2 on the A string
        // beats 2.7-3.0 dB at 2.6-4.4 Hz at every velocity, the D's at some;
        // at 0.02 (0.04 doubled) it beat only now and then. The Wolf
        // Eliminator (on T1) removes it [T].
        {
            {67.f, 30.f, 0.006f},
            {82.f, 20.f, 0.008f},
            {92.f, 20.f, 0.03f},
            {107.f, 20.f, 0.008f},
            {130.f, 20.f, 0.006f},
            {145.f, 20.f, 0.006f},
            {177.f, 40.f, 0.005f},
            {414.f, 40.f, 0.006f},
        },
        8,
        // Bridge hill: 0.5-1 kHz (Askenfelt; a French bass bridge's first mode
        // ~700 Hz clamped), the Iowa radiation's peak at 1.14 kHz; 0.9 kHz,
        // Q 2.5 (bass doc §3.2, §9) [T: the level].
        {900.f, 2.5f, 0.02f},
        // Dense band from 400 Hz, every ~60 Hz [T]: from 200 Hz (the bass
        // doc's guess) the pizzicato's two-stage decay doesn't move
        // (tools/pizz_decay.py, 205 notes: the same score to two decimals).
        400.f, 3000.f, 60.f,
        0xba55u,
        // Force trim: string_lab sweep (stick test, 0.1 m/s) puts the E's window
        // ~4x the G's force at beta 0.065, where Z0 alone gives 2.6x
        // (F ~ Z0^1.47 across the bass's strings): the heavier strings a little
        // more (calibrate_force.py, 11.2: 1.2 on the E left its ff raucous).
        {1.55f, 1.3f, 1.13f, 1.f},
        {1.0f, 0.9f, 1.6f, 1.4f},  // ff lift (calibrate_force.py): the D and G need more at ff (their fast bows), the A less; 11.x +0.6 (the faster ff bow)
        {-0.3f, -0.4f, 0.f, 0.f},  // pp lift (calibrate_force.py): the E's and A's pp windows lie a little below the law's force
        {17.7f, 13.2f, 20.f, 15.f},  // 12.4: 15 / 12 / 14 / 11 before the friction's heat change; open-string allowance (open_strings.py --instrument bass, 11.2; 11.x: 26/22/17/14 -> these, the slip drop flattens less): the heavy strings flatten most
        // The radiation target (11.4): the library curve below 800 Hz plus the
        // Modelled output's residual there, the Pickup's measure above (both
        // against the Iowa Krutz singles and runs, averaged; tools/combine_target.py,
        // docs/MODEL.md "The double bass"): every half octave within ±2 dB of
        // the recordings (the singles ±1.8, the runs ±2.8).
        data::kBassRadiationHz, data::kBassRadiationDb, data::kBassRadiationCount,
        // Low cut: the target drops 22 dB between 51.4 and 48.4 Hz (bass doc
        // §7.4), and at 50 Hz the Chebyshev's corner let E1-G1 through 6-18 dB
        // too strong. At 53 Hz C1-F1's fundamentals (re partials 2-4, steady
        // notes) are within ~1 dB of the Krutz singles (C#1 -6); F#1-A#1 stay
        // 8-12 dB strong (one or two takes each; at 56 Hz E1-F1 went 4 dB weak).
        53.f,
        0.93f,  // Modelled vs Library Mic (Smooth), 300 Hz-5 kHz: the same +1.5 dB as the violin.s (11.4) [T]
        1.04f,  // bass doc §2.1 (¾ size; 1.02-1.11 m)
        {1.f, 1.f, 1.f, 1.f},  // all four wound (steel rope core) [T]
        0.25e-3f,              // [T]
    };
    // Every string is prepared for 30 Hz: E1 is 41 Hz and keys down to A0
    // (27.5 Hz) are played (Performer). The delay lines hold half a period and
    // round up to a power of two, so at 96 kHz they reach ~12 Hz (a bend two
    // octaves under E1), in the same memory as the 40 Hz of the others.
    b.lowestHz = 30.f;
    // Pizzicato's two stages (11.5; tools/pizz_decay.py --iowa, the Krutz
    // singles and runs, 205 notes, against bass doc §7.5): the late stage is
    // the vertical polarisation. On the recordings it is 4x slower than the
    // early stage on open strings (-24 / -6 dB/s) and 2.6x on stopped notes
    // (-55 / -21): the finger damps it much more than the early stage. So the
    // vertical decays 6x slower than the horizontal in its low partials, 3x
    // in its treble (the late stage is the low partials; at 6x the open
    // strings' treble rang 2-3x too long in partial_q.py), with the finger's
    // low loss 6x its share; 0.4 of the horizontal's level. Synth / real,
    // early / late dB/s and level at 1 s: open -25 / -12 / -16.5 vs -32 / -6
    // / -19 (11.4: late -20); stopped under 80 Hz -35 / -19 / -24 vs -30 /
    // -19 / -25; 80-200 Hz -44 / -19 / -27 vs -54 / -20 / -32; 200-400 Hz -69
    // / -24 / -36 vs -58 / -23 / -32. The Wurlitzer: score 0.51 (11.4 0.57),
    // open -27 / -12 / -17 vs -26 / -11 / -19.
    b.vertT60 = 6.f;
    b.vertGain = 0.4f;
    b.vertFinger = 6.f;
    b.vertHighT60 = 3.f;
    // The output's brightness tilt (11.4; tools/brightness_spread.py
    // --instrument bass --iowa ~/data/iowa/bass-runs/wav/arco, 79 pp/ff pairs):
    // the Krutz bass brightens only +1.3 / +1.4 dB at 2-4 / 4-8 kHz from pp to
    // ff (bass doc §7.2: no brightening), the violin's 5 dB tilt gave +2.5 /
    // +4.4; 1 dB gives +1.0 / +1.6 (0: +0.6 / +0.8; 2: +1.4 / +2.3). The low
    // end's share moves as the recordings' (-0.3 vs -0.5 / -0.3). 11.x: with
    // the bass's own dynamics law the faster ff bow brightens by itself:
    // 0.5 dB gives +1.1 / +1.7, the low end -2.1 / -1.3 (recordings -0.5 /
    // -0.3; the tilt barely moves it: the ff bow's own spectrum).
    b.tiltDb = 0.5f;
    b.halfTrebleDb = 0.f;  // (String Rate Half: within 0.9 dB without)
    // Radiation (bass doc §8): omnidirectional to ~200 Hz, a body ~1.1 m tall;
    // below 200 Hz strongest low and to the front, 200-750 Hz near +11
    // degrees, above 750 Hz to the front and up (Pätynen & Lokki). The
    // bassist stands behind and a little left of the bass: the cello's shades,
    // the back's much weaker (Brown: the front ~5 dB above the back overall;
    // considerable back radiation near 500 Hz). 11.4 (radiation_lab
    // directivity): with backDb 10 the back sat 13-20 dB under the front above
    // 1 kHz; at 4 dB, 500 Hz front -0.1 / back -1.0 dB re the sphere mean, and
    // 7-9 dB front over back above 1 kHz; omnidirectional below 250 Hz (DI 0.9 dB).
    b.shape.lowestHz = 40.f;
    b.shape.monopoleHz = 200.f;
    b.shape.radius = 0.6f;
    b.shape.beamEl = 0.19f;
    b.shape.beamFromHz = 750.f;
    b.shape.calibFromHz = 30.f;
    b.shape.a0Hz = 67.f;
    b.shape.nasalHz = 380.f;  // the violin's region x the hill's ratio (0.9 / 2.6 kHz) [T]
    {
      const float head[3] = {-0.6f, 0.25f, 0.76f}, torso[3] = {-0.96f, 0.15f, 0.2f};
      for (int i = 0; i < 3; ++i) b.shape.head[i] = head[i], b.shape.torso[i] = torso[i], b.shape.back[i] = torso[i];
    }
    b.shape.headCos = 0.77f;
    b.shape.torsoDb = 0.f;
    b.shape.backDb = 4.f;
    b.shape.backHz = 300.f;
    b.shape.backCos = 0.f;
    // Each mode's pattern is mostly random (the cello's 0.4 follows the
    // smooth envelope for its narrow note-to-note spread, KB §12.1). With 0.4
    // the modes' shared, same-sign residues added up at every slip: one sharp
    // treble click per period, heard on C1-A1 (33-55 Hz) as a rattle, its
    // crest (peak over RMS above 1 kHz, per 100 ms) 16-20 dB against the
    // recordings' 11.5-13.4 (Philharmonia and Iowa Krutz, E1-A1); random
    // signs spread each slip into a burst ringing ~10 ms, as in the
    // recordings. 0.1: the E string 12.6-14.5 (recordings 12.3-13.4); 0
    // overshoots up the range (8-10 dB from G2, the recordings 11-12) [T].
    b.shape.smoothShare = 0.1f;
    // The hand (Simandl, in the neck positions): first, second and fourth
    // fingers a semitone apart, so the hand spans a whole tone and a half
    // position reaches a semitone below. A shift up lands on the first
    // finger, a shift down on the fourth, so the hand lies ahead of the line
    // (instrument_lab hand: a two-octave scale up and down, 8 shifts; the
    // second and first finger gave 14). Thumb position from the octave. Tuned
    // in fourths: a slur stays on its string up to the next string's open
    // note. Narrow chords; vibrato widens above the open G (its rate and depth
    // are the presets': 5.2 Hz, 19 cents, bass doc §6) [T].
    b.hand.reachBelow = 1.f;
    b.hand.reachAbove = 2.f;
    b.hand.upFinger = 0.f;
    b.hand.downFinger = 2.f;
    b.hand.chordSpan = 4;
    b.hand.vibRefNote = 43;
    b.hand.stayReach = 5;
    b.hand.thumbFrom = 11.f;
    b.hand.thumbReach = 5.f;
    // The E and A (December 2026; docs/EVALUATION.md "Period doubling and
    // slip regularity"): Rosin Noise at half the control, their contact point
    // 0.07 / 0.06 to 0.15 (was 0.03-0.075 / 0.04-0.12), and a level law on
    // their output. The windows below were measured with the full Rosin
    // Noise, which on these strings breaks the Helmholtz motion where
    // bassists bow (beta ~1/7, bass doc §4): with half of it the open E at
    // beta 0.14, 0.1 m/s holds clean Helmholtz from 1.4 to 5.6 N (the bass
    // doc's scaled window: 2.8-10.6 N), and the E-string attacks no longer
    // spend 0.3-0.5 s period-doubled (the 15-25 Hz flutter heard as
    // roughness; tools/attack_doubling.py: 9 of 42 Krutz notes before, none
    // after). Away from the bridge the E has no window at a fast bow either
    // (0.2-0.3 m/s: multiple slipping at 4-64 N), so its bowing can't get
    // louder: the level law (InstrumentDef::levelDbPerDyn) gives the E and A
    // the Krutz runs' pp/mf re ff and string balance (tools/dynamic_range.py:
    // E -9.1 / -4.2, +3.0 re the G; recordings -8.6 / -3.5, +3.1). The D and
    // G keep the full noise (clean at it: 0 of 46) [T].
    // The slip drop (hFloor 0.6, MODEL.md "The bass's slip drop") then gave
    // the E and A windows at a fast bow (0.22 m/s: beta 0.11-0.2 from 2-14 N
    // up; before, 25-80 N near the bridge and none beyond beta 0.13), so the
    // bass now plays the bass doc's recipe (§6.5) instead of the violin's
    // law: its own v_b / beta law (ratioA, ratioB) and speed (5 cm/s x
    // e^(2d)), at velocities 45 / 80 / 110 v_b 0.11 / 0.16 / 0.22 m/s and
    // beta ~0.15 / 0.13 / 0.11 (clamped to betaCeil). The level law is only
    // the string balance now (no slope; levelTrimDb +4.2 dB on all four, so
    // ff stays as loud as before, pizzicato untouched). Measured (11.x):
    // pp / mf re ff E -9.0 / -4.2, A -8.9 / -4.1, D -7.8 / -4.1, G -9.0 /
    // -4.2 dB (Krutz runs -8.6 / -3.5, -7.8 / -3.9, -9.5 / -3.2, -9.8 /
    // -2.2; the D and G had half that range); ff balance re the G +2.9, +1.9,
    // +1.1 (+3.1, +1.9, +1.0); calibrate_force.py mean margin 0.57 at
    // d 0.3-0.9, all straddling 0 (d 0: one-step misses on five notes, as
    // before); f - p brightening at 2-4 / 4-8 kHz +1.1 / +1.7 dB (Krutz
    // +1.3 / +1.4; before -0.1 / 0.0), tiltDb 1 -> 0.5; no period-doubled
    // attack (attack_doubling.py: 0 of 42).
    // The text below is the earlier fit, kept for its measurements.
    // The playability assistant on these strings (11.2; tools/calibrate_force.py
    // --instrument bass, the stick test, and tools/window_map.py --instrument
    // bass). The coupled windows: the E speaks cleanly only with a slow bow
    // near the bridge (~0.1 m/s, beta 0.03-0.08, 6-33 N; at 0.2 m/s it needs
    // 44-80 N, and beyond beta 0.1 it has none), the A a little higher (beta
    // up to 0.12-0.15; spotty at 0.2 m/s); the D and G have wide windows. So:
    // - force ~Z0 (the cello's law) with the E trimmed up (forceTrim);
    // - the E's bow at most 0.12 m/s and its contact point 0.03-0.075, the
    //   A's at most 0.15 m/s; their level comes from force and contact point
    //   (the arm's weight: a bass bow weighs twice a violin bow on strings
    //   10-20x the impedance, bass doc §4.2). vbMax now wins over the law's
    //   beta >= 0.02 speed, which put the E's ff bow at 0.18-0.22 m/s
    //   (no window: raucous at every dynamic);
    // - the D and G at most 0.3 m/s, their contact floor rising gently with
    //   the speed (a fast bow near the bridge has no window), so ff can come
    //   nearer the bridge than mf;
    // - the cello's slow pp bow (5 cm/s x 2^(1-d)), a little faster on the D
    //   and G (x 1.4).
    // Mean margin 0.17, worst -0.4 (seven cells at pp-mf one or two Pressure
    // steps off 0; 11.1: no window at any dynamic on the E, mf and ff off
    // on the A). The dynamic range (tools/dynamic_range.py: velocities
    // 45 / 80 / 110 vs the Iowa Krutz runs' pp / mf / ff) is half the
    // recordings': pp re ff E -4.8, A -1.1, D -4.5, G -5.7 dB (Iowa -8.6,
    // -7.8, -9.5, -9.8; 11.1 -1.7 to -2.0, mf louder than ff); ff balance re
    // the G: E +4.6, A +2.0, D +1.7 (Iowa +3.1, +1.9, +1.0). mf and ff both
    // sustain at the violin's long-note speed (Performer kLongVb), and the
    // heavy strings' windows don't allow ff nearer the bridge at speed:
    // the model's limit here, as on the cello's C (docs/PLAN.md "Backlog") [T].
    b.forceZExp = 1.0f;
    b.bodyForceK = 4.f;
    b.vbPP = 0.05f;
    b.vbGrowth = 2.0f;
    b.ratioA = 0.24f;
    b.ratioB = 2.87f;
    {
      const float floorA[4] = {0.07f, 0.06f, 0.045f, 0.035f}, floorB[4] = {0.f, 0.2f, 0.1f, 0.1f}, ceil[4] = {0.17f, 0.17f, 0.13f, 0.15f};
      const float vbMax[4] = {0.25f, 0.25f, 0.3f, 0.3f}, ppScale[4] = {1.f, 1.f, 1.f, 1.f};
      const float levelSlope[4] = {0.f, 0.f, 0.f, 0.f}, levelTrim[4] = {2.3f, 0.3f, 3.3f, 4.2f};
      for (int s = 0; s < 4; ++s) {
        b.betaFloorA[s] = floorA[s];
        b.betaFloorB[s] = floorB[s];
        b.betaCeil[s] = ceil[s];
        b.vbMax[s] = vbMax[s];
        b.vbPPScale[s] = ppScale[s];
        b.rosinScale[s] = s < 2 ? 0.5f : 1.f;
        b.levelDbPerDyn[s] = levelSlope[s];
        b.levelTrimDb[s] = levelTrim[s];
      }
    }
    b.hFloor = 0.6f;  // the E's window at 0.25 m/s (MODEL.md "The bass's slip drop")
    b.limitBeta = true;
    // The bow's flattening of stopped notes (Intonation Style 0, no vibrato,
    // held 0.9-1.9 s, velocities 45 / 80 / 110): E -9 / -15 / -22 cents, A
    // -4 to -5, D -1 to -5, G ~0. The player hears it and stops the note a
    // little higher (only while bowed), as on the cello's C [T]. With the
    // slip drop and the lighter, further bow (11.x) the E flattens ~10 cents
    // less: refitted so each string averages ~0 over the three velocities
    // (E -6 to +4, A -2 to +4, D -3 to +4, G within 1 cent).
    {
      const float t[4] = {4.f, 3.f, 2.f, 0.f};
      for (int i = 0; i < 4; ++i) b.stoppedTuneCents[i] = t[i];
    }
    // The Wolf Eliminator acts on T1 (92 Hz, F#2), the bass's most mobile
    // low mode (bass doc §5).
    b.wolfMode = 2;
    // Attacks from the air: the cello's lift.
    b.attackLift = 1.f;
    b.attackLiftTau = 0.05f;
    b.attackVary = 0.2f;
    // The attack swell, fitted to the Iowa Krutz runs (pp/mf/ff at
    // velocities 45/80/110; tools/attack_sustain.py --instrument bass): the
    // cello's depths at full Attack Swell scale (its 0.35 was by ear, against
    // recorded onsets the bass doesn't have), mf less deep, the soft and loud
    // ones half as long again. The bass starts its notes far under their level
    // (the first 60 ms 10-17 dB under, within 3 dB after 70-370 ms; the cello's
    // swell left it 1-7 dB under in 6-170 ms). Through the swell the force
    // keeps the note's own dynamic's lift (swellLift 0): lifted toward pp's,
    // the E's start at mf sat over its window and stayed raucous for ~0.5 s
    // [T].
    {
      const float db[6] = {18.5f, 18.f, 22.f, 22.f, 20.f, 16.f}, t[6] = {0.54f, 0.45f, 0.45f, 0.4f, 0.27f, 0.18f};
      for (int i = 0; i < 6; ++i) b.swellDb[i] = db[i], b.swellT[i] = t[i];
    }
    b.swellLift = 0.f;
    // The held tone's bow noise (bassBowNoise above). At the cello's and
    // viola's trim (22 dB) the A, D and G stayed 3-5 dB under both Iowa
    // basses' noise per band: 25 [T]. The E at mf and ff is already noisier
    // than the recordings (its raucous starts), so its table adds ~nothing.
    b.bowNoise = &bassBowNoise();
    b.bowNoiseTrimDb = 23.7f;  // 11.x: 25 -> 23.7, the held tone measured +1.3 dB over the recordings with the slip drop
    // String Colour: the two Iowa basses (singles and runs) where both agree (docs/MODEL.md
    // "String colour"): the E and A fuller below 1 kHz, the G leaner and brighter.
    setStringColour(b, {{3.7f, 0.6f, 2.1f, 2.7f, -0.5f, 0.f, 0.f},
                        {0.5f, 1.1f, 0.6f, 0.f, -0.8f, 0.f, 0.9f},
                        {-0.8f, -0.1f, -0.9f, -0.7f, 0.2f, -0.8f, -0.2f},
                        {-3.3f, -1.6f, -1.7f, -2.1f, 1.0f, 1.5f, 0.f}});
    // Ponticello Style's ordinario kind (InstrumentDef::pontOrdLine): the players' line
    // on the A; the E a little under it (on the line it flattened 11-25 cents near the
    // bridge and was rough at mf); the D and G raucous on it at ff (tools/ponticello.py --style 0) [T].
    b.pontOrdLine[0] = 0.8f;
    b.pontOrdLine[1] = 1.f;
    b.pontOrdLine[2] = 0.55f;
    b.pontOrdLine[3] = 0.55f;
    b.pontOrdTuneCents[2] = 7.f;
    b.pontOrdTuneCents[3] = 6.5f;
    // Flattening that follows the force (InstrumentDef::flatExcess): how much more
    // this model's open strings flatten per newton than the real string, at dynamics
    // 0, 0.125 .. 1 [fitted: tools/pressure_pitch.py --fit, 13.1b].
    {
      const float e[4][9] = {{2.7f, 2.7f, 2.7f, 2.7f, 1.3f, 0.8f, 0.3f, 0.3f, 0.3f},
                          {10.5f, 9.1f, 9.8f, 5.2f, 1.4f, 0.3f, 0.3f, 0.6f, 0.8f},
                          {8.4f, 8.4f, 8.4f, 6.2f, 3.7f, 1.4f, 1.3f, 1.5f, 1.5f},
                          {12.4f, 12.4f, 12.5f, 8.3f, 5.8f, 2.3f, 0.9f, 2.6f, 1.2f}};
      for (int i = 0; i < 4; ++i)
        for (int k = 0; k < 9; ++k) b.flatExcess[i][k] = e[i][k];
    }
    return b;
  }();
  return d;
}

}  // namespace sm
