// The held tone's bow noise (docs/MODEL.md "The cello": the held tone's
// noise), added to the bridge force with the recorded onsets.
//
// Measured against the Iowa arco and the bigcat cello (tools/bow_noise.py),
// the synth's held tone was 10-25 dB too clean between 125 Hz and 2 kHz: the
// friction's own noise (Rosin Noise, KB §7) comes out high, at 4-8 kHz, where
// it already matches. This adds the missing part: white noise in seven octave
// bands, each at a level per string and dynamic (data/CelloBowNoise.h) re the
// note's own bridge force, and only while the bow slips, as real bow noise
// comes in a burst at each slip (KB §7, Chafe; Demoucron, ref 93), and
// through a comb at the note's pitch, as the string between bow and bridge
// would shape it (throughString).
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>

namespace sm {

struct BowNoiseTable {
  const float* hz = nullptr;   // band centres
  const float* vel = nullptr;  // the three dynamics' velocities (0-127)
  const float* db = nullptr;   // [string][dynamic][band], dB re the bridge force's RMS
  int bands = 0;
};

class BowNoise {
 public:
  static constexpr int kMaxBands = 8;

  void prepare(float fs, const BowNoiseTable& t) {
    fs_ = fs;
    t_ = t;
    n_ = t.bands < kMaxBands ? t.bands : kMaxBands;
    for (int k = 0; k < n_; ++k) {
      // RBJ band-pass, 0 dB peak, an octave wide (Q = sqrt 2).
      const float f = std::fmin(t.hz[k], 0.45f * fs);
      const float w0 = 6.2831853f * f / fs, q = 1.41421356f;
      const float al = std::sin(w0) / (2.f * q), a0 = 1.f + al;
      bp_[k].b0 = al / a0;
      bp_[k].b2 = -al / a0;
      bp_[k].a1 = -2.f * std::cos(w0) / a0;
      bp_[k].a2 = (1.f - al) / a0;
      // Unit-variance noise into it gives sigma^2 * NBW / (fs / 2), NBW its
      // noise bandwidth (pi/2) f/Q: this turns a band's power ratio into an
      // amplitude.
      const float nbw = 1.5707963f * f / q;
      norm_[k] = std::sqrt(0.5f * fs / nbw);
    }
    gateA_ = 1.f - std::exp(-1.f / (0.0002f * fs));  // 0.2 ms: a slip's burst, not a click
    comb_.assign(static_cast<size_t>(fs / kMinHz) + 4, 0.f);
    combNorm_ = std::sqrt(1.f - kComb * kComb);
    reset();
  }
  void reset() {
    for (auto& b : bp_) b.s1 = b.s2 = 0.f;
    gate_ = 0.f;
    for (auto& c : comb_) c = 0.f;
    w_ = 0;
  }

  // Per control tick: the lead string's sounding pitch (Hz).
  void setPitch(float hz) { per_ = std::fmin(fs_ / std::fmax(hz, kMinHz), static_cast<float>(comb_.size() - 3)); }

  // Per control tick: the lead string (0-3) and its stroke's velocity (0-1);
  // `amount` (Bow Noise) and the instrument's trim (dB).
  void setTarget(int string, float vel, float amount, float trimDb) {
    if (!t_.db) return;
    const float v = vel * 127.f;
    int lo = 0;
    float u = 0.f;
    if (v <= t_.vel[0]) {
      lo = 0;
      u = 0.f;
    } else if (v >= t_.vel[2]) {
      lo = 1;
      u = 1.f;
    } else {
      lo = v < t_.vel[1] ? 0 : 1;
      u = (v - t_.vel[lo]) / (t_.vel[lo + 1] - t_.vel[lo]);
    }
    const float* a = t_.db + (string * 3 + lo) * t_.bands;
    const float* b = a + t_.bands;
    for (int k = 0; k < n_; ++k) {
      const float d = a[k] + (b[k] - a[k]) * u + trimDb;
      gain_[k] = amount * std::pow(10.f, d / 20.f) * norm_[k];
    }
  }

  // One host sample: `level` the note's bridge force (N RMS, before this),
  // `slip` the share of this sample's internal steps a bowed string slipped
  // (0..1), `white` uniform in [-1, 1).
  float process(float level, float slip, float white) {
    gate_ += (slip - gate_) * gateA_;
    if (level <= 0.f || gate_ < 1e-4f) {
      for (int k = 0; k < n_; ++k) bp_[k].process(0.f);
      return throughString(0.f);
    }
    const float x = white * 1.7320508f;  // unit variance
    float y = 0.f;
    for (int k = 0; k < n_; ++k) y += gain_[k] * bp_[k].process(x);
    return throughString(y * level * gate_);
  }

 private:
  static constexpr float kMinHz = 20.f;
  // The string between the bow and the bridge. Real bow noise starts at the
  // contact point and reaches the bridge through the string, so it rings at
  // the note's harmonics and is heard as the note's grain (KB methods §3.3:
  // noise inside the friction law "is shaped by the string and body for
  // free"). Added straight to the bridge force, it excited only the body,
  // and was heard as a separate breathy noise. A feedback comb at the
  // sounding period, power-normalised so the bands keep their fitted level.
  // Gain 0.85, chosen by ear over 0.5 and 0.7 (the owner) [T]: the noise
  // on the harmonics sits ~15 dB over the noise between them (0 dB unfiltered).
  // The recordings measure less pitched (the skirts 0.12-0.3 f0 off each
  // harmonic, re the valleys halfway: bigcat 3-5 dB, Iowa cello 5-6, Iowa
  // violas 2-5; 0.5 matched that), but their own hiss fills the valleys.
  static constexpr float kComb = 0.85f;
  float throughString(float x) {
    const int n = static_cast<int>(comb_.size());
    float r = static_cast<float>(w_) - per_;
    if (r < 0.f) r += static_cast<float>(n);
    // A hair under 0 (within float rounding of n) wraps to exactly n: that is
    // index 0, not one past the end (the read went past the buffer, so a
    // render now and then took a value from the next block in memory).
    if (r >= static_cast<float>(n)) r -= static_cast<float>(n);
    const int i0 = static_cast<int>(r);
    const float fr = r - static_cast<float>(i0);
    const int i1 = i0 + 1 < n ? i0 + 1 : 0;
    const float d = comb_[i0] + fr * (comb_[i1] - comb_[i0]);
    const float y = x * combNorm_ + kComb * d;
    comb_[w_] = y;
    if (++w_ >= n) w_ = 0;
    return y;
  }
  std::vector<float> comb_;
  int w_ = 0;
  float per_ = 100.f, combNorm_ = 1.f;
  struct BP {
    float b0 = 0.f, b2 = 0.f, a1 = 0.f, a2 = 0.f, s1 = 0.f, s2 = 0.f;
    float process(float x) {
      const float y = b0 * x + s1;
      s1 = -a1 * y + s2;
      s2 = b2 * x - a2 * y;
      return y;
    }
  };
  BP bp_[kMaxBands];
  float norm_[kMaxBands]{}, gain_[kMaxBands]{};
  BowNoiseTable t_{};
  int n_ = 0;
  float fs_ = 48000.f, gate_ = 0.f, gateA_ = 0.f;
};

}  // namespace sm
