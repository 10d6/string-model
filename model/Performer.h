// The gesture layer (KB §7.3, §11): turns keys and controllers into bow and
// finger motion for the physics.
//
// - Monophonic, last-note priority. Overlapping keys slur (same bow, finger
//   change) when the interval is within the slur range; a new key after all
//   keys are up is a new stroke in the other bow direction. With legato off
//   every key is a bow change (détaché). Letting go of the sounding key
//   returns to the newest key still down (up to kMaxHeld are remembered).
//   The synth feeds it through Keys.h, which merges channels and doubled
//   inputs: one noteOn per press of a key, one noteOff when it's really up.
//   On its own it still ignores a held key pressed again within kDoubleOn,
//   restrikes one pressed again later, and ignores a noteOff for a key it
//   doesn't hold (tests/key_tests.cpp).
// - The left hand has a position (KB §11.2, player doc §3.3): a slurred note
//   within its reach is a finger change (hammer-on / lift-off: the finger
//   meets the string as a light touch that firms up over 20-25 ms, with a
//   small tap or pluck); one out of reach is a
//   shift: the old finger slides with the hand, then the new finger lands
//   (a portamento glides on into the note). Slides speed up into the note,
//   the vibrato pauses through them and the bow eases off.
// - Keys pressed together (within the chord window) become a double stop on
//   two adjacent strings sharing the bow, or a rolled chord for three or four
//   (KB §11.2: the lower pair first, then onto the upper pair).
// - Playability assistant (KB §11.5): a dynamics value picks v_b/beta from the
//   measured level law, splits it into v_b and beta, and sets the force on the
//   players' line through the Schelleng diagram, F ∝ v_b * beta^-1.39 * Z^1.39.
//   Pressure moves along the force axis; contact point moves beta. High
//   positions get more force (the body loads short, high strings: F_min rises).
// - Attacks: the bow lands (force rises over ~8 ms) and accelerates at
//   a = k * F (Guettler plane, KB §7.2); velocity raises k and adds an accent.
// - Bow changes reverse v_b at a limited acceleration with a force dip; the
//   bow position is tracked so long notes change bow at the tip/frog.
// - Vibrato on stopped, bowed strings, delayed and ramped in, tied to dynamics.
// - Fingers leave strings the bow has left (after a moment), so those strings
//   ring open and in sympathy through the bridge.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "Bridge.h"
#include "InstrumentDef.h"

namespace sm {

struct PerformerControls {
  float dynamics = 0.55f;     // 0..1
  float velSens = 0.7f;       // velocity -> dynamics
  float pressure = 0.f;       // -1..1 (log2 force offset / 1.5)
  float contact = 0.f;        // -1 tasto .. +1 ponticello
  float pontStyle = 1.f;      // toward the bridge: 0 ordinario (Helmholtz, louder) .. 1 glassy (multiple slipping)
  float tilt = 0.5f;          // bow tilt: 0 flat hair (wide ribbon, even force) .. 1 tilted (~45 degrees: narrow, on its edge)
  float bite = 0.3f;          // 0..1 attack harshness
  float swell = 0.75f;        // 0..1 Attack Swell: notes grow into their level (1 = the Philharmonia player)
  bool legato = true;
  float slurRange = 12.f;     // semitones: overlapping keys further apart take a new bow
  float bowChange = 0.02f;    // s, reversal time (full speed one way to the other)
  float vibDepth = 26.f;      // cents, peak-to-peak at mf
  float vibRate = 5.5f;       // Hz
  float vibDelay = 0.1f;      // s
  float shiftTime = 0.04f;    // s
  float bend = 0.f;           // semitones
  // Semitones on top, from the mod matrix (Pitch Offset). Apart from the
  // bend, which counts as a finger on an open string: an LFO here crosses 0
  // twice a cycle, and an open string's allowances must not switch with it.
  float pitchMod = 0.f;
  float a4 = 440.f;
  float changeFloor = 0.2f;   // force at zero bow speed during a reversal, x target [T]
  float autoChangeVary = 1.f;  // 0..1: automatic bow changes vary (turn point, time, force) [T]
  float changeWidth = 1.f;    // force is back to full at this fraction of the target speed [T]
  bool autoChange = false;    // change bow at the tip/frog; off = an endless bow (the synth; the labs turn it on)
  float minAccel = 2.5f;      // m/s^2, floor on attack acceleration: below ~2 soft notes take 0.25 s to speak [T]
  float chordWindow = 0.035f; // s: keys pressed within this are one chord
  float rollTime = 0.06f;     // s per string pair when rolling a 3-4 note chord
  float fingerLift = 0.25f;   // s after the bow leaves a string before the finger lifts [T]
  // How a note ends when the last key goes up (KB §11.2 "Note release"):
  // 0 Auto (by key-up speed: quick = stop, gentle = lift), 1 Lift (the bow
  // leaves; the string rings), 2 Stop (the bow stops on the string and damps
  // it), 3 Finger Off (the bow leaves, then the finger: the note falls to the
  // open string).
  int releaseMode = 0;
  // 0..1: how freely the strings ring after the bow lifts (Lift, Finger Off,
  // Auto's gentle key-up, which is what keyboards without key-up speed
  // send): 1 rings on as before; lower, all four strings are damped evenly
  // (as by the hair and a hand resting on them) for up to
  // kRingHold (docs/MODEL.md "Release").
  float releaseRing = 1.f;
  // 0..1: Tone Wander, the held tone's slow life (docs/MODEL.md "Tone
  // wander"): 0.5 matches the Good-sounds players with vibrato off; 0 holds
  // the bow and fingers perfectly still (bit-identical to before).
  float wander = 0.5f;
  // 0..1: Pitch Wander, each finger's own slow drift (Left Hand): 0.5 is
  // the fitted amount, 0 none (the contact point's drift still moves a
  // bowed string's pitch a little: Tone Wander).
  float pitchWander = 0.5f;
  int forcedString = -1;      // -1 auto, else 0..3: play on this string when it reaches the note
  float slideNoise = 0.4f;    // 0..1: winding noise under a sliding finger
  // Articulation for new notes (KB §11.2, §11.5): 0 Arco, 1 Martelé,
  // 2 Spiccato, 3 Tremolo, 4 Pizzicato, 5 Harmonics.
  int articulation = 0;
  float tremoloRate = 12.2f;
  // Player habits (instrument-research player_technique_and_responsiveness.md).
  float intonStyle = 0.7f;   // 0 equal temperament .. 1 expressive (§3.2)
  float vibShape = 0.7f;     // 0 the same vibrato on every note .. 1 by context (§3.1)
  float metric = 0.5f;       // 0..1: metric emphasis and bowing to the meter (§2, §4)
  float portamento = 0.3f;   // 0..1: audible slides on slow slurred leaps (§3.3)
  bool avoidOpen = true;     // notes that would be open strings are stopped on the string below when they can take vibrato  // bow reversals per second (VSCO solo violin median, KB §11.2)
  // This player's tuning error on the note now starting (cents; stopped
  // notes only: an open string can't be retuned). The synth's Player
  // settings (docs/MODEL.md "Players"); 0 for Player 1.
  float noteCents = 0.f;
};

enum Articulation { kArco = 0, kMartele, kSpiccato, kTremolo, kPizzicato, kHarmonics, kSautille };

struct StringTarget {
  float hz = 440.f;        // sounding pitch incl. vibrato and bend
  bool exact = false;      // stopped at a retuned scale's own pitch: no pure intervals by ear (docs/MODEL.md "Scales")
  float noteHz = 440.f;    // without vibrato (sets bridge-side length)
  bool stopped = false;
  float force = 0.f;       // N
  float damp = 0.f;        // 0..1: the bow resting on the string as a damper (a "stop" release)
  float ringLoss = 0.f;    // 1/s: Release Ring's damping after a lift (every partial)
  float wanderCents = 0.f; // Pitch Wander's drift in hz/noteHz: a double stop's ear leaves it (Instrument)
  float slide = 0.f;       // m/s: the stopping finger's speed along the string (shifts)
  float touchQ = 0.f;      // harmonics: touch point, fraction of the vibrating length from the finger end (0 = none)
  float touchR = 0.f;      // touch resistance / Z0
  int landId = 0;          // changes when a finger lands on (or lifts off) this sounding string
  bool landUp = true;      // a hammer-on (true) or a lift-off
  float landT = 0.f;       // s: how long the finger takes to stop (or free) the string
};

// A stroke's start, for the recorded onsets (Onsets.h): read by the
// Instrument when `id` changes.
struct OnsetEvent {
  int id = 0;
  int string = 0;
  float vel = 0.7f;      // the key's velocity, 0..1
  float levelRatio = 1.f;  // the stroke's v_b / beta before the swell (the level law)
  bool down = true;      // down-bow (frog to tip)
  bool rebow = false;    // a bow change on the string, not from the air
  int art = 0;           // Articulation
};

class Performer {
 public:
  void prepare(float fs, const InstrumentDef& def) {
    fs_ = fs;
    def_ = &def;
    landRate_ = 1.f - std::exp(-1.f / (0.008f * fs_));
    liftRate_ = 1.f - std::exp(-1.f / (0.025f * fs_));
    accentDecay_ = std::exp(-1.f / (0.07f * fs_));
    reset();
  }
  void setInstrument(const InstrumentDef& def) { def_ = &def; }
  // The bridge, for the body's load on each note (see updateForceFactors).
  void setBridge(const Bridge* b) { bridge_ = b; }

  // The random generator's start (a Player's, docs/MODEL.md "Players"):
  // takes effect now and at every reset.
  void reseed(uint32_t s) {
    seed_ = s;
    rng_ = s;
    wrng_ = s ^ 0x9e3779b9u;
    grng_ = s ^ 0x7f4a7c15u;
  }

  void reset() {
    nHeld_ = 0;
    note_ = -1;
    bowing_ = false;
    vb_ = 0.f;
    dir_ = -1.f;
    bowPos_ = 0.15f;
    hand_ = 2.f;
    bright_ = 0.f;
    pUnscale_ = 1.f;
    for (int s = 0; s < 4; ++s) {
      force_[s] = 0.f;
      pShare_[s] = 1.f;
      bowed_[s] = false;
      placeFinger(s, static_cast<float>(def_->strings[s].openNote));
      stopped_[s] = false;
      offTime_[s] = 0.0;
      fingerOffAt_[s] = 0.0;
      fFactor_[s] = 1.f;
      pluckStart_[s] = -1.0;
      pluckNow_[s] = 0.f;
      tapStart_[s] = -1.0;
      tapNow_[s] = 0.f;
      tapPending_[s] = 0.f;
      touchQ_[s] = 0.f;
    }
    art_ = kArco;
    muting_ = false;
    tremPhase_ = 0.f;
    str_ = 2;
    chordN_ = 0;
    stopping_ = false;
    damp_ = 0.f;
    endRing();
    primed_ = false;
    vibPhase_ = 0.f;
    vibDrift_ = 0.f;
    noteAge_ = 0.f;
    now_ = 0.0;
    accent_ = 0.f;
    rng_ = seed_;
    wrng_ = seed_ ^ 0x9e3779b9u;
    grng_ = seed_ ^ 0x7f4a7c15u;
    for (int s = 0; s < 4; ++s) wF_[s] = wP_[s] = gj_[s] = 0.f, gjMul_[s] = 1.f;
    wV_ = wB_ = wA_ = wE_ = 0.f;
    wPubT_ = swayAz_ = swayEl_ = 0.f;
    for (float& w : wPitchPub_) w = 0.f;
    wanderSpeed_ = wanderBeta_ = 1.f;
    for (float& w : pcWeight_) w = 0.f;
    keyCenter_ = 1;
    meter_ = -1.f;
    liftedAt_ = -1.0;
    for (float& a : openAllow_) a = 0.f;
    vibMeterK_ = 1.f;
    vibShapeK_ = 1.f;
  }

  // The next note's metric strength (Meter.h), or -1 when the transport
  // isn't playing (no meter to follow).
  void setMeter(float strength) { meter_ = strength; }

  // Keys ---------------------------------------------------------------
  // A key is known by its number; where a scale puts it is `pitch` (a
  // fractional MIDI note; docs/MODEL.md "Scales"). With `exact` the scale is a
  // retuned one and the player aims at that pitch as it is.
  void noteOn(int note, float vel, const PerformerControls& c) { noteOn(note, vel, c, static_cast<float>(note), false); }
  void noteOn(int note, float vel, const PerformerControls& c, float pitch, bool exact) {
    // A key already held, pressed again within 30 ms: the same key arriving
    // twice (a keyboard seen as two MIDI inputs, or a doubled MIDI route; a
    // real key can't go down twice without coming up). Ignore it: in
    // separate strokes (sautille, spiccato, martele) it restarted the stroke,
    // a doubled attack, and its zero gap read as a very fast passage.
    for (int i = 0; i < nHeld_; ++i)
      if (held_[i] == note && since(press_[i]) < kDoubleOn) return;
    if (note >= 0 && note < 128) {
      scaleOff_[note] = exact ? pitch - static_cast<float>(note) : 0.f;
      exact_[note] = exact;
    }
    prime(c);
    // Sautillé follows the playing tempo: the time between key presses.
    const float gap = since(lastOn_);
    lastOn_ = now_;
    if (gap > 0.04f && gap < 0.3f) noteGap_ += 0.5f * (gap - noteGap_);
    hearKey(static_cast<int>(std::lround(pitchOf(note))));
    shapeVibrato(pitchOf(note), gap, c);
    gapRaw_ = gap;
    // Metric emphasis: a light lift on the downbeat and beats, lighter
    // subdivisions (+15% / -4% velocity at the default) [T].
    if (meter_ >= 0.f) vel = std::clamp(vel * (1.f + 0.5f * c.metric * (meter_ - 0.4f)), 0.f, 1.f);
    removeHeld(note);
    // Full: forget the oldest key, so the newest (the one that sounds) is
    // always held and its release is heard.
    if (nHeld_ == kMaxHeld) removeHeldAt(0);
    held_[nHeld_] = note;
    vel_[nHeld_] = vel;
    press_[nHeld_] = now_;
    ++nHeld_;
    // A note after a "stop" release is a new stroke from rest.
    const bool wasStopping = stopping_;
    stopping_ = false;
    damp_ = 0.f;
    endRing();
    for (double& t : fingerOffAt_) t = 0.0;
    muting_ = false;
    // Keys pressed together: a double stop or a rolled chord (a strum, plucked).
    if (nHeld_ >= 2 && tryChord(c)) return;
    chordN_ = 0;
    if (c.articulation == kPizzicato) {
      art_ = kPizzicato;
      pluckNote(note, vel, c, 0.f);
      return;
    }
    // Martelé and spiccato strokes are separate by nature; tremolo and
    // harmonics slur like arco.
    const bool canSlur = c.articulation == kArco || c.articulation == kTremolo || c.articulation == kHarmonics;
    // Wider leaps than the slur range take a new bow.
    const bool close = note_ >= 0 && leap(note, note_) <= static_cast<int>(std::lround(c.slurRange));
    const bool slur = bowing_ && c.legato && close && !wasStopping && canSlur && art_ == c.articulation;
    if (!slur) art_ = c.articulation;
    play(note, vel, slur, c);
  }

