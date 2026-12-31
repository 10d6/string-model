// Fractional delay line for the waveguide strings.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "Simd.h"

// The strings read their delay lines six times a step: inlined, the reads
// share their index arithmetic with the step around them.
#if defined(__GNUC__) || defined(__clang__)
#define SM_INLINE inline __attribute__((always_inline))
#elif defined(_MSC_VER)
#define SM_INLINE __forceinline
#else
#define SM_INLINE inline
#endif

namespace sm {

// A power-of-two ring buffer read with 4-point Lagrange (cubic) interpolation.
// Convention: read(d) returns the sample written d samples ago (d = 1 is the
// last write). Read a line before writing it in the same sample; d >= 2.
class Delay {
 public:
  Delay() = default;
  Delay(const Delay&) = delete;  // (it points into its memory)
  Delay& operator=(const Delay&) = delete;
  // The buffer a line of maxSamples needs, samples.
  static int sizeFor(int maxSamples) {
    int n = 8;
    while (n < maxSamples + 8) n <<= 1;
    return n;
  }
  // In memory lent to it: `slot` samples from mem, at least sizeFor(maxSamples).
  // The whole slot is cleared, so whoever takes it over finds it at rest.
  void prepare(int maxSamples, float* mem, int slot) {
    buf_ = mem;
    std::fill(mem, mem + slot, 0.f);
    mask_ = sizeFor(maxSamples) - 1;
    w_ = 0;
  }
  // Moved to other memory, all zeros; the line must be at rest too (cleared).
  void moveTo(float* mem) { buf_ = mem; }
  void clear() {
    for (int i = 0; i <= mask_; ++i) buf_[i] = 0.f;
  }
  void write(float x) {
    w_ = (w_ + 1) & mask_;
    buf_[static_cast<std::size_t>(w_)] = x;
  }
  SM_INLINE float read(float d) const {
    // d >= 2, so truncating is floor (and the same bits), without the
    // library call std::floor costs on x86 builds without SSE4.1.
    const int i = static_cast<int>(d);
    const float t = d - static_cast<float>(i);
    // Points at delays i-1, i, i+1, i+2; t in [0,1) between i and i+1.
    const float ym1 = at(i - 1), y0 = at(i), y1 = at(i + 1), y2 = at(i + 2);
    // Lagrange 3rd order with nodes -1, 0, 1, 2.
    const float c0 = y0;
    const float c1 = y1 - ym1 * (1.f / 3.f) - y0 * 0.5f - y2 * (1.f / 6.f);
    const float c2 = 0.5f * (ym1 + y1) - y0;
    const float c3 = (1.f / 6.f) * (y2 - ym1) + 0.5f * (y0 - y1);
    return ((c3 * t + c2) * t + c1) * t + c0;
  }
  // Two lines read at the same delay d >= 1, for strings at half rate
  // (docs/MODEL.md "Lighter strings"): 6-point Lagrange (nodes i - 2 .. i + 3),
  // whose loss at 48 kHz is about the 4-point's at 96 kHz. Shorter than 3
  // samples: read() with its 4 points, and under 2 the 3 points 1, 2, 3 (the
  // 4-point formula stretched to there gains up to 0.6 dB in the treble, and
  // the shortest strings ran away).
  static void weights6(float u, float w[8]) {
    const float a = u + 2.f, b = u + 1.f, c = u - 1.f, d = u - 2.f, e = u - 3.f;
    const float ab = a * b, de = d * e, uc = u * c;
    // (oldest first: nodes 3 .. -2, after two unused taps)
    w[0] = w[1] = 0.f;
    w[2] = ab * uc * d * (1.f / 120.f);
    w[3] = -ab * uc * e * (1.f / 24.f);
    w[4] = ab * u * de * (1.f / 12.f);
    w[5] = -ab * c * de * (1.f / 12.f);
    w[6] = a * uc * de * (1.f / 24.f);
    w[7] = -b * uc * de * (1.f / 120.f);
  }
  static void weights3(float t, float w[3]) {  // at 2 + t, t in [-1, 0): the samples 1, 2, 3 ago
    w[0] = 0.5f * t * (t - 1.f);
    w[1] = 1.f - t * t;
    w[2] = 0.5f * t * (t + 1.f);
  }
  static SM_INLINE void readPair(const Delay& x, const Delay& y, float d, float& rx, float& ry) {
    const int i = static_cast<int>(d);
    const float u = d - static_cast<float>(i);
    if (u == 0.f) {
      rx = x.at(i);
      ry = y.at(i);
    } else if (i >= 3) {
      float w[8];
      weights6(u, w);
      rx = x.fir8(i - 2, w);
      ry = y.fir8(i - 2, w);
    } else if (i == 2) {
      rx = x.read(d);
      ry = y.read(d);
    } else {
      float w[3];
      weights3(d - 2.f, w);
      rx = w[0] * x.at(1) + w[1] * x.at(2) + w[2] * x.at(3);
      ry = w[0] * y.at(1) + w[1] * y.at(2) + w[2] * y.at(3);
    }
  }
  // As fir12, with 8 and 16 taps (d .. d + 7, d .. d + 15).
  SM_INLINE float fir8(int d, const float* h) const {
    const int p = (w_ - d - 7 + 1) & mask_;
    float y = 0.f;
    if (p + 8 <= mask_ + 1) {
      const float* x = &buf_[static_cast<std::size_t>(p)];
      const F4 s = F4::load(h) * F4::load(x) + F4::load(h + 4) * F4::load(x + 4);
      return (s[0] + s[1]) + (s[2] + s[3]);
    }
    for (int k = 0; k < 8; ++k) y += h[k] * buf_[static_cast<std::size_t>((p + k) & mask_)];
    return y;
  }
  SM_INLINE float fir16(int d, const float* h) const { return fir8(d + 8, h) + fir8(d, h + 8); }
  // A 12-tap FIR on the samples at delays d .. d + 11 (d >= 1): sum of
  // h[k] * (the sample at delay d + 11 - k), oldest first, so the taps are
  // one run of memory (the open strings' merged chain, BowedString.h).
  SM_INLINE float fir12(int d, const float* h) const {
    const int p = (w_ - d - 11 + 1) & mask_;  // the oldest tap
    if (p + 12 <= mask_ + 1) {
      const float* x = &buf_[static_cast<std::size_t>(p)];
      const F4 s = F4::load(h) * F4::load(x) + F4::load(h + 4) * F4::load(x + 4) + F4::load(h + 8) * F4::load(x + 8);
      return (s[0] + s[1]) + (s[2] + s[3]);
    }
    float y = 0.f;
    for (int k = 0; k < 12; ++k) y += h[k] * buf_[static_cast<std::size_t>((p + k) & mask_)];
    return y;
  }
  // Integer delay d >= 1 (no interpolation).
  float tap(int d) const { return at(d); }
  // Overwrite the sample at integer delay d >= 1 (re-laying a string out).
  void set(int d, float v) { buf_[static_cast<std::size_t>((w_ - d + 1) & mask_)] = v; }
  int capacity() const { return mask_ - 4; }

