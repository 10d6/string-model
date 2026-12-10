// String Paths: each string reaches the two ears a little differently.
//
// A partial's way from the strings to each mic depends on which string plays
// it: in the Good-sounds cello (close and side mics of one performance),
// partials at the same frequency from different strings differ in their
// mic-to-mic phase by ~0.3 rad more than partials from the same string
// (median, 400-3200 Hz; tools/string_paths.py, docs/MODEL.md "String
// paths"). With one bridge force through one body every string reaches each
// ear the same way, and a double stop's shared partial cancels at the same
// moment in both: a phaser. A second body pass for the strings' differences
// would double the radiation's cost; this is a small stand-in: the
// differences (Instrument::pathForce) through the body's average colour (a
// few peaking filters fitted to the radiation's smoothed response at
// prepare) and two different phase scramblers, one per ear, added to the
// direct sound. Plain C++, real-time safe after prepare.
#pragma once

#include <cmath>

#include "Radiation.h"

namespace sm {

class StringPaths {
 public:
  void prepare(float fs, const Radiation& rad) {
    fs_ = fs;
    // The radiation's response (both ears' power), smoothed over an octave.
    constexpr int kGrid = 120;
    double gf[kGrid], raw[kGrid], tgt[kGrid];
    for (int i = 0; i < kGrid; ++i) {
      gf[i] = 80.0 * std::pow(2.0, 7.0 * i / (kGrid - 1));  // 80 Hz .. 10 kHz
      const double l = rad.responseDb(static_cast<float>(gf[i]), 0), r = rad.responseDb(static_cast<float>(gf[i]), 1);
      raw[i] = 0.5 * (std::pow(10.0, l / 10.0) + std::pow(10.0, r / 10.0));
    }
    for (int i = 0; i < kGrid; ++i) {
      double s = 0;
      int n = 0;
      for (int j = 0; j < kGrid; ++j)
        if (std::fabs(std::log2(gf[j] / gf[i])) <= 0.5) s += raw[j], ++n;
      tgt[i] = 10.0 * std::log10(s / n + 1e-30);
    }
    // Peaking filters an octave apart, fitted by a few rounds of correction.
    double gain[kEq] = {0}, g0 = 0;
    for (int it = 0; it < 30; ++it) {
      for (int k = 0; k < kEq; ++k) eq_[k].peak(kEqHz[k], 1.2f, static_cast<float>(gain[k]), fs);
      double err[kEq] = {0}, mean = 0;
      for (int k = 0; k < kEq; ++k) {
        const double f = kEqHz[k];
        int best = 0;
        for (int i = 1; i < kGrid; ++i)
          if (std::fabs(std::log(gf[i] / f)) < std::fabs(std::log(gf[best] / f))) best = i;
        err[k] = tgt[best] - (g0 + eqDb(f));
        mean += err[k] / kEq;
      }
      g0 += mean;
      for (int k = 0; k < kEq; ++k) gain[k] += 0.6 * (err[k] - mean);
    }
    for (int k = 0; k < kEq; ++k) eq_[k].peak(kEqHz[k], 1.2f, static_cast<float>(gain[k]), fs);
    level_ = static_cast<float>(std::pow(10.0, g0 / 20.0));
    // Only where the recordings show it (400-3200 Hz): out of 350-4500 Hz
    // the colour's fit is loose and nothing was measured.
    hp_.pass(350.f, fs, true);
    hp2_.pass(350.f, fs, true);
    lp_.pass(4500.f, fs, false);
    for (int k = 0; k < kAp; ++k) {
      apL_[k].allpass(kApL[k], 0.8f, fs);
      apR_[k].allpass(kApR[k], 0.8f, fs);
    }
    reset();
  }
  void reset() {
    for (auto& b : eq_) b.s1 = b.s2 = 0.f;
    hp_.s1 = hp_.s2 = hp2_.s1 = hp2_.s2 = lp_.s1 = lp_.s2 = 0.f;
    for (auto& b : apL_) b.s1 = b.s2 = 0.f;
    for (auto& b : apR_) b.s1 = b.s2 = 0.f;
  }
  // q: the strings' weighted differences (bridge force units, after the
  // output's gains); adds to the direct pair (gain: the radiation's
  // distance gain).
  void process(float q, float gain, float& l, float& r) {
    q *= level_ * gain;
    for (auto& b : eq_) q = b.process(q);
    q = lp_.process(hp2_.process(hp_.process(q)));
    float a = q, c = q;
    for (auto& b : apL_) a = b.process(a);
    for (auto& b : apR_) c = b.process(c);
    l += a;
    r += c;
  }