  // relVel: key-up velocity 0..1 (keyboards without it send 64/127).
  void noteOff(int note, float relVel, const PerformerControls& c) {
    bool wasHeld = false;
    for (int i = 0; i < nHeld_; ++i) wasHeld |= held_[i] == note;
    removeHeld(note);
    if (chordN_ > 0) {
      int k = -1;
      for (int i = 0; i < chordN_; ++i)
        if (chordNote_[i] == note) k = i;
      if (k < 0) return;
      // Drop that note from the chord; the bow stays on the rest.
      bowed_[chordStr_[k]] = false;
      for (int i = k; i + 1 < chordN_; ++i) {
        chordNote_[i] = chordNote_[i + 1];
        chordStr_[i] = chordStr_[i + 1];
      }
      --chordN_;
      if (chordN_ >= 2) {
        rollIdx_ = chordN_ - 2;
        applyChordContact();
      } else if (chordN_ == 1) {
        str_ = chordStr_[0];
        note_ = chordNote_[0];
        chordN_ = 0;
        for (int s = 0; s < 4; ++s) bowed_[s] = s == str_;
        updateForceFactors();
      } else {
        chordN_ = 0;
        release(relVel, c);
      }
      return;
    }
    if (!wasHeld) return;  // a key it doesn't hold: nothing to do
    if (nHeld_ == 0) {
      release(relVel, c);  // the last key up ends the note, however it was reached
      return;
    }
    // Another key goes up: the note being played goes on. Only the key of
    // the note sounding hands over. (Not "the newest key": a chord can drop
    // the newest key, and a chord let go down to one note plays that note,
    // so the two can differ; when the sounding note's key went up while the
    // newest was down, the note played on with no key: stress seed 46,
    // tests/key_tests.cpp performer_released_key_stops_under_a_dropped_key.)
    if (note != note_) return;
    // Back to the newest key still down: slurred if close enough, else a
    // new bow. A plucked note isn't re-sounded (the string just rings).
    if (art_ == kPizzicato) return;
    const int back = held_[nHeld_ - 1];
    play(back, vel_[nHeld_ - 1], c.legato && leap(back, note_) <= static_cast<int>(std::lround(c.slurRange)), c);
  }

  void allNotesOff() {
    nHeld_ = 0;
    chordN_ = 0;
    stopping_ = false;
    damp_ = 0.f;
    endRing();
    lift();
  }

  // Per sample: bow kinematics and forces. Returns the bow velocity.
  float tickSample(const PerformerControls& c) {
    const float dt = 1.f / fs_;
    now_ += 1.0 / static_cast<double>(fs_);
    // Bow velocity: approach dir * vbTarget at a limited acceleration. A
    // "stop" release brings the bow to rest on the string in ~40 ms, then
    // lifts it.
    float want = bowing_ ? dir_ * vbT_ : vb_ * 0.999f;
    float accel = bowing_ ? accel_ : 0.5f;
    if (stopping_) {
      want = 0.f;
      accel = std::max(vbT_, 0.05f) / 0.04f;
      // Once the bow has (nearly) stopped, it rests on the string as a damper
      // (over ~15 ms), then lifts after 150 ms.
      if (std::fabs(vb_) < 0.1f * std::max(vbT_, 0.05f)) damp_ = std::min(1.f, damp_ + dt / 0.015f);
      if (std::fabs(vb_) < 1e-3f && since(stopStart_) > 0.15f) {
        stopping_ = false;
        lift();
      }
    } else if (muting_) {
      // The hand damps a plucked string, then lets go after 200 ms.
      damp_ = std::min(1.f, damp_ + dt / 0.015f);
      if (since(muteStart_) > 0.2f) muting_ = false;
    } else if (damp_ > 0.f) {
      damp_ = std::max(0.f, damp_ - dt / 0.02f);
    }
    // Release Ring: once the bow's force has fallen (25 ms), the damping
    // grows over 30 ms; after kRingHold it lets go over 20 ms.
    if (ringing_) {
      const float t = since(ringStart_);
      if (t > kRingHold) ringing_ = false;
      else if (t > 0.025f) ringA_ = std::min(ringTarget_, ringA_ + ringTarget_ * dt / 0.03f);
    } else if (ringA_ > 0.f) {
      ringA_ = std::max(0.f, ringA_ - ringTarget_ * dt / 0.02f);
    }
    // Bow-stroke templates (Demoucron, KB §11.5) set the bow's speed directly.
    templateForce_ = -1.f;
    if (bowing_ && (art_ == kMartele || art_ == kSpiccato || art_ == kTremolo || art_ == kSautille)) strokeTemplate(c, dt, want);
    if (rounding_ && (!bowing_ || stopping_ || templateForce_ >= 0.f)) rounding_ = false;
    if (rounding_) {
      // Automatic reversal: half-cosine from the old speed to the new target
      // (the acceleration peaks at the zero crossing, as in tremolo).
      const float u = since(revStart_) / revT_;
      if (u >= 1.f) rounding_ = false;
      else vb_ = revFrom_ + (dir_ * vbT_ - revFrom_) * 0.5f * (1.f - std::cos(3.14159265f * u));
    }
    if (rounding_) {
    } else if (templateForce_ >= 0.f) {
      vb_ = want;  // the template's speed is already smooth
    } else {
      const float dv = want - vb_;
      const float step = accel * dt;
      vb_ += std::clamp(dv, -step, step);
    }
    // Bow position along the hair; change bow at the ends.
    bowPos_ += vb_ * dt / def_->bowLength;
    if (!c.autoChange) bowPos_ = std::clamp(bowPos_, 0.1f, 0.9f);  // never runs out
    if (bowing_ && c.autoChange && art_ == kArco) {
      if (dir_ > 0 && bowPos_ > 1.f - turnAt_) bowChange(c, true);
      else if (dir_ < 0 && bowPos_ < turnAt_) bowChange(c, true);
    }
    bowPos_ = std::clamp(bowPos_, 0.f, 1.f);
    // Rolled chords move onto the next pair of strings.
    if (chordN_ >= 3 && rollIdx_ < chordN_ - 2 && since(rollStart_) >= c.rollTime * static_cast<float>(rollIdx_ + 1)) {
      ++rollIdx_;
      applyChordContact();
    }
    // Force per string: landing ramp, change dip, accent; lift ramps to 0.
    const float speedFrac = vbT_ > 1e-4f ? std::min(1.f, std::fabs(vb_) / vbT_) : 1.f;
    // Force dips through a reversal: players lighten the bow, which shortens the
    // gap and cleans the re-attack (KB §11.5: dip 0.6 -> 0.1 N, gap 28 -> 16 ms).
    const float sf = std::min(1.f, speedFrac / c.changeWidth);
    // (A stop holds its force: the stationary bow is what damps the string.)
    const float dip = stopping_ ? 1.f : c.changeFloor + (1.f - c.changeFloor) * sf * sf;
    accent_ *= accentDecay_;
    const float weight = 1.f + 0.12f * (0.5f - bowPos_);  // +6% at the frog, -6% at the tip
    float fTarget = fT_ * dip * (1.f + accent_) * strokeForce_ * weight;
    if (startLift_ > 0.f) {
      fTarget *= 1.f + startLift_;
      startLift_ *= startLiftDecay_;
      if (startLift_ < 1e-3f) startLift_ = 0.f;
    }
    for (int s = 0; s < 4; ++s) {
      const float base = templateForce_ >= 0.f ? templateForce_ : fTarget;
      const float goal = (bowed_[s] && bowing_) ? std::min(base * fFactor_[s] * wanderForce(s), fMax_[s]) : 0.f;
      // The force this string would have at Pressure 0, as a share of this one (flatCents).
      pShare_[s] = (pUnscale_ != 1.f && goal > 0.f) ? std::min(base * fFactor_[s] * wanderForce(s) * pUnscale_, fMax_[s]) / goal : 1.f;
      const float rate = goal > force_[s] ? landRate_ : liftRate_;
      force_[s] += (goal - force_[s]) * rate;
      if (force_[s] < 1e-4f && goal == 0.f) force_[s] = 0.f;
    }
    noteAge_ += dt;
    keyAge_ += dt;
    vibPhase_ += vibRateNow_ * dt;
    if (vibPhase_ >= 1.f) {
      vibPhase_ -= 1.f;
      // Slow random drift of rate and depth per cycle (KB §11.2).
      vibRateJit_ = 1.f + 0.05f * bipolar();
      vibDepthJit_ = 1.f + 0.15f * bipolar();
    }
    // The vibrato's centre wanders (the finger rolls about a centre that
    // itself drifts): measured 2.2 cents (std over ~0.2 s and up) on the
    // Philharmonia violin, 3.4 on VSCO's, against 0.6 for a fixed centre (the
    // tracker's noise). With a fixed centre each partial keeps a steady line
    // at its centre pitch ~14 dB over the vibrato's smear (recordings ~7):
    // heard as a ring, like beating. An Ornstein-Uhlenbeck drift, kVibDriftTau,
    // kVibDriftCents (std) [T].
    vibDrift_ += (-vibDrift_ / kVibDriftTau) * dt + kVibDriftCents * std::sqrt(6.f * dt / kVibDriftTau) * bipolar();
    for (int s = 0; s < 4; ++s) {
      if (shiftT_[s] < 1.f) {
        shiftT_[s] = std::min(1.f, shiftT_[s] + dt / shiftDur_[s]);
        if (tapHalf_[s] != 0.f && shiftT_[s] >= 0.5f) {
          tapStart_[s] = now_;
          tapAmp_[s] = tapHalf_[s];
          tapHalf_[s] = 0.f;
        }
      } else if (dropT_[s] < 1.f) {
        // The slide has arrived: the new finger lands (or lifts) now.
        if (landAfterSlide_[s]) {
          landAfterSlide_[s] = false;
          requestLanding(s, fingerTo_[s] > fingerVia_[s]);
          dropT_[s] = 1.f;
        }
        if (tapPending_[s] != 0.f) {
          tapStart_[s] = now_;
          tapAmp_[s] = tapPending_[s];
          tapPending_[s] = 0.f;
        }
        dropT_[s] = std::min(1.f, dropT_[s] + dt / dropDur_[s]);
      }
    }
    // Finger taps: a raised-cosine velocity pulse at the finger.
    for (int s = 0; s < 4; ++s) {
      tapNow_[s] = 0.f;
      if (tapStart_[s] < 0.f) continue;
      const float t = since(tapStart_[s]);
      if (t < kTapDur) {
        const float x = std::sin(3.14159265f * t / kTapDur);
        tapNow_[s] = tapAmp_[s] * x * x;
      } else {
        tapStart_[s] = -1.0;
      }
    }
    // Plucks: the finger loads the string (force rises over 10-25 ms), then
    // slips off (falls in 1-2.5 ms) (KB §11.2 "Pizzicato").
    for (int s = 0; s < 4; ++s) {
      pluckNow_[s] = 0.f;
      if (pluckStart_[s] < 0.f || now_ < pluckStart_[s]) continue;
      const float t = since(pluckStart_[s]);
      if (t < pluckRise_[s]) {
        const float x = std::sin(1.5707963f * t / pluckRise_[s]);
        pluckNow_[s] = pluckF_[s] * x * x;
      } else if (t < pluckRise_[s] + pluckRel_[s]) {
        const float x = std::cos(1.5707963f * (t - pluckRise_[s]) / pluckRel_[s]);
        pluckNow_[s] = pluckF_[s] * x * x;
      } else {
        pluckStart_[s] = -1.0;
      }
    }
    return vb_ * wanderSpeed_;
  }

  // Per sample: the plucking finger's force on string s (N).
  // The pluck splits between the polarisations by its angle.
  float pluckForce(int s) const { return pluckNow_[s] * pluckDir_[s] * pluckCos_[s]; }
  float pluckForceVertical(int s) const { return pluckNow_[s] * pluckSin_[s]; }
  // Per sample: a landing or lifting finger's pulse on string s (m/s, added
  // at the finger end).
  float fingerTap(int s) const { return tapNow_[s]; }
  float fingerNote(int s) const { return fingerTo_[s]; }  // the note (MIDI) string s is fingered for
  // The labs only: pin the bow's contact point (beta), speed (m/s) and force on
  // the string (N) after the dynamics law; 0 = the law's.
  float labBeta = 0.f, labVb = 0.f, labForce = 0.f;
  float handPlace() const { return hand_; }  // labs: the hand's place, semitones above the open string
  float labPinAfter = 0.f;  // s into the note before the pins apply (after the performer's own attack)
  bool labNoFlat = false;   // labs: the model's own flattening with Pressure (flatCents off)
  float labAttackLift = -1.f, labAttackTau = -1.f, labAttackVary = -1.f;  // >= 0: override InstrumentDef's

  // Flattening that follows the force (docs/MODEL.md; docs/HISTORY.md 13.1b). This
  // model's open strings flatten with force far more than the real string where
  // the bow is slow (the robot-bowed cello G, mdw Vienna, CC BY 4.0:
  // tools/mdw_steady.py); its stopped notes don't. InstrumentDef::flatExcess
  // holds the difference per newton at nine dynamics, measured in the
  // instrument (tools/pressure_pitch.py --fit). The open-string allowance is
  // fitted at Pressure 0, so only Pressure's share of the force (pShare_) is
  // corrected: the allowance takes the excess back, so the pitch moves with
  // Pressure as the real string's does. 0 at Pressure 0.
  float flatCents(int s) const {
    const float* e = def_->flatExcess[s];
    const float u = std::clamp(dyn_, 0.f, 1.f) * (InstrumentDef::kFlatNodes - 1);
    const int i = std::min(static_cast<int>(u), InstrumentDef::kFlatNodes - 2);
    const float slope = e[i] + (e[i + 1] - e[i]) * (u - static_cast<float>(i));
    if (slope <= 0.f) return 0.f;
    const float F = force_[s];
    return std::clamp(slope * (F - F * pShare_[s]), -30.f, 30.f);
  }

