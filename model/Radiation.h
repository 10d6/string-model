// Synthetic radiation: bridge force -> sound at a microphone, in stereo
// (KB §5.3, §5.5, §12.3a).
//
// A bank of body modes, log-spaced from 180 Hz to 10 kHz (16 per octave to
// 1 kHz at Q 22, 48 per octave above at Q ~80 falling slowly; a little random
// jitter), each a peak-normalised band-pass driven by the total bridge force.
// Microphones share the modes and mix them with their own residues (KB
// §12.3a: shared poles, direction-specific residues):
//
//   - below ~600 Hz the body radiates as a monopole: the same residue in
//     every direction (KB §5.5, §12.1, §12.3a low band);
//   - above, each mode has a random radiation pattern on the sphere: real
//     spherical harmonics up to order ceil(k a) + 1 (a = the body's
//     effective radius: violin 0.2 m, cello 0.4 m), random
//     Gaussian coefficients, so it is smooth at 1 kHz and changes every few
//     degrees at 8 kHz; times the measured overall shape (the treble beams
//     front-up, weaker toward the floor; KB §12.1) [T]. Blended over
//     600-1200 Hz. Each pattern has unit mean power over the sphere.
//
// A spaced pair of omnis (1.5 m from the violin, `width` x kSpacing apart)
// hears the modes from slightly different directions, so neighbouring modes
// interfere differently in each ear: the response changes from semitone to
// semitone and differently left and right ("directional tone colour",
// Weinreich; KB §5.5). Vibrato then sweeps each partial through different
// peaks in each ear, the main "life" of string tone (KB §8). The mic's place
// (micAz, micEl) changes the colour the way placement does; its distance
// (micDist) narrows or widens the pair's view and sets the direct level
// (1/r re kRefDistance).
//
// The room is fed separately with the power response (KB §12.3e): the
// sphere-averaged |H|^2, i.e. each mode at its mean level with a random sign
// (two sign sets: a decorrelated stereo feed). It is smoother and darker
// than any one direction in front, by the directivity index.
//
// A player who sits behind the instrument (the cello: RadiationShape::backDb)
// shades the whole sound toward them from the mid band up: a high shelf on
// each mic's output, set by the mic's direction (the low modes' skirts carry
// much of the 0.5-1 kHz sound, so shading the modes alone barely darkened
// the rear). The room feed is not shaded: it is the power response.
//
// The residues are calibrated in prepare(), at the default mic place, so the
// smoothed power response there matches a target curve (for the violin, the CC0 library-mic response with
// the synth's own bridge-force spectrum taken out: data/violin/,
// tools/combine_target.py). Controls (bridge hill, mute, body resonance,
// width) rescale the residues; changes glide over a few ms.
#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <utility>
#include <cstdint>
#include <memory>
#include <vector>
#include "Simd.h"

namespace sm {

// The body's size and how it radiates, per instrument (InstrumentDef).
// The defaults are the violin's.
struct RadiationShape {
  float lowestHz = 180.f;    // the mode bank's first mode (below the lowest air mode)
  float monopoleHz = 600.f;  // below: one monopole residue; patterns blend in over the octave above (KB §12.3a)
  float radius = 0.2f;       // m, effective radius for the patterns' order (KB §12.3a: violin 0.2, cello 0.4)
  float beamEl = 0.61f;      // rad, the treble beam's elevation (violin: front-up, KB §12.1)
  float beamFromHz = 1000.f; // the beam fades in over the two octaves above (the cello's from ~500 Hz, KB §12.1)
  float calibFromHz = 160.f; // the calibration grid's lowest frequency
  float a0Hz = 280.f;        // Air Resonance's centre (the A0 air mode, KB §5.2/§5.4)
  float nasalHz = 1100.f;    // Nasality's centre (KB §5.8)
  // The player's shade on the treble (KB §12.3d): unit directions from the
  // instrument in the player's frame (x front, y the player's left, z up),
  // and the cones' half-angle cosines. Violin: the head and chin above and to
  // the player's right, the torso behind and below.
  float head[3] = {-0.25f, -0.68f, 0.69f};
  float headCos = 0.77f;
  float torso[3] = {-0.62f, -0.35f, -0.70f};
  float torsoCos = 0.64f;
  float torsoDb = 8.f;         // dB, the treble shade toward the torso [T]
  // A shade toward the player from the mid band up, over the whole sound
  // toward that direction (0 dB: none): a high shelf on each mic's output,
  // so the low modes' skirts are shaded too. The cellist sits behind the
  // cello: front-to-back over 10 dB near 400-500 Hz (KB §12.1, Meyer).
  float backDb = 0.f;          // dB at the centre of the cone, above the shelf
  float backHz = 350.f;        // the shelf's centre (half the shade in dB)
  float back[3] = {-1.f, 0.f, 0.f};
  float backCos = 0.f;         // the cone's edge (0: the whole rear half)
  // Share of each pattern's power that is the smooth envelope alone rather
  // than random lobes (0: all random). A body whose fine pattern varies less
  // from note to note (the cello's class, KB §12.1) has some.
  float smoothShare = 0.f;
};

// A radiation's calibration computed ahead of time (model/data/RadiationCalib.h,
// written by radiation_lab calib): each mode's amplitudes and the overall
// normalisation, exactly as calibrate() finds them at this sample rate. The
// browser prepares every instrument when audio starts, and calibrating is
// most of a radiation's start-up; prepare uses these when they match (the
// same rate and mode count) and calibrates otherwise. CI checks they are
// current (radiation_lab calib-check).
struct RadiationCalib {
  float fs;
  int count;
  const float* amp;
  const float* ampSmooth;
  float norm;
};

struct RadiationSettings {
  float hillHz = 2600.f;   // bridge hill centre; the target was measured at baseHillHz
  float mute = 0.f;        // 0..1: a practice/orchestral mute (hill down, highs cut)
  float resonance = 1.f;   // 0..1: low body peaks and dips (1 = as measured, 0 = smoothed)
  float width = 1.f;       // 0..1: stereo width of the high band
  // Body character (KB §5.8): offsets from the measured response, in dB.
  float a0 = 0.f;          // A0 air resonance (~280 Hz): the one measured quality correlate
  float nasal = 0.f;       // 0.8-1.5 kHz: the "nasal" region (factory violins: strong)
  float brilliance = 0.f;  // the bridge hill's level (2-3 kHz)
  float softness = 0.f;    // cut above ~4 kHz (negative: more air)
  float voice = 0.f;       // F1-F3 shift, fraction: +0.06 ~ Tai's Stradivari vs other old Italians
  // The mic pair's place, in the player's frame (degrees): azimuth 0 = in
  // front of the player, +90 = the player's left (where the scroll points),
  // 180 = behind; elevation 0 = level with the violin, 90 = straight above.
  float micAz = 0.f;
  float micEl = 30.f;
  float micDist = 1.5f;    // m, violin to the pair (far field: 0.4 m and up for now)
  bool operator==(const RadiationSettings& o) const {
    return hillHz == o.hillHz && mute == o.mute && resonance == o.resonance && width == o.width && a0 == o.a0 &&
           nasal == o.nasal && brilliance == o.brilliance && softness == o.softness && voice == o.voice &&
           micAz == o.micAz && micEl == o.micEl && micDist == o.micDist;
  }
  bool sameMic(const RadiationSettings& o) const {
    return width == o.width && micAz == o.micAz && micEl == o.micEl && micDist == o.micDist;
  }
};

class Radiation {
 public:
  // lowCutHz: below the instrument's lowest air mode it radiates very little
  // (violin: weak at the open G, KB §12.7): below the air mode the f-holes'
  // air and the plates move in antiphase and cancel, like a vented speaker
  // box. A sharp-cornered Chebyshev high-pass there (kLowCutOrder, 0.5 dB
  // ripple). The modes' band-pass skirts fall only 6 dB/oct below them, so
  // with a gentle cut the modes just above A0 leaked into the open-G region:
  // the G3 fundamental came out ~17 dB stronger than in the recordings.
  void prepare(float fs, const float* targetHz, const float* targetDb, int targetCount, uint32_t seed, float baseHillHz,
               float lowCutHz, const RadiationShape& shape = RadiationShape{}, const RadiationCalib* calib = nullptr) {
    fs_ = fs;
    shape_ = shape;
    lowCut_ = lowCutHz;
    setupLowCut();
    baseHill_ = baseHillHz;
    tHz_.assign(targetHz, targetHz + targetCount);
    tDb_.assign(targetDb, targetDb + targetCount);
    buildModes(seed);
    levelsValid_ = false;
    settings_ = RadiationSettings{};
    settings_.hillHz = baseHillHz;
    micGeometry(settings_);  // the calibration is at the default place
    snapShelves();
    if (calib && calib->fs == fs && calib->count == static_cast<int>(modes_.size())) {
      for (std::size_t k = 0; k < modes_.size(); ++k) {
        modes_[k].amp = calib->amp[k];
        modes_[k].ampSmooth = calib->ampSmooth[k];
      }
      gain_ = 1.f;
      norm_ = calib->norm;
    } else {
      calibrate();
    }
    applySettings(settings_, true);
    // The audio loop reads plain arrays (structure of arrays, padded to 4
    // with silent modes) so it vectorises.
    voiceNow_ = 0.f;
    const std::size_t n = (modes_.size() + 3) & ~std::size_t(3);
    for (auto* v : {&b0_, &a1_, &a2_, &s1_, &s2_, &rl_, &rr_, &ra_, &rb_, &tl_, &tr_, &ta_, &tb_}) v->assign(n, 0.f);
    for (std::size_t k = 0; k < modes_.size(); ++k) {
      b0_[k] = modes_[k].b0;
      a1_[k] = modes_[k].a1;
      a2_[k] = modes_[k].a2;
    }
    syncTargets();
    syncResidues();
    reset();
  }

