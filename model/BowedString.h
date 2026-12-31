// One bowed string as a digital waveguide split at the bow (KB §6.1, §10).
//
//   nut/finger  <-- dN -->  [bow junction]  <-- dB -->  bridge
//
// Four one-way fractional delay lines carry velocity waves. Losses are lumped
// into the two terminations: -g * one-pole low-pass at the nut (or finger),
// and g * one-pole low-pass on the wave arriving at the bridge, which then
// meets the moving bridge (Bridge.h): reflected r = u - a.
// Torsion is folded into an effective impedance at the bow
// (1/Zeff = 1/Z0 + 1/ZR, KB §3.6). The torsional share of the bow's push is a
// high-passed resistance: torsion has fixed ends too, so it can't absorb a
// steady push (a pure resistance would let the bow spin the string forever).
// The high-pass sits near the torsional fundamental's range [T]; only
// f/(2 Z0) enters the transverse waves.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

#include "Delay.h"
#include "Friction.h"

namespace sm {

struct StringDef {
  const char* name;
  int openNote;   // MIDI note of the open string
  float z0;       // transverse wave impedance (kg/s)
  float zr;       // torsional impedance seen at the surface (kg/s)
  // Scales the treble damping down (rates / hf): thicker, wound strings lose
  // their high partials faster (internal viscous loss grows with frequency
  // and diameter, KB §2.3) [T]. 1 = the plain E.
  float hf = 1.f;
};

// A string family's damping as decay rates (1/s, amplitude) that depend on a
// partial's frequency, not on the note (Valette-Cuesta, KB §2.3):
//   sigma(f) = low + (high - low) f^2 / (f^2 + fT^2)
// for the string itself, plus the stopping finger's on stopped notes. Fitted
// to the Philharmonia pizzicato's per-partial decay (tools/partial_q.py),
// the bridge and body's own losses included by the model [T].
struct LossDef {
  float lowRate;      // 1/s, the string's own, low partials
  float highRate;     // 1/s, the string's own, high partials (/ hf per string)
  float fT;           // Hz, where the rise is half-way
  float fingerLow;    // 1/s, added by a stopping finger, low partials
  float fingerHigh;   // 1/s, added by a stopping finger, high partials
  float bridgeShare;  // of the string's own loss, at the bridge end (the bow-bridge segment is short)
};

enum class FrictionModel { Thermal, Classic, Enhanced };

// The strings' working memory: every delay line of an instrument (8 a string), and
// the scratch a finger's landing lays the waves out in. Apart from the strings, so
// instruments that never sound together can take turns with it (docs/MODEL.md
// "Memory").
struct StringMemory {
  static constexpr int kLines = 8;  // per string
  int strings = 0, slot = 0, snap = 0;
  std::vector<float> lines, scratch;
  // Room for `n` strings of up to maxLen samples; never shrinks, so it
  // allocates only when it must grow.
  void fit(int n, int maxLen) {
    const int s = std::max(slot, Delay::sizeFor(maxLen)), k = std::max(snap, maxLen + 16);
    n = std::max(n, strings);
    if (s != slot || n != strings) lines.assign(static_cast<std::size_t>(n) * kLines * static_cast<std::size_t>(s), 0.f);
    if (k != snap) scratch.assign(static_cast<std::size_t>(2 * k), 0.f);
    strings = n;
    slot = s;
    snap = k;
  }
  float* line(int string, int i) { return lines.data() + static_cast<std::size_t>(string * kLines + i) * static_cast<std::size_t>(slot); }
};

class BowedString {
 public:
  // The longest line at this rate, samples.
  static int maxLength(float fs, float lowestHz) { return static_cast<int>(fs / lowestHz) + 16; }
  // half: at half the usual rate (docs/MODEL.md "Lighter strings").
  // mem: where its lines live, as string `index` of it (null: memory of its own, the labs).
  void prepare(float fs, float lowestHz, bool half = false, StringMemory* mem = nullptr, int index = 0) {
    fs_ = fs;
    half_ = half;
    // Lengths in samples are twice as long at half rate: the same string
    // needs half as many.
    minD_ = half ? 1.f : 2.f;
    minWidth_ = half ? 1 : 2;
    minPeriod_ = half ? 14.f : 16.f;
    memo_ = false;
    const int maxLen = maxLength(fs, lowestHz);
    maxLen_ = maxLen;
    if (!mem) {
      if (!own_) own_ = std::make_unique<StringMemory>();
      own_->fit(1, maxLen);
      mem = own_.get();
      index = 0;
    }
    index_ = index;
    snapN_ = maxLen + 16;
    int i = 0;
    for (Delay* d : lines()) d->prepare(maxLen, mem->line(index, i++), mem->slot);
    setScratch(*mem);
    thermal.prepare(fs);
    thermal2.prepare(fs);
    smooth_ = 1.f - std::exp(-1.f / (0.001f * fs));  // 1 ms for delay-length steps
    touchGlide_ = 1.f - std::exp(-1.f / (0.01f * fs));  // ~10 ms touch on/off (KB: 5-20 ms)
    reset();
  }

