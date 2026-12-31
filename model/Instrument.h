// The whole instrument: four strings driven by the performer, run at an
// oversampled internal rate and decimated to the host rate. Output is the
// summed transverse bridge force (N) at the host rate; the body/output stage
// lives in the synth.
//
// Also the player's ear: on stopped notes a slow loop compares the measured
// slip-to-slip period with the wanted period and moves the finger, as a
// player corrects intonation by ear (bowed strings go flat under force,
// KB §1.2). Open strings can't be corrected.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "BowedString.h"
#include "Bridge.h"
#include "Performer.h"
#include "Simd.h"
#include "defs/Instruments.h"

namespace sm {

// Band-pass biquad (RBJ, constant 0 dB peak) for the winding noise.
struct BandPass {
  float b0 = 0, b2 = 0, a1 = 0, a2 = 0, s1 = 0, s2 = 0;
  void setBandPass(float hz, float q, float fs) {
    const float w0 = 6.2831853f * hz / fs, al = std::sin(w0) / (2.f * q), a0 = 1.f + al;
    b0 = al / a0;
    b2 = -b0;
    a1 = -2.f * std::cos(w0) / a0;
    a2 = (1.f - al) / a0;
  }
  float process(float x) {
    const float y = b0 * x + s1;
    s1 = -a1 * y + s2;
    s2 = b2 * x - a2 * y;
    return y;
  }
};

// Linear-phase low-pass FIR decimator by an integer factor (1, 2 or 4).
class Decimator {
 public:
  void prepare(int factor) {
    factor_ = factor;
    if (factor_ <= 1) return;
    const int taps = 24 * factor_ + 1;
    h_.assign(static_cast<std::size_t>(taps), 0.f);
    const double fc = 0.45 / factor_;  // of the internal rate: just under the host Nyquist
    double sum = 0;
    for (int i = 0; i < taps; ++i) {
      const double m = i - (taps - 1) / 2.0;
      const double sinc = m == 0 ? 2 * fc : std::sin(2 * 3.141592653589793 * fc * m) / (3.141592653589793 * m);
      // Blackman-Harris window
      const double w = 0.35875 - 0.48829 * std::cos(2 * 3.141592653589793 * i / (taps - 1)) +
                       0.14128 * std::cos(4 * 3.141592653589793 * i / (taps - 1)) -
                       0.01168 * std::cos(6 * 3.141592653589793 * i / (taps - 1));
      h_[static_cast<std::size_t>(i)] = static_cast<float>(sinc * w);
      sum += sinc * w;
    }
    for (float& v : h_) v = static_cast<float>(v / sum);
    buf_.assign(static_cast<std::size_t>(2 * taps), 0.f);
    pos_ = 0;
  }
  int factor() const { return factor_; }
  // Push `factor` internal samples, get one host sample.
  float process(const float* x) {
    if (factor_ <= 1) return x[0];
    const int taps = static_cast<int>(h_.size());
    for (int k = 0; k < factor_; ++k) {
      buf_[static_cast<std::size_t>(pos_)] = buf_[static_cast<std::size_t>(pos_ + taps)] = x[k];
      pos_ = (pos_ + 1) % taps;
    }
    // buf_[pos_ .. pos_+taps) is oldest..newest; h_ is symmetric, so no reversal
    return dot(h_.data(), &buf_[static_cast<std::size_t>(pos_)], taps);
  }
  void reset() { std::fill(buf_.begin(), buf_.end(), 0.f); }

 private:
  int factor_ = 1, pos_ = 0;
  std::vector<float> h_, buf_;
};

struct InstrumentControls {
  float stringColour = 1.f;  // 0..1: String Colour (InstrumentDef::stringColourDb)
  FrictionModel friction = FrictionModel::Enhanced;
  float noise = 0.12f;       // rosin noise during slip
  float intonation = 0.8f;   // 0..1: how much the player corrects flattening
  float intonStyle = 0.7f;   // 0..1: Intonation Style (a double stop's ear tuning aims pure from 0.5 up)
  float coupling = 1.f;      // bridge admittance scale (0 = rigid bridge, no sympathy)
  float hillHz = 2600.f;     // bridge hill centre (admittance; the radiation follows in the synth)
  float mute = 0.f;          // 0..1: the mute's mass on the bridge
  float slideNoise = 0.4f;   // 0..1: winding noise under a sliding finger
  float bowWidth = 0.006f;   // m: hair in contact (two contact points this far apart; 0 = one point) [T]
  float wolf = 0.f;          // 0..1: the wolf eliminator (instruments with a wolfMode)
  float bowCatch = 1.f;      // 0..2: the recorded onsets' level (instruments with onsets; 1 = as recorded)
  float bowNoise = 1.f;      // 0..2: the held tone's added bow noise (instruments with a table; 1 = as measured)
};

class Instrument {
 public:
  // def: which instrument (model/defs/; it must outlive this object).
  void prepare(double hostRate, const InstrumentDef& def = violin()) {
    host_ = static_cast<float>(hostRate);
    harmGlide_ = 1.f - std::exp(-1.f / (0.02f * host_));  // ~20 ms in/out
    def_ = &def;
    colourOn_ = false;
    colourAmt_ = -1.f;  // set at the first control tick
    levelLaw_ = def.levelLaw();
    lvlOn_ = levelLaw_;
    lvlPizz_ = false;
    for (int s = 0; s < 4; ++s)
      lvl_[s] = std::pow(10.f, (def.levelTrimDb[s] + def.levelDbPerDyn[s] * (0.55f - 0.75f)) / 20.f);
    half_ = wantHalf_;
    prepareStrings();
    perf_.prepare(host_, *def_);
    onsets_.prepare(host_);
    if (def_->bowNoise) bowNoise_.prepare(host_, *def_->bowNoise);
    noiseLevelA_ = 1.f - std::exp(-1.f / (0.02f * host_));
    levelA_ = 1.f - std::exp(-1.f / (0.0025f * host_));
    perf_.setBridge(&bridge_);
    swap_ = -1;
    reset();
  }