  // The calibration's results (radiation_lab calib writes them out).
  float modeAmp(int k) const { return modes_[k].amp; }
  float modeAmpSmooth(int k) const { return modes_[k].ampSmooth; }
  float normalisation() const { return norm_; }

  void reset() {
    for (auto& m : modes_) m.s1 = m.s2 = 0.f;
    std::fill(s1_.begin(), s1_.end(), 0.f);
    std::fill(s2_.begin(), s2_.end(), 0.f);
    for (auto& h : hp_) h.s1 = h.s2 = 0.f;
    shelfL_.s1 = shelfL_.s2 = shelfR_.s1 = shelfR_.s2 = 0.f;
  }

  // Control rate: new settings (cheap; recomputes target residues on change)
  // and the residues' glide toward them.
  void control(const RadiationSettings& s) {
    if (!(s == settings_)) {
      if (!s.sameMic(settings_)) micPending_ = true;
      settings_ = s;
      applySettings(s, false);
      syncTargets();
    }
    // Moving the mic re-evaluates every mode's pattern (~80k multiply-adds):
    // at most every kMicEvery control ticks; the residues glide meanwhile.
    if (micPending_ && ++micTick_ >= kMicEvery) {
      micTick_ = 0;
      micPending_ = false;
      micGeometry(settings_);
      applySettings(settings_, false);
      syncTargets();
    }
    // The residues glide to their targets, in the audio loop's arrays (four
    // at a time where the compiler can); once a whole pass moves none (they sit
    // at the float they converge to), they rest until the targets move.
    if (gliding_) gliding_ = glide();
    directNow_ += (direct_ / directRef_ - directNow_) * kGlide;
    if (shape_.backDb != 0.f && (shelfNowL_ != shelfWantL_ || shelfNowR_ != shelfWantR_)) {
      shelfNowL_ += (shelfWantL_ - shelfNowL_) * kGlide;
      shelfNowR_ += (shelfWantR_ - shelfNowR_) * kGlide;
      if (std::fabs(shelfWantL_ - shelfNowL_) < 0.01f) shelfNowL_ = shelfWantL_;
      if (std::fabs(shelfWantR_ - shelfNowR_) < 0.01f) shelfNowR_ = shelfWantR_;
      setShelf(shelfL_, shelfNowL_);
      setShelf(shelfR_, shelfNowR_);
    }
    // Voice moves the modes themselves: glide, recomputing their filters.
    if (voiceNow_ != settings_.voice) {
      voiceNow_ += (settings_.voice - voiceNow_) * kGlide;
      if (std::fabs(settings_.voice - voiceNow_) < 1e-4f) voiceNow_ = settings_.voice;
      for (std::size_t k = 0; k < modes_.size(); ++k) {
        float b0, a1, a2;
        coefficients(modes_[k].hz * voiceScale(modes_[k].hz, voiceNow_), modes_[k].q, b0, a1, a2);
        b0_[k] = b0;
        a1_[k] = a1;
        a2_[k] = a2;
      }
    }
  }

