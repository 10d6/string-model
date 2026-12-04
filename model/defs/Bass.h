// Double bass data (Phase 11). A first bass from the research alone
// (instrument-research docs/bowed_strings/double_bass_modelling_data.md, "bass
// doc" below; its §9 is the preset this follows): Thomastik Spirocore
// Orchestra ¾ strings at 1.04 m, the measured pizzicato losses of two Iowa
// basses, the body modes the Iowa Krutz bass radiates, the bridge hill
// Askenfelt reports, and the library-mic response fitted from the Iowa MIS 2012
// bass (anechoic, stereo), extended below 55 Hz by the measured weakness of
// its lowest fundamentals (bass doc §7.4; tools/extend_low.py). Everything a
// player does (the force law, attacks, swell) is the cello's for now: the bass
// G (1.47 kg/s) is about the cello C (1.46), and the cello brought the
// per-string tools (docs/PLAN.md "Phase 11"). [T] marks tuning guesses.
#pragma once

#include "../InstrumentDef.h"
#include "../data/BassRadiation.h"

namespace sm {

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
        // the synth 108 / 188 / 191 / 196).
        {4.5f, 52.f, 1450.f, 0.8f, 46.f, 0.1f},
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
        // The body at the bridge. No bass admittance has been measured (bass
        // doc §10), so the frequencies are the modes the Iowa Krutz bass
        // radiates (§3.1, §7.1: A0 67, T1 92, 130, ~177, 414 Hz) and the
        // mobilities are estimated from its pizzicato (§7.5): stopped partials
        // within 4% of T1 lose ~1.9x the shelf's rate, ~2.7/s more, which a
        // string of Z0 ~2.7 kg/s at f0 ~60 Hz loses through a bridge
        // conductance of ~0.008 s/kg (sigma = 2 Z0 G f0), ~0.015 at the peak
        // of a Q 40 mode; near 130 Hz 1.4x (~0.006); near A0 less than the
        // shelf (an air mode, weak at the bridge). 11.3 fits them to the
        // excess loss itself [T]. These are 5-10x less mobile than the
        // cello's modes: no wolf by default (the owner's choice; neither Iowa
        // bass has one, §5).
        {
            {67.f, 30.f, 0.006f},
            {92.f, 40.f, 0.015f},
            {130.f, 40.f, 0.006f},
            {177.f, 40.f, 0.005f},
            {414.f, 40.f, 0.006f},
            {0.f, 0.f, 0.f},
            {0.f, 0.f, 0.f},
            {0.f, 0.f, 0.f},
        },
        5,
        // Bridge hill: 0.5-1 kHz (Askenfelt; a French bass bridge's first mode
        // ~700 Hz clamped), the Iowa radiation's peak at 1.14 kHz; 0.9 kHz,
        // Q 2.5 (bass doc §3.2, §9) [T: the level].
        {900.f, 2.5f, 0.02f},
        // Dense band from 400 Hz, every ~60 Hz [T]: the bass doc's statistical
        // band from ~0.2 kHz is a guess like the cello doc's ~400 Hz, which
        // doubled the cello's open-string decay rates: the pizzicato decides
        // (11.3).
        400.f, 3000.f, 60.f,
        0xba55u,
        // Force trim: string_lab sweep (stick test, 0.1 m/s) puts the E's window
        // ~4x the G's force at beta 0.065, where Z0 alone gives 2.6x
        // (F ~ Z0^1.47 across the bass's strings): the heavier strings a little
        // more (calibrate_force.py, 11.2: 1.2 on the E left its ff raucous).
        {1.55f, 1.3f, 1.13f, 1.f},
        {0.4f, 0.3f, 1.0f, 0.8f},  // ff lift (calibrate_force.py): the D and G need more at ff (their fast bows), the A less
        {-0.3f, -0.2f, 0.f, 0.f},  // pp lift (calibrate_force.py): the E's and A's pp windows lie a little below the law's force
        {26.f, 22.f, 17.f, 14.f},  // open-string allowance (open_strings.py --instrument bass, 11.2): the heavy strings flatten most
        data::kBassRadiationHz, data::kBassRadiationDb, data::kBassRadiationCount,
        50.f,   // below A0 (67 Hz): E1-G1's fundamentals radiate 26-32 dB under their second harmonics (bass doc §7.4) [T]
        1.21f,  // Modelled vs Library Mic (Smooth), 300 Hz-5 kHz: the same +1.5 dB as the violin's [T]
        1.04f,  // bass doc §2.1 (¾ size; 1.02-1.11 m)
        {1.f, 1.f, 1.f, 1.f},  // all four wound (steel rope core) [T]
        0.25e-3f,              // [T]
    };
    // Every string is prepared for 30 Hz: E1 is 41 Hz and keys down to A0
    // (27.5 Hz) are played (Performer). The delay lines hold half a period and
    // round up to a power of two, so at 96 kHz they reach ~12 Hz (a bend two
    // octaves under E1), in the same memory as the 40 Hz of the others.
    b.lowestHz = 30.f;
    // Radiation (bass doc §8): omnidirectional to ~200 Hz, a body ~1.1 m tall;
    // below 200 Hz strongest low and to the front, 200-750 Hz near +11
    // degrees, above 750 Hz to the front and up (Pätynen & Lokki). The
    // bassist stands behind and a little left of the bass: the cello's shades,
    // weaker (Brown: the front ~5 dB above the back overall; considerable
    // back radiation near 500 Hz) [T].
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
    b.shape.backDb = 10.f;
    b.shape.backHz = 300.f;
    b.shape.backCos = 0.f;
    b.shape.smoothShare = 0.4f;
    // The hand (Simandl, in the neck positions): first, second and fourth
    // fingers a semitone apart, so the hand spans a whole tone and a half
    // position reaches a semitone below; a shift lands on the first or
    // second finger. Thumb position from the octave. Tuned in fourths: a slur
    // stays on its string up to the next string's open note. Narrow chords;
    // vibrato widens above the open G [T: 11.6].
    b.hand.reachBelow = 1.f;
    b.hand.reachAbove = 2.f;
    b.hand.upFinger = 1.f;
    b.hand.downFinger = 0.f;
    b.hand.chordSpan = 4;
    b.hand.vibRefNote = 43;
    b.hand.stayReach = 5;
    b.hand.thumbFrom = 11.f;
    b.hand.thumbReach = 5.f;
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
    // the model's limit here, as on the cello's C (docs/PLAN.md) [T].
    b.forceZExp = 1.0f;
    b.bodyForceK = 4.f;
    b.vbPP = 0.05f;
    b.vbGrowth = 2.1f;
    {
      const float floorA[4] = {0.03f, 0.04f, 0.045f, 0.035f}, floorB[4] = {0.f, 0.2f, 0.1f, 0.1f}, ceil[4] = {0.075f, 0.12f, 0.12f, 0.12f};
      const float vbMax[4] = {0.12f, 0.15f, 0.3f, 0.3f}, ppScale[4] = {2.f, 2.f, 1.4f, 1.4f};
      for (int s = 0; s < 4; ++s) {
        b.betaFloorA[s] = floorA[s];
        b.betaFloorB[s] = floorB[s];
        b.betaCeil[s] = ceil[s];
        b.vbMax[s] = vbMax[s];
        b.vbPPScale[s] = ppScale[s];
      }
    }
    b.limitBeta = true;
    // The bow's flattening of stopped notes (Intonation Style 0, no vibrato,
    // held 0.9-1.9 s, velocities 45 / 80 / 110): E -9 / -15 / -22 cents, A
    // -4 to -5, D -1 to -5, G ~0. The player hears it and stops the note a
    // little higher (only while bowed), as on the cello's C [T].
    {
      const float t[4] = {14.f, 4.5f, 3.f, 0.f};
      for (int i = 0; i < 4; ++i) b.stoppedTuneCents[i] = t[i];
    }
    // The Wolf Eliminator acts on T1, the bass's most mobile low mode (bass
    // doc §5: a bass wolf, where there is one, is near G#2).
    b.wolfMode = 1;
    // Attacks from the air and the attack swell: the cello's [T: 11.6].
    b.attackLift = 1.f;
    b.attackLiftTau = 0.05f;
    b.attackVary = 0.2f;
    {
      const float db[6] = {18.5f, 18.f, 22.f, 28.f, 20.f, 14.f}, t[6] = {0.36f, 0.3f, 0.34f, 0.4f, 0.18f, 0.1f};
      for (int i = 0; i < 6; ++i) b.swellDb[i] = db[i] * (0.35f / 0.75f), b.swellT[i] = t[i];
    }
    return b;
  }();
  return d;
}

}  // namespace sm