  // String Rate (docs/MODEL.md "Lighter strings"): the strings, the bow's friction
  // and the bridge at the host's rate instead of twice it. Only below 70 kHz: a
  // faster host already runs them at its own rate. It takes effect at the next
  // control tick: at once while asleep, otherwise the sound fades over kSwapFade
  // and the strings start again from rest under the same bow (the performer
  // carries on, so held keys stay held). No allocation once prepared at the full rate.
  void setHalfRate(bool on) { wantHalf_ = on; }
  bool halfRate() const { return half_; }
  // Back to the full rate, before prepare(): the full rate needs the most
  // room, so one prepared at it can change either way without allocating.
  void forgetRate() { half_ = wantHalf_ = false; }

  // Its strings' memory: its own unless some is lent to it, before prepare()
  // (sized with fitMemory for every instrument that will use it). moveStrings
  // hands it other memory later, without allocating: its strings and that
  // memory both at rest (docs/MODEL.md "Memory").
  void lendMemory(StringMemory* m) { mem_ = m; }
  void moveStrings(StringMemory& m) {
    mem_ = &m;
    for (int s = 0; s < 4; ++s) {
      str_[s].moveTo(m);
      vert_[s].moveTo(m);
    }
  }
  static void fitMemory(StringMemory& m, double hostRate, const InstrumentDef& def) {
    const float host = static_cast<float>(hostRate);
    m.fit(8, BowedString::maxLength(host * (host < 70000.f ? 2.f : 1.f), def.lowestHz));  // (the full rate needs the most)
  }

 private:
  // Everything that runs at the strings' rate.
  void prepareStrings() {
    os_ = host_ < 70000.f && !half_ ? 2 : 1;
    const bool half = half_ && host_ < 70000.f;
    trebleOn_ = half && def_->halfTrebleDb != 0.f;
    if (trebleOn_) treble_.setHighShelf(def_->halfTrebleHz, def_->halfTrebleDb, host_);
    fs_ = host_ * static_cast<float>(os_);
    dec_.prepare(os_);
    if (!mem_) {
      own_ = std::make_unique<StringMemory>();
      mem_ = own_.get();
    }
    fitMemory(*mem_, host_, *def_);
    for (int s = 0; s < 4; ++s) {
      str_[s].prepare(fs_, def_->lowestHz, half, mem_, s);
      str_[s].setDef(def_->strings[s], def_->loss);
      str_[s].setSlipDrop(def_->hFloor);
      LossDef lv = def_->loss;
      // The vertical polarisation decays vertT60 x slower; its treble
      // vertHighT60 x (0: as the low end), and the finger's low loss
      // vertFinger x more (the bass: its late stage is the low partials, and
      // the finger damps it much more than the early stage).
      const float hiT60 = def_->vertHighT60 > 0.f ? def_->vertHighT60 : def_->vertT60;
      lv.lowRate /= def_->vertT60;
      lv.fingerLow /= def_->vertT60;
      lv.highRate /= hiT60;
      lv.fingerHigh /= hiT60;
      lv.fingerLow *= def_->vertFinger;
      vert_[s].prepare(fs_, def_->lowestHz, half, mem_, 4 + s);
      vert_[s].setDef(def_->strings[s], lv);
    }
    {
      float z[4];
      for (int s = 0; s < 4; ++s) z[s] = def_->strings[s].z0;
      bridge_.setStringImpedances(z);
    }
    bridge_.prepare(fs_, def_->modes, def_->modeCount, def_->hill, def_->bodySeed, def_->denseFrom, def_->denseTo,
                    def_->denseSpacing);
  }
  void restring() {
    half_ = wantHalf_;
    prepareStrings();
    colourAmt_ = -1.f;  // (its filters' rate: set again at the next control tick)
    swap_ = -1;
    silence();
  }

 public:

  void reset() {
    perf_.reset();
    silence();
    tick_ = 0;
  }
  // Every sound in the instrument to rest (strings, bridge, output filters,
  // onsets, bow noise), the performer untouched: its bow, hand, keys and
  // generators carry on, so the next note plays as it would have. Poly puts a
  // released player to sleep this way once its note has died away (docs/MODEL.md "Poly").
  void silence() {
    settled_ = false;
    resetColour();
    for (auto& s : str_) s.reset();
    for (auto& s : vert_) s.reset();
    for (float& p : pluckV_) p = 0.f;
    onsets_.reset();
    onsetSeen_ = perf_.onset().id;
    level2_ = 0.f;
    noiseLevel2_ = 0.f;
    bowNoise_.reset();
    dec_.reset();
    treble_.z1 = treble_.z2 = 0.f;
    trebleMix_ = perf_.pizzicato() ? 0.f : 1.f;
    for (int s = 0; s < 4; ++s) {
      corr_[s] = 0.f;
      sinceSlip_[s] = 0;
      perAge_[s] = 1 << 30;
      prevSlip_[s] = false;
    }
    dcX_ = dcY_ = 0.f;
    for (auto& t : tilt_) t.lp = 0.f;
    ribbon_.lp = 0.f;
    bridge_.reset();
    uPrev_ = 0.f;
  }

  // A Player's random generators (docs/MODEL.md "Players"): 0 is Player 1,
  // today's seeds; others decorrelate the performer's jitters and drifts and
  // the friction and bow noise, so two players never make the same choices.
  void seed(uint32_t player) {
    if (player == 0) {
      perf_.reseed(0x12345678u);
      rng_ = 0x9e3779b9u;
      rngN_ = 0x2545f491u;
      return;
    }
    uint32_t h = player * 0x9e3779b9u;
    auto next = [&h]() {
      h ^= h >> 16;
      h *= 0x7feb352du;
      h ^= h >> 15;
      h *= 0x846ca68bu;
      h ^= h >> 16;
      return h | 1u;
    };
    perf_.reseed(next());
    rng_ = next();
    rngN_ = next();
  }

  Performer& performer() { return perf_; }
  const Bridge& bridge() const { return bridge_; }
  // Sympathetic ringing (on by default): off, the bridge's motion no longer
  // wakes a resting string, so only the strings this instrument touches
  // (bow, pluck, finger) run. Poly Load's Light takes it from Poly's extra
  // players (docs/MODEL.md "Poly"). A string already ringing rings on.
  void setSympathy(bool on) { sympathy_ = on; }
  BowedString& string(int s) { return str_[s]; }
  const InstrumentDef& def() const { return *def_; }