 private:
  struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, s1 = 0, s2 = 0;
    float process(float x) {
      const float y = b0 * x + s1;
      s1 = b1 * x - a1 * y + s2;
      s2 = b2 * x - a2 * y;
      return y;
    }
    void peak(float hz, float q, float db, float fs) {  // RBJ peaking
      const double A = std::pow(10.0, db / 40.0), w = 2 * 3.141592653589793 * hz / fs, al = std::sin(w) / (2 * q);
      const double a0 = 1 + al / A;
      b0 = static_cast<float>((1 + al * A) / a0);
      b1 = static_cast<float>(-2 * std::cos(w) / a0);
      b2 = static_cast<float>((1 - al * A) / a0);
      a1 = b1;
      a2 = static_cast<float>((1 - al / A) / a0);
    }
    void pass(float hz, float fs, bool high) {  // RBJ high/low pass, Q 0.707
      const double w = 2 * 3.141592653589793 * hz / fs, al = std::sin(w) / std::sqrt(2.0), c = std::cos(w), a0 = 1 + al;
      b0 = static_cast<float>((high ? (1 + c) : (1 - c)) / 2 / a0);
      b1 = static_cast<float>((high ? -(1 + c) : (1 - c)) / a0);
      b2 = b0;
      a1 = static_cast<float>(-2 * c / a0);
      a2 = static_cast<float>((1 - al) / a0);
    }
    void allpass(float hz, float q, float fs) {
      const double w = 2 * 3.141592653589793 * hz / fs, al = std::sin(w) / (2 * q), a0 = 1 + al;
      b0 = static_cast<float>((1 - al) / a0);
      b1 = static_cast<float>(-2 * std::cos(w) / a0);
      b2 = 1.f;
      a1 = b1;
      a2 = b0;
    }
    double db(double hz, double fs) const {
      const double w = 2 * 3.141592653589793 * hz / fs;
      const double c1 = std::cos(w), s1 = std::sin(w), c2 = std::cos(2 * w), s2 = std::sin(2 * w);
      const double nr = b0 + b1 * c1 + b2 * c2, ni = -(b1 * s1 + b2 * s2);
      const double dr = 1 + a1 * c1 + a2 * c2, di = -(a1 * s1 + a2 * s2);
      return 10 * std::log10((nr * nr + ni * ni) / (dr * dr + di * di));
    }
  };
  double eqDb(double hz) const {
    double s = 0;
    for (const auto& b : eq_) s += b.db(hz, fs_);
    return s;
  }
  static constexpr int kEq = 5, kAp = 5;
  static constexpr float kEqHz[kEq] = {250.f, 500.f, 1000.f, 2000.f, 4000.f};
  // Different scramblers per ear [T]: interleaved, so the ears' phases differ
  // at every frequency.
  static constexpr float kApL[kAp] = {330.f, 760.f, 1700.f, 3600.f, 7400.f};
  static constexpr float kApR[kAp] = {500.f, 1150.f, 2500.f, 5200.f, 9500.f};
  Biquad eq_[kEq], apL_[kAp], apR_[kAp], hp_, hp2_, lp_;
  float fs_ = 48000.f, level_ = 1.f;
};

}  // namespace sm