  // To other memory of the same shape, both at rest (after reset()).
  void moveTo(StringMemory& mem) {
    int i = 0;
    for (Delay* d : lines()) d->moveTo(mem.line(index_, i++));
    setScratch(mem);
  }

  void setDef(const StringDef& s, const LossDef& l) {
    def_ = s;
    loss_ = l;
    memo_ = false;
    updateZeff();
  }
  const StringDef& def() const { return def_; }
  // The enhanced friction's slip drop floor (InstrumentDef::hFloor).
#ifdef SM_FRICTION_CANDIDATE
  // Listening-test build only (13.2b, docs/EVALUATION.md): every instrument's floor 0.4, with heatScale 2.
  void setSlipDrop(float) { thermal.hFloor = thermal2.hFloor = 0.4f; }
#else
  void setSlipDrop(float hFloor) { thermal.hFloor = thermal2.hFloor = hFloor; }
#endif

  void reset() {
    for (Delay* d : lines()) d->clear();
    nutLoss_.clear();
    bridgeLoss_.clear();
    torX_ = torY_ = torX2_ = torY2_ = 0.f;
    touchR_ = 0.f;
    thermal.reset();
    thermal2.reset();
    classic.reset();
    classic2.reset();
    level_ = 0.f;
    quiet_ = 0;
    asleep_ = true;
    first_ = true;
    merged_ = false;
    steady_ = 0;
    openFor_ = 0;
  }

  // Called at control rate. hz: sounding pitch (with vibrato). noteHz: the
  // pitch without vibrato, which fixes the bridge-side length (vibrato moves
  // only the finger, KB §11.2). beta: relative bow–bridge distance.
  // slide: finger speed (m/s) during a shift; a sliding finger presses
  // lighter, so the stop is lossier [T].
  // Release Ring (Performer): an extra decay rate (1/s, amplitude) on every
  // partial, as from the hair or a hand resting along the string; it takes
  // effect at the next setGeometry.
  void setRingLoss(float alpha) { ringLoss_ = alpha; }

  void setGeometry(float hz, float noteHz, float beta, bool stopped, float slide = 0.f) {
    // Far above any instrument's range (a key transposed or echoed up to
    // MIDI 123-127) a period of a few samples makes the bow-string loop run
    // away and never stop: play such a key at the highest pitch the loop
    // holds (16 samples a period: 6 kHz, about F#8, at the usual 96 kHz, 14 at
    // half rate: 3.4 kHz at 48;
    // the violin's top note, G7, is 3.1 kHz).
    hz = std::min(hz, fs_ / minPeriod_);
    noteHz = std::min(noteHz, fs_ / minPeriod_);
    // Losses per round trip (1/hz s): each end's shelf takes its share of the
    // rates. A sliding finger presses lighter, so the stop is lossier [T].
    // The loss shelves, their delays and the torsion's corner depend only on
    // the pitch, the stop, the slide, Release Ring and the touch: most calls
    // (open strings, the vertical polarisations, a note without vibrato) repeat
    // the last ones, so they're recomputed only when one of those moves
    // (docs/MODEL.md "Speed"; the same arithmetic, so bit-identical).
    const bool same = memo_ && hz == mHz_ && stopped == mStopped_ && slide == mSlide_ && ringLoss_ == mRing_ && touchQ_ == mTouch_;
    if (!same) {
      const float hi = loss_.highRate / std::max(def_.hf, 0.1f);
      const float sb = loss_.bridgeShare;
      const float fk = stopped ? 1.f + 1.5f * slide : 0.f;
      // ringLoss_: Release Ring's damping after a lift, the same rate at every
      // partial (0 otherwise).
      const float nLow = (1.f - sb) * loss_.lowRate + fk * loss_.fingerLow + ringLoss_;
      const float nHigh = (1.f - sb) * hi + fk * loss_.fingerHigh + ringLoss_;
      nutLoss_.set(std::exp(-nLow / hz), std::exp(-nHigh / hz), loss_.fT, fs_);
      bridgeLoss_.set(std::exp(-sb * loss_.lowRate / hz), std::exp(-sb * hi / hz), loss_.fT, fs_);
      // The loss shelves delay low partials more than high ones: tune at the
      // partial that sounds (the k-th, for a harmonic touched at 1/k).
      const float fTune = touchQ_ > 0.f ? hz / touchQ_ : hz;
      mTauN_ = nutLoss_.delayAt(fTune, fs_);
      mFilt_ = mTauN_ + bridgeLoss_.delayAt(fTune, fs_);
      memo_ = true;
      mHz_ = hz;
      mStopped_ = stopped;
      mSlide_ = slide;
      mRing_ = ringLoss_;
      mTouch_ = touchQ_;
    }
    const float period = fs_ / hz;
    const float filt = mFilt_;
    const float net = std::max(period - filt, 8.f);
    const float netNote = std::max(fs_ / noteHz - filt, 8.f);
    float dB = 0.5f * beta * netNote;
    dB = std::clamp(dB, minD_, 0.5f * net - minD_);
    const float dN = 0.5f * net - dB;
    tdN_ = dN;
    tdB_ = dB;
    // The touch point (harmonics) splits the finger side at q of the
    // vibrating length from the finger/nut end: the round trip finger ->
    // touch -> finger, including the nut filter's delay, is q of the period,
    // so the touched partial is in tune. Off, the split just sits mid-way (at
    // half rate, two samples from the nut: restT).
    const float tauN = mTauN_;
    tdT_ = std::clamp(touchQ_ > 0.f ? 0.5f * (noteHz > 0.f ? fs_ / noteHz : period) * touchQ_ - 0.5f * tauN : restT(dN), minD_,
                      dN - minD_);
    if (first_) {
      dN_ = tdN_;
      dB_ = tdB_;
      dT_ = tdT_;
      first_ = false;
    }
    betaActual_ = dB / (dN + dB);
    const float targetN = tdN_;
    if (landPending_ != 0) {
      unmerge(true);  // (the landing re-lays the segments out from where they are)
      openFor_ = 0;
      startLanding();
    }
    if (landing_ != 0) {
      // Landing: the string keeps its layout; the new note's lengths wait.
      pendN_ = targetN;
      tdN_ = dN_;
      tdT_ = dT_;
    }
    // Torsion high-pass y = a (y1 + x - x1), corner at 2 x the pitch [T].
    if (!same) {
      torA_ = std::exp(-2.f * 3.14159265f * 2.f * hz / fs_);
      updateZeff();
    }
    // The shelves' gain falls with frequency, so the loop's gain at DC never
    // exceeds the fundamental's: a DC wave (a uniform slope a fixed string
    // can't have, that the bow's one-way drag would feed) decays at the low
    // rate.
  }