  // The pair (direct sound, 1/r re the reference distance) and the room feed
  // (the power response, two decorrelated channels; the same at any place).
  void process(float f, float& l, float& r, float& roomA, float& roomB) {
    for (auto& h : hp_) f = h.process(f);
    // Four modes at a time (Simd.h); lane j sums modes j, j+4, j+8, ...
    F4 L = F4::zero(), R = F4::zero(), A = F4::zero(), B = F4::zero();
    const F4 fv = F4::splat(f);
    const std::size_t n = b0_.size();
    float* __restrict s1 = s1_.data();
    float* __restrict s2 = s2_.data();
    const float* __restrict b0 = b0_.data();
    const float* __restrict a1 = a1_.data();
    const float* __restrict a2 = a2_.data();
    const float* __restrict rl = rl_.data();
    const float* __restrict rr = rr_.data();
    const float* __restrict ra = ra_.data();
    const float* __restrict rb = rb_.data();
    for (std::size_t k = 0; k < n; k += 4) {
      const F4 b = F4::load(b0 + k);
      const F4 y = b * fv + F4::load(s1 + k);
      (-F4::load(a1 + k) * y + F4::load(s2 + k)).store(s1 + k);
      (-b * fv - F4::load(a2 + k) * y).store(s2 + k);
      L = L + F4::load(rl + k) * y;
      R = R + F4::load(rr + k) * y;
      A = A + F4::load(ra + k) * y;
      B = B + F4::load(rb + k) * y;
    }
    const float g = gain_ * directNow_;
    l = ((L[0] + L[1]) + (L[2] + L[3])) * g;
    r = ((R[0] + R[1]) + (R[2] + R[3])) * g;
    if (shape_.backDb != 0.f) {
      l = shelfL_.process(l);
      r = shelfR_.process(r);
    }
    roomA = ((A[0] + A[1]) + (A[2] + A[3])) * gain_;
    roomB = ((B[0] + B[1]) + (B[2] + B[3])) * gain_;
  }
  void process(float f, float& l, float& r) {
    float a, b;
    process(f, l, r, a, b);
  }
  // The direct sound's gain re the reference distance (1 there).
  float directGain() const { return directNow_; }

  int modeCount() const { return static_cast<int>(modes_.size()); }

  // Labs: move the mic (and settle every glide) at once.
  void setNow(const RadiationSettings& s) {
    settings_ = s;
    micGeometry(s);
    applySettings(s, true);
    micPending_ = false;
    directNow_ = direct_ / directRef_;
    snapShelves();
    syncTargets();
    syncResidues();
  }
  // Labs: the residue of mode k toward a unit direction (pattern only, no level).
  float patternAt(int k, const float d[3]) const {
    float y[kMaxOrder1 * kMaxOrder1];
    realSH(d, modes_[k].order, y);
    return pattern(modes_[k], d, y);
  }
  float modeHz(int k) const { return modes_[k].hz; }

  // Magnitude (dB) of one channel's current response at hz (0 left, 1 right,
  // 2 and 3 the room feed), without the distance gain.
  float responseDb(float hz, int ch) const {
    std::complex<double> sum = 0;
    for (std::size_t k = 0; k < modes_.size(); ++k) {
      Mode m = modes_[k];  // with the current (voice-shifted) filter
      m.b0 = b0_[k];
      m.a1 = a1_[k];
      m.a2 = a2_[k];
      const float res = ch == 0 ? rl_[k] : ch == 1 ? rr_[k] : ch == 2 ? ra_[k] : rb_[k];
      sum += static_cast<double>(res) * modeResponse(m, hz);
    }
    for (const auto& h : hp_) sum *= h.response(hz, fs_);
    if (shape_.backDb != 0.f && ch < 2) sum *= (ch == 0 ? shelfL_ : shelfR_).response(hz, fs_);
    return static_cast<float>(20.0 * std::log10(std::abs(sum) * gain_ + 1e-12));
  }
  // The calibration target (dB, peak 0) at hz.
  float targetDb(float hz) const { return target(hz); }

 private:
  // High-pass biquad sections.
  struct Biquad {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, s1 = 0, s2 = 0;
    float process(float x) {
      const float y = b0 * x + s1;
      s1 = b1 * x - a1 * y + s2;
      s2 = b2 * x - a2 * y;
      return y;
    }
    std::complex<double> response(float hz, float fs) const {
      const double w = 2 * 3.141592653589793 * hz / fs;
      const std::complex<double> z1 = std::polar(1.0, -w), z2 = z1 * z1;
      return (static_cast<double>(b0) + static_cast<double>(b1) * z1 + static_cast<double>(b2) * z2) /
             (1.0 + static_cast<double>(a1) * z1 + static_cast<double>(a2) * z2);
    }
  };
  // Chebyshev type I high-pass: the low-pass prototype's pole pairs, each
  // mapped to a high-pass section (natural frequency fc/|p|, Q |p|/-2Re p),
  // then the RBJ bilinear high-pass. Passband ripple peaks at +kLowCutRipple.
  void setupLowCut() {
    const double pi = 3.141592653589793, n = kLowCutSections * 2;
    const double eps = std::sqrt(std::pow(10.0, kLowCutRipple / 10.0) - 1.0);
    const double mu = std::asinh(1.0 / eps) / n;
    for (int i = 0; i < kLowCutSections; ++i) {
      const double th = pi * (2 * i + 1) / (2 * n);
      const double re = -std::sinh(mu) * std::sin(th), im = std::cosh(mu) * std::cos(th);
      const double mag = std::sqrt(re * re + im * im);
      const double f0 = std::min(lowCut_ / mag, 0.45 * fs_), q = mag / (-2 * re);
      const double w0 = 2 * pi * f0 / fs_, cw = std::cos(w0), al = std::sin(w0) / (2 * q);
      const double a0 = 1 + al;
      hp_[i].b0 = static_cast<float>((1 + cw) / 2 / a0);
      hp_[i].b1 = static_cast<float>(-(1 + cw) / a0);
      hp_[i].b2 = hp_[i].b0;
      hp_[i].a1 = static_cast<float>(-2 * cw / a0);
      hp_[i].a2 = static_cast<float>((1 - al) / a0);
    }
  }