  // One host sample of summed bridge force (N).
  float process(const PerformerControls& pc, const InstrumentControls& ic) {
    bool awake = true;
    return process(pc, ic, awake);
  }
  // The same, for an instrument that may be asleep (awake false: its sound
  // has died away, so the strings, bridge and output filters aren't run; the
  // synth decides when, docs/MODEL.md "Sleep"). The performer and the control
  // tick still run every sample, on the same clock, so the next note finds
  // the bow, the hand and the smoothed controls just where they'd be. The
  // moment anything touches a string (the bow's force, a pluck, a finger's
  // tap), this sets awake and runs the sample in full: the strings resume
  // from where they stopped, a residue far below hearing.
  float process(const PerformerControls& pc, const InstrumentControls& ic, bool& awake) {
    if (tick_ == 0) {
      if (wantHalf_ != half_ && swap_ < 0) {
        if (awake) swap_ = 0;
        else restring();
      } else if (swap_ >= swapLen()) {
        restring();
      }
      controlTick(pc, ic, awake);
    }
    tick_ = (tick_ + 1) % kControl;
    const float vb = perf_.tickSample(pc);
    bool touched = perf_.bowing();
    for (int s = 0; s < 4; ++s) {
      pluck_[s] = perf_.pluckForce(s);
      tap_[s] = perf_.fingerTap(s);
      pluckV_[s] = perf_.pluckForceVertical(s);
      touched = touched || pluck_[s] != 0.f || tap_[s] != 0.f || pluckV_[s] != 0.f || target_[s].force > 0.f;
    }
    if (!awake) {
      if (!touched) {
        // Keep the per-sample generators and glides in step.
        if (def_->bowNoise) rngN_ = rngN_ * 1664525u + 1013904223u;
        harmMix_ += (harmMixTarget_ - harmMix_) * harmGlide_;
        return 0.f;
      }
      awake = true;
      if (skipped_) stringTick(ic, true);
    }
    float x[4];
    slipSteps_ = 0;
    for (int k = 0; k < os_; ++k) x[k] = internalSample(vb, ic);
    float y = dec_.process(x);
    if (trebleOn_) {
      // Bowed only: plucked strings keep their treble at half rate.
      trebleMix_ += ((perf_.pizzicato() ? 0.f : 1.f) - trebleMix_) * harmGlide_;
      y += trebleMix_ * (treble_.process(y) - y);
    }
    y = tilt_[1].process(tilt_[0].process(y));
    if (ribbonOn_) y = ribbon_.process(y);
    const float y0 = y;
    if (def_->onsets) {
      // The note's envelope for the onsets (Onsets.h): RMS over ~2.5 ms
      // (tools/make_onsets.py follows the recordings' tone the same way).
      level2_ += (y * y - level2_) * levelA_;
      y += onsets_.process(std::sqrt(level2_));
    }
    if (def_->bowNoise) {
      // The held tone's bow noise (BowNoise.h): re the note's level over
      // ~20 ms, in bursts while a bowed string slips (with or without
      // recorded onsets: the viola has none).
      noiseLevel2_ += (y0 * y0 - noiseLevel2_) * noiseLevelA_;
      rngN_ = rngN_ * 1664525u + 1013904223u;
      const float white = static_cast<float>(rngN_ >> 8) * (2.f / 16777216.f) - 1.f;
      y += bowNoise_.process(std::sqrt(noiseLevel2_), static_cast<float>(slipSteps_) / static_cast<float>(os_), white);
    }
    harmMix_ += (harmMixTarget_ - harmMix_) * harmGlide_;
    const float yh = harmLP_.process(y);
    y += harmMix_ * (yh - y);
    // DC blocker (5 Hz).
    const float out = y - dcX_ + dcR_ * dcY_;
    dcX_ = y;
    dcY_ = out;
    if (swap_ >= 0) {
      const float u = static_cast<float>(std::min(swap_, swapLen())) / static_cast<float>(swapLen());
      ++swap_;
      return out * (0.5f + 0.5f * std::cos(3.14159265f * u));
    }
    return out;
  }