  // At control rate: pitch, vibrato and force targets per string.
  void strings(StringTarget out[4], const PerformerControls& c) const {
    for (int s = 0; s < 4; ++s) {
      const bool lead = bowed_[s] && (bowing_ || s == str_);
      float n = currentFinger(s);
      if (lead && note_ >= 0) n += c.bend + c.pitchMod;
      const bool stopped = stopped_[s] || (lead && std::fabs(c.bend) > 0.01f);
      // Open strings are tuned a little sharp at rest (InstrumentDef): the bow
      // pulls them down. Plucked, there is no bow, so they sound at pitch.
      // The bow flattens a string it's on; an open string can't be corrected
      // by the finger, so it carries an allowance while (and only while) the
      // bow is on it (openAllow_). Unbowed open strings sit at true pitch, so
      // they ring in sympathy with stopped notes.
      // Harmonics are bowed much lighter (updateForceFactors), so they flatten
      // less: about half the allowance (natural harmonics within ±3 cents) [T].
      // Above mf the faster bow, its force capped (forceMax), flattens the
      // string less: the allowance falls to 70% at ff (tools/open_strings.py) [T].
      const float dt = std::clamp((dyn_ - 0.5f) / 0.35f, 0.f, 1.f);
      // Toward the bridge the glassy kind's light bow (contactForceOct) hardly
      // flattens it: the allowance falls to nothing by contact 0.9 (open strings
      // within ~4 cents at p and mf, sul ponticello included) [T]; the
      // ordinario kind's bow is on the players' line and keeps it.
      const float allow = (touchQ_[s] > 0.f ? 0.55f : 1.f) * (1.f - 0.3f * dt * dt * (3.f - 2.f * dt))
                          * (1.f - pontIn_ * (1.f - std::clamp(1.f - contactIn_ / 0.9f, 0.f, 1.f)));
      float tune = stopped ? 0.f : def_->openTuneCents[s] * 0.01f * openAllow_[s] * allow;
      // Ordinario near the bridge: its lighter bow flattens the open string less
      // (InstrumentDef::pontOrdTuneCents), less so toward ff (its faster bow).
      if (!stopped && pontIn_ < 1.f && contactIn_ > 0.f && def_->pontOrdTuneCents[s] != 0.f)
        tune -= def_->pontOrdTuneCents[s] * 0.01f * openAllow_[s] * (1.f - pontIn_)
                * std::min(contactIn_ / 0.85f, 1.2f) * (1.f - 0.6f * dt * dt * (3.f - 2.f * dt));
      // Open strings in pure fifths around A (G -3.9, D -2.0, E +2.0 cents).
      if (!stopped) tune += 0.01f * c.intonStyle * openPureCents(s);
      // Stopped notes: the finger corrects the bow's flattening (the
      // instrument's stoppedTuneCents), only while bowed; harmonics, bowed
      // lighter, about half.
      if (stopped && lead && art_ != kPizzicato)
        tune += def_->stoppedTuneCents[s] * 0.01f * (touchQ_[s] > 0.f ? 0.55f : 1.f);
      // Pressure: an open string flattens as the real one does (flatCents).
      if (!stopped && pShare_[s] != 1.f && !labNoFlat && bowed_[s] && bowing_ && art_ != kPizzicato && touchQ_[s] <= 0.f)
        tune += 0.01f * flatCents(s);
      // Tone Wander: the finger's own slow drift, per string (not on an open
      // string, which has no finger).
      const float wc = (stopped && lead) ? wanderPitch(s) : 0.f;
      tune += 0.01f * wc;
      const float noteHz = mtof(n + tune, c.a4);
      float vib = 0.f;
      if (stopped && (lead || s == str_)) {
        // The centre drift goes with the vibrato (a straight note stays put).
        const float withVib = std::min(1.f, vibCents_ / 10.f);
        vib = vibCents_ * std::sin(6.2831853f * vibPhase_) + withVib * vibDrift_;
      }
      out[s].noteHz = noteHz;
      out[s].wanderCents = wc;
      out[s].hz = noteHz * std::pow(2.f, vib / 1200.f);
      out[s].stopped = stopped;
      out[s].exact = stopped_[s] && fingerExact_[s];
      out[s].force = force_[s] * gjMul_[s];
      out[s].damp = (bowed_[s] || s == str_) ? damp_ : 0.f;
      out[s].ringLoss = ringMask_[s] ? ringA_ : 0.f;
      out[s].touchQ = touchQ_[s];
      out[s].touchR = touchQ_[s] > 0.f ? kTouchR : 0.f;
      out[s].landId = landId_[s];
      out[s].landUp = landUp_[s];
      out[s].landT = landUp_[s] ? kLandOn : kLandOff;
      // Finger speed along the string during a shift: x = L (1 - 2^(-p/12)),
      // p semitones above the open string; dn/dt from the S-curve.
      out[s].slide = 0.f;
      if (shiftT_[s] < 1.f && stopped) {
        const float t = shiftT_[s];
        const float dndt = (fingerVia_[s] - fingerFrom_[s]) * slideRate(t) / shiftDur_[s];
        const float pos = n - static_cast<float>(def_->strings[s].openNote);
        const float dxdn = def_->scaleLength * 0.0577623f * std::pow(2.f, -pos / 12.f);  // L ln2/12 2^(-p/12)
        out[s].slide = std::fabs(dxdn * dndt);
      }
    }
  }

  float beta() const { return betaT_ * wanderBeta_; }
  float speedTarget() const { return vbT_; }  // m/s, the bow's target speed (labs)
  float dynamicNow() const { return dyn_; }  // the dynamic the bow plays now (labs)
  const OnsetEvent& onset() const { return onset_; }
  float forceOn(int s) const { return force_[s]; }
  // Bow force re mf on the players' line, in octaves (smoothed; 0 unbowed).
  float brightness() const { return bright_; }
  float dynamic() const { return dyn_; }
  bool pizzicato() const { return art_ == kPizzicato; }
  float bowVelocity() const { return vb_; }
  int currentString() const { return str_; }
  int chordSize() const { return chordN_; }
  int heldCount() const { return nHeld_; }  // keys down (tests)
  int heldNote(int i) const { return held_[i]; }  // i < heldCount(), oldest first

  // Rules about the keys and the bow that always hold, however the keys
  // were played (the notes sounding needn't match the keys down: a slur, a
  // rolled chord, a too-wide chord, a ringing string all differ). Returns
  // the broken rules (0: none) and a note involved. Cheap (no allocation):
  // the tests check it constantly and the synth once per control block.
  enum Audit : int {
    kAuditTooManyBowed = 1,     // the bow on more than two strings
    kAuditBowedCount = 2,       // bowed strings don't match the note or chord being bowed
    kAuditBowWithoutKey = 4,    // the bow on a string with no key down (and not a "stop" release)
    kAuditStopTooLong = 8,      // a "stop" release still on the string after kAuditStopMax
    kAuditNotHeld = 16,         // the note (or a chord note) being bowed is not a key down
    kAuditHeldTwice = 32,       // a key in the held list twice
  };
  static constexpr float kAuditStopMax = 2.f;  // s: a stop takes ~0.2 s (tremolo up to ~0.5)
  int audit(int& note) const {
    int bad = 0;
    note = -1;
    int bowed = 0;
    for (int s = 0; s < 4; ++s) bowed += bowed_[s];
    if (bowed > 2) bad |= kAuditTooManyBowed;
    if (!bowing_ && bowed != 0) bad |= kAuditBowedCount;
    if (bowing_ && bowed != (chordN_ >= 2 ? 2 : 1)) bad |= kAuditBowedCount;
    if (bowing_ && nHeld_ == 0 && !stopping_) bad |= kAuditBowWithoutKey, note = note_;
    if (stopping_ && since(stopStart_) > kAuditStopMax) bad |= kAuditStopTooLong, note = note_;
    auto held = [&](int n) {
      for (int i = 0; i < nHeld_; ++i)
        if (held_[i] == n) return true;
      return false;
    };
    if (bowing_ && !stopping_ && nHeld_ > 0) {
      if (chordN_ >= 2) {
        for (int i = 0; i < chordN_; ++i)
          if (!held(chordNote_[i])) bad |= kAuditNotHeld, note = chordNote_[i];
      } else if (!held(note_)) {
        bad |= kAuditNotHeld, note = note_;
      }
    }
    for (int i = 0; i < nHeld_; ++i)
      for (int j = i + 1; j < nHeld_; ++j)
        if (held_[i] == held_[j]) bad |= kAuditHeldTwice, note = held_[i];
    return bad;
  }
  int sounding() const { return note_; }    // the note last played (the top of a chord), -1 before any
  // The key this player is following: the last one pressed of those down, else
  // the note last played (a chord waiting for its window is already followed).
  int following() const { return nHeld_ > 0 ? held_[nHeld_ - 1] : note_; }
  // The same once `note` is let go (the note itself if no other key is down).
  int followingWithout(int note) const {
    for (int i = nHeld_ - 1; i >= 0; --i)
      if (held_[i] != note) return held_[i];
    return note;
  }
  bool bowing() const { return bowing_; }
  bool bowedString(int s) const { return bowed_[s]; }
  float bowPosition() const { return bowPos_; }

  // At control rate: smoothing, targets, vibrato envelope, finger lifts.
  void controlTick(const PerformerControls& c, float dtControl) {
    // Smooth the continuous controls (~15 ms) on this fixed clock.
    prime(c);
    const float k = 1.f - std::exp(-dtControl / 0.015f);
    wanderTick(c, dtControl);
    glassyTick(dtControl);
    dynIn_ += (c.dynamics - dynIn_) * k;
    pressureIn_ += (c.pressure - pressureIn_) * k;
    contactIn_ += (c.contact - contactIn_) * k;
    pontIn_ += (c.pontStyle - pontIn_) * k;
    tiltIn_ += (c.tilt - tiltIn_) * k;
    // Brightness drive: the bow force on the players' line, in octaves re mf
    // (dynamics 0.557, the middle of the p/f pair the radiation was fitted on).
    // f ~ e^(3.62 d) x 2^(1.5 pressure) x 2^contactForceOct(contact)
    // (computeTargets:
    // vb ~ e^(1.4 d), vb/beta ~ e^(3 d), f ~ vb^-0.39 (vb/beta)^1.39; the
    // contact moves beta by 2^(-1.5 c)). Not bowing: neutral. ~20 ms glide.
    {
      const bool bowed = bowing_ && art_ != kPizzicato;
      const float want = bowed ? std::clamp(5.23f * (dyn_ - 0.557f) + 1.5f * pressureIn_ + contactBrightOct(contactIn_, pontIn_, def_->glassyDepth), -3.f, 3.f) : 0.f;
      bright_ += (want - bright_) * (1.f - std::exp(-dtControl / 0.02f));
    }
    // Open-string bow allowance: eases in and out with the bow (~30 ms).
    const float ka = 1.f - std::exp(-dtControl / 0.03f);
    for (int st = 0; st < 4; ++st) {
      const float want = bowed_[st] && bowing_ && art_ != kPizzicato ? 1.f : 0.f;
      openAllow_[st] += (want - openAllow_[st]) * ka;
    }
    computeTargets(c);
    const float d = dyn_;
    const float age = noteAge_ - c.vibDelay;
    const float ramp = age <= 0.f ? 0.f : std::min(1.f, age / 0.35f);
    // Peak-to-peak depth given; amplitude is half. Louder = wider, faster.
    // Shaped by context (shapeVibrato), and on long strokes it keeps growing
    // a little for ~1.5 s, as players' vibrato does [T].
    const float grow = 1.f - c.vibShape * 0.25f * (1.f - std::min(1.f, std::max(0.f, age) / 1.5f));
    const float fast = vibFast_ * std::max(0.f, 1.f - keyAge_ / 0.5f);
    vibShapeK_ = 1.f + c.vibShape * (vibReg_ * (1.f - 0.7f * fast) - 1.f);
    vibCents_ = 0.5f * c.vibDepth * (0.6f + 0.8f * d) * ramp * vibDepthJit_ * vibShapeK_ * grow * vibAfterShift();
    vibRateNow_ = c.vibRate * (0.9f + 0.2f * d) * vibRateJit_ * vibMeterK_;
    // Fingers leave strings the bow has left, so they ring open (a "finger
    // off" release lifts the playing finger too, soon after the bow).
    for (int s = 0; s < 4; ++s) {
      const bool due = fingerOffAt_[s] > 0.f && now_ >= fingerOffAt_[s] && !(bowed_[s] && bowing_);
      if (due) fingerOffAt_[s] = 0.0;
      if (!stopped_[s] || (!due && (bowed_[s] || s == str_))) continue;
      if (due || since(offTime_[s]) >= c.fingerLift) {
        stopped_[s] = false;
        placeFinger(s, static_cast<float>(def_->strings[s].openNote));
      }
    }
  }

  static float mtof(float n, float a4) { return a4 * std::pow(2.f, (n - 69.f) / 12.f); }

 private:
  static constexpr int kMaxHeld = 16;

  // Scales (docs/MODEL.md "Scales") --------------------------------------
  // Where a key sounds, as a fractional MIDI note: the key itself, unless a
  // retuned scale put it elsewhere as it was pressed.
  float pitchOf(int note) const {
    return note >= 0 && note < 128 ? static_cast<float>(note) + scaleOff_[note] : static_cast<float>(note);
  }
  bool exact(int note) const { return note >= 0 && note < 128 && exact_[note]; }
  // Semitones between two keys as they sound, rounded.
  int leap(int a, int b) const { return static_cast<int>(std::lround(std::fabs(pitchOf(a) - pitchOf(b)))); }
  // The open strings stay in their own tuning whatever the scale, so an
  // open string plays a scale's note only if it's there already, within
  // kOpenTol; where no string below could finger it (the lowest string, or a
  // chosen one), also the note it is named for.
  static constexpr float kOpenTol = 0.025f;
  static constexpr float kNut = 0.35f;  // semitones: no finger stops a string nearer its nut than this [T]
  bool openWithin(int s, float pitch, float tol, const PerformerControls& c) const {
    return std::fabs(pitch - static_cast<float>(def_->strings[s].openNote) - 0.01f * c.intonStyle * openPureCents(s)) <= tol;
  }
  // Does string s, open, play this key?
  bool playsOpen(int s, int note, const PerformerControls& c) const {
    return exact(note) ? openWithin(s, pitchOf(note), kOpenTol, c) || std::fabs(pitchOf(note) - static_cast<float>(def_->strings[s].openNote)) <= kOpenTol
                       : note == def_->strings[s].openNote;
  }
  // Can string s take this key at the scale's pitch, open or stopped?
  bool takes(int s, int note, const PerformerControls& c) const {
    const int open = def_->strings[s].openNote;
    if (!exact(note)) return open <= note;
    return pitchOf(note) >= static_cast<float>(open) + kNut || openWithin(s, pitchOf(note), kOpenTol, c);
  }