  struct Mode {
    float hz, q;
    float b0 = 0, a1 = 0, a2 = 0, s1 = 0, s2 = 0;
    float amp = 1, ampSmooth = 1;      // calibrated level (as measured / smoothed low band)
    float gl = 1, gr = 1;              // per-channel residues toward the left / right mic
    float sa = 1, sb = 1;              // the room feed's random signs (two channels)
    float ta = 0, tb = 0, ra = 0, rb = 0;  // the room feed's residues: target, gliding
    int order = 0;                     // spherical-harmonic order of its pattern (0: monopole)
    std::size_t coef = 0;              // its coefficients in coef_
    float blend = 0.f;                 // 0 below 600 Hz (monopole) .. 1 above 1.2 kHz (pattern)
    float envNorm = 1.f;               // 1 / rms of the overall shape over the sphere
    float tl = 0, tr = 0, rl = 0, rr = 0;
    float an = 0;                      // its level x norm_ (applySettings, before the mics' patterns)
  };
  static constexpr float kGlide = 0.06f;
  static constexpr float kHighDensity = 48.f;
  static constexpr float kLowQ = 22.f, kHighQ = 80.f;  // per control tick (~5 ms at 48 kHz, 16-sample ticks)

  float target(float hz) const {
    const float lx = std::log(hz);
    if (hz <= tHz_.front()) return tDb_.front();
    if (hz >= tHz_.back()) return tDb_.back();
    const auto it = std::upper_bound(tHz_.begin(), tHz_.end(), hz);
    const std::size_t i = static_cast<std::size_t>(it - tHz_.begin());
    const float x0 = std::log(tHz_[i - 1]), x1 = std::log(tHz_[i]);
    const float t = (lx - x0) / (x1 - x0);
    return tDb_[i - 1] + t * (tDb_[i] - tDb_[i - 1]);
  }

  // Smoothed target (log-frequency Gaussian, sigma in octaves), in dB.
  float smoothTarget(float hz, float sigmaOct) const {
    double num = 0, den = 0;
    for (int j = -24; j <= 24; ++j) {
      const double o = j * sigmaOct / 8.0;
      const double w = std::exp(-0.5 * (o / sigmaOct) * (o / sigmaOct));
      num += w * std::pow(10.0, target(static_cast<float>(hz * std::pow(2.0, o))) / 10.0);
      den += w;
    }
    return static_cast<float>(10.0 * std::log10(num / den));
  }

  static std::complex<double> modeResponse(const Mode& m, float hz, double fs) {
    const double w = 2 * 3.141592653589793 * hz / fs;
    const std::complex<double> z1 = std::polar(1.0, -w), z2 = z1 * z1;
    return (static_cast<double>(m.b0) * (1.0 - z2)) / (1.0 + static_cast<double>(m.a1) * z1 + static_cast<double>(m.a2) * z2);
  }
  std::complex<double> modeResponse(const Mode& m, float hz) const { return modeResponse(m, hz, fs_); }

  // Peak-normalised band-pass (bilinear, prewarped).
  void coefficients(float hz, float q, float& b0, float& a1, float& a2) const {
    const double w = 2 * 3.141592653589793 * hz;
    const double K = w / std::tan(w / (2.0 * fs_));
    const double a = w / q, b = w * w;
    const double a0 = K * K + a * K + b;
    b0 = static_cast<float>(a * K / a0);
    a1 = static_cast<float>((2 * b - 2 * K * K) / a0);
    a2 = static_cast<float>((K * K - a * K + b) / a0);
  }

  // Voice: scale the formant region (F1-F3, below ~3 kHz) by 1 + v, fading to
  // no shift by 4.5 kHz so F4 and the top stay put (Tai et al.: F4 ~1%).
  static float voiceScale(float hz, float v) {
    const float t = hz <= 3000.f ? 1.f : (hz >= 4500.f ? 0.f : 0.5f * (1.f + std::cos(3.14159265f * (hz - 3000.f) / 1500.f)));
    return 1.f + v * t;
  }

  // A smooth bump in log frequency (1 at the centre).
  static float bump(float hz, float centre, float sigmaOct) {
    const float o = std::log2(hz / centre) / sigmaOct;
    return std::exp(-0.5f * o * o);
  }

  void buildModes(uint32_t seed) {
    modes_.clear();
    uint32_t r = seed;
    auto uni = [&r]() {
      r = r * 1664525u + 1013904223u;
      return static_cast<float>(r >> 8) * (1.f / 16777216.f);
    };
    auto gauss = [&]() {
      const float a = std::max(uni(), 1e-7f), b = uni();
      return std::sqrt(-2.f * std::log(a)) * std::cos(6.2831853f * b);
    };
    // 16 modes per octave up to 1 kHz, kHighDensity above; Q kLowQ below
    // 1 kHz, kHighQ above (falling slowly with frequency).
    float lhz = std::log2(shape_.lowestHz);
    for (;;) {
      const float base = std::pow(2.f, lhz);
      if (base > 10000.f || base > 0.42f * fs_) break;
      const float per = base < 1000.f ? 16.f : kHighDensity;
      lhz += 1.f / per;
      float hz = base;
      if (hz > 600.f) hz *= std::pow(2.f, (uni() - 0.5f) * 0.6f / per);  // jitter ±0.3 spacing
      Mode m;
      m.hz = hz;
      m.q = hz < 1000.f ? kLowQ : kHighQ * std::pow(1000.f / hz, 0.15f);
      // (Four draws kept from the earlier per-channel residues, so the modes'
      // frequencies, which use the same sequence, stay where they were.)
      uni();
      uni();
      gauss();
      gauss();
      // Radiation pattern: a monopole below 600 Hz, random spherical
      // harmonics above, blended over an octave (KB §12.3a).
      m.blend = std::clamp((std::log2(hz) - std::log2(shape_.monopoleHz)) / 1.f, 0.f, 1.f);
      if (m.blend > 0.f) {
        const float ka = 2.f * 3.14159265f * hz * shape_.radius / kSound;
        m.order = std::min(static_cast<int>(std::ceil(ka)) + 1, kMaxOrder1 - 1);
      }
      coefficients(hz, m.q, m.b0, m.a1, m.a2);
      modes_.push_back(m);
    }
    // Coefficients (own random stream), scaled to unit mean power over the
    // sphere: sum c^2 = 4 pi for orthonormal harmonics.
    std::vector<float> coef;
    uint32_t r2 = seed ^ 0x9e3779b9u;
    auto uni2 = [&r2]() {
      r2 = r2 * 1664525u + 1013904223u;
      return static_cast<float>(r2 >> 8) * (1.f / 16777216.f);
    };
    for (auto& m : modes_) {
      m.coef = coef.size();
      if (m.blend <= 0.f) continue;
      const int n = (m.order + 1) * (m.order + 1);
      double ss = 0;
      for (int i = 0; i < n; ++i) {
        const float a = std::max(uni2(), 1e-7f), b = uni2();
        const float g = std::sqrt(-2.f * std::log(a)) * std::cos(6.2831853f * b);
        coef.push_back(g);
        ss += static_cast<double>(g) * g;
      }
      const float k = static_cast<float>(std::sqrt(4.0 * 3.141592653589793 / ss));
      for (int i = 0; i < n; ++i) coef[m.coef + i] *= k;
    }
    coef.shrink_to_fit();
    coef_ = std::make_shared<const std::vector<float>>(std::move(coef));
    // The room feed's signs (above the monopole band; blended like the patterns).
    for (auto& m : modes_) {
      m.sa = uni2() < 0.5f ? -1.f : 1.f;
      m.sb = uni2() < 0.5f ? -1.f : 1.f;
    }
    // The overall shape's rms over the sphere, per mode (a 256-point
    // Fibonacci sphere), so each pattern keeps unit mean power.
    float fib[256][3];
    for (int i = 0; i < 256; ++i) fibonacci(i, 256, fib[i]);
    for (auto& m : modes_) {
      double p = 0;
      const EnvTerms et = envTerms(m.hz);
      for (int i = 0; i < 256; ++i) {
        const float* d = fib[i];
        const float g = envelope(et, d);
        p += static_cast<double>(g) * g;
      }
      m.envNorm = static_cast<float>(1.0 / std::sqrt(p / 256.0));
    }
    // The shade's rms over the sphere (its treble level), taken out.
    backLift_ = 0.f;
    if (shape_.backDb != 0.f) {
      double q = 0;
      for (int i = 0; i < 256; ++i) {
        float d[3];
        fibonacci(i, 256, d);
        q += std::pow(10.0, backShadeDb(d) / 10.0);
      }
      backLift_ = static_cast<float>(-10.0 * std::log10(q / 256.0));
    }
  }