  // A finger landing on (up = true: a hammer-on, the string gets shorter) or
  // lifting off (false: longer) the vibrating string, over `seconds`. Takes
  // effect with the next setGeometry(), which carries the new note: the
  // finger meets the string at the new stop as a touch whose resistance
  // grows from a light graze (the fundamental and the partials without a
  // node there die, as on a harmonic) to a firm stop (a lift-off, the
  // reverse); only then is the string re-laid out at its new length.
  void land(bool up, float seconds) {
    if (touchQ_ > 0.f) return;  // (a harmonic's own touch is in use)
    landPending_ = up ? 1 : -1;
    landLen_ = std::max(1, static_cast<int>(seconds * fs_));
  }
  bool landing() const { return landing_ != 0; }

  // A light finger touch (harmonics, KB §11.2): at q of the vibrating length
  // from the finger end (1/2, 1/3, 1/4...), with resistance rOverZ * Z0 (a
  // light touch is about 1-10 Z, KB [T]); 0 = no touch. The resistance glides
  // in over ~10 ms. Takes effect with the next setGeometry().
  void setTouch(float q, float rOverZ) {
    touchQ_ = q;
    touchTarget_ = rOverZ;
  }

  // Finite bow width (KB §3.5): the hair ribbon touches the string over a few
  // mm, so the bow is two contact points `samples` apart (each with its own
  // friction and contact temperature, half the force each). They can slip at
  // different moments (differential slipping), which adds the ribbon's noise
  // and roughness. 0 = one point.
  void setBowWidth(int samples, float share = 0.8f) {
    width_ = samples > 0 ? std::max(samples, minWidth_) : 0;
    share_ = share;
  }

  float betaActual() const { return betaActual_; }
  bool asleep() const { return asleep_; }
  float temperature() const { return thermal.temperature(); }
  bool slipping() const { return slipping_; }
  // The wave arriving at the nut (or finger) this sample, m/s: the force there is
  // ~2 Z0 times it (labs: slips counted at both ends, Phase 13.2; no effect on the sound).
  float nutWave() const { return nutIn_; }

  // One sample on a rigid bridge (the labs): step() then finish(0).
  float process(float vb, float fb, FrictionModel model, float noiseAmt, float noise) {
    if (asleep_) {
      if (fb <= 0.f) return 0.f;
      wake();
    }
    step(vb, fb, model, noiseAmt, noise, 0.f);
    return finish(0.f);
  }

  void wake() {
    if (!asleep_) return;
    asleep_ = false;
    quiet_ = 0;
  }