  // The smoothed controls start at their first values (no glide from defaults).
  void prime(const PerformerControls& c) {
    if (primed_) return;
    dynIn_ = c.dynamics;
    pressureIn_ = c.pressure;
    contactIn_ = c.contact;
    pontIn_ = c.pontStyle;
    tiltIn_ = c.tilt;
    primed_ = true;
  }

  void removeHeld(int note) {
    for (int i = nHeld_ - 1; i >= 0; --i)
      if (held_[i] == note) removeHeldAt(i);
  }
  void removeHeldAt(int i) {
    for (int j = i; j + 1 < nHeld_; ++j) {
      held_[j] = held_[j + 1];
      vel_[j] = vel_[j + 1];
      press_[j] = press_[j + 1];
    }
    --nHeld_;
  }

  // The last key went up: end the note the chosen way.
  void release(float relVel, const PerformerControls& c) {
    int mode = c.releaseMode;
    if (mode == 0) mode = relVel > 0.7f ? 2 : 1;  // a quick key-up stops the bow on the string
    if (art_ == kPizzicato) {
      // A plucked note rings on; "stop" damps it with the hand.
      if (mode == 2) {
        muting_ = true;
        muteStart_ = now_;
      }
      if (mode == 3)
        for (int s = 0; s < 4; ++s)
          if (stopped_[s]) fingerOffAt_[s] = now_ + 0.04f;
      return;
    }
    if (mode == 2 && bowing_) {
      stopping_ = true;
      stopStart_ = now_;
      return;
    }
    if (bowing_ && c.releaseRing < 0.999f) {
      // Release Ring below 100%: damp the strings after the lift,
      // kRingMax x (1 - ring)^2 (1/s): the top of the range changes the ring
      // gently [T].
      ringing_ = true;
      ringStart_ = now_;
      ringTarget_ = kRingMax * (1.f - c.releaseRing) * (1.f - c.releaseRing);
      // Every string: the tail after a lift is mostly the others ringing in
      // sympathy (the cello's G3 leaves its open G ringing an octave below);
      // damping only the bowed one hardly shortened it [T].
      for (int s = 0; s < 4; ++s) ringMask_[s] = true;
    }
    lift();
    if (mode == 3)
      for (int s = 0; s < 4; ++s)
        if (stopped_[s]) fingerOffAt_[s] = now_ + 0.04f;  // the finger leaves just after the bow
  }

  // A new note (or all notes off) ends Release Ring's damping at once: the
  // stroke that follows starts as if it weren't there.
  void endRing() {
    ringing_ = false;
    ringA_ = 0.f;
    for (bool& m : ringMask_) m = false;
  }

  void lift() {
    if (bowing_) liftedAt_ = now_;
    bowing_ = false;  // the bow leaves the string(s); they ring on
    for (int s = 0; s < 4; ++s)
      if (bowed_[s]) {
        bowed_[s] = false;
        offTime_[s] = now_;
      }
  }

  void setBowed(int s, bool on) {
    if (bowed_[s] && !on) offTime_[s] = now_;
    bowed_[s] = on;
  }

  // Keys pressed within the chord window of the newest key, lowest first.
  // Assign them to adjacent strings (lowest positions); false if they can't
  // be played as one chord.
  bool tryChord(const PerformerControls& c) {
    int notes[4], n = 0;
    float vel = 0.f;
    for (int i = nHeld_ - 1; i >= 0 && n < 4; --i)
      if (since(press_[i]) <= c.chordWindow) {
        notes[n++] = held_[i];
        vel = std::max(vel, vel_[i]);
      }
    if (n < 2) return false;
    std::sort(notes, notes + n, [this](int a, int b) { return pitchOf(a) < pitchOf(b); });
    for (int i = 1; i < n; ++i)
      if (notes[i] == notes[i - 1]) return false;
    // The whole chord if it fits on adjacent strings, else its top notes.
    int best = -1;
    while (n >= 2) {
      int bestCost = 1 << 20;
      for (int s0 = 0; s0 + n <= 4; ++s0) {
        int lo = 99, hi = -99;
        bool ok = true;
        for (int j = 0; j < n && ok; ++j) {
          const int pos = static_cast<int>(std::lround(pitchOf(notes[j]) - static_cast<float>(def_->strings[s0 + j].openNote)));
          if (pos < 0 || pos > 14) ok = false;
          // (A retuned note near a string's nut: that string can't, unless it's the lowest.)
          if (s0 + j > 0 && !takes(s0 + j, notes[j], c)) ok = false;
          lo = std::min(lo, pos);
          hi = std::max(hi, pos);
        }
        if (!ok || hi - lo > def_->hand.chordSpan) continue;  // the hand spans about a fifth on the violin
        const int cost = hi;               // lowest positions win
        if (cost < bestCost) bestCost = cost, best = s0;
      }
      if (best >= 0) break;
      for (int j = 0; j + 1 < n; ++j) notes[j] = notes[j + 1];  // drop the lowest
      --n;
    }
    if (best < 0) return false;
    const bool wasChord = chordN_ > 0;
    // A chord started from silence (the first of its keys began this stroke)
    // keeps that stroke; otherwise it's a new one, like any key.
    const bool fresh = !bowing_ || noteAge_ <= c.chordWindow + 0.005f;
    for (int s = 0; s < 4; ++s) setBowed(s, false);
    chordN_ = n;
    for (int j = 0; j < n; ++j) {
      const int s = best + j;
      chordStr_[j] = s;
      chordNote_[j] = notes[j];
      stopped_[s] = !playsOpen(s, notes[j], c);
      fingerExact_[s] = exact(notes[j]);
      placeFinger(s, stopped_[s] ? pitchOf(notes[j]) : static_cast<float>(def_->strings[s].openNote));
    }
    tuneChord(n, c);
    note_ = notes[n - 1];
    str_ = chordStr_[n - 1];
    vel_now_ = vel;
    for (float& q : touchQ_) q = 0.f;
    if (c.articulation == kPizzicato) {
      // A plucked chord is strummed, low to high, ~12 ms apart.
      art_ = kPizzicato;
      for (int j = 0; j < n; ++j) startPluck(chordStr_[j], vel, 0.012f * static_cast<float>(j));
      chordN_ = 0;
      lift();
      return true;
    }
    art_ = c.articulation == kHarmonics ? kArco : c.articulation;  // chords: no harmonics
    rollIdx_ = 0;
    rollStart_ = now_;
    applyChordContact();
    if (!fresh && !wasChord) startStroke(vel, c, true);
    else if (!bowing_) startStroke(vel, c, false);
    else computeTargets(c);
    return true;
  }

  // Which strings the bow touches: both of a double stop; for 3-4 notes, the
  // pair at rollIdx_ (lower pair first, then onto the upper pair).
  void applyChordContact() {
    for (int s = 0; s < 4; ++s) setBowed(s, false);
    if (chordN_ == 2) {
      setBowed(chordStr_[0], true);
      setBowed(chordStr_[1], true);
    } else if (chordN_ >= 3) {
      setBowed(chordStr_[rollIdx_], true);
      setBowed(chordStr_[rollIdx_ + 1], true);
    }
    updateForceFactors();
  }

  int chooseString(int note, bool slur, const PerformerControls& c) const {
    // A chosen string (keyswitch / String parameter) plays every note it
    // reaches: from its open note up two octaves.
    const int forced = c.forcedString;
    if (forced >= 0 && forced < 4) {
      const int open = def_->strings[forced].openNote;
      if (exact(note)) {
        const float up = pitchOf(note) - static_cast<float>(open);
        if ((up >= 0.f || playsOpen(forced, note, c)) && up <= 24.5f) return forced;
      } else if (note >= open && note <= open + 24) {
        return forced;
      }
    }
    const bool slow = gapRaw_ >= 0.25f;
    if (slur) {
      const int open = def_->strings[str_].openNote;
      // Portamento (player doc §3.3): a player who slides keeps a slow,
      // slurred leap of a third or more on the string and shifts, from a
      // stopped note, up to an octave above the open string [T].
      const int at = static_cast<int>(std::lround(pitchOf(note)));  // (the key itself, but in a retuned scale)
      const bool isOpen = playsOpen(str_, note, c), fits = takes(str_, note, c);
      if (c.portamento > 0.f && gapRaw_ >= 0.3f && pitchOf(note_) > static_cast<float>(open) && leap(note, note_) >= 3 && fits && !isOpen &&
          at <= open + 12)
        return str_;
      // Otherwise stay on the current string up to the next string's open note
      // (and the note isn't its open string we'd rather stop on the string below).
      if (fits && at <= open + def_->hand.stayReach && !(isOpen && str_ > 0 && wantsStopped(slow, c)))
        return str_;
    }
    int s = 0;
    for (int i = 0; i < 4; ++i)
      if (takes(i, note, c)) s = i;
    // An open string can't take vibrato: unless the playing is fast, a player
    // stops the note with the fourth finger on the string below (player doc
    // §3.1; Avoid Open Strings, #24) [T].
    if (s > 0 && playsOpen(s, note, c) && wantsStopped(slow, c)) --s;
    return s;
  }
  bool wantsStopped(bool slow, const PerformerControls& c) const {
    return c.avoidOpen && slow && c.vibDepth > 0.f && (c.articulation == kArco || c.articulation == kMartele);
  }

  void play(int note, float vel, bool slur, const PerformerControls& c) {
    int s = chooseString(note, slur, c);
    const float prevNote = pitchOf(note_ >= 0 ? note_ : note);
    vel_now_ = vel;
    note_ = note;
    float n = std::max(pitchOf(note), static_cast<float>(def_->strings[0].openNote - 7));
    bool open = playsOpen(s, note, c);
    // Harmonics: play the note as a natural or artificial harmonic; the
    // finger stops the fundamental and a light touch picks the partial.
    for (float& q : touchQ_) q = 0.f;
    if (art_ == kHarmonics) {
      int hs;
      float q, stop;
      bool natural;
      if (findHarmonic(note, c, hs, stop, q, natural)) {
        s = hs;
        n = stop;
        open = natural;
        touchQ_[s] = q;
      }
    }
    if (open) n = static_cast<float>(def_->strings[s].openNote);
    fingerExact_[s] = exact(note);
    if (!open && !exact(note)) n += 0.01f * c.intonStyle * (melodicCents(note) + leadingToneLift(note));  // the sounding note's tuning
    if (!open && c.noteCents != 0.f) n += 0.01f * c.noteCents;                             // this player's error
    // Finger (KB §11.2, player doc §3.3). Slurred on a sounding string:
    // within the hand's reach (or to/from the open string) a finger lands or
    // lifts; out of reach the hand shifts: the old finger slides with it,
    // then the new finger lands (Flesch's L-type; the same finger if the
    // slide reaches the note). Otherwise the finger is placed silently.
    const float openN = static_cast<float>(def_->strings[s].openNote);
    const float k = n - openN;
    const bool sounding = force_[s] > 0.f || (s == str_ && bowing_);
    if (sounding && slur) {
      const float from = currentFinger(s);
      const float kFrom = from - openN;
      const bool up = k > kFrom;
      fingerFrom_[s] = fingerVia_[s] = from;
      fingerTo_[s] = n;
      shiftT_[s] = 1.f;
      dropT_[s] = 0.f;
      dropDur_[s] = up ? 0.002f : 0.003f;
      tapPending_[s] = tapFor(up, vel);
      if (open || kFrom < 0.5f || (inReach(k) && inReach(kFrom))) {
        // A finger change. A stopped note out of reach after the open string:
        // the hand moved while the open string sounded.
        if (!open && !inReach(k)) hand_ = handFor(k, up);
      } else {
        const float newHand = handFor(k, up);
        float via = from + (newHand - hand_);
        via = up ? std::min(via, n) : std::max(via, n);  // never past the note
        // Portamento glides into the note: the new finger takes over part-way
        // and completes the slide (the "Russian" way, from underneath),
        // rather than the old finger stopping at the intermediary note and
        // the new one dropping on (Flesch's B-portamento, as quick shifts
        // still do). Chosen by ear over the B-type (docs/HISTORY.md, #33).
        const bool glideIn = kArriveGlide && c.portamento > 0.f && gapRaw_ >= 0.3f;
        if (glideIn) via = n;
        hand_ = newHand;
        fingerVia_[s] = via;
        const float slideSt = std::fabs(via - from);
        const float interval = std::fabs(n - prevNote);
        // A gentle key slides slowly and expressively, a hard one shifts quickly
        // (x1.4 at velocity 0.2, x1 at 0.5, x0.4 at 1).
        const float speed = std::clamp(1.6f - 1.2f * vel, 0.4f, 1.4f);
        shiftDur_[s] = 0.008f + c.shiftTime * std::min(1.f, slideSt / 5.f) * speed;
        // Portamento (player doc §3.3): on slow slurred leaps of a third or
        // more, an audible slide, up to x7 longer: none in fast passages [T].
        const float slow = std::clamp((gapRaw_ - 0.3f) / 0.5f, 0.f, 1.f);
        const float leap = std::clamp((interval - 2.f) / 5.f, 0.f, 1.f);
        shiftDur_[s] *= 1.f + 6.f * c.portamento * slow * leap;
        shiftT_[s] = slideSt > 0.01f ? 0.f : 1.f;
        if (slideSt > 0.01f) {
          slideFrom_ = now_;
          slideTo_ = now_ + shiftDur_[s];
        }
        if (std::fabs(n - via) < 0.01f) {
          dropT_[s] = 1.f;  // the same finger: it just arrives
          // (gliding in: the new finger lands half-way through the slide)
          tapHalf_[s] = glideIn && tapPending_[s] != 0.f ? tapPending_[s] : 0.f;
          tapPending_[s] = 0.f;
        }
      }
      // A finger change with no slide lands at once: softly (the string
      // takes the landing, BowedString::land), so the pitch target moves now.
      if (kSoftLanding && shiftT_[s] >= 1.f && dropT_[s] < 1.f) {
        requestLanding(s, fingerTo_[s] > fingerVia_[s]);
        dropT_[s] = 1.f;
      } else if (kSoftLanding && shiftT_[s] < 1.f && dropT_[s] < 1.f) {
        landAfterSlide_[s] = true;
      }
      if (shiftT_[s] >= 1.f && tapPending_[s] != 0.f) {
        tapStart_[s] = now_;
        tapAmp_[s] = tapPending_[s];
        tapPending_[s] = 0.f;
      }
    } else {
      placeFinger(s, n);
      if (!open && !inReach(k)) hand_ = handFor(k, k > hand_);
    }
    stopped_[s] = !open;
    str_ = s;
    // The bow is on this string only (a crossing leaves the others ringing).
    for (int k = 0; k < 4; ++k) setBowed(k, k == s);
    updateForceFactors();
    if (!slur) startStroke(vel, c, bowing_);
    else computeTargets(c);
  }

