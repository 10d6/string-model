// Viola data (Phase 10). A first viola from the research alone
// (instrument-research docs/bowed_strings/viola_modelling_data.md, "viola
// doc" below; its §9 is the preset this follows): Thomastik Dominant strings
// at 0.37 m, the body modes makers and Hutchins report (A0 and B1 3-4
// semitones above the open G and D), the bridge hill the radiation points to,
// and the library-mic response fitted from the Iowa MIS 2012 viola
// (anechoic, stereo). Everything a player does (the force law, attacks,
// swell, hand) is the violin's for now: the viola's A, D and G strings carry
// the violin's impedances, and only the C goes beyond them (docs/HISTORY.md
// "Phase 10"). [T] marks tuning guesses.
#pragma once

#include "../InstrumentDef.h"
#include "../data/ViolaBowNoise.h"
#include "../data/ViolaOnsets.h"
#include "../data/ViolaRadiation.h"

namespace sm {

// The Iowa MIS violas' onsets (free of restrictions; tools/make_onsets_iowa.py).
inline const OnsetBank& violaOnsets() {
  static const OnsetBank b = [] {
    OnsetBank o;
    o.data = viola_onsets::kData;
    o.scale = viola_onsets::kScale;
    o.hz = viola_onsets::kHz;
    o.midi = viola_onsets::kMidi;
    o.dynVel = viola_onsets::kDynVel;
    o.env = viola_onsets::kEnv;
    o.envLen = viola_onsets::kEnvLen;
    o.envRate = static_cast<float>(viola_onsets::kEnvRate);
    o.notes = viola_onsets::kNotes;
    o.dyns = viola_onsets::kDyns;
    o.bows = viola_onsets::kBows;
    o.len = viola_onsets::kLen;
    o.pre = viola_onsets::kPre;
    o.rate = static_cast<float>(viola_onsets::kRate);
    return o;
  }();
  return b;
}

// The held tone's missing bow noise (tools/bow_noise.py --instrument viola:
// both Iowa violas' arco against this synth, 10.6).
inline const BowNoiseTable& violaBowNoise() {
  static const BowNoiseTable t{data::viola::kBowNoiseHz, data::viola::kBowNoiseVel, &data::viola::kBowNoiseDb[0][0][0],
                               data::viola::kBowNoiseBands};
  return t;
}

inline const InstrumentDef& viola() {
  static const InstrumentDef d = [] {
    InstrumentDef v{
        "Viola",
        {
            // name, open note, Z0 (Dominant medium at 0.37 m, viola doc §2.1),
            // Z_R ~3.5 Z0 as the violin's [T], HF loss scale (wound strings
            // lose their treble faster; the violin's G for the silver-wound
            // G, the C more) [T]
            {"C", 48, 0.496f, 1.74f, 0.45f},
            {"G", 55, 0.325f, 1.14f, 0.55f},
            {"D", 62, 0.226f, 0.80f, 0.70f},
            {"A", 69, 0.181f, 0.64f, 0.85f},
        },
        // String damping (1/s): the measured totals from both Iowa violas'
        // pizzicato (viola doc §7.5: open 1.5 -> 20, stopped 6.6 -> 38 around
        // 1.3 kHz; the finger adds ~5 low, ~17 high). The bridge and body add
        // their own losses in the model: refitted with tools/partial_q.py in
        // 10.2. (1.2/s left plucked open strings ringing past the stress
        // test's 8 s.)
        {2.5f, 22.f, 1300.f, 14.f, 38.f, 0.1f},
        0.64f,  // hair length: a viola bow is about a violin bow's length (74-75 cm, viola doc §4.2)
        // The violin's force law (Demoucron, KB §11.5), scaled per string by
        // Z0 (forceZExp): the viola's A, D and G sit in the violin's range.
        0.22f,
        0.35f, 0.13f, 0.07f,
        10.0f,  // ff on the C needs ~2.3x the violin G's force (viola doc §4.2) [T]
        0.153f,  // bridge force -> output: tests/viola.json through the Library Mic (Smooth) as loud (60 Hz-8 kHz) as the violin's tests/legato-scale.json [T]
        // The body at the bridge, fitted to a measured viola admittance (|Y_hh|:
        // Maestre, Scavone & Smith, SMAC 2013, a McGill viola; digitized in
        // instrument-research data/bridge_admittance/, CC BY 3.0; viola doc
        // §3.2, §9). The synth's violin sits within 2.8 dB rms of the violin
        // measured in the same rig (third-octave bands 160 Hz-4 kHz), so the
        // measurement's dB are read as re 1 s/kg; this viola fits its own to
        // 2.6 dB rms (tools/admittance_lab viola <csv>).
        // - A0 235 Hz (McGill 247, Iowa 221; viola doc §9), 0.025 s/kg as
        //   measured (-32 dB).
        // - B1- 361 Hz and B1+ 452 Hz, as measured (and as both Iowa violas'
        //   radiation): B1+ is the more mobile (-22.8 vs -25.7 dB). Their
        //   peaks here are ~2 dB above the measured peaks: Q 40 is sharper
        //   than the measured widths (Q 10-16, broadened by the support:
        //   lower bounds), and the band levels decide.
        // - 780, 925, 1057 Hz: the measured peaks above B1 (was a guess:
        //   the violin's x 0.8).
        // - CBR 320 and A1 400 weak [T] (not resolved in the measurement).
        // The low modes are 3-9 dB less mobile than the violin's, as measured
        // (viola Y_hh 3.8 dB below the violin's over 150-1000 Hz). 10.3's
        // B1- at 0.3 s/kg, weighted toward the C (a guess, to make a wolf),
        // was 15 dB above this measurement and is gone.
        {
            {235.f, 40.f, 0.025f},
            {320.f, 30.f, 0.020f},
            {361.f, 40.f, 0.065f},
            {400.f, 40.f, 0.030f},
            {452.f, 40.f, 0.095f},
            {780.f, 25.f, 0.036f},
            {925.f, 25.f, 0.047f},
            {1057.f, 25.f, 0.077f},
        },
        8,
        // Bridge hill: measured at 2.19 kHz (-3 dB span 1.97-2.42 kHz: Q ~5;
        // the violin in the same rig 2.36 kHz). Its level set with the dense
        // band's by the fit above. (Was 1.7 kHz, from radiation peaks.)
        {2200.f, 5.f, 0.09f},
        1150.f, 6000.f, 120.f,  // above the measured 1057 Hz mode; the violin's spacing x 0.8 [T]
        0x710a5u,
        {1.f, 1.f, 1.f, 1.f},
        {1.0f, 0.9f, 0.6f, 0.6f},  // ff lift (calibrate_force.py): stopped notes at ff sat at their window's floor
        {-0.6f, -0.2f, 0.f, 0.f},  // pp lift (calibrate_force.py): the C's pp window lies below the law's force
        {11.75f, 5.9f, 2.5f, 3.1f},  // 12.4: 17.5 / 13.5 / 7.8 / 6.5 before the friction's heat change; open-string allowance (open_strings.py --instrument viola; refitted with the measured body, whose stiffer bridge flattens the open strings less)
        data::kViolaRadiationHz, data::kViolaRadiationDb, data::kViolaRadiationCount,
        195.f,  // the Iowa violas radiate ~20 dB less below ~190 Hz (viola doc §7.3-7.4): the C string's weak fundamental
        1.66f,  // Modelled vs Library Mic (Smooth), 300 Hz-5 kHz: the same +1.5 dB as the violin's [T]
        0.37f,  // viola doc §2.1 (36-39.5 cm on full-size violas)
        {1.f, 1.f, 0.8f, 0.5f},  // silver C and G, aluminium-wound D and A (Dominant) [T]
        0.13e-3f,                // [T]
    };
    // Radiation (viola doc §8): less directive than the violin, about
    // omnidirectional below the 630 Hz band; held as a violin (the
    // violinist's posture, its head and torso shades); a body ~15% larger.
    v.shape.lowestHz = 150.f;
    v.shape.monopoleHz = 630.f;
    v.shape.radius = 0.23f;
    v.shape.beamFromHz = 800.f;
    v.shape.calibFromHz = 100.f;
    v.shape.a0Hz = 230.f;
    v.shape.nasalHz = 880.f;  // the violin's region x 0.8 [T]
    // The hand: the violin's; vibrato widens above the open D, as the
    // violin's does above its open A (a fifth lower) [T].
    v.hand.vibRefNote = 62;
    // The C string at ff (calibrate_force.py, 10.2): the violin's law puts a
    // 0.35 m/s bow at beta 0.04, where the C (Z0 1.5x the violin G) has no
    // Helmholtz window at any force (tools/window_map.py --instrument viola:
    // none below beta 0.11 at 0.35 m/s, none at all at 0.5; at 0.23 m/s
    // windows down to beta 0.04, at 3-10 N). A contact floor rising with the
    // bow's speed (the cello's way) held ff there but left it quieter than mf:
    // the sustain keeps the contact point and slows the bow, so the level
    // (v_b / beta) fell. Instead the C's bow stays at or under 0.25 m/s,
    // nearer the bridge (beta >= 0.045), and its force rises (ffLift) [T].
    v.vbMax[0] = 0.25f;
    v.limitBeta = true;
    v.betaFloorA[0] = 0.045f;
    // The wolf (viola doc §5) sits on the most mobile low mode: B1+ at
    // 452 Hz on the measured viola (A4-Bb4, where some players report
    // viola wolfs; Hutchins' E-F#4 is B1-).
    // Pizzicato's second polarisation (10.5, tools/pizz_decay.py --iowa on
    // both Iowa violas, mf/ff, 90 notes): the violin's (2.5x the string's
    // T60, as loud as the horizontal) let the second stage fall at -68 dB/s
    // (Iowa -29) and score 1.50. A longer, weaker one carries the slow stage:
    // 4x at 0.3 scores 0.92 (early -118 / -107, late -43 / -29 dB/s, level at
    // 1 s -55.6 / -51.3 dB). Longer still fits the envelope better (6x at 0.2:
    // 0.83) but, as on the cello, pulls every partial's decay off the
    // recordings (partial_q.py, stopped Q 1-2 kHz 409 vs 224; at 4x 289) [T].
    v.vertT60 = 4.f;
    v.vertGain = 0.3f;
    v.wolfMode = 4;
    // The held tone's bow noise (MODEL.md "The held tone's noise"): the
    // measured missing part, 1-4 kHz 5-15 dB (10.6) [T: the trim].
    // The attack swell (10.6): the violin's table, deeper at f and ff. Both
    // references put the viola's loud attacks slower than the violin's table
    // makes them: rise to within 3 dB of the held level 70-100 ms
    // (Philharmonia violist, measured only) and 190-300 ms (Iowa pre-2012,
    // no vibrato), the synth 18-67 ms [T].
    {
      const float db[6] = {18.5f, 20.f, 14.f, 14.f, 12.f, 11.f};
      for (int i = 0; i < 6; ++i) v.swellDb[i] = db[i];
    }
    // mp at 14 dB, not the violin's 23 (10.8): the violist's mp notes rise
    // faster than their p (84 against 195 ms; the synth's 164).
    // ...and above C4 (10.8). Scored against the held note (EVALUATION.md
    // "The attack's scale"), the high notes started too loud too soon: C6+
    // loud was within 3 dB in 45 ms against the Philharmonia violist's 108,
    // its attack's mids +14 % (soft +30 %). The swell grows x2^0.35 longer
    // and x2^0.8 deeper per octave (at most x2): perceptual score 36.4 ->
    // 33.7, attack 35.1 -> 32.2, C6+ 45.6 -> 40.2. Shorter and deeper scored
    // worse (C6+ 47-49, the 80-250 ms window), though the time to within
    // 3 dB now overshoots (C6+ loud 174 ms against 86: the recordings' level
    // arrives early, their treble late) [T].
    v.swellPitchRef = 60.f;
    v.swellTPerOct = 0.35f;
    v.swellDbPerOct = 0.8f;
    v.swellPitchMax = 2.f;
    // Recorded onsets (10.8; MODEL.md "Recorded onsets"): the Iowa violas'
    // (tools/make_onsets_iowa.py). Level fitted with tools/onset_level.py
    // --instrument viola: the onset 40-120 ms in re its note, synth against
    // the Iowa runs, median per string within 0.1 dB (at the cello's 0.19 it
    // was 8.5 dB short; the G 6.6 dB shorter than the rest, the A 4.9 over).
    // Above C5 -12 dB per octave: the Iowa player's high ff attacks are
    // raucous, and at full level the synth's C6+ attacks came out 7-16 dB
    // more aperiodic than both recordings (attack_sustain.py) [T].
    v.onsets = &violaOnsets();
    v.onsetGain = 0.5f;
    {
      const float trim[4] = {-3.2f, 6.6f, 3.f, -4.9f};
      for (int i = 0; i < 4; ++i) v.onsetTrimDb[i] = trim[i];
    }
    v.onsetPitchRef = 72.f;
    v.onsetDbPerOct = -12.f;
    v.bowNoise = &violaBowNoise();
    v.bowNoiseTrimDb = 22.f;
    // The body-force term (the assistant presses harder on notes on a body
    // resonance) at the cello's gentler setting: the violin's 25 counted most
    // notes of these heavier strings and leaned into B1- (calibrate_force.py
    // unchanged, mean margin 0.56).
    v.bodyForceK = 4.f;
    // String Colour: the two Iowa violas where both agree (docs/MODEL.md "String colour"):
    // the C fuller, the A brighter, the G duller on top.
    setStringColour(v, {{0.f, 0.f, 2.6f, 1.4f, -0.1f, -0.8f, 0.f},
                        {0.f, 0.f, 0.f, 0.9f, 0.f, -2.6f, -2.6f},
                        {0.f, 0.f, -0.4f, -0.6f, 0.f, 0.f, 0.f},
                        {0.f, 0.f, -1.8f, -1.2f, 0.f, 3.3f, 2.4f}});
    // Ponticello Style's ordinario kind (InstrumentDef::pontOrdLine): the C lightest
    // (raucous at ff above 0.4, slipping at mf under 0.3; its middle is rough at ff
    // too), the A heaviest (E5 slips at mf under 0.7) (tools/ponticello.py --style 0) [T].
    v.pontOrdTuneCents[0] = 6.5f;
    v.pontOrdTuneCents[1] = 4.f;
    v.pontOrdTuneCents[2] = 3.5f;
    v.pontOrdTuneCents[3] = 1.f;
    v.pontOrdLine[0] = 0.4f;
    v.pontOrdLine[1] = 0.55f;
    v.pontOrdLine[2] = 0.55f;
    v.pontOrdLine[3] = 0.55f;  // 0.7 before the friction's heat change (12.4)
    v.glassyJitSd = 0.25f;  // glassy unsteadiness: Poppy Crum's violin pairs (InstrumentDef::glassyJitSd); the viola as the violin (no data)
    v.glassyDepth = 0.7f;   // the glassy kind's depth (InstrumentDef::glassyDepth)
    // Flattening that follows the force (InstrumentDef::flatExcess): how much more
    // this model's open strings flatten per newton than the real string, at dynamics
    // 0, 0.125 .. 1 [fitted: tools/pressure_pitch.py --fit, 13.1b].
    {
      const float e[4][9] = {{28.9f, 21.1f, 12.8f, 5.7f, 2.7f, 1.9f, 1.9f, 1.9f, 1.9f},
                          {47.8f, 34.2f, 22.4f, 15.2f, 4.5f, 0.9f, 2.4f, 2.4f, 2.4f},
                          {41.2f, 28.9f, 19.5f, 10.1f, 4.3f, 1.1f, 1.3f, 1.5f, 0.5f},
                          {27.3f, 19.0f, 15.4f, 8.2f, 4.8f, 2.9f, 0.0f, 0.0f, 3.2f}};
      for (int i = 0; i < 4; ++i)
        for (int k = 0; k < 9; ++k) v.flatExcess[i][k] = e[i][k];
    }
    return v;
  }();
  return d;
}

}  // namespace sm