  // Point i of n on a Fibonacci sphere (unit vector).
  static void fibonacci(int i, int n, float d[3]) {
    const float z = 1.f - (2.f * i + 1.f) / n;
    const float rho = std::sqrt(std::max(0.f, 1.f - z * z));
    const float phi = 2.39996323f * i;  // the golden angle
    d[0] = rho * std::cos(phi);
    d[1] = rho * std::sin(phi);
    d[2] = z;
  }

  // The measured overall shape (KB §12.1, Pätynen & Lokki): above ~1 kHz the
  // treble beams toward front-up (at 4-8 kHz only the front is within -3 dB),
  // and at 2-6.3 kHz the bottom elevations are considerably weaker. Gain
  // (linear) toward unit direction d in the player's frame (x front, y the
  // player's left, z up) [T: kBeamDb, kFloorDb, the axis].
  // The envelope's terms that depend only on the frequency (so a loop over
  // directions computes them once: the same arithmetic as envelope()).
  struct EnvTerms {
    float w, ce, se, wf, ws;
  };
  EnvTerms envTerms(float hz) const {
    EnvTerms t;
    t.w = std::clamp(std::log2(hz / shape_.beamFromHz) / 2.f, 0.f, 1.f);  // violin: 0 at 1 kHz .. 1 at 4 kHz+
    t.ce = std::cos(shape_.beamEl);
    t.se = std::sin(shape_.beamEl);
    t.wf = std::clamp(std::log2(hz / 1500.f) / 0.5f, 0.f, 1.f) * std::clamp(std::log2(9000.f / hz) / 0.5f, 0.f, 1.f);
    t.ws = std::clamp(std::log2(hz / 700.f) / 1.1f, 0.f, 1.f);
    return t;
  }
  float envelope(float hz, const float d[3]) const { return envelope(envTerms(hz), d); }
  float envelope(const EnvTerms& t, const float d[3]) const {
    const float w = t.w;
    const float ce = t.ce, se = t.se;
    const float cosg = d[0] * ce + d[2] * se;
    float db = w * kBeamDb * (cosg - 1.f);
    const float wf = t.wf;
    db -= wf * kFloorDb * std::max(0.f, -d[2]);
    // The player (KB §12.3d; directions per instrument, RadiationShape): the
    // violinist's head and chin above the violin and toward the player's
    // right, the torso behind and below, shade the treble in those
    // directions: up to kHeadDb / torsoDb above ~1.5 kHz, fading in from
    // 700 Hz, over cones of ~40 / ~50 degrees [T].
    const float ws = t.ws;
    auto cone = [&](const float* a, float halfCos) {
      const float c = d[0] * a[0] + d[1] * a[1] + d[2] * a[2];
      return std::clamp((c - halfCos) / (1.f - halfCos), 0.f, 1.f);
    };
    db -= ws * (kHeadDb * cone(shape_.head, shape_.headCos) + shape_.torsoDb * cone(shape_.torso, shape_.torsoCos));
    return std::pow(10.f, db / 20.f);
  }

  // The shade toward the player above the shelf (RadiationShape::back*), dB.
  float backShadeDb(const float d[3]) const {
    const float c = d[0] * shape_.back[0] + d[1] * shape_.back[1] + d[2] * shape_.back[2];
    return -shape_.backDb * std::clamp((c - shape_.backCos) / (1.f - shape_.backCos), 0.f, 1.f);
  }
  // The shelf's level toward d (dB): the shade, re its rms over the sphere,
  // so the treble's mean power over the sphere stays as calibrated.
  float shelfDb(const float d[3]) const { return backShadeDb(d) + backLift_; }
  // RBJ high shelf (S = 1) at the shape's backHz with gain db.
  Biquad shelf(float db) const {
    const double A = std::pow(10.0, db / 40.0), w0 = 2 * 3.141592653589793 * shape_.backHz / fs_;
    const double cw = std::cos(w0), al = std::sin(w0) / 2 * std::sqrt(2.0), sa = 2 * std::sqrt(A) * al;
    const double a0 = (A + 1) - (A - 1) * cw + sa;
    Biquad q;
    q.b0 = static_cast<float>(A * ((A + 1) + (A - 1) * cw + sa) / a0);
    q.b1 = static_cast<float>(-2 * A * ((A - 1) + (A + 1) * cw) / a0);
    q.b2 = static_cast<float>(A * ((A + 1) + (A - 1) * cw - sa) / a0);
    q.a1 = static_cast<float>(2 * ((A - 1) - (A + 1) * cw) / a0);
    q.a2 = static_cast<float>(((A + 1) - (A - 1) * cw - sa) / a0);
    return q;
  }
  // Set a channel's shelf to db, keeping its state.
  void setShelf(Biquad& q, float db) const {
    const Biquad n = shelf(db);
    q.b0 = n.b0, q.b1 = n.b1, q.b2 = n.b2, q.a1 = n.a1, q.a2 = n.a2;
  }