  // The swell's depth (dB, at Attack Swell 1) and length by dynamic
  // (InstrumentDef::swellDb/swellT). The violin's fitted to the Philharmonia
  // rise times per dynamic (pp..ff at velocities 20..120, i.e. dynamics
  // 0.24..0.79 at the default Velocity -> Dynamics): within 3 dB of the
  // sustain after ~150 / 160 / 170+ / 75 / 50 / 35 ms [T].
  static float swellTable(float d, const float* v) {
    static constexpr float kD[6] = {0.24f, 0.35f, 0.46f, 0.571f, 0.681f, 0.792f};
    if (d <= kD[0]) return v[0];
    for (int i = 1; i < 6; ++i)
      if (d < kD[i]) return v[i - 1] + (v[i] - v[i - 1]) * (d - kD[i - 1]) / (kD[i] - kD[i - 1]);
    return v[5];
  }
  float swellDepth(float d) const { return swellTable(d, def_->swellDb); }
  float swellLength(float d) const { return swellTable(d, def_->swellT); }  // s

  // A new stroke: a bow change if the bow is moving, else from the air.
  void startStroke(float vel, const PerformerControls& c, bool change) {
    const bool rebow = change && bowing_;
    noteAge_ = 0.f;
    rounding_ = false;
    strokeForce_ = 1.f;
    turnAt_ = 0.03f + 0.025f * c.autoChangeVary * (1.f + bipolar());
    // Guettler plane: acceleration proportional to force, steeper with velocity.
    attackK_ = (6.f + 8.f * vel) * (1.f + 1.5f * c.bite);
    accent_ = std::max(0.f, vel - 0.55f) * (0.6f + 1.2f * c.bite);
    // Attack swell (measured on the Philharmonia violin, docs/EVALUATION.md):
    // a bowed note grows into its level. Its first 60 ms sit 12-13 dB under
    // the peak at pp-mp, ~7 dB at mf, 3-5 dB at f-ff; within 3 dB after
    // 170-250 / 70-200 / 58-77 ms. Fitted [T]: the deficit D0 (1 - t/T)^2 with
    // D0 15 dB (soft) .. 4 dB (loud), T 0.36 .. 0.26 s. From rest only in
    // full: a new bow mid-phrase (detache) gets 40% of the depth over half the
    // time, and in fast passages less still (notes under ~0.3 s apart).
    computeDyn(c);
    {
      swellDb_ = c.swell * swellDepth(dyn_);
      swellT_ = swellLength(dyn_);
      // Above a register (InstrumentDef::swellTPerOct; the viola's high notes).
      if ((def_->swellTPerOct != 0.f || def_->swellDbPerOct != 0.f) && note_ >= 0) {
        const float oct = std::max(0.f, (pitchOf(note_) - def_->swellPitchRef) / 12.f);
        const float lo = def_->swellPitchMin, hi = def_->swellPitchMax;
        swellT_ *= std::clamp(std::exp2(def_->swellTPerOct * oct), lo, hi);
        swellDb_ *= std::clamp(std::exp2(def_->swellDbPerOct * oct), lo, hi);
      }
      if (change && bowing_) {
        swellDb_ *= 0.4f * std::clamp((gapRaw_ - 0.12f) / 0.25f, 0.f, 1.f);
        swellT_ *= 0.5f;
      }
    }
    if (change && bowing_) {
      bowChange(c);
    } else {
      // From the air: the starting force (InstrumentDef::attackLift).
      const float lift = labAttackLift >= 0.f ? labAttackLift : def_->attackLift;
      if (lift > 0.f) {
        const float tau = labAttackTau >= 0.f ? labAttackTau : def_->attackLiftTau;
        const float vary = labAttackVary >= 0.f ? labAttackVary : def_->attackVary;
        startLift_ = lift * (1.f + vary * bipolar());
        startLiftDecay_ = std::exp(-1.f / (std::max(tau, 1e-3f) * fs_));
      }
      // From the air: alternate, unless the bow is nearly at one end.
      dir_ = bowPos_ > 0.8f ? -1.f : (bowPos_ < 0.2f ? 1.f : -dir_);
      // Bowing to the meter (player doc §2): a down-bow (frog to tip) on a
      // strong beat, an up-bow on a phrase's pickup, if 40% of the bow is
      // left that way (with less, a long note would run out of bow and change
      // mid-note: an unexpected extra note). With time in the air (80 ms+),
      // the bow is re-taken first: to the frog for a down-bow, to the middle
      // for a pickup up-bow, so the downbeat after it has most of the bow.
      // Strong beats only (the downbeat, a mid-bar beat); other beats alternate.
      // A phrase starting on any beat after a rest (0.25 s+) starts down-bow;
      // one starting off the beat (a pickup) starts up-bow. Mid-phrase, other
      // notes alternate.
      const float rest = since(liftedAt_);
      const bool down = meter_ >= 0.7f || (meter_ >= 0.5f && rest > 0.25f);
      const bool up = meter_ <= 0.25f && rest > 0.25f;
      if (meter_ >= 0.f && c.metric > 0.05f && (down || up)) {
        const float want = down ? 1.f : -1.f;
        const bool retake = rest > 0.08f;
        if (retake) bowPos_ = want > 0.f ? 0.15f + 0.03f * bipolar() : 0.5f + 0.03f * bipolar();
        if (retake || (want > 0.f ? bowPos_ < 0.6f : bowPos_ > 0.4f)) dir_ = want;
      }
      vb_ = 0.f;
      bowing_ = true;
    }
    // The hand balances the bow's weight, imperfectly (player doc §1.4: frog
    // heavier, tip lighter; residual error a few % per stroke) [T].
    strokeForce_ = 1.f + 0.03f * bipolar();
    computeTargets(c);
    ++onset_.id;
    onset_.string = str_;
    onset_.vel = vel;
    onset_.levelRatio = levelRatio_;
    onset_.down = dir_ > 0.f;
    onset_.rebow = rebow;
    onset_.art = art_;
  }

  // Force scale per bowed string, relative to the assistant's base force:
  // string impedance (F ∝ Z^1.39 on the players' line), more force above a
  // fifth up the string (short, high strings: the body loads them, F_min
  // rises) [T], and more on each string when two share the bow: two strings
  // driving one bridge load each other (e.g. A4's 3rd harmonic is E5's 2nd),
  // which raises F_min (measured with instrument_lab chord) [T].
  // Notes whose fundamental sits on a body resonance need more force too
  // (the body absorbs, F_min rises, KB §5.4): log2 F += 1.5 * 25 Z0 |Y(f0)|,
  // fitted with tools/calibrate_force.py (C#5 on the 550 Hz mode) [T].
  void updateForceFactors() {
    int count = 0;
    for (int s = 0; s < 4; ++s) count += bowed_[s];
    for (int s = 0; s < 4; ++s) {
      const float z = def_->strings[s].z0;
      const float ratio = std::pow(2.f, (fingerTo_[s] - static_cast<float>(def_->strings[s].openNote)) / 12.f);
      const float pos = std::pow(std::max(1.f, ratio / 1.5f), 0.7f);
      float body = 1.f;
      if (bridge_) {
        const float hz = mtof(fingerTo_[s], 440.f);
        const float load = std::min(1.f, def_->bodyForceK * z * bridge_->magnitude(hz, s));
        body = std::pow(2.f, 1.5f * load);
      }
      fFactor_[s] = std::pow(z / def_->zRef, def_->forceZExp) * pos * body * def_->forceTrim[s] * (count >= 2 ? 1.0f : 1.f);
      fMax_[s] = def_->forceMax * pos;
      // Harmonics: a much lighter bow; quarter touches lighter still. Through
      // the synth: octaves within ~5 cents, thirds/quarters within ~15 [T].
      if (touchQ_[s] > 0.f) fFactor_[s] *= touchQ_[s] < 0.3f ? 0.15f : 0.3f;
    }
    // Double stops: more weight on the lower string so the upper one doesn't
    // go flat (player doc §2.6) [T: 1.12 / 0.9].
    if (count == 2) {
      int lo = -1, hi = -1;
      for (int s = 0; s < 4; ++s)
        if (bowed_[s]) (lo < 0 ? lo : hi) = s;
      fFactor_[lo] *= 1.12f;
      fFactor_[hi] *= 0.9f;
    }
  }

  // Intonation (player doc §3.2) ---------------------------------------
  // Players tune by fifths from the open strings (Pythagorean-leaning),
  // which raises leading tones in the usual keys and makes a note matching
  // an open string ring it; double stops are tuned pure. Each note's place on
  // the chain of fifths depends on the key, estimated from recent notes.
  static int chainOf(int pc) {  // fifths above A, 0..11
    int k = (7 * (pc - 9)) % 12;
    return k < 0 ? k + 12 : k;
  }
  void hearKey(int note) {
    // Krumhansl-Kessler major profile against a decaying pitch-class count
    // (~7 notes of memory); relative minors share the key signature.
    static constexpr float kProfile[12] = {6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f};
    for (float& w : pcWeight_) w *= 0.85f;
    pcWeight_[((note % 12) + 12) % 12] += 1.f;
    int best = 2;
    float bestScore = -1.f;
    for (int t = 0; t < 12; ++t) {
      float sc = 0.f;
      for (int pc = 0; pc < 12; ++pc) sc += pcWeight_[pc] * kProfile[(pc - t + 12) % 12];
      if (sc > bestScore + 1e-4f) bestScore = sc, best = t;
    }
    int k = chainOf(best);
    if (k > 5) k -= 12;
    keyCenter_ = k + 2;  // the middle of the major scale's span on the chain (-1..+5 from the tonic)
  }
  // Cents from equal temperament: Pythagorean, the note spelled nearest the
  // key (from 5 fifths flat to 6 sharp of its centre, so minor-key leading
  // tones are sharps). A Pythagorean fifth is 1.955 cents wide.
  float melodicCents(int note) const {
    int rel = ((chainOf(((note % 12) + 12) % 12) - keyCenter_) % 12 + 12) % 12;
    if (rel > 6) rel -= 12;
    return 1.955f * static_cast<float>(keyCenter_ + rel);
  }
  // Leading tones a little higher still on metrically weak notes (player doc
  // §3.2: students preferred the sharpest leading tones there): up to +3 cents.
  float leadingToneLift(int note) const {
    if (meter_ < 0.f) return 0.f;
    int rel = ((chainOf(((note % 12) + 12) % 12) - keyCenter_) % 12 + 12) % 12;
    if (rel > 6) rel -= 12;
    return rel == 3 ? 3.f * (1.f - meter_) : 0.f;  // the major key's 7th: 5 fifths above the tonic (centre + 3)
  }
  float openPureCents(int s) const {
    int k = chainOf(def_->strings[s].openNote % 12);
    if (k > 5) k -= 12;
    return 1.955f * static_cast<float>(k);
  }
  // Pure intervals, cents from equal temperament, by semitones mod 12.
 public:
  static float justCents(int semis) {  // (also Instrument's double-stop ear)
    static constexpr float kJust[12] = {0.f, 11.7f, 3.9f, 15.6f, -13.7f, -2.0f, -9.8f, 2.0f, 13.7f, -15.6f, -3.9f, -11.7f};
    const int m = ((semis % 12) + 12) % 12;
    return kJust[m];
  }

 private:
  // A chord's notes pure against one reference: an open string if it has one
  // (it can't be retuned), else its lowest note at its melodic tuning.
  void tuneChord(int n, const PerformerControls& c) {
    int ref = 0;
    for (int j = 0; j < n; ++j)
      if (!stopped_[chordStr_[j]]) ref = j;
    const bool refOpen = !stopped_[chordStr_[ref]];
    const float refCents = refOpen ? openPureCents(chordStr_[ref]) : melodicCents(chordNote_[ref]);
    for (int j = 0; j < n; ++j) {
      const int s = chordStr_[j];
      if (!stopped_[s]) continue;
      if (exact(chordNote_[j])) {  // at the scale's pitch, not pure against the others
        placeFinger(s, pitchOf(chordNote_[j]) + 0.01f * c.noteCents);
        continue;
      }
      const int iv = chordNote_[j] - chordNote_[ref];
      const float cents = refCents + (iv >= 0 ? justCents(iv) : -justCents(-iv));
      // The player's error moves the whole chord: its intervals stay pure.
      float n = static_cast<float>(chordNote_[j]) + 0.01f * c.intonStyle * cents;
      if (c.noteCents != 0.f) n += 0.01f * c.noteCents;
      placeFinger(s, n);
    }
  }

  // Vibrato by context (player doc §3.1): wider higher up; narrow in fast
  // passages (the time since the last key: under ~0.12 s, ~30%), opening up
  // over half a second if the note is held [T].
  void shapeVibrato(float note, float gap, const PerformerControls& c) {
    vibReg_ = std::clamp(1.f + 0.25f * (note - static_cast<float>(def_->hand.vibRefNote)) / 12.f, 0.8f, 1.35f);
    vibFast_ = std::clamp((0.28f - gap) / 0.16f, 0.f, 1.f);
    keyAge_ = 0.f;
    // Faster on metrically weak notes (Timmers & Desain, KB ref 65): ±4%.
    vibMeterK_ = meter_ >= 0.f ? 1.f + 0.12f * c.vibShape * (0.5f - meter_) : 1.f;
  }