 private:
  static constexpr int kControl = 16;  // host samples per control tick
  static constexpr float kWindDirect = 1.f;  // winding noise straight to the bridge [T]
  static constexpr float kHalfLate = 0.3f;  // samples: a bowed period at String Rate Half, late [fitted: open_strings.py]
  static constexpr float kHarmLP = 3.f;  // harmonics' low-pass, x the sounding pitch [T]
  static constexpr float kTiltMax = 9.f;     // dB
  // First-order high shelf: x + (g - 1) x highpass(x) at fc.
  struct Shelf {
    float a = 0.f, g = 1.f, lp = 0.f;
    void set(float fc, float gain, float fs) {
      a = 1.f - std::exp(-2.f * 3.14159265f * fc / fs);
      g = gain;
    }
    float process(float x) {
      lp += a * (x - lp);
      return x + (g - 1.f) * (x - lp);
    }
  };
  Shelf tilt_[2];
  // Bow Tilt's brilliance (pont doc §1.3, SP5): a narrower ribbon sharpens the
  // slip's corner. Flat -> 45 degrees near the bridge raised the partials from
  // the 6th by 1 dB to over 5 dB at the 50th; the waveguide's two contact points
  // are too coarse for it (one sample is ~3 mm of string on the violin's A), so
  // the output carries it: a first-order shelf of kRibbonDb over the tilt's
  // range at the bowed note's kRibbonPartial-th partial (fitted: +1.0/+2.3/
  // +4.2/+5.4 dB at partials 6/10/20/50), weighted toward the bridge. Off at
  // the default tilt (0.5), the bow before Phase 12.5.
  static constexpr float kRibbonDb = 6.25f, kRibbonPartial = 11.f;
  Shelf ribbon_;
  // Bow Tilt's partial slipping: a wide (flat) ribbon slips in part during the
  // stick, noisier near the bridge (pont doc §1.3, SP3, SP5); the rosin noise
  // x(1 + kSlipNoise (1 - 2 tilt) near): x1.6 flat at the bridge, x0.4 tilted [T].
  static constexpr float kSlipNoise = 0.6f;
  float slipNoise_ = 1.f;
  bool ribbonOn_ = false;
  float ribbonHz_ = 0.f;
  // How much the ribbon's width matters: little in the middle, most at the
  // bridge (the width against the bow-bridge distance, KB §3.5) [T].
  static float ribbonNear(float contact) { return std::clamp((contact + 0.5f) / 1.5f, 0.f, 1.f); }
  // Harmonics' purity (see controlTick): 2-pole low-pass, crossfaded in. The
  // half-rate strings' treble: a high shelf.
  struct Biquad2 {
    float b0 = 1.f, b1 = 0.f, b2 = 0.f, a1 = 0.f, a2 = 0.f, z1 = 0.f, z2 = 0.f;
    void set(float fc, float fs) {  // RBJ, Q 0.707
      const float w = 2.f * 3.14159265f * std::min(fc, 0.45f * fs) / fs, al = std::sin(w) / (2.f * 0.70710678f), c = std::cos(w);
      const float n = 1.f / (1.f + al);
      b0 = b2 = 0.5f * (1.f - c) * n;
      b1 = (1.f - c) * n;
      a1 = -2.f * c * n;
      a2 = (1.f - al) * n;
    }
    void setHighShelf(float fc, float db, float fs) {  // RBJ, Q 0.5
      const float A = std::pow(10.f, db / 40.f), w = 2.f * 3.14159265f * fc / fs, c = std::cos(w), r = 2.f * std::sqrt(A) * std::sin(w);
      const float n = 1.f / ((A + 1.f) - (A - 1.f) * c + r);
      b0 = A * ((A + 1.f) + (A - 1.f) * c + r) * n;
      b1 = -2.f * A * ((A - 1.f) + (A + 1.f) * c) * n;
      b2 = A * ((A + 1.f) + (A - 1.f) * c - r) * n;
      a1 = 2.f * ((A - 1.f) - (A + 1.f) * c) * n;
      a2 = ((A + 1.f) - (A - 1.f) * c - r) * n;
    }
    float process(float x) {  // transposed direct form II
      const float y = b0 * x + z1;
      z1 = b1 * x - a1 * y + z2;
      z2 = b2 * x - a2 * y;
      return y;
    }
  };
  Biquad2 harmLP_;
  Biquad2 treble_;            // String Rate Half: InstrumentDef::halfTrebleDb
  bool trebleOn_ = false;
  float trebleMix_ = 1.f;     // 1 bowed .. 0 plucked
  float harmMix_ = 0.f, harmMixTarget_ = 0.f, harmGlide_ = 0.f;

  // One internal-rate sample: every string's bow junction, then the bridge
  // they share, solved together without a delay (Bridge.h):
  //   F = Σ Z_i (2 a_i - u) = S - Zs u,   u = Y0 F + h
  //   =>  u = (Y0 S + h) / (1 + Y0 Zs)
  // A sleeping string still loads the bridge (its Z is in Zs); it wakes when
  // the bridge moves, which is how open strings ring in sympathy.
  float internalSample(float vb, const InstrumentControls& ic) {
    float S = 0.f, zs = 0.f, direct = 0.f;
    float Sv[4] = {0.f, 0.f, 0.f, 0.f};  // per string, for the weighted solve
    bool any = false;
    bool slipNow = false;  // a bowed string slipping this step (BowNoise.h)
    const bool coupled = bridge_.coupling() > 0.f;
    const bool bridgeMoving = sympathy_ && coupled && std::fabs(uPrev_) > 1e-7f;
    for (int s = 0; s < 4; ++s) {
      BowedString& st = str_[s];
      const float fb = target_[s].force;
      const float damp = target_[s].damp;
      zs += st.z0();
      active_[s] = !st.asleep() || fb > 0.f || bridgeMoving || damp > 0.f || windAmp_[s] > 0.f || pluck_[s] != 0.f || tap_[s] != 0.f;
      if (!active_[s]) continue;
      any = true;
      st.wake();
      rng_ = rng_ * 1664525u + 1013904223u;
      const float noise = static_cast<float>(rng_ >> 8) * (1.f / 16777216.f);
      // Winding noise: injected at the finger (it travels the string), and,
      // because a sticking bow reflects it back toward the finger, also
      // straight into the bridge force (in reality it also reaches the body
      // through the neck and the string's other wave types) [T].
      float wn = 0.f;
      if (windAmp_[s] > 0.f) wn = windAmp_[s] * windBp_[s].process(2.f * noise - 1.f);
      // A finger landing or lifting (slurs) taps the string at the finger.
      st.setFingerNoise(wn + tap_[s]);
      direct += st.z0() * wn;
      Sv[s] = 2.f * st.z0() * st.step(vb, fb, ic.friction, ic.noise * def_->rosinScale[s] * slipNoise_, noise, damp, pluck_[s]);
      S += Sv[s];
      // Intonation: slip onsets mark periods in Helmholtz motion.
      const bool sl = st.slipping();
      if (sl && fb > 0.f) slipNow = true;
      ++sinceSlip_[s];
      if (perAge_[s] < (1 << 30)) ++perAge_[s];
      if (sl && !prevSlip_[s]) {
        onPeriod(s, static_cast<float>(sinceSlip_[s]), ic);
        sinceSlip_[s] = 0;
      }
      prevSlip_[s] = sl;
    }
    if (slipNow) ++slipSteps_;
    if (!any && (!coupled || bridge_.activity() < 1e-12f) && vertAsleep()) {
      uPrev_ = 0.f;
      return 0.f;
    }
    if (levelLaw_ && perf_.pizzicato() != lvlPizz_) {
      lvlPizz_ = perf_.pizzicato();
      for (int s = 0; s < 4; ++s) lvl_[s] = levelWant(s);
      lvlOn_ = !lvlPizz_;
    }
    float force;
    if (coupled && bridge_.weighted()) {
      // Per-string mode strengths (Bridge.h): each string sees its own
      // bridge velocity.
      float uv[4], Fv[4];
      bridge_.solveWeighted(Sv, uv);
      float um = 0.f;
      for (int s = 0; s < 4; ++s) {
        if (active_[s]) str_[s].finish(uv[s]);
        Fv[s] = Sv[s] - str_[s].z0() * uv[s];
        um = std::max(um, std::fabs(uv[s]));
      }
      bridge_.advanceWeighted(Fv);
      if (lvlOn_)
        force = lvl_[0] * Fv[0] + lvl_[1] * Fv[1] + lvl_[2] * Fv[2] + lvl_[3] * Fv[3];
      else
        force = Fv[0] + Fv[1] + Fv[2] + Fv[3];
      if (colourOn_) force = coloured(Fv);
      uPrev_ = um;
    } else {
      float u = 0.f;
      if (coupled) {
        const float y0 = bridge_.y0();
        u = (y0 * S + bridge_.history()) / (1.f + y0 * zs);
      }
      for (int s = 0; s < 4; ++s)
        if (active_[s]) str_[s].finish(u);
      force = S - zs * u;
      if (coupled) bridge_.advance(force);
      if (lvlOn_) {
        force = 0.f;
        for (int s = 0; s < 4; ++s) force += lvl_[s] * (Sv[s] - str_[s].z0() * u);
      }
      if (colourOn_) {
        float Fs[4];
        for (int s = 0; s < 4; ++s) Fs[s] = Sv[s] - str_[s].z0() * u;
        force = coloured(Fs);
      }
      uPrev_ = u;
    }
    // Vertical polarisations (plucks only): on a rigid bridge, into the output.
    float vert = 0.f;
    for (int s = 0; s < 4; ++s) {
      BowedString& v = vert_[s];
      if (v.asleep() && pluckV_[s] == 0.f) continue;
      v.wake();
      // A damping hand or resting bow stops both polarisations.
      v.step(0.f, 0.f, ic.friction, 0.f, 0.f, target_[s].damp, pluckV_[s]);
      vert += v.finish(0.f);
    }
    return force + kWindDirect * direct + def_->vertGain * vert;
  }