  // Real, orthonormal spherical harmonics up to order n at unit direction d:
  // y[l*l + l + m], m = -l..l (cos terms for m > 0, sin for m < 0).
  static void realSH(const float d[3], int n, float* y) {
    const double x = std::clamp(static_cast<double>(d[2]), -1.0, 1.0);
    const double st = std::sqrt(std::max(0.0, 1.0 - x * x));
    const double phi = std::atan2(static_cast<double>(d[1]), static_cast<double>(d[0]));
    const double pi = 3.141592653589793;
    double pmm = 1.0 / std::sqrt(4.0 * pi);  // normalised P_m^m
    for (int m = 0; m <= n; ++m) {
      if (m > 0) pmm *= std::sqrt((2.0 * m + 1.0) / (2.0 * m)) * st;
      const double cm = m == 0 ? 1.0 : std::sqrt(2.0) * std::cos(m * phi);
      const double sm = std::sqrt(2.0) * std::sin(m * phi);
      double p2 = 0.0, p1 = pmm;  // P_{l-2}^m, P_{l-1}^m
      for (int l = m; l <= n; ++l) {
        double p;
        if (l == m) {
          p = pmm;
        } else if (l == m + 1) {
          p = std::sqrt(2.0 * m + 3.0) * x * pmm;
        } else {
          const double a = std::sqrt((4.0 * l * l - 1.0) / (static_cast<double>(l) * l - static_cast<double>(m) * m));
          const double b = std::sqrt((static_cast<double>(l - 1) * (l - 1) - static_cast<double>(m) * m) /
                                     (4.0 * (l - 1) * (l - 1) - 1.0));
          p = a * (x * p1 - b * p2);
        }
        if (l > m) {
          p2 = p1;
          p1 = p;
        }
        y[l * l + l + m] = static_cast<float>(p * cm);
        if (m > 0) y[l * l + l - m] = static_cast<float>(p * sm);
      }
    }
  }

  // Mode m's residue toward d (y: its harmonics there, up to its order).
  float pattern(const Mode& m, const float d[3], const float* y) const {
    if (m.blend <= 0.f) return 1.f;
    const int n = (m.order + 1) * (m.order + 1);
    const float s = dot(coef_->data() + m.coef, y, n);
    if (shape_.smoothShare == 0.f) return (1.f - m.blend) + m.blend * s * envelope(m.hz, d) * m.envNorm;
    // Smooth share: the envelope alone carries part of the power (the
    // random part has unit mean power and averages to zero, so the shares'
    // powers add).
    const float a = std::sqrt(shape_.smoothShare), b = std::sqrt(1.f - shape_.smoothShare);
    return (1.f - m.blend) + m.blend * (a + b * s) * envelope(m.hz, d) * m.envNorm;
  }

  // The pair's directions from the violin, and every mode's residue toward
  // each. Omnis micDist from the violin at (micAz, micEl), spaced
  // width x kSpacing along the line across the mic's view (left = the
  // listener's left, looking at the player).
  void micGeometry(const RadiationSettings& s) {
    const float az = s.micAz * 3.14159265f / 180.f, el = std::clamp(s.micEl, -89.9f, 89.9f) * 3.14159265f / 180.f;
    const float c[3] = {std::cos(el) * std::cos(az), std::cos(el) * std::sin(az), std::sin(el)};
    // Left, seen from the mic looking at the player: up x (-horizontal view).
    const float lx = std::sin(az), ly = -std::cos(az);
    const float half = 0.5f * std::clamp(s.width, 0.f, 1.f) * kSpacing;
    const float dist = std::max(s.micDist, kMinDistance);
    float dl[3], dr[3];
    for (int i = 0; i < 3; ++i) {
      const float u = i == 0 ? lx : (i == 1 ? ly : 0.f);
      dl[i] = dist * c[i] + half * u;
      dr[i] = dist * c[i] - half * u;
    }
    // The direct sound's level: 1/r from the reference distance (each mic's
    // own distance, so a close pair is a little quieter than its centre).
    direct_ = kRefDistance / std::sqrt(dist * dist + half * half);
    directRef_ = kRefDistance / std::sqrt(kRefDistance * kRefDistance + 0.25f * kSpacing * kSpacing);
    for (float* v : {dl, dr}) {
      const float len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
      for (int i = 0; i < 3; ++i) v[i] /= len;
    }
    realSH(dl, kMaxOrder1 - 1, yL_);
    realSH(dr, kMaxOrder1 - 1, yR_);
    for (auto& m : modes_) {
      m.gl = pattern(m, dl, yL_);
      m.gr = pattern(m, dr, yR_);
    }
    if (shape_.backDb != 0.f) {
      shelfWantL_ = shelfDb(dl);
      shelfWantR_ = shelfDb(dr);
    }
  }
  // Move the shelves to their targets now (prepare, labs).
  void snapShelves() {
    if (shape_.backDb == 0.f) return;
    shelfNowL_ = shelfWantL_;
    shelfNowR_ = shelfWantR_;
    setShelf(shelfL_, shelfNowL_);
    setShelf(shelfR_, shelfNowR_);
  }