  // The slide follows a minimum-jerk curve, the usual model of a human
  // point-to-point reach (Flash & Hogan 1985): it starts and lands more
  // gently than a cubic S-curve [T]. A finger landing or lifting is a fast
  // S-curve (KB §11.2: 1-3 ms).
  // Players' slides are not symmetric: fitted with a logistic curve, a
  // violinist's slide turns fastest after its midpoint (Yang & Chew 2015/16:
  // the normalised inflection time sits past 0.5 for the violin, before it
  // for the erhu): the finger leaves gently and speeds into the note. Time
  // is warped (u = t^p) so the minimum-jerk curve's fastest point lands at
  // kSlideInflect of the slide [T: the value].
  static float slideWarpP() { return std::log(0.5f) / std::log(kSlideInflect); }
  static float slideCurve(float t) {
    const float u = kSlideInflect == 0.5f ? t : std::pow(t, slideWarpP());
    return u * u * u * (10.f + u * (6.f * u - 15.f));
  }
  // d(slideCurve)/dt.
  static float slideRate(float t) {
    const float p = kSlideInflect == 0.5f ? 1.f : slideWarpP();
    const float u = std::pow(t, p);
    const float du = p == 1.f ? 1.f : p * std::pow(std::max(t, 1e-6f), p - 1.f);
    return 30.f * u * u * (1.f - u) * (1.f - u) * du;
  }
  float currentFinger(int s) const {
    if (shiftT_[s] < 1.f) {
      return fingerFrom_[s] + (fingerVia_[s] - fingerFrom_[s]) * slideCurve(shiftT_[s]);
    }
    if (dropT_[s] < 1.f) {
      const float t = dropT_[s];
      return fingerVia_[s] + (fingerTo_[s] - fingerVia_[s]) * t * t * (3.f - 2.f * t);
    }
    return fingerTo_[s];
  }

  void placeFinger(int s, float n) {
    fingerFrom_[s] = fingerVia_[s] = fingerTo_[s] = n;
    shiftT_[s] = dropT_[s] = 1.f;
    tapPending_[s] = 0.f;
  }

  // The hand's reach (KB §11.2; player doc §3.3; HandDef): violin, from a
  // low first finger (one below the hand's place) to an extended fourth
  // (five above). k: semitones above the open string. Positions are the
  // same on every string.
  bool inReach(float k) const {
    const float r = std::round(k);
    const bool thumb = hand_ >= def_->hand.thumbFrom;
    const float below = thumb ? def_->hand.thumbBelow : def_->hand.reachBelow, above = thumb ? def_->hand.thumbReach : def_->hand.reachAbove;
    return r <= 0.f || (r >= hand_ - below && r <= hand_ + above);
  }
  // Where the hand goes for a note out of reach [T]: going up, the note
  // lands on the third finger, so the old (lower) finger slides and a higher
  // one drops (Flesch's L-type; from the third or fourth finger it is a
  // same-finger slide); going down, on the second, so the old finger slides
  // and lifts off onto the note. (HandDef: how far above the hand's place
  // those fingers stop.)
  float handFor(float k, bool up) const {
    if (!up && k - def_->hand.thumbDown >= def_->hand.thumbFrom) return std::round(k - def_->hand.thumbDown);
    return std::max(2.f, std::round(up ? k - def_->hand.upFinger : k - def_->hand.downFinger));
  }

  // A finger lands (hammer-on) or lifts sideways (lift-off, a small pluck) on
  // a bowed string: a velocity pulse at the finger (KB §11.2) [T level]. The
  // hammer-on mostly pushes the string toward the fingerboard (the other
  // polarisation), so it is the weaker of the two here.
  float tapFor(bool down, float vel) {
    return (down ? kTapHammer : kTapLift) * (0.5f + vel) * (bipolar() < 0.f ? -1.f : 1.f);
  }

  // Bow-stroke templates, from Demoucron's measured strokes (KB §11.5).
  // Sets `want` (bow velocity) and templateForce_ (base force before the
  // per-string factors); t is the time since the stroke began.
  void strokeTemplate(const PerformerControls& c, float dt, float& want) {
    const float t = noteAge_, d = dyn_;
    auto sin2 = [](float x) { const float v = std::sin(1.5707963f * x); return v * v; };
    if (art_ == kMartele) {
      // Pinch with the bow still, then a fast stroke while the force drops
      // over 0.2 s, with the bow's ~13 Hz ripple; the bow stays on the string.
      const float fp = 0.8f + 1.9f * d, tp = 0.06f * d, vm = 0.5f + 0.7f * d, T = 0.25f + 0.08f * d, A = 0.42f;
      const float fmin = 0.25f + 0.2f * d;
      if (t < tp) {
        want = 0.f;
        templateForce_ = fp;
        return;
      }
      const float u = t - tp;
      float v = 0.f;
      if (u < A * T) v = vm * sin2(u / (A * T));
      else if (u < T) v = vm * (1.f - sin2((u - A * T) / ((1.f - A) * T)));
      else damp_ = std::min(1.f, damp_ + 2.f * dt / 0.015f);  // at rest on the string: it damps
      want = dir_ * v;
      const float drop = u < 0.2f ? 0.5f * (fp - fmin) * (1.f + std::cos(3.14159265f * u / 0.2f)) : 0.f;
      // Bow Tilt: fewer hairs, a softer contact spring, a slower bounce (KB §11.5: tilt lowers
      // k_c; f ~ sqrt(k_c)): x2^(-(tilt - 0.5) / 2), 13 Hz at the default [T].
      const float bounceHz = 13.f * std::pow(2.f, -0.5f * (tiltIn_ - 0.5f));
      const float ripple = 0.15f * fp * std::exp(-u / 0.08f) * std::cos(6.2831853f * bounceHz * u);
      templateForce_ = std::max(0.f, fmin + drop + ripple);
    } else if (art_ == kSautille) {
      // The bow bounces by itself (Guettler & Askenfelt 1997, KB §11.5): the
      // speed is a sine at half the note rate (one note per half cycle,
      // starting at the reversal) and the force a cosine at the note rate,
      // clipped at 0 (briefly in the air), peaking 53 degrees of its cycle
      // after the reversal: their "perfect" phase. The cycle is the time
      // between key presses (60-200 ms). Peak force as spiccato (x0.4 of
      // Demoucron's 0.5-3 N).
      const float T = std::clamp(noteGap_, 0.06f, 0.2f);
      const float fm = 0.4f * (0.5f + 2.5f * std::pow(d, 1.5f));
      const float vm = 0.08f + 0.6f * std::pow(d, 1.2f);
      if (t < T) {
        const float ph = 6.2831853f * t / T - 0.925f;  // 53 degrees
        templateForce_ = std::max(0.f, fm * (0.35f + 0.65f * std::cos(ph)));
        want = dir_ * vm * std::sin(3.14159265f * t / T);
      } else {
        templateForce_ = 0.f;  // no next note: the bow leaves the string
        want = 0.f;
      }
    } else if (art_ == kSpiccato) {
      // Thrown: a ~75 ms force bell (rise a little faster than the fall) with a
      // half-sine stroke, then in the air. Demoucron measured 0.5 N (p) to 3 N
      // (f) peaks; x0.4 maps them onto this string's force scale (at x1 the
      // notes went 20-40 cents flat, a sign of crushing) [T].
      // Slower spiccato stays longer on the string, faster shorter (the note
      // rate, from the time between keys: x0.7 at 9/s, x1.5 at 3/s) [T].
      const float len = std::clamp(noteGap_ / 0.15f, 0.7f, 1.5f);
      const float tc = 0.075f * len, A = 0.45f, fm = 0.4f * (0.5f + 2.5f * std::pow(d, 1.5f));
      const float vm = 0.08f + 0.7f * std::pow(d, 1.2f), tb = 0.14f * len;
      float f = 0.f;
      if (t < A * tc) f = fm * sin2(t / (A * tc));
      else if (t < tc) f = fm * (1.f - sin2((t - A * tc) / ((1.f - A) * tc)));
      want = t < tb ? dir_ * vm * std::sin(3.14159265f * t / tb) : 0.f;
      templateForce_ = f;
    } else {
      // Tremolo: ~12 reversals/s, near-sinusoidal speed; down-bows lighter
      // than up-bows (0.4 vs 0.6 N measured); timing and force jitter per stroke.
      const float v0 = 0.15f + 0.35f * d;
      const float before = tremPhase_;
      tremPhase_ += 0.5f * c.tremoloRate * tremRateJit_ * dt;
      if ((before < 0.5f && tremPhase_ >= 0.5f) || tremPhase_ >= 1.f) {
        if (tremPhase_ >= 1.f) tremPhase_ -= 1.f;
        tremRateJit_ = 1.f + 0.12f * bipolar();
        tremForceJit_ = 1.f + 0.15f * bipolar();
      }
      const float v = v0 * std::sin(6.2831853f * tremPhase_);
      want = dir_ * v;
      templateForce_ = fT_ * (v * dir_ > 0.f ? 0.8f : 1.2f) * tremForceJit_;
    }
  }

  // Pluck note on its string (pizzicato): the finger stops it, the bow is away.
  void pluckNote(int note, float vel, const PerformerControls& c, float delay) {
    const int s = chooseString(note, false, c);
    vel_now_ = vel;
    note_ = note;
    float n = std::max(pitchOf(note), static_cast<float>(def_->strings[0].openNote - 7));
    stopped_[s] = !playsOpen(s, note, c);
    fingerExact_[s] = exact(note);
    if (!stopped_[s]) n = static_cast<float>(def_->strings[s].openNote);
    if (stopped_[s] && !exact(note)) n += 0.01f * c.intonStyle * melodicCents(note);
    if (stopped_[s] && c.noteCents != 0.f) n += 0.01f * c.noteCents;
    placeFinger(s, n);
    for (float& q : touchQ_) q = 0.f;
    str_ = s;
    noteAge_ = 0.f;
    lift();
    startPluck(s, vel, delay);
  }

  // Each pluck varies a little (KB §11.2: the same pluck every time sounds
  // mechanical): force, rise, release and the pluck point [T].
  void startPluck(int s, float vel, float delay) {
    pluckStart_[s] = now_ + static_cast<double>(delay);
    pluckF_[s] = (0.6f + 3.0f * std::pow(vel, 1.3f)) * (1.f + 0.1f * bipolar());
    pluckRise_[s] = 0.012f + 0.006f * (1.f + bipolar());
    // The release is a ramp: one as long as the period would cancel the
    // fundamental (a sinc null), which made open E plucks weak and uneven. Keep
    // it under ~0.35 period: 1-2.5 ms on the G string, ~0.5 ms on the E [T].
    const float period = 1.f / mtof(fingerTo_[s], 440.f);
    pluckRel_[s] = std::min(0.001f + 0.00075f * (1.f + bipolar()), (0.25f + 0.05f * (1.f + bipolar())) * period);
    pluckDir_[s] = 1.f;
    const float ang = def_->pluckAngleMin + (def_->pluckAngleMax - def_->pluckAngleMin) * 0.5f * (1.f + bipolar());
    pluckCos_[s] = std::cos(ang);
    pluckSin_[s] = std::sin(ang);
    pluckBeta_ = 0.2f + 0.05f * bipolar();
  }

  // A harmonic for `note`: natural (an open string's 2nd, 3rd or 4th
  // partial, touched at 1/2, 1/3, 1/4) if there is one, else artificial
  // (a stopped note two octaves, a twelfth or an octave below, touched at
  // 1/4, 1/3 or 1/2 of the stopped length), lowest position first.
  // In a retuned scale a natural harmonic must be in tune with it (the open
  // strings aren't moved); an artificial one's stop is set to the exact pitch.
  bool findHarmonic(int note, const PerformerControls& c, int& s, float& stop, float& q, bool& natural) const {
    const int forced = c.forcedString;
    static constexpr float kPartial[3] = {12.f, 19.01955f, 24.f};
    static constexpr int kInterval[3] = {12, 19, 24};
    static constexpr float kQ[3] = {0.5f, 1.f / 3.f, 0.25f};
    int bestCost = 1 << 20;
    for (int str = 0; str < 4; ++str) {
      if (forced >= 0 && str != forced) continue;
      const int open = def_->strings[str].openNote;
      for (int k = 0; k < 3; ++k) {
        const float st = exact(note) ? pitchOf(note) - kPartial[k] : static_cast<float>(note - kInterval[k]);
        int pos = static_cast<int>(std::lround(st - static_cast<float>(open)));
        const bool nat = exact(note) ? openWithin(str, st, kOpenTol, c) : pos == 0;
        if (exact(note) && !nat && st < static_cast<float>(open) + kNut) continue;
        if (nat) pos = 0;
        else pos = std::max(pos, exact(note) ? 1 : pos);
        if (pos < 0 || pos > 12) continue;
        // Natural first (cost by partial), then artificial, two-octave first.
        const int cost = pos == 0 ? k : 100 + pos * 4 + (2 - k);
        if (cost < bestCost) bestCost = cost, s = str, stop = nat ? static_cast<float>(open) : st, q = kQ[k], natural = nat;
      }
    }
    return bestCost < (1 << 20);
  }

  void bowChange(const PerformerControls& c, bool automatic = false) {
    dir_ = -dir_;
    const float vary = c.autoChangeVary;
    if (automatic) {
      rounding_ = true;
      changing_ = false;
      revFrom_ = vb_;
      revStart_ = now_;
      // Same reversal time as before, but the half-cosine spends less of it
      // near zero speed: above 1 kHz the gap went from ~25 to ~15 ms
      // (instrument_lab hold, G3-E6, soft to loud). Holding more force
      // through the turn, as tremolo does, made no difference.
      revT_ = std::max(c.bowChange, 0.005f) * (1.f + 0.2f * vary * bipolar());
      // Each stroke a little different (KB §11.2): its force, and where the
      // bow turns next time (2-8% from the end) [T].
      strokeForce_ = 1.f + 0.06f * vary * bipolar();
      turnAt_ = 0.03f + 0.025f * vary * (1.f + bipolar());
      return;
    }
    rounding_ = false;
    strokeForce_ = 1.f;
    // Reversal time ~ bowChange; acceleration so that 2*vb/a matches.
    const float a = 2.f * std::max(vbT_, 0.05f) / std::max(c.bowChange, 0.005f);
    accelChange_ = a;
    changing_ = true;
  }

  void requestLanding(int s, bool up) {
    ++landId_[s];
    landUp_[s] = up;
  }

