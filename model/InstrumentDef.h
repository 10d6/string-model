// What makes one instrument of the family: its strings, losses, bridge and
// body, bow, and the few player constants that differ between instruments.
// Each instrument is one of these in model/defs/ (Violin.h, Cello.h).
// [T] marks tuning guesses.
#pragma once

#include <cstdint>

#include "BowedString.h"
#include "Bridge.h"
#include "BowNoise.h"
#include "Onsets.h"
#include "Radiation.h"

namespace sm {

// The left hand: how far it reaches and where it goes (Performer). Positions
// are counted in semitones above the open string; the hand's place is where
// the first finger stops a whole tone above it in first position.
struct HandDef {
  float reachBelow = 1.f;  // semitones below the hand's place (a low first finger)
  float reachAbove = 5.f;  // semitones above it (an extended fourth finger)
  float upFinger = 3.f;    // a shift up lands the note this far above the new hand place
  float downFinger = 2.f;  // a shift down, this far above
  int chordSpan = 7;       // the widest chord across adjacent strings (semitones between its lowest and highest stop)
  int vibRefNote = 69;     // vibrato is wider above this note and narrower below (player doc §3.1)
  // A slur stays on its string up to this many semitones above the open
  // string: the next string's open note (a fifth on the violin family, a
  // fourth on the bass).
  int stayReach = 7;
  // Thumb position (the cello): with the hand's place this far above the
  // open string or higher, the thumb lies across the strings as a finger and
  // the hand reaches thumbBelow under it to thumbReach above; a shift down
  // into it lands thumbDown above the new place (none on the violin).
  float thumbFrom = 99.f;
  float thumbReach = 5.f, thumbBelow = 1.f, thumbDown = 3.f;
};

struct InstrumentDef {
  const char* name;
  StringDef strings[4];
  LossDef loss;
  float bowLength;     // m, usable hair length
  float zRef;          // impedance the force law below was measured on (kg/s)
  float forceRef;      // N at vbRef and betaRef (players' line, KB §11.5)
  float vbRef, betaRef;
  float forceMax;      // N, clamp for the assistant
  float outputGain;    // bridge force (N) -> output units
  // Bridge admittance in the bowing direction (KB §5.1-5.4).
  BridgeMode modes[8];
  int modeCount;
  BridgeMode hill;     // bridge hill: shapes the dense band's levels
  float denseFrom, denseTo, denseSpacing;
  uint32_t bodySeed;
  float forceTrim[4];  // per-string force calibration (tools/calibrate_force.py) [T]
  float ffLift[4];     // extra Pressure (x d^2) per string: ff close to the bridge needs more on the low strings [T]
  float ppLift[4];     // extra Pressure (x (1-d)^2) per string [T]
  // The bow flattens an open string, and no finger can correct it: the
  // performer raises a bowed open string by this much, only while the bow is
  // on it (unbowed open strings stay at true pitch to ring in sympathy) [T].
  float openTuneCents[4];
  // Radiation (Radiation.h): the calibration target and its measured hill,
  // the low cut below the lowest air mode, and a gain matching the
  // library-mic output's loudness.
  const float* radiationHz;
  const float* radiationDb;
  int radiationCount;
  float radiationLowCut;
  float radiationGain;
  float scaleLength;      // m, nut to bridge (for the finger's speed along the string)
  float winding[4];       // 0..1 per string: how much a sliding finger rubs a winding (0 = plain)
  float windingPitch;     // m between turns of the winding
  // Pizzicato's second (vertical) polarisation, KB §4/§11.2: weakly coupled
  // to the bridge, so it rings on after the horizontal one has given its
  // energy to the body (the two-stage decay) [T].
  float vertT60 = 2.5f;          // x the string's own T60
  float vertGain = 1.f;          // its bridge force into the output, x the horizontal's
  float vertHighT60 = 0.f;       // its treble's T60, x the string's (0: vertT60)
  float vertFinger = 1.f;        // the finger's low loss in the vertical polarisation, x its share of vertT60
  float vertDetuneCents = 1.5f;  // slightly different stiffness/termination: slow beating
  float pluckAngleMin = 0.25f, pluckAngleMax = 0.8f;  // rad from the bowing plane
  // The force law across strings: x (Z0 / zRef)^forceZExp. Schelleng's
  // window has F_max ~ Z0 and F_min ~ Z0^2; on the violin's narrow range of
  // impedances 1.39 fits, on the cello's heavy strings the window's centre
  // grows about as Z0 (string_lab sweep).
  float forceZExp = 1.39f;
  // Notes whose fundamental sits on a body resonance need more force (the
  // body absorbs, F_min rises, KB §5.4): log2 F += 1.5 min(1, bodyForceK Z0 |Y(f0)|).
  float bodyForceK = 25.f;
  // The dynamics law's bow speed at the attack: vbPP e^(vbGrowth d), m/s
  // (the violin's: Demoucron, 0.10 at pp to 0.35 at ff).
  float vbPP = 0.10f, vbGrowth = 1.4f;
  float vbPPScale[4]{1.f, 1.f, 1.f, 1.f};  // per string, x^(1 - d): the soft end's speed
  // The attack's bow speed at most this, per string (m/s; the violin and
  // cello: unlimited). The law then moves the bow nearer the bridge for the
  // same level (v_b / beta).
  float vbMax[4]{1e9f, 1e9f, 1e9f, 1e9f};
  // Limits on the dynamics law's contact point (Performer::computeTargets),
  // per string: beta >= betaFloorA + betaFloorB v_b (v_b in m/s), and <=
  // betaCeil unless the floor is higher. Off (limitBeta false) for the violin.
  bool limitBeta = false;
  float betaFloorA[4]{}, betaFloorB[4]{}, betaCeil[4]{0.3f, 0.3f, 0.3f, 0.3f};
  // Rosin Noise per string, x the control (Instrument: the friction's noise
  // during slips). On a heavy string the same share of the friction breaks
  // the Helmholtz motion where players bow (the bass E at beta 1/7: raucous
  // at every force with 0.12, a 1.4-5.6 N window at 0.06; docs/MODEL.md
  // "The double bass") [T].
  float rosinScale[4]{1.f, 1.f, 1.f, 1.f};
  // The enhanced friction's slip drop h(u) floor (ThermalFriction::hFloor,
  // 0.8: a guess, Woodhouse & Galluzzo's fitted constants weren't available,
  // KB §3.2a [T]). Once the contact is hot, h(u) is all that separates
  // sticking from sliding friction, and Schelleng's F_min ~ Z0^2 / delta-mu:
  // on the bass E bowed at 0.25 m/s (35-55 K) the 0.8 floor left no window
  // below ~80 N. A deeper drop keeps the sliding level (Y's hot end is
  // muDynamic / hFloor) and raises the hot sticking level (docs/MODEL.md
  // "The bass's slip drop") [T]. Bass rosin is much stickier (bass doc §4.1).
  // 0.6 for every instrument since Phase 12.4: with heatScale 1.5 it fits the
  // mdw robot-bowed cello G string's window (its floor's rise with bow speed,
  // the regime at each point; docs/MODEL.md "Friction") [T].
  float hFloor = 0.6f;
  // The dynamics law's v_b / beta = ratioA exp(ratioB d) (Performer: L ~
  // 7.7 ln(v_b / beta), Demoucron's violin: 0.6, 3). The bass plays further
  // from the bridge (bass doc §6.5: pp beta 1/5-1/6, mf 1/7) [T].
  float ratioA = 0.6f, ratioB = 3.0f;
  // A level law on the output, per string, for strings whose bowing can't
  // get louder in the model (the bass E and A: no window at a fast bow, and
  // near the bridge their attacks period-double): the string's share of the
  // bridge force x levelTrimDb[s] + levelDbPerDyn[s] (d - 0.75) dB, d the
  // dynamic (0.75: velocity 110 at the default Dynamics and Velocity ->
  // Dynamics). The bridge itself feels the true force. Off when every
  // levelDbPerDyn and levelTrimDb is 0 [T]. (The bass uses only the trims
  // since its slip drop: a string balance on bowed notes, hFloor below.)
  float levelDbPerDyn[4]{}, levelTrimDb[4]{};
  bool levelLaw() const {
    for (int s = 0; s < 4; ++s)
      if (levelDbPerDyn[s] != 0.f || levelTrimDb[s] != 0.f) return true;
    return false;
  }
  // The body mode a wolf eliminator acts on (index into modes; -1: none).
  int wolfMode = -1;
  // Attacks from the air (KB §7.2; cello doc §4.2): starting from rest needs
  // ~4x the force that sustains the note (Galluzzo), so players press harder
  // at first and let the force settle into the window. Extra force at the
  // first contact, x the note's force (0: none), decaying with attackLiftTau
  // (s); varied per note by attackVary (fraction: identical gestures don't
  // give identical onsets, cello doc §4.3).
  float attackLift = 0.f, attackLiftTau = 0.05f, attackVary = 0.f;
  // The attack swell (Performer: a note grows into its level), by dynamic at
  // d = 0.24, 0.35, 0.46, 0.571, 0.681, 0.792 (velocities 20..120): depth
  // (dB at Attack Swell 1) and length (s). The violin's: fitted to the
  // Philharmonia violinist's rise times.
  float swellDb[6]{18.5f, 20.f, 23.f, 12.f, 6.6f, 5.9f};
  float swellT[6]{0.36f, 0.36f, 0.356f, 0.2f, 0.268f, 0.26f};
  // How far the swell's quiet start takes the force toward the soft
  // dynamics' lift (Performer: the margin follows the dynamic the note is at
  // now; 1 = all the way, 0 = the note's own dynamic's lift throughout) [T].
  float swellLift = 1.f;
  // The swell above a register: its length and depth x 2^(per-octave rate x
  // octaves above swellPitchRef (MIDI); none below it), each factor clamped
  // to [swellPitchMin, swellPitchMax]. Off (0 per octave) unless set.
  float swellPitchRef = 60.f, swellTPerOct = 0.f, swellDbPerOct = 0.f;
  float swellPitchMin = 0.5f, swellPitchMax = 2.f;
  // Recorded onsets (Onsets.h): the bow's catch and scratch at a stroke's
  // start, added to the bridge force (none: the model's attack alone).
  // onsetGain scales a clip into bridge force: N per unit of the held note's
  // RMS at Z0 (v_b / beta)^0.886 = 1 (the performer's level law), fitted with
  // tools/attack_sustain.py [T].
  // Per string: the law's exponent (the C string's dynamic range is far
  // narrower than the law's) and a trim (dB).
  const OnsetBank* onsets = nullptr;
  float onsetGain = 0.f;
  float onsetExp[4]{0.886f, 0.886f, 0.886f, 0.886f};
  float onsetTrimDb[4]{};
  // ...and above a register: dB per octave above onsetPitchRef (MIDI; 0: off).
  float onsetPitchRef = 72.f, onsetDbPerOct = 0.f;
  // The bow flattens stopped notes too, the heavier strings most; the player
  // hears it and places the finger a little higher: bowed stopped notes are
  // raised by this much (none plucked) [T]. Default none.
  float stoppedTuneCents[4]{};
  // Flattening that follows the force (Performer::flatCents, docs/MODEL.md):
  // how much more this model's open string flattens per newton than the real
  // one (the mdw robot's law, Phase 13.1), cents/N, per string (lowest first),
  // at dynamics 0, 0.125 .. 1; >= 0 [fitted: tools/pressure_pitch.py --fit].
  // Stopped notes need none: this model's flatten no more than the real string
  // (the same fit). All 0: off.
  static constexpr int kFlatNodes = 9;
  float flatExcess[4][kFlatNodes]{};
  // The held tone's bow noise (BowNoise.h): the missing part, per string,
  // dynamic and octave band (none: the friction's own noise alone), and a
  // trim fitted with tools/bow_noise.py (gating to the slips lowers it) [T].
  const BowNoiseTable* bowNoise = nullptr;
  float bowNoiseTrimDb = 0.f;
  // The body's size and radiation patterns, and where the body controls act.
  RadiationShape shape{};
  HandDef hand{};
  // Every string's delay lines are prepared for this pitch (Hz; they hold
  // half a period): the lowest note, a bend under it included.
  float lowestHz = 40.f;
  // The output's brightness tilt: dB (at the top) per octave of bow force re
  // mf (Instrument, "Force-dependent brightness"), fitted to the violin's
  // VSCO p/f takes [T]; the other instruments keep it unless measured.
  float tiltDb = 5.f;
  // String Rate Half (docs/MODEL.md "Lighter strings"): what the bow's slips
  // lose in the treble when the strings run at the host's rate, given back
  // outside the loop: a high shelf (Q 0.5), bowed notes only [fitted: half
  // against full rate, third octaves 2.8-18 kHz]. 0 dB: none.
  float halfTrebleHz = 12000.f, halfTrebleDb = 3.8f;
  // Ponticello Style's ordinario kind (Performer::pontForceOct): the share of the
  // players' line's force rise toward the bridge, per string (lowest first). The
  // line keeps the cello's strings in Helmholtz motion near the bridge (its
  // windows are wide there); the violin's, viola's and bass's upper strings turn
  // raucous on it at ff and hold with less, and less still lets the lower ones
  // slip twice per period at mf [T: tools/ponticello.py --style 0, Phase 12.2].
  float pontOrdLine[4] = {1.f, 1.f, 1.f, 1.f};
  // Ordinario's open strings (Performer, the open-string allowance): under the
  // line the bow flattens an open string less than in the middle, and the
  // allowance (openTuneCents, set for the middle) left it 3-10 cents sharp near
  // the bridge. The cents taken off at contact 0.85 in Ordinario (× contact /
  // 0.85, less toward ff), per string, fitted to the Good-sounds cellist: his
  // open strings at the bridge +0.7 cents re the middle (median of 36 takes)
  // [fitted: tools/ponticello.py --style 0, Phase 12.6].
  float pontOrdTuneCents[4] = {0.f, 0.f, 0.f, 0.f};
  // Glassy unsteadiness (Performer::glassyTick): the rms of the force's wobble
  // in the glassy kind near the bridge. Poppy Crum's violinist (sul pont, pp)
  // added +6 to +9 dB of noise between the harmonics, fitted by 0.25 (0.15 before
  // the friction's heat change, Phase 12.4); the
  // Good-sounds cellist's collapse at p near the bridge was clean (harmonic-
  // to-noise -0.7 dB re middle, the C +4.7), which a wobble makes 8-10 dB
  // noisier: 0 (one player each: the instrument or the player?) [T].
  float glassyJitSd = 0.f;
  // The glassy kind's depth (Performer::contactForceOct): × the light bow's
  // octaves under the ordinary force past the knee. 1: the law fitted to the
  // violin (Poppy Crum's pairs); the viola's strings fell much further below
  // the floor on it (level −10 to −12 dB re the middle, the violin's −2 to −4,
  // the robot's −9) [T: Phase 12.6].
  float glassyDepth = 1.f;
  // Each string's own colour (dB per octave band at 125, 250, 500, 1000,
  // 2000, 4000, 8000 Hz; strings from the lowest): the string's radiation
  // residual against recordings less the mean of the strings', where two
  // recordings agree (tools/string_colour.py; docs/MODEL.md "String
  // colour"). The body's colour, which all strings share, is the radiation
  // target's. Zero: none (String Colour scales it).
  float stringColourDb[4][7]{};
  // A second body fit (Body Fit, docs/MODEL.md "Body fit"): the Modelled
  // output's radiation target and the Library Mic responses fitted to other
  // recordings. None: Body Fit has no effect on this instrument.
  const struct BodyFit* altFit = nullptr;
};

// A body fitted to other recordings: its radiation target (the Modelled
// output's calibration; `name` keys its precomputed calibration) and its
// gain, as radiationGain. Its Library Mic responses are the synth's
// (src/ir), chosen by the instrument and the fit.
struct BodyFit {
  const char* name;
  const float* radiationHz;
  const float* radiationDb;
  int radiationCount;
  float radiationGain;
};

// Copies a fitted String Colour table (tools/string_colour.py prints it).
inline void setStringColour(InstrumentDef& d, const float (&t)[4][7]) {
  for (int s = 0; s < 4; ++s)
    for (int b = 0; b < 7; ++b) d.stringColourDb[s][b] = t[s][b];
}

}  // namespace sm