  void controlTick(const PerformerControls& pc, const InstrumentControls& ic, bool awake) {
    if (ic.stringColour != colourAmt_) setColour(ic.stringColour);
    bridge_.setCoupling(ic.coupling);
    if (def_->wolfMode >= 0) bridge_.setDamper(def_->wolfMode, ic.wolf);
    // A mute moves the hill to ~65% and weakens it (KB §11.2) [T level].
    bridge_.setHill(ic.hillHz * (1.f - 0.35f * ic.mute), 1.f - 0.4f * ic.mute);
    perf_.controlTick(pc, kControl / host_);
    perf_.strings(target_, pc);
    startOnset(ic);
    bool landing = false;
    for (int s = 0; s < 4; ++s) landing = landing || target_[s].landId != landSeen_[s];
    if (!awake && settled_ && !landing) {
      // Asleep (docs/MODEL.md "Speed", idle players): only the strings and the
      // output's filters read the rest of the tick, so it waits until something
      // touches a string (process). What moves tick by tick keeps moving.
      skipped_ = true;
      tickGlides(ic);
      harmMixTarget_ = 0.f;
      for (int s = 0; s < 4; ++s)
        if (target_[s].touchQ > 0.f && target_[s].force > 0.f) harmMixTarget_ = 1.f;
      return;
    }
    stringTick(ic, false);
  }

  // The tick's own steps: the level law's glide (InstrumentDef::levelDbPerDyn),
  // ~20 ms, not for plucks (their level already follows the velocity: process()
  // snaps the gains when the articulation turns); and the intonation's
  // correction letting go on strings that aren't corrected.
  void tickGlides(const InstrumentControls& ic) {
    if (levelLaw_) {
      const float a = 1.f - std::exp(-static_cast<float>(kControl) / (0.02f * host_));
      for (int s = 0; s < 4; ++s) lvl_[s] += a * (levelWant(s) - lvl_[s]);
      lvlOn_ = !lvlPizz_;  // plucks: every gain is 1, and the plain sum keeps them bit-identical
    }
    for (int s = 0; s < 4; ++s)
      if ((!target_[s].stopped && !openPair(s)) || ic.intonation <= 0.f) corr_[s] *= 0.995f;
  }