  void computeDyn(const PerformerControls& c) {
    dyn_ = std::clamp(dynIn_ + c.velSens * (vel_now_ - 0.6f), 0.f, 1.f);
  }

  void computeTargets(const PerformerControls& c) {
    computeDyn(c);
    const float d = dyn_;
    // Level law: L ≈ 7.7 ln(vb/beta) dB; pp..ff spans ~23 dB here.
    const float ratio = def_->ratioA * std::exp(def_->ratioB * d);
    // (vbMax: a string whose windows close at fast bows keeps a slower bow,
    // nearer the bridge, InstrumentDef::vbMax; it wins over the beta floor's
    // speed, so the bass E's ff gets its level from force, not speed. The
    // viola C's cap, 0.25 m/s, is above that floor's 0.24 at d = 1.)
    const float vbAttack = std::min(std::max(def_->vbPP * std::pow(def_->vbPPScale[str_], 1.f - d) * std::exp(def_->vbGrowth * d),
                                             ratio * 0.02f),  // beta can't go below 0.02
                                    def_->vbMax[str_]);
    float beta = vbAttack / ratio;
    // Heavy strings (InstrumentDef::betaFloor/betaCeil): a fast bow near the
    // bridge can't hold Helmholtz motion at any force (F_min ~ Z0^2 v_b /
    // beta^2), so the contact point stays above a floor that rises with the
    // bow's speed, and below a ceiling where the windows break up
    // (tools/window_map.py). The violin's law is Demoucron's, unlimited.
    if (def_->limitBeta) {
      const float lo = def_->betaFloorA[str_] + def_->betaFloorB[str_] * vbAttack;
      beta = std::clamp(beta, lo, std::max(lo, def_->betaCeil[str_]));  // a fast bow's floor wins over the ceiling
    }
    // Long notes save bow (KB §7.3 step 2; Demoucron: 12 cm/s on whole notes,
    // 22 on halves, 54 on quarters): after the attack the bow slows to no
    // more than kLongVb, keeping its contact point (Demoucron: 25-40 mm), so loud long notes settle a
    // little softer. (Moving toward the bridge to keep the level brightened
    // soft notes most and erased the p -> f brightening; a fast ff bow held
    // on overheats the rosin and turns raucous.)
    const float age = std::clamp((noteAge_ - 0.25f) / 0.6f, 0.f, 1.f);
    const float ease = age * age * (3.f - 2.f * age);
    const float vbLong = std::min(vbAttack, kLongVb);
    float vb = vbAttack + (vbLong - vbAttack) * ease;
    // Players trade bow speed for contact point (pont doc §3.1: the Good-sounds
    // cellist's level rose only ~3 dB per tasto -> middle -> ponticello step,
    // not the ~7 dB of beta alone): toward the fingerboard a faster bow, toward
    // the bridge (ordinario kind only) a slower one, by contactSpeedOct. After
    // the long-note cap (which would undo a faster tasto bow); beta stays.
    const float trade = std::pow(2.f, contactSpeedOct(contactIn_, pontIn_));
    vb *= trade;
    if (art_ == kSpiccato || art_ == kSautille) beta = 0.18f - 0.1f * d;   // Demoucron: 58 / 40 / 29 mm at p / mf / f
    if (art_ == kPizzicato) beta = pluckBeta_;        // the pluck point
    levelRatio_ = vbAttack * trade / std::clamp(beta * std::pow(2.f, -1.5f * contactIn_), 0.015f, 0.3f);
    // Attack swell (startStroke): the level deficit, 40% from a slower bow
    // (the bow accelerates through the stroke, KB §11.5) and 60% from further
    // from the bridge, on the level law L = 7.7 ln(vb/beta); the force below
    // follows the players' line for both, so it stays in the window.
    float swellNow = 0.f;  // dB under the note's level now
    if (art_ == kArco && swellDb_ > 0.f && noteAge_ < swellT_) {
      const float u = 1.f - noteAge_ / swellT_;
      swellNow = swellDb_ * u * u;
      vb *= std::exp(-kSwellSpeed * swellNow / 7.7f);
      beta *= std::exp((1.f - kSwellSpeed) * swellNow / 7.7f);
    }
    // Through a slide the bow eases off (players slide "with a slight
    // diminuendo"; a lighter left hand too, KB §11.2): a dip of kSlideDipDb
    // (bell-shaped over the slide and the landing), on the same level law as
    // the swell; short shifts barely [T].
    if (kSlideDipDb > 0.f && art_ == kArco && slideFrom_ >= 0.f && now_ >= slideFrom_ && now_ < slideTo_ + kSlideDipTail) {
      const float len = static_cast<float>(slideTo_ - slideFrom_) + kSlideDipTail;
      const float x = since(slideFrom_) / len;
      const float dip = kSlideDipDb * std::min(1.f, static_cast<float>(slideTo_ - slideFrom_) / 0.15f) * std::sin(3.14159265f * x);
      vb *= std::exp(-kSwellSpeed * dip / 7.7f);
      beta *= std::exp((1.f - kSwellSpeed) * dip / 7.7f);
      swellNow += dip;
    }
    // A touched string vibrates in k segments, like a string 1/k as long: the
    // bow goes closer to the bridge, by sqrt(k) (relative to the whole string;
    // by k it sat as far along the segment as a stopped note's bow, and the
    // harmonic kept a stopped note's spectrum), with less force
    // (updateForceFactors) [T: Philharmonia harmonics].
    if (art_ == kHarmonics && touchQ_[str_] > 0.f) beta /= std::sqrt(std::round(1.f / touchQ_[str_]));
    // Sul ponticello (KB §11.2): close to the bridge the bow leaves the
    // players' line (f ~ beta^-1.39, x3.4 at c = 0.85) and comes back down
    // below the ordinary force (contactForceOct: -0.97 octaves at c = 0.85,
    // -1 from there to the bridge, +0.3 at most, near c = 0.3). The Helmholtz window's floor rises as
    // ~beta^-2, so the string falls below it into multiple slipping, the
    // n-th partial strongest and the level down (Guettler, "The Sound
    // Sculpturing bow": beta 1/24, 7 slips, -11 dB, "glassy"). Along the
    // players' line it stayed in Helmholtz at up to 5 N, louder and
    // raucous at f. More Pressure brings back the pressed, gritty kind.
    // Toward the fingerboard (c < 0) the force follows the line down.
    const float betaOrd = std::clamp(beta, 0.015f, 0.3f);
    beta *= std::pow(2.f, -1.5f * contactIn_);
    beta = std::clamp(beta, 0.015f, 0.3f);
    const bool pinned = noteAge_ >= labPinAfter;
    if (labBeta > 0.f && pinned) beta = labBeta;
    if (labVb > 0.f && pinned) vb = labVb;
    // Base force on the players' line at the reference impedance; per-string
    // factors (impedance, position, double stops) are in fFactor_.
    // Ponticello Style (pont doc §4): ordinario (0) stays on the players' line
    // at the moved beta, inside the narrowed window (~its geometric mean: the
    // floor ~beta^-2, the ceiling ~beta^-1); glassy (1) is the light bow above.
    const bool pont = contactIn_ > 0.f && !(labBeta > 0.f && pinned);  // a lab's pinned beta takes the players' line
    float f = def_->forceRef * (vb / def_->vbRef) * std::pow((pont ? betaOrd : beta) / def_->betaRef, -1.39f);
    if (pont) f *= std::pow(2.f, pontForceOct(contactIn_, pontIn_, def_->pontOrdLine[str_], def_->glassyDepth));
    // Soft playing sits near the bottom of the Helmholtz window in this model
    // (calibrate_force.py): lift it, most at pp; ff close to the bridge on
    // the lower strings is near the bottom too: lift it a little (ffLift) [T].
    // During an attack swell, by the dynamic the note is at now (the level
    // law: ~23 dB per unit of d), so the quiet start is lifted like pp
    // (InstrumentDef::swellLift of the way).
    const float dNow = std::max(0.f, d - def_->swellLift * swellNow / 23.1f);
    const float margin = 0.1f + (0.8f + def_->ppLift[str_]) * (1.f - dNow) * (1.f - dNow) + def_->ffLift[str_] * dNow * dNow;
    f *= std::pow(2.f, 1.5f * (pressureIn_ + margin));
    if (labForce > 0.f && pinned) f = labForce / fFactor_[str_];
    // Pressure's share of the force, taken out again (flatCents); 1 at Pressure 0
    // and under a lab's pinned force.
    pUnscale_ = (pressureIn_ != 0.f && !(labForce > 0.f && pinned)) ? std::pow(2.f, -1.5f * pressureIn_) : 1.f;
    vbT_ = vb;
    betaT_ = beta;
    fT_ = f;
    // Acceleration: attack (k * F) until near target speed, then gentle;
    // reversals use the bow-change acceleration.
    const float fLead = std::min(f * fFactor_[str_], fMax_[str_]);
    const float attackA = std::clamp(attackK_ * fLead, c.minAccel, 30.f);
    if (changing_) {
      accel_ = accelChange_;
      if (vb_ * dir_ > 0.9f * vbT_) changing_ = false;
    } else {
      accel_ = std::fabs(vb_) < 0.9f * vbT_ ? attackA : 2.f;
    }
  }

  // Tone Wander (docs/MODEL.md "Tone wander"): slow Ornstein-Uhlenbeck
  // drifts, at control rate, from a generator of their own (the performer's
  // other random choices draw the same numbers with or without it). Per
  // string: the force (the hand's weight into each string differs) and the
  // finger's pitch; shared: the bow's speed. Scaled by 2 x wander, so 0.5 is
  // the fitted amount [T: fitted to the Good-sounds players, vibrato off].
  static constexpr float kWanderForceSd = 0.05f, kWanderForceTau = 0.6f;    // x force
  static constexpr float kWanderSpeedSd = 0.09f, kWanderSpeedTau = 1.0f;    // x bow speed
  static constexpr float kWanderBetaSd = 0.10f, kWanderBetaTau = 0.8f;      // x contact point (beta)
  // The player sways: the instrument turns and tilts against the mic, which
  // moves each partial through the radiation's patterns (the Good-sounds
  // players' partials move ~0.5-0.7 dB each, more than the bow explains).
  static constexpr float kSwayAzSd = 4.f, kSwayElSd = 2.f, kSwayTau = 2.f;  // degrees
  static constexpr float kWanderPitchSd = 0.3f, kWanderPitchTau = 0.5f;     // cents
  void wanderTick(const PerformerControls& c, float dt) {
    wanderAmt_ = 2.f * std::clamp(c.wander, 0.f, 1.f);
    pitchAmt_ = 2.f * std::clamp(c.pitchWander, 0.f, 1.f);
    if (wanderAmt_ <= 0.f && pitchAmt_ <= 0.f) {
      wanderSpeed_ = wanderBeta_ = 1.f;
      swayAz_ = swayEl_ = 0.f;
      for (float& w : wPitchPub_) w = 0.f;
      return;
    }
    const float kf = std::sqrt(6.f * dt / kWanderForceTau), ks = std::sqrt(6.f * dt / kWanderSpeedTau),
                kp = std::sqrt(6.f * dt / kWanderPitchTau);
    for (int s = 0; s < 4; ++s) {
      wF_[s] += -wF_[s] / kWanderForceTau * dt + kf * wbipolar();
      wP_[s] += -wP_[s] / kWanderPitchTau * dt + kp * wbipolar();
    }
    wV_ += -wV_ / kWanderSpeedTau * dt + ks * wbipolar();
    wB_ += -wB_ / kWanderBetaTau * dt + std::sqrt(6.f * dt / kWanderBetaTau) * wbipolar();
    const float kw = std::sqrt(6.f * dt / kSwayTau);
    wA_ += -wA_ / kSwayTau * dt + kw * wbipolar();
    wE_ += -wE_ / kSwayTau * dt + kw * wbipolar();
    wanderSpeed_ = 1.f + wanderAmt_ * kWanderSpeedSd * wV_;
    // The contact point, the fingers' pitch and the sway are published 20
    // times a second: each change makes the strings redo their geometry and
    // the radiation its patterns (every control tick, they doubled a held
    // note's cost). They drift slowly: a 50 ms step is ~0.1 cent, ~0.1% beta,
    // a few hundredths of a degree.
    wPubT_ += dt;
    if (wPubT_ >= 0.05f) {
      wPubT_ = 0.f;
      wanderBeta_ = 1.f + wanderAmt_ * kWanderBetaSd * wB_;
      swayAz_ = wanderAmt_ * kSwayAzSd * wA_;
      swayEl_ = wanderAmt_ * kSwayElSd * wE_;
      for (int s = 0; s < 4; ++s) wPitchPub_[s] = pitchAmt_ * kWanderPitchSd * wP_[s];
    }
  }
  float wanderForce(int s) const { return 1.f + wanderAmt_ * kWanderForceSd * wF_[s]; }
  float wanderPitch(int s) const { return wPitchPub_[s]; }

 public:
  // The player's sway (degrees, added to the mic's azimuth and elevation).
  // Bow Tilt, smoothed (0 flat .. 1 tilted; the Instrument sets the ribbon from it).
  float tilt() const { return tiltIn_; }
  // Contact point, smoothed (-1 tasto .. 0 middle .. 1 at the bridge).
  float contact() const { return contactIn_; }
  float swayAz() const { return swayAz_; }
  float swayEl() const { return swayEl_; }