  // First half of a sample: the bow junction and the nut end. Returns the
  // velocity wave arriving at the bridge (after the string's own losses);
  // the caller solves the bridge and calls finish() with its velocity.
  // vb: bow velocity (m/s), fb: bow force (N, 0 = bow off).
  // damp (0..1): the bow resting on the string as a lossy contact (hair
  // compliance and rosin) instead of a friction junction: a resistance
  // R = damp * 2 Z0 at the bow point (2 Z0 absorbs best). A stopped bow damps
  // the string (KB §11.2); a rigid stick would only pin it.
  // pluck (N): an external force at the junction point with the bow off (a
  // plucking finger, KB §11.2 "Pizzicato").
  float step(float vb, float fb, FrictionModel model, float noiseAmt, float noise, float damp = 0.f, float pluck = 0.f) {
    const bool open = fb <= 0.f && damp <= 0.f && pluck == 0.f && fingerNoise_ == 0.f && landing_ == 0 && touchTarget_ == 0.f;
    if (merged_) {
      if (open && glideMerged()) {
        ++openFor_;
        return stepMerged();
      }
      unmerge(open);
    }
    if (!open) {
      // A long open spell ends (the bow, a pluck, a finger or a touch
      // arrives): the junctions, held where they were, move to their places
      // at once (the waves re-laid from the histories, as unmerge does).
      if (openFor_ > static_cast<int>(dN_ + dB_) + 16) {
        placeJunctions();
        refillAll();
      }
      openFor_ = 0;
    }
    const float n0 = dN_, b0 = dB_, t0 = dT_;
    if (landing_ != 0) {
      // R from a graze to a stop (or back), log-linearly.
      const float u = static_cast<float>(landPos_) / static_cast<float>(landLen_);
      const float x = landing_ > 0 ? u : 1.f - u;
      touchR_ = kLandR0 * std::pow(kLandR1 / kLandR0, x);
      if (++landPos_ >= landLen_) finishLanding();
    } else if (open) {
      // Open (the bow off, nothing on the string): the junctions pass the
      // waves straight through, so where they sit doesn't matter, while
      // moving one shifts the waves passing it. They hold still (the bow's
      // place on another string moves every string's targets: it would
      // modulate this one), and only the length glides, at the same rate.
      // The merged form (stepMerged) does the same.
      dN_ += ((tdN_ + tdB_) - (dN_ + dB_)) * smooth_;
      dT_ = std::clamp(dT_, minD_, dN_ - minD_);
      touchR_ += (touchTarget_ - touchR_) * touchGlide_;
      ++openFor_;
    } else {
      dN_ += (tdN_ - dN_) * smooth_;
      dB_ += (tdB_ - dB_) * smooth_;
      dT_ += (tdT_ - dT_) * smooth_;
      dT_ = std::clamp(dT_, minD_, dN_ - minD_);
      touchR_ += (touchTarget_ - touchR_) * touchGlide_;
    }
    dB_ += landing_ != 0 ? (tdB_ - dB_) * smooth_ : 0.f;
    const float dBT = dN_ - dT_;

    const int w = width_ > 0 && dB_ > static_cast<float>(width_) + minD_ ? width_ : 0;
    const float dBB = dB_ - static_cast<float>(w);  // bridge side of the second point
    // From the touch point toward the bow; from the bow, arriving at the touch
    // point; at the nut; from the nut/finger, arriving at the touch point;
    // toward the (first) bow point; the second point: from the first, and from
    // the bridge; at the bridge.
    float vinN, atTouchB, atNut, atTouchN, vinB, vin2N, vin2B, atBridge;
    if (half_) {
      float fromB;
      Delay::readPair(fromTouch_, toTouch_, dBT, vinN, atTouchB);
      Delay::readPair(touchToNut_, nutToTouch_, dT_, atNut, atTouchN);
      Delay::readPair(fromBridge_, toBridge_, dBB, fromB, atBridge);
      vinB = w ? fromB2_.tap(w) : fromB;
      vin2N = w ? toB2_.tap(w) : 0.f;
      vin2B = w ? fromB : 0.f;
    } else {
      vinN = fromTouch_.read(dBT);
      atTouchB = toTouch_.read(dBT);
      atNut = touchToNut_.read(dT_);
      atTouchN = nutToTouch_.read(dT_);
      vinB = w ? fromB2_.tap(w) : fromBridge_.read(dB_);
      vin2N = w ? toB2_.tap(w) : 0.f;
      vin2B = w ? fromBridge_.read(dBB) : 0.f;
      atBridge = toBridge_.read(dBB);
    }

    // Contact velocity = vh + f/(2 Z0) + HP(f)/(2 ZR); the HP's instantaneous
    // part folds into Zeff, its memory into the history term.
    const float zeff = zeff_;
    const float vh = vinN + vinB + torA_ * (torY_ - torX_) / (2.f * def_.zr);
    const float f1 = w ? fb * share_ : fb;
    JunctionResult r;
    if (damp > 0.f) {
      // Point resistor: f = -R v, v = vh + f/(2 Zeff)  =>  v = vh / (1 + R/(2 Zeff)).
      const float R = damp * 2.f * def_.z0;
      r.v = vh / (1.f + R / (2.f * zeff));
      r.f = -R * r.v;
      thermal.coolIdle();
    } else if (fb <= 0.f) {
      // Bow off: the junction is transparent (or a plucking finger pushes);
      // the contact just cools.
      r.f = pluck;
      r.v = vh + pluck / (2.f * zeff);
      thermal.coolIdle();
    } else {
      r = solve(thermal, classic, model, vh, vb, f1, zeff, noiseAmt, noise);
    }
    slipping_ = r.slipping;
    torY_ = torA_ * (torY_ + r.f - torX_);
    torX_ = r.f;
    const float inc = r.f / (2.f * def_.z0);
    if (w) {
      // The second point: the rest of the force, its own noise sample.
      const float vh2 = vin2N + vin2B + torA_ * (torY2_ - torX2_) / (2.f * def_.zr);
      JunctionResult r2;
      if (fb > 0.f && damp <= 0.f) {
        const float n2 = noise * 7.31f + 0.37f;
        r2 = solve(thermal2, classic2, model, vh2, vb, fb - f1, zeff, noiseAmt, n2 - std::floor(n2));
      } else {
        r2.v = vh2;
        thermal2.coolIdle();
      }
      // (Slip is reported for the first point: the labs count slips per period.)
      torY2_ = torA_ * (torY2_ + r2.f - torX2_);
      torX2_ = r2.f;
      const float inc2 = r2.f / (2.f * def_.z0);
      toB2_.write(vinN + inc);
      toTouch_.write(vinB + inc);
      toBridge_.write(vin2N + inc2);
      fromB2_.write(vin2B + inc2);
    } else {
      toBridge_.write(vinN + inc);
      toTouch_.write(vinB + inc);
      toB2_.write(0.f);
      fromB2_.write(0.f);
    }

    const float reflNut = -nutLoss_.process(atNut) + fingerNoise_;
    // Touch junction: a resistance R between the two sides,
    // v = 2Z (a1 + a2) / (2Z + R); each side gets v - its own incoming wave
    // (R = 0: transparent).
    const float R = touchR_ * def_.z0;
    const float vt = 2.f * def_.z0 * (atTouchB + atTouchN) / (2.f * def_.z0 + R);
    touchToNut_.write(vt - atTouchN);
    nutToTouch_.write(reflNut);
    fromTouch_.write(vt - atTouchB);

    arrive_ = bridgeLoss_.process(atBridge);
    lv_ = std::fabs(atBridge) + std::fabs(atNut);
    nutIn_ = atNut;
    fb_ = fb;
    pluck_ = pluck;
#ifndef SM_NO_MERGE
    // Open and unchanged long enough for every wave on the string to have
    // travelled it that way: the segments can merge (stepMerged).
    // (The string's length must hold still. The 1 ms glide stalls a
    // rounding step short of its target on long strings, so "still" is per
    // sample, not "at the target"; merged, the glide runs on as here.)
    if (open && touchR_ < 1e-9f && std::fabs((dN_ + dB_) - (n0 + b0)) < 1e-4f && w == steadyW_ &&
        std::fabs(torY_) < 1e-12f && std::fabs(torY2_) < 1e-12f) {
      if (++steady_ > static_cast<int>(dN_ + dB_) + 16) merge();
    } else {
      steady_ = 0;
      steadyW_ = w;
    }
#endif
    return arrive_;
  }