  // The rest of the control tick: what the strings and the output's filters
  // read. `late`: a tick put off while asleep (its glides are already done).
  void stringTick(const InstrumentControls& ic, bool late) {
    skipped_ = false;
    settled_ = true;
    if (!late) tickGlides(ic);
    if (def_->bowNoise) {
      const OnsetEvent& ev = perf_.onset();
      bowNoise_.setTarget(std::clamp(ev.string, 0, 3), ev.vel, ic.bowNoise, def_->bowNoiseTrimDb);
      const StringTarget& lt = target_[std::clamp(ev.string, 0, 3)];
      bowNoise_.setPitch(lt.touchQ > 0.f ? lt.hz * std::round(1.f / lt.touchQ) : lt.hz);
    }
    // Force-dependent brightness (KB §2 "corner rounding", §11.5: log centroid
    // rises linearly with log bow force). With the loss shelves the string
    // gives about half of the recordings' p -> f brightening by itself (VSCO
    // G3-E5 median, 2-4/4-8/8-16 kHz: +1.3/+2.9/+3.4 dB of +2.5/+6.4/+8.0); the
    // output is tilted for the rest, outside the loop: tiltDb per octave of
    // force re mf, half on a shelf at 2.5 kHz, half at 7 kHz [T, fitted to
    // VSCO p/f: +3.0/+6.1/+8.2 dB]. Per instrument (InstrumentDef::tiltDb):
    // the bass brightens much less.
    const float tiltDb = std::clamp(def_->tiltDb * perf_.brightness(), -kTiltMax, kTiltMax);
    const float g = std::pow(10.f, 0.5f * tiltDb / 20.f);
    tilt_[0].set(2500.f, g, host_);
    tilt_[1].set(7000.f, g, host_);
    {
      // Bow Tilt's brilliance at the bowed note's partials (ribbon_ above).
      const float near = ribbonNear(perf_.contact());
      slipNoise_ = 1.f + kSlipNoise * (1.f - 2.f * perf_.tilt()) * near;
      const float db = kRibbonDb * (perf_.tilt() - 0.5f) * near;
      float hz = 0.f;
      for (int s = 0; s < 4; ++s)
        if (target_[s].force > 0.f) hz = std::max(hz, target_[s].hz);
      if (hz > 0.f) ribbonHz_ = hz;
      const bool on = db != 0.f && ribbonHz_ > 0.f;
      if (on && !ribbonOn_) ribbon_.lp = 0.f;
      ribbonOn_ = on;
      if (on) {
        const float gr = std::pow(10.f, db / 20.f);
        ribbon_.set(std::min(kRibbonPartial * ribbonHz_ * std::sqrt(gr), 0.45f * host_), gr, host_);
      }
    }
    // Harmonics sound purer than a stopped note at the same pitch: partials
    // 3-6 are 5-12 dB weaker in the Philharmonia recordings (harmonic vs
    // arco-normal, same pitch: mics and body cancel), while the touched
    // waveguide gives the stopped note's spectrum. The finger pad (~1 cm)
    // damps the higher partials, but any loss in the loop stops the light bow
    // a harmonic needs, so the output is low-passed instead, outside the loop,
    // at kHarmLP x the sounding pitch while a bowed string is touched [T].
    {
      harmMixTarget_ = 0.f;
      for (int s = 0; s < 4; ++s)
        if (target_[s].touchQ > 0.f && target_[s].force > 0.f) {
          harmLP_.set(kHarmLP * target_[s].hz / target_[s].touchQ, host_);
          harmMixTarget_ = 1.f;
        }
    }
    const float beta = perf_.beta();
    for (int s = 0; s < 4; ++s) {
      float k = std::pow(2.f, corr_[s] / 1200.f);
      // A bowed string's period comes out this much longer at half rate (its
      // slips are caught a little later): shorten the string by as much.
      if (half_ && host_ < 70000.f && target_[s].force > 0.f) k *= 1.f + kHalfLate * target_[s].hz / fs_;
      wantHz_[s] = target_[s].hz;
      str_[s].setTouch(target_[s].touchQ, target_[s].touchR);
      if (target_[s].landId != landSeen_[s]) {
        landSeen_[s] = target_[s].landId;
        str_[s].land(target_[s].landUp, target_[s].landT);
      }
      // Width in samples: the wave speed is 2 x scale x open pitch on any stop.
      // Bow Tilt (pont doc §1.3; KB §3.5, §12): flat hair is a wide ribbon with
      // the force spread over it, tilted hair a narrow one on its edge. The two
      // contact points' distance x(1 + 1.2 (0.5 - tilt)) (9.6 mm flat, 2.4 mm
      // at 45 degrees) and the outer point's share 0.8 + 0.4 (tilt - 0.5)
      // (0.6 flat, 0.95 tilted): 6 mm and 0.8 at the default 0.5 [T].
      const float tilt = perf_.tilt();
      const float widthM = ic.bowWidth * (1.f + 1.2f * (0.5f - tilt));
      const float share = std::clamp(0.8f + 0.4f * (tilt - 0.5f), 0.6f, 0.95f);
      const float openHz = 440.f * std::pow(2.f, (static_cast<float>(def_->strings[s].openNote) - 69.f) / 12.f);
      str_[s].setBowWidth(ic.bowWidth > 0.f ? static_cast<int>(std::lround(widthM * fs_ / (2.f * def_->scaleLength * openHz))) : 0, share);
      str_[s].setRingLoss(target_[s].ringLoss);
      vert_[s].setRingLoss(target_[s].ringLoss);
      str_[s].setGeometry(target_[s].hz * k, target_[s].noteHz * k, beta, target_[s].stopped, target_[s].slide);
      const float kv = k * std::pow(2.f, def_->vertDetuneCents / 1200.f);
      vert_[s].setGeometry(target_[s].hz * kv, target_[s].noteHz * kv, beta, target_[s].stopped, target_[s].slide);
      // Winding noise: the finger rubbing turns of winding at speed v gives a
      // band of noise around v / pitch (KB §11.2 "Shifts") [T level].
      const float v = target_[s].slide * def_->winding[s];
      windAmp_[s] = ic.slideNoise * 0.3f * std::min(v, 2.f);  // ~-18 dB re the note at 1, ~-26 dB at 0.4 [T]
      if (windAmp_[s] > 0.f) {
        const float fc = std::clamp(v / def_->windingPitch, 300.f, 0.4f * fs_);
        windBp_[s].setBandPass(fc, 2.f, fs_);
      }
    }
    dcR_ = std::exp(-2.f * 3.14159265f * 5.f / host_);
  }