  // Fit the modes' common levels so the channels' mean power, smoothed,
  // follows the target: 1/12-octave detail below 1 kHz (the low body peaks
  // and dips), 1/3 octave above (where only the envelope is meaningful). A
  // second pass fits the smoothed low band (Body Resonance 0). Responses and
  // smoothing weights are computed once: this runs in prepare, which in the
  // browser is when audio starts.
  void calibrate() {
    std::vector<float> grid;
    for (float f = shape_.calibFromHz; f < std::min(12000.f, 0.45f * fs_); f *= std::pow(2.f, 1.f / 32.f)) grid.push_back(f);
    const std::size_t K = modes_.size(), G = grid.size();
    std::vector<std::complex<float>> H(K * G);
    std::vector<float> hpPow(G), wDetail(K * G), wSmooth(K * G), shL(G, 1.f), shR(G, 1.f);
    for (std::size_t g = 0; g < G; ++g) {
      double hp = 1;
      for (const auto& h : hp_) hp *= std::norm(h.response(grid[g], fs_));
      hpPow[g] = static_cast<float>(hp);
      if (shape_.backDb != 0.f) {
        shL[g] = static_cast<float>(std::norm(shelfL_.response(grid[g], fs_)));
        shR[g] = static_cast<float>(std::norm(shelfR_.response(grid[g], fs_)));
      }
    }
    std::vector<float> wantDetail(K), wantSmooth(K);
    for (std::size_t k = 0; k < K; ++k) {
      const Mode& m = modes_[k];
      const double sig = m.hz < 1000.f ? 1.0 / 12.0 : 1.0 / 3.0;
      double sd = 0, ss = 0;
      for (std::size_t g = 0; g < G; ++g) {
        H[k * G + g] = std::complex<float>(modeResponse(m, grid[g]));
        const double o = std::log2(grid[g] / m.hz);
        const double wd = std::exp(-0.5 * (o / sig) * (o / sig)), ws = std::exp(-0.5 * (o / 0.5) * (o / 0.5));
        wDetail[k * G + g] = static_cast<float>(wd);
        wSmooth[k * G + g] = static_cast<float>(ws);
        sd += wd;
        ss += ws;
      }
      for (std::size_t g = 0; g < G; ++g) {
        wDetail[k * G + g] /= static_cast<float>(sd);
        wSmooth[k * G + g] /= static_cast<float>(ss);
      }
      wantDetail[k] = smoothTarget(m.hz, static_cast<float>(sig));
      wantSmooth[k] = smoothTarget(m.hz, 0.5f);
    }
    for (auto& m : modes_) {
      m.amp = std::pow(10.f, target(m.hz) / 20.f);
      m.ampSmooth = std::pow(10.f, smoothTarget(m.hz, 0.5f) / 20.f);
    }
    // The responses again, frequency-major, so the sums over modes below read
    // memory in order (the same products in the same order as before: the
    // result is bit-identical, ~3x faster in the browser, where this runs
    // when audio starts, once per instrument).
    std::vector<std::complex<float>> Ht(G * K);
    for (std::size_t k = 0; k < K; ++k)
      for (std::size_t g = 0; g < G; ++g) Ht[g * K + k] = H[k * G + g];
    std::vector<float> gal(K), gar(K);
    std::vector<float> pw(G);
    for (int pass = 0; pass < 2; ++pass) {
      const bool smoothPass = pass == 1;
      const std::vector<float>& W = smoothPass ? wSmooth : wDetail;
      const std::vector<float>& want = smoothPass ? wantSmooth : wantDetail;
      // The detail pass needs more: a mode whose pattern is near a null toward
      // the calibration place moves its band slowly.
      for (int it = 0; it < (smoothPass ? 10 : 30); ++it) {
        for (std::size_t k = 0; k < K; ++k) {
          const Mode& m = modes_[k];
          const float a = smoothPass ? m.ampSmooth : m.amp;
          gal[k] = a * m.gl;
          gar[k] = a * m.gr;
        }
        for (std::size_t g = 0; g < G; ++g) {
          std::complex<float> L = 0, R = 0;
          const std::complex<float>* hg = &Ht[g * K];
          for (std::size_t k = 0; k < K; ++k) {
            const std::complex<float> h = hg[k];
            L += gal[k] * h;
            R += gar[k] * h;
          }
          pw[g] = shape_.backDb != 0.f ? 0.5f * (std::norm(L) * shL[g] + std::norm(R) * shR[g]) * hpPow[g]
                                       : 0.5f * (std::norm(L) + std::norm(R)) * hpPow[g];
        }
        for (std::size_t k = 0; k < K; ++k) {
          float have = 0.f;
          for (std::size_t g = 0; g < G; ++g) have += W[k * G + g] * pw[g];
          const float haveDb = 10.f * std::log10(have + 1e-30f);
          const float step = std::clamp((want[k] - haveDb) * 0.7f, -6.f, 6.f);
          (smoothPass ? modes_[k].ampSmooth : modes_[k].amp) *= std::pow(10.f, step / 20.f);
        }
      }
    }
    // Overall gain: peak of the response = 0 dB (the target's peak).
    gain_ = 1.f;
    float peak = 0.f;
    for (std::size_t k = 0; k < K; ++k) gal[k] = modes_[k].amp * modes_[k].gl;
    for (std::size_t g = 0; g < G; ++g) {
      std::complex<float> L = 0;
      for (std::size_t k = 0; k < K; ++k) L += gal[k] * Ht[g * K + k];
      peak = std::max(peak, std::abs(L) * std::sqrt(shL[g]));
    }
    norm_ = 1.f / std::max(peak, 1e-9f);
    levelsValid_ = false;
  }

  // Bridge hill as a 2nd-order resonance shape (KB §5.3), |H| at hz.
  static float hillShape(float hz, float centre, float q) {
    const float x = hz / centre;
    return (x / q) / std::sqrt((1.f - x * x) * (1.f - x * x) + (x / q) * (x / q));
  }