  // Second half: the bridge moves at u (m/s). Reflects r = u - a and returns
  // the force on the bridge, Z (a - r) = Z (2a - u).
  float finish(float u) {
    const float refl = u - arrive_;
    fromBridge_.write(refl);
    const float force = def_.z0 * (arrive_ - refl);
    // Sleep when the bow is off and the string has died away.
    level_ = std::max(lv_, level_ * 0.9995f);
    if (fb_ <= 0.f && pluck_ == 0.f && level_ < 1e-7f) {
      if (++quiet_ > 2048) {
        for (Delay* d : lines()) d->clear();
        nutLoss_.clear();
        bridgeLoss_.clear();
        torX_ = torY_ = torX2_ = torY2_ = 0.f;
        asleep_ = true;
        merged_ = false;
        steady_ = 0;
        openFor_ = 0;
      }
    } else {
      quiet_ = 0;
    }
    return force;
  }

  float z0() const { return def_.z0; }
  // A sliding finger rubbing the winding: velocity (m/s) added at the finger
  // end this sample.
  void setFingerNoise(float v) { fingerNoise_ = v; }
  // Recent peak wave amplitude at the ends (m/s), 0 when asleep.
  float level() const { return asleep_ ? 0.f : level_; }

  ThermalFriction thermal, thermal2;  // the two contact points (thermal2: bow width)
  ClassicFriction classic, classic2;

 private:
  static JunctionResult solve(ThermalFriction& th, ClassicFriction& cl, FrictionModel model, float vh, float vb, float fb, float zeff,
                              float noiseAmt, float noise) {
    JunctionResult r;
    if (model == FrictionModel::Thermal) {
      r = th.solve(vh, vb, fb, zeff, noiseAmt, noise);
    } else if (model == FrictionModel::Enhanced) {
      r = th.solveEnhanced(vh, vb, fb, zeff, noiseAmt, noise);
    } else {
      r = cl.solve(vh, vb, fb, zeff, noiseAmt, noise);  // the temperature still follows, for switching
    }
    th.update(r, vb, fb);
    return r;
  }