  // Recorded onsets (Onsets.h, MODEL.md "Recorded onsets"): a new stroke
  // starts the nearest clip, at the note's level by the performer's level law
  // (L = 7.7 ln(v_b / beta) dB, so amplitude ~ (v_b / beta)^0.886, x Z0).
  // From the air the clip follows the note's own build-up, capped at
  // kAirHeadroom x that level; bow changes on the string catch less than a
  // bow landing (kRebowCatch) and use the level alone;
  // short strokes (spiccato, sautille) are cut to kShortCatch; harmonics and
  // pizzicato have none [T].
  static constexpr float kRebowCatch = 0.5f;
  static constexpr float kAirHeadroom = 2.f;
  static constexpr float kShortCatch = 0.08f;  // s
  void startOnset(const InstrumentControls& ic) {
    const OnsetEvent& ev = perf_.onset();
    if (ev.id == onsetSeen_) return;
    onsetSeen_ = ev.id;
    if (!def_->onsets || ic.bowCatch <= 0.f || ev.art == kHarmonics || ev.art == kPizzicato) return;
    const int s = std::clamp(ev.string, 0, 3);
    // The fitted scale (InstrumentDef::onsetGain, per-string trims) applies to
    // both: the clips' sawtooth convention against this model's bridge force.
    const float k = def_->onsetGain * std::pow(10.f, def_->onsetTrimDb[s] / 20.f);
    float cap = def_->strings[s].z0 * std::pow(std::max(ev.levelRatio, 1e-3f), def_->onsetExp[s]);
    if (!ev.rebow) cap *= kAirHeadroom;
    float amount = ic.bowCatch * k * (ev.rebow ? kRebowCatch : 1.f);
    if (def_->onsetDbPerOct != 0.f) {  // above a register (InstrumentDef::onsetDbPerOct)
      const float oct = std::log2(std::max(target_[s].noteHz, 20.f) / 440.f) + (69.f - def_->onsetPitchRef) / 12.f;
      if (oct > 0.f) amount *= std::pow(10.f, def_->onsetDbPerOct * oct / 20.f);
    }
    const float fadeEnd = ev.art == kSpiccato || ev.art == kSautille ? kShortCatch : 0.f;
    const float hz = target_[s].noteHz;
    const int midi = static_cast<int>(std::lround(69.f + 12.f * std::log2(std::max(hz, 20.f) / 440.f)));
    onsets_.trigger(*def_->onsets, midi, hz, ev.vel, ev.down, cap, !ev.rebow, amount, fadeEnd);
  }

  // The string a double-stopped string s tunes to: another bowed string with a
  // recent steady period (within ~50 ms), open if there is one, else lower.
  // -1: none, or s leads.
  int leaderFor(int s) const {
    int best = -1;
    for (int p = 0; p < 4; ++p) {
      if (p == s || target_[p].force <= 0.f || target_[p].touchQ > 0.f) continue;
      if (perAge_[p] > static_cast<int>(0.05f * fs_) || lastPer_[p] <= 0.f) continue;
      const bool pOpen = !target_[p].stopped, sOpen = !target_[s].stopped;
      // An open string leads a stopped one; otherwise (both open, both
      // stopped) the lower leads. A stopped string never leads an open one.
      const bool leads = (pOpen && !sOpen) || (pOpen == sOpen && target_[p].hz < target_[s].hz);
      if (!leads) continue;
      if (best < 0 || (pOpen && target_[best].stopped) || target_[p].hz < target_[best].hz) best = p;
    }
    return best;
  }

  // Two open strings bowed together: the upper one settles pure to the lower
  // (as if the pegs had been tuned by bowing the fifths, which is how players
  // tune). Each string flattens less in a double stop (less force each), so
  // the single-string open allowance left open fifths 1.4-5 cents wide:
  // a steady 0.3-1.3 Hz beat.
  bool openPair(int s) const {
    if (target_[s].stopped || target_[s].force <= 0.f) return false;
    const int p = leaderFor(s);
    return p >= 0 && !target_[p].stopped;
  }

  void onPeriod(int s, float period, const InstrumentControls& ic) {
    // Every bowed string's steady period, open ones too (they lead double
    // stops: leaderFor).
    if (target_[s].force > 0.f && target_[s].touchQ <= 0.f) {
      const float e0 = period * wantHz_[s] / fs_;
      if (e0 > 0.96f && e0 < 1.04f) lastPer_[s] = period, perAge_[s] = 0;
    }
    if ((!target_[s].stopped && !openPair(s)) || ic.intonation <= 0.f || target_[s].force <= 0.f) return;
    // A touched (harmonic) string slips k times per fundamental period: the
    // player tunes an artificial harmonic by ear the same way.
    const float k = target_[s].touchQ > 0.f ? std::round(1.f / target_[s].touchQ) : 1.f;
    float want = fs_ / (wantHz_[s] * k);
    float err = period / want;
    if (err < 0.96f || err > 1.04f) return;  // not steady one-slip-per-period motion
    if (k == 1.f) {
      // A double stop is tuned by ear: the finger tunes to the other
      // string's actual pitch at the interval the player means (the targets'
      // ratio: pure by Intonation Style), as a player listens for the beat
      // to stop. The leader: an open string (it can't move), else the lower
      // note; it keeps its own target (player doc §3.2) [T].
      // (In a retuned scale each finger keeps to the scale's own pitch instead.)
      const int p = target_[s].exact ? -1 : leaderFor(s);
      if (p >= 0) {
        // The interval the player means, toward pure: a sustained double stop
        // is tuned until it stops beating (Style 0.5 and up: pure; 0: as
        // the targets, equal temperament).
        // (Each finger's own drift, Pitch Wander, stays on top: the ear aims
        // at pure but doesn't hold the interval still; held still, the
        // partials the notes share froze into a comb.)
        const float cents = 1200.f * std::log2(target_[s].noteHz / target_[p].noteHz)
                            - target_[s].wanderCents + target_[p].wanderCents;
        const int semis = static_cast<int>(std::lround(cents / 100.f));
        const float pure = 100.f * static_cast<float>(semis) + Performer::justCents(semis);
        const float aim = cents + std::clamp(ic.intonStyle / 0.5f, 0.f, 1.f) * (pure - cents)
                          + target_[s].wanderCents - target_[p].wanderCents;
        const float w = lastPer_[p] * std::pow(2.f, -aim / 1200.f) * (target_[p].hz / target_[p].noteHz)
                        / (target_[s].hz / target_[s].noteHz);
        const float e2 = period / w;
        if (e2 > 0.97f && e2 < 1.03f) want = w, err = e2;
      }
    }
    // Flat (long period) -> raise the finger pitch. ~60 periods to settle.
    // An open pair settles ten times slower (~1 s): pegs are set, not
    // played, so the bow's own drift on each string still moves the
    // fifth (tracked as fast as a finger, it froze the shared partials).
    const float gain = target_[s].stopped ? 0.016f : 0.0016f;
    corr_[s] += ic.intonation * gain * 1200.f * std::log2(err);
    corr_[s] = std::clamp(corr_[s], -60.f, 60.f);
  }