  // The settings that set the modes' levels (all but the mic pair's place).
  static bool sameLevels(const RadiationSettings& a, const RadiationSettings& b) {
    return a.hillHz == b.hillHz && a.mute == b.mute && a.resonance == b.resonance && a.a0 == b.a0 && a.nasal == b.nasal &&
           a.brilliance == b.brilliance && a.softness == b.softness && a.voice == b.voice;
  }
  void applySettings(const RadiationSettings& s, bool snap) {
    // Mute: adds mass to the bridge, moving the hill down (to ~65%) and
    // cutting the highs (KB §11.2 "Mute") [T].
    const float hill = s.hillHz * (1.f - 0.35f * s.mute);
    // The levels (a dozen pow()s a mode) move only with the body controls; a
    // moved mic (Tone Wander's sway, a few times a second) needs only the
    // patterns (bit-identical: the same products).
    const bool levels = !levelsValid_ || !sameLevels(s, levelKey_);
    levelsValid_ = true;
    levelKey_ = s;
    gliding_ = true;
    for (auto& m : modes_) {
      if (!levels) {
        m.tl = m.an * m.gl;
        m.tr = m.an * m.gr;
        m.ta = m.an * ((1.f - m.blend) + m.blend * m.sa);
        m.tb = m.an * ((1.f - m.blend) + m.blend * m.sb);
        if (snap) {
          m.rl = m.tl;
          m.rr = m.tr;
          m.ra = m.ta;
          m.rb = m.tb;
        }
        continue;
      }
      float a = m.amp + (m.ampSmooth - m.amp) * (1.f - s.resonance) * (m.hz < 1200.f ? 1.f : 0.f);
      // Move the hill: the ratio of the new hill shape to the measured one,
      // normalised so frequencies well below the hill don't move, limited to
      // ±12 dB.
      const float ratio = hillShape(m.hz, hill, 2.5f) / hillShape(m.hz, baseHill_, 2.5f) * (hill / baseHill_);
      a *= std::clamp(ratio, 0.25f, 4.f);
      // Mute's extra high cut: up to -5 dB above ~1.5 kHz (with the hill's
      // move, about -10 to -12 dB in the bridge-hill region) [T].
      const float hi = 1.f / (1.f + std::pow(1500.f / m.hz, 4.f));
      a *= std::pow(10.f, -5.f * s.mute * hi / 20.f);
      // Body character (KB §5.8): bumps at the regions the research names,
      // placed where the mode sounds (after Voice) [T: widths].
      const float hz = m.hz * voiceScale(m.hz, s.voice);
      const float soft = 1.f / (1.f + std::pow(4000.f / hz, 4.f));
      const float db = s.a0 * bump(hz, shape_.a0Hz, 0.2f) + s.nasal * bump(hz, shape_.nasalHz, 0.4f) +
                       s.brilliance * bump(hz, hill, 0.4f) - s.softness * soft;
      a *= std::pow(10.f, db / 20.f);
      // Each mic's own residue (its direction; the pair's spacing is the width).
      m.an = a * norm_;
      m.tl = m.an * m.gl;
      m.tr = m.an * m.gr;
      // The room: the same level, a random sign (blended like the patterns).
      m.ta = m.an * ((1.f - m.blend) + m.blend * m.sa);
      m.tb = m.an * ((1.f - m.blend) + m.blend * m.sb);
      if (snap) {
        m.rl = m.tl;
        m.rr = m.tr;
        m.ra = m.ta;
        m.rb = m.tb;
      }
    }
  }

  // The targets into the glide's arrays (after applySettings).
  void syncTargets() {
    for (std::size_t k = 0; k < modes_.size() && k < tl_.size(); ++k) {
      tl_[k] = modes_[k].tl;
      tr_[k] = modes_[k].tr;
      ta_[k] = modes_[k].ta;
      tb_[k] = modes_[k].tb;
    }
  }
  // One control tick of the residues' glide (the residues live in rl_..rb_;
  // syncResidues sets them from the modes when snapped). Returns whether any
  // moved.
  bool glide() {
    int moved = 0;
    for (auto [r, t] : {std::pair{&rl_, &tl_}, std::pair{&rr_, &tr_}, std::pair{&ra_, &ta_}, std::pair{&rb_, &tb_}}) {
      float* __restrict rv = r->data();
      const float* __restrict tv = t->data();
      const std::size_t n = r->size();
      for (std::size_t k = 0; k < n; ++k) {
        const float o = rv[k], v = o + (tv[k] - o) * kGlide;
        moved |= v != o;
        rv[k] = v;
      }
    }
    return moved != 0;
  }
  void syncResidues() {
    for (std::size_t k = 0; k < modes_.size() && k < rl_.size(); ++k) {
      rl_[k] = modes_[k].rl;
      rr_[k] = modes_[k].rr;
      ra_[k] = modes_[k].ra;
      rb_[k] = modes_[k].rb;
    }
  }

  // Radiation geometry [T]: effective radius, speed of sound, the mic pair.
  static constexpr float kSound = 343.f;       // m/s
  static constexpr int kMaxOrder1 = 40;        // harmonic orders 0..39 (violin: ka ~ 37 at 10 kHz; the cello reaches the cap at ~5 kHz,
                                               // where patterns already change every few degrees)
  static constexpr float kRefDistance = 1.5f;  // m: the calibration's distance (the default)
  static constexpr float kMinDistance = 0.4f;  // m: closer needs the near field (Phase 7c)
  static constexpr float kHeadDb = 6.f;        // dB, treble shade toward the player's head [T]
  static constexpr float kSpacing = 0.6f;      // m between the omnis at width 1
  static constexpr float kBeamDb = 4.5f;       // dB per unit of (cos angle - 1) from the beam, fully in
  static constexpr float kFloorDb = 3.f;       // dB toward straight down, 2-6.3 kHz
  static constexpr int kMicEvery = 16;         // control ticks between pattern re-evaluations
  // The patterns' coefficients: most of a radiation's memory, and never changed
  // once built, so copies share them (a copy made on the audio thread neither
  // allocates nor frees while the original lives).
  std::shared_ptr<const std::vector<float>> coef_;
  float yL_[kMaxOrder1 * kMaxOrder1]{}, yR_[kMaxOrder1 * kMaxOrder1]{};
  bool micPending_ = false;
  int micTick_ = 0;
  // applySettings' levels are for levelKey_ (levelsValid_); gliding_: the
  // residues haven't settled on their targets.
  bool levelsValid_ = false, gliding_ = true;
  RadiationSettings levelKey_;
  std::vector<Mode> modes_;
  std::vector<float> b0_, a1_, a2_, s1_, s2_, rl_, rr_, ra_, rb_;  // audio-loop copies (SoA); rl_..rb_ glide (control)
  std::vector<float> tl_, tr_, ta_, tb_;                           // the residues' targets (syncTargets)
  float direct_ = 1.f, directRef_ = 1.f, directNow_ = 1.f;  // the direct sound's 1/r gain (re the reference)
  static constexpr int kLowCutSections = 3;    // order 6
  static constexpr double kLowCutRipple = 0.5;  // dB
  Biquad hp_[kLowCutSections];
  // The shade toward the player (RadiationShape::backDb): each mic's shelf,
  // its target and gliding level (dB), and the shade's lift (dB).
  Biquad shelfL_, shelfR_;
  float shelfWantL_ = 0.f, shelfWantR_ = 0.f, shelfNowL_ = 0.f, shelfNowR_ = 0.f, backLift_ = 0.f;
  std::vector<float> tHz_, tDb_;
  RadiationSettings settings_;
  RadiationShape shape_;
  float fs_ = 48000.f, baseHill_ = 2600.f, gain_ = 1.f, norm_ = 1.f, lowCut_ = 230.f, voiceNow_ = 0.f;
};

}  // namespace sm