  // ---- Open strings: the segments merged ----
  // With the bow off and nothing touching the string (no finger landing, no
  // harmonic touch, no pluck, no finger noise) every junction passes the
  // waves straight through, so each direction is three interpolated delays
  // in a row: bridge -> bow -> touch -> nut, and back. With the lengths
  // fixed that chain is one fixed filter: the three 4-point Lagrange
  // kernels convolved, 10 taps, read straight from the two lines written
  // every sample anyway (fromBridge_: the bridge's reflections; nutToTouch_:
  // the nut's). 2 reads a sample instead of 6, no junction arithmetic: the
  // same filter, so the same waves up to rounding. The other lines aren't
  // written meanwhile; unmerge() refills them from the same two histories
  // before anything else reads them.
  // Weights of read(d) (Delay.h) on the samples at delays i-1, i, i+1, i+2.
  static void lagrange(float t, double h[4]) {
    const double u = t;
    h[0] = -u / 3.0 + u * u / 2.0 - u * u * u / 6.0;
    h[1] = 1.0 - u / 2.0 - u * u + u * u * u / 2.0;
    h[2] = u + u * u / 2.0 - u * u * u / 2.0;
    h[3] = -u / 6.0 + u * u * u / 6.0;
  }
  // One read's weights (Delay::read, or readPair's at half rate) and the delay
  // of the first; returns how many.
  int kernel(float d, double k[6], int& first) const {
    const int i = static_cast<int>(d);
    const float t = d - static_cast<float>(i);
    if (half_ && t == 0.f) {
      k[0] = 1.0;
      first = i;
      return 1;
    }
    if (half_ && i != 2) {
      float w[8];
      if (i >= 3) {
        Delay::weights6(t, w);
        for (int j = 0; j < 6; ++j) k[j] = w[7 - j];
        first = i - 2;
        return 6;
      }
      Delay::weights3(d - 2.f, w);
      for (int j = 0; j < 3; ++j) k[j] = w[j];
      first = 1;
      return 3;
    }
    lagrange(t, k);
    first = i - 1;
    return 4;
  }
  // A chain of (up to three) reads as one kernel: n taps at delays off + j.
  struct Chain {
    float h[16] = {};
    int off = 0, n = 0;
    float rev[16] = {};  // h oldest first, padded to 12 (Delay::fir12), at half rate 16 (fir16)
  };
  Chain chain(std::initializer_list<float> ds, int extra) const {
    double h[16] = {1.0}, k[6];
    int len = 1, off = extra;
    for (const float d : ds) {
      int first = 0;
      const int nk = kernel(d, k, first);
      double r[16] = {};
      for (int a = 0; a < len; ++a)
        for (int b = 0; b < nk; ++b) r[a + b] += h[a] * k[b];
      len += nk - 1;
      for (int a = 0; a < len; ++a) h[a] = r[a];
      off += first;
    }
    Chain c;
    for (int a = 0; a < len; ++a) c.h[a] = static_cast<float>(h[a]);
    c.off = off;
    c.n = len;
    const int last = half_ ? 15 : 11;
    for (int a = 0; a < len; ++a) c.rev[last - a] = c.h[a];  // delay off + a, read as 12 (16) taps from off
    return c;
  }
  static float readChain(const Delay& line, const Chain& c, int d) {
    float y = 0.f;
    for (int a = 0; a < c.n; ++a) y += c.h[a] * line.tap(d + c.off + a);
    return y;
  }
  // Where the touch point rests with no finger on it. At half rate it sits a
  // whole number of samples from the nut, so its reads don't interpolate: two
  // of the round trip's six losses gone.
  float restT(float dN) const { return half_ ? 2.f : 0.5f * dN; }
  int widthAt(float dB) const { return width_ > 0 && dB > static_cast<float>(width_) + minD_ ? width_ : 0; }
  // Merged, the length glides as in step() for an open string (the
  // junctions hold), and the chain is rebuilt when it has moved kRebuild. A
  // real change of length (a new note, vibrato) returns to the full path.
  bool glideMerged() {
    if (std::fabs((tdN_ + tdB_) - (dN_ + dB_)) > kFollow || widthAt(dB_) != mw_) return false;
    dN_ += ((tdN_ + tdB_) - (dN_ + dB_)) * smooth_;
    const float t = std::clamp(dT_, minD_, dN_ - minD_);
    if (std::fabs((dN_ + dB_) - (cN_ + cB_)) > kRebuild || t != dT_) {
      dT_ = t;
      setChain();
    }
    return true;
  }
  void setChain() {
    full_ = chain({dB_ - static_cast<float>(mw_), dN_ - dT_, dT_}, mw_);
    cN_ = dN_;
    cB_ = dB_;
    cT_ = dT_;
  }
  void merge() {
    mw_ = widthAt(dB_);
    setChain();
    merged_ = true;
    steady_ = 0;
  }
  float stepMerged() {
    // The bow junction(s) as in step() with the bow off: the contact cools,
    // the torsion filter rings down (it's < 1e-12 here), nothing slips.
    thermal.coolIdle();
    if (mw_) thermal2.coolIdle();
    torY_ = torA_ * (torY_ - torX_);
    torX_ = 0.f;
    torY2_ = torA_ * (torY2_ - torX2_);
    torX2_ = 0.f;
    slipping_ = false;
    // (Delay 0 + off: now, as read() in step; 12 taps from off, the last 2 zero.)
    const float atNut = half_ ? fromBridge_.fir16(full_.off, full_.rev) : fromBridge_.fir12(full_.off, full_.rev);
    const float atBridge = half_ ? nutToTouch_.fir16(full_.off, full_.rev) : nutToTouch_.fir12(full_.off, full_.rev);
    nutToTouch_.write(-nutLoss_.process(atNut));
    arrive_ = bridgeLoss_.process(atBridge);
    lv_ = std::fabs(atBridge) + std::fabs(atNut);
    nutIn_ = atNut;
    fb_ = 0.f;
    pluck_ = 0.f;
    return arrive_;
  }
  // Refill the lines the merged string didn't write, as step() would have
  // written them (oldest first), as deep as the histories reach.
  void refill(Delay& line, const Delay& from, const Chain& c) {
    // (No segment is longer than half the string's open period.)
    const int deep = std::min({line.capacity(), from.capacity() - c.off - c.n - (half_ ? 6 : 0), openHalf() + 16}) - 1;
    for (int d = deep; d >= 1; --d) line.write(readChain(from, c, d));
  }
  void refillZero(Delay& line) {
    for (int d = std::min(line.capacity(), openHalf() + 16) - 1; d >= 1; --d) line.write(0.f);
  }
  int openHalf() const {
    const float openHz = 440.f * std::pow(2.f, (static_cast<float>(def_.openNote) - 69.f) / 12.f);
    return std::min(static_cast<int>(0.5f * fs_ / openHz * 1.15f), maxLen_ / 2);  // (2+ semitones of margin: tuning, intonation)
  }
  // Back to the full path. Still open (the length jumped): the junctions
  // stay; otherwise they go to their places. Either way the lines the merged
  // string didn't write are refilled.
  void unmerge(bool open) {
    if (!merged_) return;
    merged_ = false;
    steady_ = 0;
    if (!open) {
      placeJunctions();
      openFor_ = 0;
    }
    refillAll();
  }
  // The junctions at their targets, the string's length kept.
  void placeJunctions() {
    const float total = dN_ + dB_;
    dB_ = std::clamp(tdB_, minD_, total - 2.f * minD_ - 1.f);
    dN_ = total - dB_;
    dT_ = std::clamp(tdT_, minD_, dN_ - minD_);
  }
  // Every line but the two histories, as step() would have written it with
  // the junctions where they are now and open all along (oldest first): the
  // waves laid out on the current segments.
  void refillAll() {
    const int w = widthAt(dB_);
    const float dBB = dB_ - static_cast<float>(w), dBT = dN_ - dT_;
    // Toward the nut: the bridge's reflections through the bow point(s), then the touch point.
    refill(toTouch_, fromBridge_, chain({dBB}, w));
    refill(touchToNut_, fromBridge_, chain({dBB, dBT}, w));
    // Toward the bridge: the nut's reflections through the touch point, then the bow.
    refill(fromTouch_, nutToTouch_, chain({dT_}, 0));
    refill(toBridge_, nutToTouch_, chain({dT_, dBT}, w));
    if (w) {
      refill(fromB2_, fromBridge_, chain({dBB}, 0));
      refill(toB2_, nutToTouch_, chain({dT_, dBT}, 0));
    } else {
      refillZero(fromB2_);
      refillZero(toB2_);
    }
  }