  const InstrumentDef* def_ = nullptr;
  std::unique_ptr<StringMemory> own_;
  StringMemory* mem_ = nullptr;  // where the strings live: own_, or lent (lendMemory)
  BowedString str_[4], vert_[4];  // vert_: the vertical polarisation (pizzicato)
  // String Colour: each string's force through its own peaking filters before
  // they are summed for the output (the bridge hears them plain), only the
  // bands with a correction (InstrumentDef::stringColourDb) [fitted].
  // The four strings side by side: slot k of every string is one Peak4 (a lane
  // per string; a string with fewer bands passes through the rest).
  struct Peak4 {
    float b0[4] = {1, 1, 1, 1}, b1[4]{}, b2[4]{}, a1[4]{}, a2[4]{}, s1[4]{}, s2[4]{};
    F4 process(F4 x) {
      const F4 y = F4::load(b0) * x + F4::load(s1);
      (F4::load(b1) * x - F4::load(a1) * y + F4::load(s2)).store(s1);
      (F4::load(b2) * x - F4::load(a2) * y).store(s2);
      return y;
    }
    void pass(int s) {  // string s straight through, at rest
      b0[s] = 1.f;
      b1[s] = b2[s] = a1[s] = a2[s] = s1[s] = s2[s] = 0.f;
    }
  };
  static constexpr float kColourHz[7] = {125.f, 250.f, 500.f, 1000.f, 2000.f, 4000.f, 8000.f};
  Peak4 colour_[7];
  int colourN_ = 0;  // slots in use: the most bands any string has
  bool colourOn_ = false;
  float colourAmt_ = -1.f;
  void setColour(float amt) {
    const bool was = colourOn_;
    colourAmt_ = amt;
    colourN_ = 0;
    for (int s = 0; s < 4; ++s) {
      int n = 0;
      for (int b = 0; b < 7; ++b) {
        const double db = amt * def_->stringColourDb[s][b];
        if (db == 0.0 || kColourHz[b] > 0.45f * fs_) continue;
        // RBJ peaking, an octave wide (Q 1.41); keep the state if the band stays
        Peak4& p = colour_[n++];
        const double A = std::pow(10.0, db / 40.0), w = 2 * 3.141592653589793 * kColourHz[b] / fs_;
        const double al = std::sin(w) / (2 * 1.41), a0 = 1 + al / A;
        p.b0[s] = static_cast<float>((1 + al * A) / a0);
        p.b1[s] = static_cast<float>(-2 * std::cos(w) / a0);
        p.b2[s] = static_cast<float>((1 - al * A) / a0);
        p.a1[s] = p.b1[s];
        p.a2[s] = static_cast<float>((1 - al / A) / a0);
      }
      for (int k = n; k < 7; ++k) colour_[k].pass(s);
      colourN_ = std::max(colourN_, n);
    }
    colourOn_ = colourN_ > 0;
    if (!was) resetColour();  // switching on: from rest
  }
  void resetColour() {
    for (Peak4& p : colour_)
      for (int s = 0; s < 4; ++s) p.s1[s] = p.s2[s] = 0.f;
  }
  // The output's force: each string's own (Fs, before the level weights) coloured.
  float coloured(const float* Fs) {
    F4 x = F4::load(Fs);
    for (int k = 0; k < colourN_; ++k) x = colour_[k].process(x);
    float sum = 0.f;
    for (int s = 0; s < 4; ++s) sum += (lvlOn_ ? lvl_[s] : 1.f) * x[s];
    return sum;
  }
  float pluckV_[4]{};
  bool vertAsleep() const {
    for (int s = 0; s < 4; ++s)
      if (!vert_[s].asleep() || pluckV_[s] != 0.f) return false;
    return true;
  }
  Performer perf_;
  OnsetPlayer onsets_;
  int onsetSeen_ = 0;
  float level2_ = 0.f, levelA_ = 0.f;  // the note's envelope (squared), its one-pole
  BowNoise bowNoise_;
  float noiseLevel2_ = 0.f, noiseLevelA_ = 0.f;  // the note's level for the bow noise (~20 ms)
  uint32_t rngN_ = 0x2545f491u;                  // the bow noise's own generator
  int slipSteps_ = 0;                            // internal steps this host sample with a bowed string slipping
  Decimator dec_;
  Bridge bridge_;
  bool active_[4]{};
  float uPrev_ = 0.f;
  BandPass windBp_[4];
  float pluck_[4]{};
  float tap_[4]{};  // finger taps (m/s at the finger), per host sample
  float windAmp_[4]{};
  StringTarget target_[4];
  float host_ = 48000.f, fs_ = 96000.f;
  bool sympathy_ = true;
  int os_ = 2, tick_ = 0;
  bool half_ = false, wantHalf_ = false;  // String Rate: as the strings run, as asked
  int swap_ = -1;                          // host samples into the fade before they change; -1: none
  static constexpr float kSwapFade = 0.01f;  // s
  int swapLen() const { return std::max(1, static_cast<int>(kSwapFade * host_)); }
  bool skipped_ = false;   // the last tick's stringTick waits (asleep)
  bool settled_ = false;   // a full tick has run since the strings were last put to rest
  float corr_[4]{}, wantHz_[4]{440, 440, 440, 440};
  int landSeen_[4]{};
  int sinceSlip_[4]{};
  // Each string's last steady period (samples), and how many samples ago:
  // a double stop's follower tunes to it (onPeriod).
  float lastPer_[4]{};
  int perAge_[4]{1 << 30, 1 << 30, 1 << 30, 1 << 30};
  bool prevSlip_[4]{};
  float dcX_ = 0.f, dcY_ = 0.f, dcR_ = 0.999f;
  bool levelLaw_ = false;              // def_->levelLaw(), set in setDef
  float lvl_[4]{1.f, 1.f, 1.f, 1.f};   // the level law's gains now
  bool lvlPizz_ = false;               // plucking when the gains were last snapped
  bool lvlOn_ = false;                 // the level law scales the output now
  float levelWant(int s) const {
    if (perf_.pizzicato()) return 1.f;
    return std::pow(10.f, (def_->levelTrimDb[s] + def_->levelDbPerDyn[s] * (perf_.dynamic() - 0.75f)) / 20.f);
  }
  uint32_t rng_ = 0x9e3779b9u;
};

}  // namespace sm
