// Viola data (Phase 10). A first viola from the research alone
// (instrument-research docs/bowed_strings/viola_modelling_data.md, "viola
// doc" below; its §9 is the preset this follows): Thomastik Dominant strings
// at 0.37 m, the body modes makers and Hutchins report (A0 and B1 3-4
// semitones above the open G and D), the bridge hill the radiation points to,
// and the library-mic response fitted from the Iowa MIS 2012 viola
// (anechoic, stereo). Everything a player does (the force law, attacks,
// swell, hand) is the violin's for now: the viola's A, D and G strings carry
// the violin's impedances, and only the C goes beyond them (docs/PLAN.md
// "Phase 10"). [T] marks tuning guesses.
#pragma once

#include "../InstrumentDef.h"
#include "../data/ViolaBowNoise.h"
#include "../data/ViolaRadiation.h"

namespace sm {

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
        // Signature modes (viola doc §3.1, §9): A0 ~230 Hz (210-263 reported;
        // the Iowa violas' bump at 221 Hz), a weak CBR ~320 Hz, B1- 360 Hz (both
        // Iowa violas peak at 361 Hz; the wolf candidate), a weak A1 ~400 Hz,
        // B1+ 455 Hz (451-463 reported). Effective masses 1.2-1.5x the
        // violin's (no measurement; peak = Q / (m w)). Above them the
        // violin's 660-1150 Hz modes x 0.8 [T].
        // B1- (10.3): 0.3 s/kg at the C (m_eff ~60 g), weighted C 1 / G 0.9 /
        // D 0.6 / A 0.5 (a viola's wolf is strongest high on the C and on the
        // G, weaker on the D, viola doc §5; the order as the cello's wolf
        // mode, Zhang et al.) [T]. At the violin-like 0.14 no note wolfs at
        // all; even at 0.9 s/kg the G string only narrows its window (no
        // beating): the viola's strings are too light (Z0 |Y| ~0.1 at the C,
        // the cello's G 0.14, its C 0.25). At 0.3 the C's F4 slips more than
        // once per period at ff, a note that won't speak cleanly, which the
        // Wolf Eliminator cures (tools/wolf_check.py --instrument viola).
        {
            {230.f, 40.f, 0.025f},
            {320.f, 30.f, 0.025f},
            {360.f, 40.f, 0.3f, {1.f, 0.9f, 0.6f, 0.5f}},
            {400.f, 40.f, 0.040f},
            {455.f, 40.f, 0.160f},
            {530.f, 30.f, 0.055f},
            {800.f, 25.f, 0.100f},
            {920.f, 25.f, 0.075f},
        },
        8,
        // Bridge hill: no viola admittance measured; the radiation's peaks put
        // it at 1.4-1.9 kHz (viola doc §3.2) [T: level, between the violin's
        // and the cello's].
        {1700.f, 3.f, 0.11f},
        1050.f, 6000.f, 120.f,  // the violin's dense band x 0.8 [T]
        0x710a5u,
        {1.f, 1.f, 1.f, 1.f},
        {1.0f, 0.9f, 0.6f, 0.6f},  // ff lift (calibrate_force.py): stopped notes at ff sat at their window's floor
        {-0.6f, -0.2f, 0.f, 0.f},  // pp lift (calibrate_force.py): the C's pp window lies below the law's force
        {19.f, 15.5f, 10.3f, 11.f},  // open-string allowance (open_strings.py --instrument viola): the violin's, a string lower; the C more (its heavier bow flattens it most)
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
    // The wolf (viola doc §5: E-F#4, on the G and the high C) sits on B1-.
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
    v.wolfMode = 2;
    // The held tone's bow noise (MODEL.md "The held tone's noise"): the
    // measured missing part, 1-4 kHz 5-15 dB (10.6) [T: the trim].
    // The attack swell (10.6): the violin's table, deeper at f and ff. Both
    // references put the viola's loud attacks slower than the violin's table
    // makes them: rise to within 3 dB of the held level 70-100 ms
    // (Philharmonia violist, measured only) and 190-300 ms (Iowa pre-2012,
    // no vibrato), the synth 18-67 ms [T].
    {
      const float db[6] = {18.5f, 20.f, 23.f, 14.f, 12.f, 11.f};
      for (int i = 0; i < 6; ++i) v.swellDb[i] = db[i];
    }
    v.bowNoise = &violaBowNoise();
    v.bowNoiseTrimDb = 22.f;
    // The body-force term (the assistant presses harder on notes on a body
    // resonance) at the cello's gentler setting: the violin's 25 counted most
    // notes of these heavier strings and leaned into B1- (calibrate_force.py
    // unchanged, mean margin 0.56).
    v.bodyForceK = 4.f;
    return v;
  }();
  return d;
}

}  // namespace sm