  float minD_ = 2.f;          // the shortest segment, samples (prepare)
  float minPeriod_ = 16.f;    // samples: the shortest round trip setGeometry plays
  int minWidth_ = 2;
  bool half_ = false;
  static constexpr float kLandR0 = 0.5f, kLandR1 = 1000.f;  // touch resistance / Z0: a graze .. a stop [T]

  // The waves on the finger side as they are now, by distance x (samples)
  // from the bow: toward the nut (snapT_) and toward the bow (snapR_).
  // Positions past `keep` (samples) are taken as at rest.
  void snapshot(int n, float keep) {
    const float dBT = dN_ - dT_;
    for (int x = 0; x < n; ++x) {
      const float fx = static_cast<float>(x);
      float t = 0.f, r = 0.f;
      if (fx <= keep) {
        t = fx <= dBT ? lineAt(toTouch_, fx) : lineAt(touchToNut_, fx - dBT);
        r = fx <= dBT ? lineAt(fromTouch_, dBT - fx) : lineAt(nutToTouch_, dN_ - fx);
      }
      snapT_[static_cast<std::size_t>(x)] = t;
      snapR_[static_cast<std::size_t>(x)] = r;
    }
  }
  static float lineAt(const Delay& d, float delay) {
    return delay >= 2.f ? d.read(delay) : d.tap(std::max(1, static_cast<int>(std::lround(delay))));
  }
  float snapAt(const float* v, float x, int n) const {
    x = std::clamp(x, 0.f, static_cast<float>(n - 1));
    const int i = std::min(static_cast<int>(x), n - 2);
    const float f = x - static_cast<float>(i);
    return v[static_cast<std::size_t>(i)] * (1.f - f) + v[static_cast<std::size_t>(i + 1)] * f;
  }
  // Re-lay the finger side out with lengths dN, dT (the junction dT from the
  // nut), from the snapshot: the same waves at the same places.
  void relayout(float dN, float dT, int n) {
    const float dBT = dN - dT;
    const int a = static_cast<int>(dBT) + 3, b = static_cast<int>(dT) + 3;
    for (int d = 1; d <= a; ++d) {
      toTouch_.set(d, snapAt(snapT_, static_cast<float>(d), n));
      fromTouch_.set(d, snapAt(snapR_, dBT - static_cast<float>(d), n));
    }
    for (int d = 1; d <= b; ++d) {
      touchToNut_.set(d, snapAt(snapT_, dBT + static_cast<float>(d), n));
      nutToTouch_.set(d, snapAt(snapR_, dN - static_cast<float>(d), n));
    }
    dN_ = tdN_ = dN;
    dT_ = tdT_ = dT;
  }
  void startLanding() {
    const int dir = landPending_;
    landPending_ = 0;
    const float oldN = dN_, newN = tdN_;
    const float cut = dir > 0 ? oldN - newN : newN - oldN;
    if (cut < minD_ + 1.f) return;  // (no real change of length)
    const int n = std::min(static_cast<int>(std::max(oldN, newN)) + 6, snapN_);
    snapshot(n, oldN);
    // Hammer-on: the old length stays, the junction at the new stop; lift-off:
    // the new (longer) length, the junction at the lifting finger, the freed
    // segment at rest.
    relayout(dir > 0 ? oldN : newN, cut, n);
    landing_ = dir;
    landPos_ = 0;
    pendN_ = newN;
    touchTarget_ = 0.f;
  }
  void finishLanding() {
    // Hammer-on: only the bow side remains (past the stop is cut off); lift-off:
    // the junction is transparent now. Either way, the plain layout.
    const float keep = landing_ > 0 ? dN_ - dT_ : dN_;
    const float newN = std::max(pendN_, 2.f * minD_ + 1.f);
    const int n = std::min(static_cast<int>(std::max(dN_, newN)) + 6, snapN_);
    snapshot(n, keep);
    landing_ = 0;
    touchR_ = 0.f;
    relayout(newN, restT(newN), n);
  }
  // The finger side is split at the touch point: bow -> touch -> nut and back.
  // With bow width, the bridge side is split at the second contact point.
  Delay toTouch_, touchToNut_, nutToTouch_, fromTouch_, toBridge_, fromBridge_, toB2_, fromB2_;
  std::array<Delay*, 8> lines() {
    return {&toTouch_, &touchToNut_, &nutToTouch_, &fromTouch_, &toBridge_, &fromBridge_, &toB2_, &fromB2_};
  }
  int width_ = 0;
  float share_ = 0.8f, torX2_ = 0.f, torY2_ = 0.f;
  LossShelf nutLoss_, bridgeLoss_;
  StringDef def_{"", 69, 0.2f, 0.7f};
  LossDef loss_{2.f, 25.f, 2000.f, 3.f, 5.f, 0.1f};
  float ringLoss_ = 0.f;
  float fs_ = 96000.f, smooth_ = 0.01f, torA_ = 0.99f, torX_ = 0.f, torY_ = 0.f;
  // Contact impedance Zeff (step): depends only on the string and torA_, so
  // it's computed when they change rather than every step (the same bits).
  float zeff_ = 1.f;
  void updateZeff() { zeff_ = 1.f / (1.f / def_.z0 + torA_ / def_.zr); }
  // setGeometry's last loss inputs and what they gave (memo_ false: none yet).
  bool memo_ = false, mStopped_ = false;
  float mHz_ = 0.f, mSlide_ = 0.f, mRing_ = 0.f, mTouch_ = 0.f, mFilt_ = 0.f, mTauN_ = 0.f;
  float dN_ = 100.f, dB_ = 10.f, tdN_ = 100.f, tdB_ = 10.f, betaActual_ = 0.1f;
  float dT_ = 50.f, tdT_ = 50.f, touchQ_ = 0.f, touchTarget_ = 0.f, touchR_ = 0.f, pluck_ = 0.f;
  float touchGlide_ = 0.001f;
  std::unique_ptr<StringMemory> own_;
  int index_ = 0, snapN_ = 0;
  float *snapT_ = nullptr, *snapR_ = nullptr;  // only used within a landing's start and end
  void setScratch(StringMemory& mem) {
    snapT_ = mem.scratch.data();
    snapR_ = snapT_ + mem.snap;
  }
  int landPending_ = 0, landing_ = 0, landPos_ = 0, landLen_ = 1;
  float pendN_ = 100.f;
  float level_ = 0.f, arrive_ = 0.f, lv_ = 0.f, fb_ = 0.f, fingerNoise_ = 0.f;
  float nutIn_ = 0.f;  // the wave arriving at the nut (nutWave)
  int quiet_ = 0;
  bool asleep_ = true, first_ = true, slipping_ = false;
  // Open strings (merge): the merged chain, its bow width, how long the
  // string has been open and unchanged.
  Chain full_;
  bool merged_ = false;
  int mw_ = 0, steady_ = 0, steadyW_ = 0, maxLen_ = 64;
  float cN_ = 0.f, cB_ = 0.f, cT_ = 0.f;  // the lengths the chain was built at
  // (samples) A merged string follows a length change up to kFollow; its
  // chain is rebuilt when the length moves kRebuild.
  static constexpr float kFollow = 0.5f, kRebuild = 2.5e-4f;
  int openFor_ = 0;  // samples open in a row (step): long enough, the histories hold every wave
};

}  // namespace sm