 private:
  // Glassy unsteadiness (Phase 12.3; pont doc §3.2, §4 step 6): in the glassy
  // kind the bow sits below the window's floor, where the player's light,
  // unsteady bow keeps knocking the string between slip patterns. Poppy
  // Crum's violin pairs (pp): sul pont adds +6 to +9 dB of noise between the
  // harmonics at 250 Hz-4 kHz and none above, which a steady bow doesn't (the
  // mdw robot: the glassy bridge force 4.4 dB noisier but 9 dB quieter, so
  // its absolute noise falls). The force on each string wobbles: low-passed
  // noise (one pole, kGlassyJitHz), kGlassyJitSd rms, from a generator of its
  // own, faded in with the glassy kind's weight (glassyWeight: 0 at contact
  // <= kPontZero or in the ordinario kind, so those stay bit-identical). Not
  // in ordinario or mid-window: there the string is inside its window, and
  // the model's pp there is more fragile to it than a violin's. The rms is
  // the instrument's (InstrumentDef::glassyJitSd: the violin's 0.15 fitted to
  // the Poppy pairs' noise by band, tools/ponticello.py --poppy; 0 = none).
  static constexpr float kGlassyJitHz = 20.f;
  float glassyWeight() const {
    const float x = std::clamp((contactIn_ - kPontZero) / (0.85f - kPontZero), 0.f, 1.f);
    return pontIn_ * x * x * (3.f - 2.f * x);
  }
  void glassyTick(float dt) {
    const float g = glassyWeight() * (def_ ? def_->glassyJitSd : 0.f);
    if (g <= 0.f) {
      for (int s = 0; s < 4; ++s) gjMul_[s] = 1.f;
      return;
    }
    const float a = 1.f - std::exp(-6.2831853f * kGlassyJitHz * dt);
    const float norm = 1.f / std::sqrt((1.f / 3.f) * a / (2.f - a));  // unit rms (bipolar [-1, 1): variance 1/3)
    for (int s = 0; s < 4; ++s) {
      grng_ = grng_ * 1664525u + 1013904223u;
      gj_[s] += a * (static_cast<float>(grng_ >> 8) * (2.f / 16777216.f) - 1.f - gj_[s]);
      gjMul_[s] = std::max(0.f, 1.f + g * norm * gj_[s]);
    }
  }

  float wbipolar() {
    wrng_ = wrng_ * 1664525u + 1013904223u;
    return static_cast<float>(wrng_ >> 8) * (2.f / 16777216.f) - 1.f;
  }

  float bipolar() {
    rng_ = rng_ * 1664525u + 1013904223u;
    return static_cast<float>(rng_ >> 8) * (2.f / 16777216.f) - 1.f;
  }

  const InstrumentDef* def_ = nullptr;
  const Bridge* bridge_ = nullptr;
  float fs_ = 48000.f;
  int held_[kMaxHeld]{};
  float vel_[kMaxHeld]{};
  double press_[kMaxHeld]{};
  int nHeld_ = 0, note_ = -1, str_ = 2;
  int chordN_ = 0, chordStr_[4]{}, chordNote_[4]{}, rollIdx_ = 0;
  double rollStart_ = 0.0;
  float vel_now_ = 0.7f;
  float dynIn_ = 0.55f, pressureIn_ = 0.f, contactIn_ = 0.f, pontIn_ = 1.f, tiltIn_ = 0.5f;  // smoothed controls
  float bright_ = 0.f;  // brightness drive, octaves of force re mf
  bool primed_ = false;
  bool bowing_ = false, changing_ = false, rounding_ = false;
  float revFrom_ = 0.f, revT_ = 0.06f, strokeForce_ = 1.f, turnAt_ = 0.03f;
  float vb_ = 0.f, dir_ = -1.f, bowPos_ = 0.15f;
  float vbT_ = 0.2f, betaT_ = 0.08f, fT_ = 0.4f, dyn_ = 0.5f;
  float levelRatio_ = 2.5f;  // v_b / beta before the swell (computeTargets)
  OnsetEvent onset_;
  float accel_ = 5.f, accelChange_ = 5.f, attackK_ = 10.f, accent_ = 0.f;
  float swellDb_ = 0.f, swellT_ = 0.3f;  // the attack swell's depth (dB) and length (s)
  static constexpr float kDoubleOn = 0.03f;  // s: a held key's repeat within this is the same press, arriving twice
  // A finger's landing on the vibrating string, soft: first a light touch
  // (as on a harmonic: the fundamental dies, partials with a node near the
  // finger lead to the new note), firm after kLandOn; a lift-off frees it
  // over kLandOff (BowedString::land). The Philharmonia cellist's legato steps
  // take a median 34 ms from pitch to pitch (17-65 ms); a 2-3 ms switch made
  // same-string slurs sound artificial (the owner, by ear) [T: the values;
  // the spread didn't follow the register, so no dependence on the string's
  // height over the fingerboard].
  static constexpr bool kSoftLanding = true;
  static constexpr float kLandOn = 0.025f, kLandOff = 0.02f;  // s
  int landId_[4]{};
  bool landUp_[4]{true, true, true, true}, landAfterSlide_[4]{};
  static constexpr float kSlideInflect = 0.65f;  // where a slide is fastest, of its length (0.5: symmetric)
  static constexpr bool kVibStopsInShift = true;
  static constexpr bool kArriveGlide = true;
  static constexpr float kSlideDipDb = 3.f, kSlideDipTail = 0.06f;  // dB, s
  static constexpr float kVibStopT = 0.04f, kVibAfterShift = 0.1f, kVibRampShift = 0.3f;  // s
  static constexpr float kLongVb = 0.22f;  // m/s: the fastest long-note bow (Demoucron: half notes) [T]
  // Contact Point toward the bridge (c > 0): the bow's force, in octaves re
  // the ordinary contact point's, is 2.09 c (1 - c / kPontZero): up the
  // players' line at first (2.09 c, as toward the fingerboard), back to the
  // ordinary force at kPontZero, below it beyond, an octave below at most
  // (c ~ 0.86: lighter, the bow can't hold the string and it turns to noise)
  // (computeTargets) [T].
  static constexpr float kPontZero = 0.58f;
  // The glassy kind's light bow, past the knee: kGlassyGain x the parabola, at
  // most kGlassyMax octaves under (Phase 12.4 deepened it, 1 / -1 before: the
  // friction's heat change widened the window at mid beta, and the old light
  // bow stayed in Helmholtz motion at contact 0.85 on the violin at pp).
  static constexpr float kGlassyGain = 1.75f, kGlassyMax = 1.75f;  // fitted to Poppy Crum's pairs (tools/ponticello.py --poppy) [T]
  static float contactForceOct(float c, float depth = 1.f) {
    if (c < 0.f) return 2.09f * c;
    const float o = 2.09f * c * (1.f - c / kPontZero);
    return std::max(-kGlassyMax * depth, o < 0.f ? kGlassyGain * depth * o : o);
  }
  // Ponticello Style s (0 ordinario .. 1 glassy) toward the bridge (c > 0): the
  // force re the ordinary contact point's, in octaves, blends the players' line
  // (2.09 c) with the glassy law (contactForceOct). s = 1 is the law before
  // Phase 12 exactly.
  // (the ordinario kind's share of the line's rise: InstrumentDef::pontOrdLine)
  static float pontForceOct(float c, float s, float line, float depth = 1.f) { return s >= 1.f ? contactForceOct(c, depth) : (1.f - s) * line * 2.09f * c + s * contactForceOct(c, depth); }
  // The speed trade (computeTargets), in octaves of bow speed: -kContactSpeed
  // of the contact's octaves of beta (1.5 c), toward the fingerboard always,
  // toward the bridge in the ordinario kind only. 0 at c = 0 [T: pont doc §3.1].
  static constexpr float kContactSpeed = 0.5f;
  static float contactSpeedOct(float c, float s) { return c < 0.f ? -kContactSpeed * 1.5f * c : -(1.f - s) * kContactSpeed * 1.5f * c; }
  // The brightness tilt's contact term: only the glassy kind's light force.
  // Tasto and ordinario ponticello keep the middle's colour (pont doc §3.1:
  // the Good-sounds cellist's centroid within 0.1-0.2 harmonics, partials
  // 15-30 within ~2 dB; the tilt had followed tasto's lighter force down,
  // 5-7 dB under the recordings above the 15th partial).
  static float contactBrightOct(float c, float s, float depth = 1.f) { return c <= 0.f ? 0.f : s >= 1.f ? contactForceOct(c, depth) : s * contactForceOct(c, depth); }
  float kSwellSpeed = 0.4f;             // share of the swell taken by bow speed (the rest by distance)
  float landRate_ = 0.01f, liftRate_ = 0.01f, accentDecay_ = 0.999f;
  float startLift_ = 0.f, startLiftDecay_ = 0.999f;
  float tapHalf_[4]{};  // a finger landing half-way through a slide (gliding in)
  double slideFrom_ = -1.0, slideTo_ = -1.0;  // the latest shift's slide: start and arrival (now_ clock)
  // The vibrato through a shift (KB §11.2): the hand that slides can't also
  // vibrate. It stops as the slide starts (kVibStopT), and comes back after
  // arrival: kVibAfterShift later, ramping in over kVibRampShift [T, from the
  // KB's onset 100-300 ms and ramp 150-400 ms for a new note].
  float vibAfterShift() const {
    if (!kVibStopsInShift || slideFrom_ < 0.f || now_ < slideFrom_) return 1.f;
    if (now_ < slideTo_) return std::max(0.f, 1.f - since(slideFrom_) / kVibStopT);
    const float g = std::clamp((since(slideTo_) - kVibAfterShift) / kVibRampShift, 0.f, 1.f);
    const float gone = std::max(0.f, 1.f - static_cast<float>(slideTo_ - slideFrom_) / kVibStopT);  // a quick shift barely stopped it
    return gone + (1.f - gone) * g * g * (3.f - 2.f * g);
  }  // the attack's extra force (InstrumentDef::attackLift)
  float force_[4]{}, fFactor_[4]{1, 1, 1, 1};
  float pUnscale_ = 1.f;           // 2^(-1.5 Pressure): the force without Pressure, re with it
  float pShare_[4]{1, 1, 1, 1};    // per string: its force at Pressure 0 re now (1: no Pressure)
  // Force cap per string: forceMax in low positions, scaled up high like the
  // force law itself (pos): short strings need more and stay clean (D5 and
  // G5 on the G at ff: Helmholtz from ~5 N to 20 N) [T].
  float fMax_[4]{3, 3, 3, 3};
  bool stopping_ = false, muting_ = false;
  // Release Ring (releaseRing): damping the strings after a lift.
  static constexpr float kRingHold = 2.f;   // s: then the damping lets go [T]
  static constexpr float kRingMax = 30.f;   // 1/s at 0%: about 260 dB/s more [T]
  bool ringing_ = false;
  bool ringMask_[4] = {false, false, false, false};
  float ringTarget_ = 0.f, ringA_ = 0.f, damp_ = 0.f;
  int art_ = kArco;
  float noteGap_ = 0.1f, vibShapeK_ = 1.f, vibReg_ = 1.f, vibFast_ = 0.f, keyAge_ = 0.f;
  float pcWeight_[12]{};
  int keyCenter_ = 1;  // D major until notes say otherwise
  float meter_ = -1.f, gapRaw_ = 1.f, vibMeterK_ = 1.f;
  float openAllow_[4]{};  // 0..1: the bow-flattening allowance on each open string
  float templateForce_ = -1.f, tremPhase_ = 0.f, tremRateJit_ = 1.f, tremForceJit_ = 1.f;
  float pluckF_[4]{}, pluckRise_[4]{}, pluckRel_[4]{}, pluckDir_[4]{1, 1, 1, 1};
  float pluckCos_[4]{1, 1, 1, 1}, pluckSin_[4]{};
  float pluckNow_[4]{}, pluckBeta_ = 0.2f;
  float touchQ_[4]{};
  static constexpr float kTapDur = 0.0015f;   // s
  static constexpr float kTapHammer = 0.05f;  // m/s at velocity 0.5 [T]
  static constexpr float kTapLift = 0.09f;    // m/s at velocity 0.5 [T]
  static constexpr float kTouchR = 4.f;  // a light touch: R = 4 Z (KB: 1-10 Z) [T]
  bool bowed_[4]{};
  bool stopped_[4]{};
  float scaleOff_[128]{};   // each key's pitch less its number, semitones, as it was last pressed (retuned scales)
  bool exact_[128]{}, fingerExact_[4]{};  // pressed in a retuned scale; the note each string is fingered for was
  // The stopping finger: a shift slides from -> via (shiftT_), then a finger
  // lands or lifts via -> to (dropT_). A plain finger change has via = from.
  float fingerFrom_[4]{}, fingerVia_[4]{}, fingerTo_[4]{}, shiftT_[4]{1, 1, 1, 1}, shiftDur_[4]{0.03f, 0.03f, 0.03f, 0.03f};
  float dropT_[4]{1, 1, 1, 1}, dropDur_[4]{0.0025f, 0.0025f, 0.0025f, 0.0025f};
  float tapAmp_[4]{}, tapNow_[4]{}, tapPending_[4]{};
  float hand_ = 2.f;  // the first finger's place, semitones above the open string (2: first position)
  float vibDrift_ = 0.f;  // the vibrato centre's drift, cents
  static constexpr float kVibDriftTau = 0.25f, kVibDriftCents = 2.5f;
  // The performer's clock, s since the last reset, and the moments kept on it.
  // Doubles: a float stops counting samples at 512 s (1/48000 is under half
  // its last bit there), which left every pluck at its first sample, silent,
  // once the synth had been open for 8 minutes. Take times elapsed with since().
  double now_ = 0.0;
  double lastOn_ = -1.0, liftedAt_ = -1.0, revStart_ = 0.0, ringStart_ = 0.0, stopStart_ = 0.0, muteStart_ = 0.0;
  double offTime_[4]{}, fingerOffAt_[4]{}, pluckStart_[4]{-1.0, -1.0, -1.0, -1.0}, tapStart_[4]{-1.0, -1.0, -1.0, -1.0};
  float since(double t) const { return static_cast<float>(now_ - t); }
  float noteAge_ = 0.f, vibPhase_ = 0.f, vibCents_ = 0.f, vibRateNow_ = 5.5f, vibRateJit_ = 1.f,
        vibDepthJit_ = 1.f;
  uint32_t rng_ = 1;
  // Tone Wander's state: unit-variance drifts, scaled when used.
  uint32_t wrng_ = 0x9e3779b9u;
  uint32_t grng_ = 0x7f4a7c15u;                 // glassy unsteadiness (glassyTick)
  float gj_[4] = {0.f, 0.f, 0.f, 0.f}, gjMul_[4] = {1.f, 1.f, 1.f, 1.f};
  float wF_[4] = {0.f, 0.f, 0.f, 0.f}, wP_[4] = {0.f, 0.f, 0.f, 0.f}, wV_ = 0.f, wB_ = 0.f, wA_ = 0.f, wE_ = 0.f;
  float pitchAmt_ = 0.f;
  float wanderAmt_ = 0.f, wanderSpeed_ = 1.f, wanderBeta_ = 1.f, wPubT_ = 0.f, swayAz_ = 0.f, swayEl_ = 0.f;
  float wPitchPub_[4] = {0.f, 0.f, 0.f, 0.f};
  uint32_t seed_ = 0x12345678u;  // rng_ at reset (Player 1's; reseed())
};

}  // namespace sm
