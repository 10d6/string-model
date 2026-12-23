// Four floats at a time, the same on every compiler: GCC and Clang vector
// types (SSE on x86, NEON on Arm, simd128 in the browser), SSE intrinsics on
// MSVC, plain arrays elsewhere. Lane by lane, each operation is the scalar
// one, so a loop written with F4 gives the same bits as the scalar loop it
// replaces (same operations in the same order per lane); it just doesn't
// depend on the auto-vectoriser, which gave up on the radiation's loop in
// the native builds (GCC: scalar code, ~30% of a voice).
#pragma once

#if !defined(__GNUC__) && !defined(__clang__) && (defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1))
#include <xmmintrin.h>
#define SM_SIMD_SSE 1
#endif

namespace sm {

#if defined(__GNUC__) || defined(__clang__)
struct F4 {
  typedef float V __attribute__((vector_size(16), aligned(4)));
  V v;
  static F4 load(const float* p) {
    F4 r;
    __builtin_memcpy(&r.v, p, 16);
    return r;
  }
  void store(float* p) const { __builtin_memcpy(p, &v, 16); }
  static F4 splat(float x) { return F4{V{x, x, x, x}}; }
  static F4 zero() { return F4{V{0.f, 0.f, 0.f, 0.f}}; }
  float operator[](int i) const { return v[i]; }
  friend F4 operator+(F4 a, F4 b) { return F4{a.v + b.v}; }
  friend F4 operator-(F4 a, F4 b) { return F4{a.v - b.v}; }
  friend F4 operator*(F4 a, F4 b) { return F4{a.v * b.v}; }
  friend F4 operator-(F4 a) { return F4{-a.v}; }
};
#elif defined(SM_SIMD_SSE)
struct F4 {
  __m128 v;
  static F4 load(const float* p) { return F4{_mm_loadu_ps(p)}; }
  void store(float* p) const { _mm_storeu_ps(p, v); }
  static F4 splat(float x) { return F4{_mm_set1_ps(x)}; }
  static F4 zero() { return F4{_mm_setzero_ps()}; }
  float operator[](int i) const {
    alignas(16) float t[4];
    _mm_store_ps(t, v);
    return t[i];
  }
  friend F4 operator+(F4 a, F4 b) { return F4{_mm_add_ps(a.v, b.v)}; }
  friend F4 operator-(F4 a, F4 b) { return F4{_mm_sub_ps(a.v, b.v)}; }
  friend F4 operator*(F4 a, F4 b) { return F4{_mm_mul_ps(a.v, b.v)}; }
  friend F4 operator-(F4 a) { return F4{_mm_xor_ps(a.v, _mm_set1_ps(-0.f))}; }  // flips the sign, as scalar -x
};
#else
struct F4 {
  float v[4];
  static F4 load(const float* p) { return F4{{p[0], p[1], p[2], p[3]}}; }
  void store(float* p) const {
    for (int i = 0; i < 4; ++i) p[i] = v[i];
  }
  static F4 splat(float x) { return F4{{x, x, x, x}}; }
  static F4 zero() { return F4{{0.f, 0.f, 0.f, 0.f}}; }
  float operator[](int i) const { return v[i]; }
  friend F4 operator+(F4 a, F4 b) { return F4{{a.v[0] + b.v[0], a.v[1] + b.v[1], a.v[2] + b.v[2], a.v[3] + b.v[3]}}; }
  friend F4 operator-(F4 a, F4 b) { return F4{{a.v[0] - b.v[0], a.v[1] - b.v[1], a.v[2] - b.v[2], a.v[3] - b.v[3]}}; }
  friend F4 operator*(F4 a, F4 b) { return F4{{a.v[0] * b.v[0], a.v[1] * b.v[1], a.v[2] * b.v[2], a.v[3] * b.v[3]}}; }
  friend F4 operator-(F4 a) { return F4{{-a.v[0], -a.v[1], -a.v[2], -a.v[3]}}; }
};
#endif

// Sum of a[i] * b[i], eight running sums at a time. Not the bits of a loop that
// adds one product after another (rounding differs, ~1e-7 of the terms): only
// for the output's path, never inside the string's loop, where bowing would
// amplify the difference (docs/MODEL.md "Speed").
inline float dot(const float* a, const float* b, int n) {
  F4 p = F4::zero(), q = F4::zero();
  int i = 0;
  for (; i + 8 <= n; i += 8) {
    p = p + F4::load(a + i) * F4::load(b + i);
    q = q + F4::load(a + i + 4) * F4::load(b + i + 4);
  }
  p = p + q;
  float s = (p[0] + p[1]) + (p[2] + p[3]);
  for (; i < n; ++i) s += a[i] * b[i];
  return s;
}

}  // namespace sm