 private:
  // d samples ago, with d counted so that d = 1 is the last write.
  float at(int d) const { return buf_[static_cast<std::size_t>((w_ - d + 1) & mask_)]; }
  float* buf_ = nullptr;
  int mask_ = -1, w_ = 0;
};

// One-pole low-pass y = (1-a) x + a y[-1], used as termination loss.
struct OnePoleLP {
  float a = 0.f, y = 0.f;
  void setCutoff(float hz, float fs) { a = std::exp(-2.f * 3.14159265f * hz / fs); }
  float process(float x) { return y = (1.f - a) * x + a * y; }
  // Phase delay in samples at frequency hz (for tuning the loop).
  float delayAt(float hz, float fs) const {
    const float w = 2.f * 3.14159265f * hz / fs;
    // H = (1-a)/(1 - a e^{-jw}); phase = -atan(a sin w / (1 - a cos w))
    const float ph = std::atan2(a * std::sin(w), 1.f - a * std::cos(w));
    return w > 0 ? ph / w : a / (1.f - a);
  }
  float gainAt(float hz, float fs) const {
    const float w = 2.f * 3.14159265f * hz / fs;
    return (1.f - a) / std::sqrt(1.f - 2.f * a * std::cos(w) + a * a);
  }
};

// First-order loss shelf for a string termination: per pass, gain gLow on the
// low partials and gHigh (< gLow) on the high ones, crossing over around
// fT. On a log scale the loss is ~ ln(1/gLow) + ln(gLow/gHigh) f^2/(f^2 + fT^2):
// Valette-Cuesta's damping (KB §2.3), rising like f^2 and saturating.
// Analog H(s) = gHigh (s + wz)/(s + wp), wp = wT sqrt(gHigh/gLow), wz = wT
// sqrt(gLow/gHigh); bilinear, pre-warped at fT. Minimum phase, stable.
struct LossShelf {
  float b0 = 1.f, b1 = 0.f, a1 = 0.f, x1 = 0.f, y = 0.f;
  void set(float gLow, float gHigh, float fT, float fs) {
    gHigh = std::min(gHigh, gLow);
    const float k = std::tan(3.14159265f * std::min(fT, 0.45f * fs) / fs);  // pre-warped wT / (2 fs)
    // (r >= 1e-6: on a very long period, a very lossy stop's gHigh underflows
    // to 0, and the zero k / r became infinite: NaN coefficients, the bass
    // under performer_fuzz. Ordinary strings never come near it.)
    const float r = std::max(std::sqrt(gHigh / gLow), 1e-6f);
    const float p = k * r, z = k / r;  // pole and zero, warped
    // H(z) = gHigh (1 + z - (1 - z) z^-1) / (1 + p - (1 - p) z^-1)
    const float n = 1.f / (1.f + p);
    b0 = gHigh * (1.f + z) * n;
    b1 = -gHigh * (1.f - z) * n;
    a1 = -(1.f - p) * n;
  }
  float process(float x) {
    y = b0 * x + b1 * x1 - a1 * y;
    x1 = x;
    return y;
  }
  void clear() { x1 = y = 0.f; }
  // Phase delay in samples at frequency hz (for tuning the loop).
  float delayAt(float hz, float fs) const {
    const float w = 2.f * 3.14159265f * hz / fs;
    if (w <= 0.f) return (b1 + b0 * 0.f) == 0.f ? 0.f : 0.f;
    // H = (b0 + b1 e^{-jw}) / (1 + a1 e^{-jw})
    const float nr = b0 + b1 * std::cos(w), ni = -b1 * std::sin(w);
    const float dr = 1.f + a1 * std::cos(w), di = -a1 * std::sin(w);
    const float ph = std::atan2(ni, nr) - std::atan2(di, dr);
    return -ph / w;
  }
  float gainAt(float hz, float fs) const {
    const float w = 2.f * 3.14159265f * hz / fs;
    const float nr = b0 + b1 * std::cos(w), ni = -b1 * std::sin(w);
    const float dr = 1.f + a1 * std::cos(w), di = -a1 * std::sin(w);
    return std::sqrt((nr * nr + ni * ni) / (dr * dr + di * di));
  }
};

}  // namespace sm
