// radiation_lab: check the synthetic radiation against its target (no synthkit).
//   radiation_lab [sampleRate]
//   radiation_lab character [a0 nasal brilliance softness voice%]
//     body character: per 1/3-octave band, the change from the measured
//     response for each control at its extremes (or the given setting).
// Per 1/3-octave band: the target, the channels' mean power response (1/3-oct
// smoothed), the left/right difference, and how much the fine structure
// varies within the band (what vibrato sweeps through).
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include "LabInstrument.h"
#include "../model/Radiation.h"
#include "../model/data/RadiationCalib.h"
#include "../model/data/ViolinRadiation.h"
#include "../model/defs/Violin.h"
using namespace sm;
// Mean power (dB) of the two channels over a 1/3-octave band centred at c.
static double bandDb(const Radiation& rad, float c) {
  double pw = 0;
  int n = 0;
  for (float f = c * std::pow(2.f, -1.f / 6); f < c * std::pow(2.f, 1.f / 6); f *= std::pow(2.f, 1.f / 96)) {
    pw += 0.5 * (std::pow(10.0, rad.responseDb(f, 0) / 10) + std::pow(10.0, rad.responseDb(f, 1) / 10));
    ++n;
  }
  return 10 * std::log10(pw / n);
}

static void settle(Radiation& rad, const RadiationSettings& s) {
  for (int i = 0; i < 400; ++i) rad.control(s);  // the glides
}

int character(int argc, char** argv) {
  const float fs = 48000.f;
  Radiation rad;
  prepareLabRadiation(rad, fs);
  std::vector<float> bands;
  for (int b = labInstrument().shape.lowestHz < 100.f ? -13 : -9; b <= 10; ++b) bands.push_back(1000.f * std::pow(2.f, b / 3.f));
  std::vector<double> base;
  for (float c : bands) base.push_back(bandDb(rad, c));
  std::vector<std::pair<const char*, RadiationSettings>> cases;
  if (argc >= 7) {
    RadiationSettings s;
    s.a0 = static_cast<float>(std::atof(argv[2]));
    s.nasal = static_cast<float>(std::atof(argv[3]));
    s.brilliance = static_cast<float>(std::atof(argv[4]));
    s.softness = static_cast<float>(std::atof(argv[5]));
    s.voice = 0.01f * static_cast<float>(std::atof(argv[6]));
    cases.push_back({"given", s});
  } else {
    RadiationSettings s;
    s.a0 = 9; cases.push_back({"a0+9", s}); s.a0 = 0;
    s.nasal = 9; cases.push_back({"nas+9", s}); s.nasal = 0;
    s.brilliance = 9; cases.push_back({"bril+9", s}); s.brilliance = 0;
    s.softness = 12; cases.push_back({"soft12", s}); s.softness = 0;
    s.voice = 0.1f; cases.push_back({"voice+10", s}); s.voice = -0.1f; cases.push_back({"voice-10", s});
  }
  std::printf("  band ");
  for (auto& c : cases) std::printf("%9s", c.first);
  std::printf("   (dB change from the measured response)\n");
  std::vector<std::vector<double>> d(cases.size());
  for (std::size_t i = 0; i < cases.size(); ++i) {
    settle(rad, cases[i].second);
    for (std::size_t b = 0; b < bands.size(); ++b) d[i].push_back(bandDb(rad, bands[b]) - base[b]);
    settle(rad, RadiationSettings{});
  }
  for (std::size_t b = 0; b < bands.size(); ++b) {
    std::printf("%6.0f ", bands[b]);
    for (std::size_t i = 0; i < cases.size(); ++i) std::printf("%+9.1f", d[i][b]);
    std::printf("\n");
  }
  return 0;
}


// Directivity (KB §12.1): one omni (width 0) on a sphere around the violin.
// Per octave band: level toward front, front-up, sides, back, top and bottom
// re the mean over the sphere, the share of directions within 3 dB of the
// loudest, and the directivity index; then how much the directivity index
// varies from semitone to semitone (KB: 2.2-8.1 dB for the violin's class).
int directivity() {
  const float fs = 48000.f;
  Radiation rad;
  prepareLabRadiation(rad, fs);
  const int G = 200;
  std::vector<std::pair<float, float>> dirs;  // az, el (deg)
  for (int i = 0; i < G; ++i) {
    const float z = 1.f - (2.f * i + 1.f) / G, phi = 2.39996323f * i;
    dirs.push_back({std::atan2(std::sin(phi), std::cos(phi)) * 57.29578f, std::asin(z) * 57.29578f});
  }
  // The player's head and torso: the instrument's own (RadiationShape).
  const RadiationShape& sh = labInstrument().shape;
  auto azel = [](const float* v) {
    return std::pair<float, float>{std::atan2(v[1], v[0]) * 57.29578f, std::asin(std::clamp(v[2], -1.f, 1.f)) * 57.29578f};
  };
  const std::pair<const char*, std::pair<float, float>> named[] = {
      {"front", {0, 0}}, {"fr-up", {0, 35}}, {"left", {90, 0}}, {"right", {-90, 0}}, {"back", {180, 0}}, {"top", {0, 90}}, {"bottom", {0, -60}},
      {"head", azel(sh.head)}, {"torso", azel(sh.torso)}};
  const float octs[] = {250, 500, 1000, 2000, 4000, 8000};
  // Power per direction per 1/12-octave point from 177 Hz to 11.3 kHz.
  std::vector<float> fr;
  for (float f = 177.f; f < 11300.f; f *= std::pow(2.f, 1.f / 12.f)) fr.push_back(f);
  // Played notes: every semitone over the instrument's range (lowest open
  // string + 45), its partials (power 1/n^2) in the 1, 2 and 4 kHz octaves.
  const int lowNote = labInstrument().strings[0].openNote;
  std::vector<float> fh;                    // the partials' frequencies
  std::vector<std::array<int, 3>> owner;    // note, band, harmonic number
  for (int nn = lowNote; nn <= lowNote + 45; ++nn) {
    const float f0 = 440.f * std::pow(2.f, (nn - 69) / 12.f);
    for (int b = 0; b < 3; ++b) {
      const float c = 1000.f * static_cast<float>(1 << b);
      for (int h = 1; h * f0 < c * 1.4142f; ++h)
        if (h * f0 >= c / 1.4142f) fh.push_back(h * f0), owner.push_back({nn - lowNote, b, h});
    }
  }
  std::vector<std::vector<double>> PH(G);
  auto measure = [&](float az, float el, std::vector<double>& out, std::vector<double>* outH) {
    RadiationSettings s;
    s.width = 0.f;
    s.micAz = az;
    s.micEl = el;
    rad.setNow(s);
    out.resize(fr.size());
    for (std::size_t j = 0; j < fr.size(); ++j) out[j] = std::pow(10.0, rad.responseDb(fr[j], 0) / 10);
    if (outH) {
      outH->resize(fh.size());
      for (std::size_t j = 0; j < fh.size(); ++j) (*outH)[j] = std::pow(10.0, rad.responseDb(fh[j], 0) / 10);
    }
  };
  std::vector<std::vector<double>> P(G);
  for (int i = 0; i < G; ++i) measure(dirs[i].first, dirs[i].second, P[i], &PH[i]);
  std::vector<std::vector<double>> N(9);
  for (int i = 0; i < 9; ++i) measure(named[i].second.first, named[i].second.second, N[i], nullptr);
  auto band = [&](const std::vector<double>& p, float c) {
    double s = 0;
    int n = 0;
    for (std::size_t j = 0; j < fr.size(); ++j)
      if (fr[j] >= c / std::sqrt(2.f) && fr[j] < c * std::sqrt(2.f)) s += p[j], ++n;
    return s / n;
  };
  std::printf("octave  front  fr-up   left  right   back    top bottom   head  torso   (dB re sphere mean)  within 3 dB of max   DI\n");
  for (float c : octs) {
    double mean = 0, mx = 0;
    std::vector<double> b(G);
    for (int i = 0; i < G; ++i) b[i] = band(P[i], c), mean += b[i] / G, mx = std::max(mx, b[i]);
    int within = 0;
    for (int i = 0; i < G; ++i) within += b[i] > mx / 2 ? 1 : 0;
    std::printf("%6.0f ", c);
    for (int i = 0; i < 9; ++i) std::printf(" %+6.1f", 10 * std::log10(band(N[i], c) / mean));
    std::printf("   %25.0f%%   %4.1f dB\n", 100.0 * within / G, 10 * std::log10(mx / mean));
  }
  double lo = 1e9, hi = -1e9;
  for (std::size_t j = 0; j < fr.size(); ++j) {
    if (fr[j] < 1000.f || fr[j] > 4000.f) continue;
    double mean = 0, mx = 0;
    for (int i = 0; i < G; ++i) mean += P[i][j] / G, mx = std::max(mx, P[i][j]);
    const double di = 10 * std::log10(mx / mean);
    lo = std::min(lo, di);
    hi = std::max(hi, di);
  }
  std::printf("semitone to semitone, 1-4 kHz: directivity index %.1f to %.1f dB (variation %.1f dB)\n", lo, hi, hi - lo);
  // Per played note (Pätynen & Lokki's measure, KB §12.1: the maximum
  // directivity's spread across tones; violin class 2.2-8.1 dB, cello 1.2-3.2):
  // each note's partials in the band, summed per direction.
  // Twice: over all 200 directions, and over every 9th (22, about as many
  // as their array's microphones, which miss narrow lobes).
  const int notes = 46;
  for (int every : {1, 9}) {
    std::printf("played notes, max re mean over %d directions:", (G + every - 1) / every);
    for (int b = 0; b < 3; ++b) {
      double nlo = 1e9, nhi = -1e9;
      for (int nn = 0; nn < notes; ++nn) {
        double mean = 0, mx = 0;
        int cnt = 0;
        bool any = false;
        for (int i = 0; i < G; i += every) {
          double p = 0;
          for (std::size_t j = 0; j < fh.size(); ++j)
            if (owner[j][0] == nn && owner[j][1] == b) p += PH[i][j] / (owner[j][2] * owner[j][2]), any = true;
          mean += p;
          ++cnt;
          mx = std::max(mx, p);
        }
        if (!any) continue;
        const double di = 10 * std::log10(mx / (mean / cnt));
        nlo = std::min(nlo, di);
        nhi = std::max(nhi, di);
      }
      std::printf("  %d kHz %.1f-%.1f (spread %.1f)", 1 << b, nlo, nhi, nhi - nlo);
    }
    std::printf(" dB\n");
  }
  return 0;
}

// The radiations' calibrations, computed ahead (RadiationCalib, Radiation.h):
// "calib" writes model/data/RadiationCalib.h for every instrument at 44.1 and
// 48 kHz; "calib-check" calibrates again and fails unless the header matches
// to the bit (CI: after changing the radiation, a target or a body shape,
// regenerate: ./build/radiation_lab calib > model/data/RadiationCalib.h).
// fit 1: the instrument's second body fit (InstrumentDef::altFit, Body Fit).
static void calibrated(Radiation& rad, const InstrumentDef& d, float fs, int fit = 0) {
  const bool alt = fit == 1 && d.altFit;
  rad.prepare(fs, alt ? d.altFit->radiationHz : d.radiationHz, alt ? d.altFit->radiationDb : d.radiationDb,
              alt ? d.altFit->radiationCount : d.radiationCount, d.bodySeed ^ 0x9e3779b9u, d.hill.hz, d.radiationLowCut, d.shape);
}
static const char* fitName(const InstrumentDef& d, int fit) { return fit == 1 ? d.altFit->name : d.name; }

static int calib() {
  const float rates[2] = {44100.f, 48000.f};
  std::printf("// Generated by tools/radiation_lab calib: each instrument's radiation\n"
              "// calibration (Radiation::calibrate) at 44.1 and 48 kHz, so prepare can skip\n"
              "// it. Do not edit; regenerate after changing the radiation, a target or a body\n"
              "// shape (CI: radiation_lab calib-check).\n#pragma once\n\n#include <cstring>\n\n"
              "#include \"../Radiation.h\"\n\nnamespace sm::data {\n\n");
  std::vector<std::string> names;
  for (int i = 0; i < kInstrumentCount; ++i) {
    const InstrumentDef& d = instrumentDef(i);
    for (int fit = 0; fit < (d.altFit ? 2 : 1); ++fit)
    for (int r = 0; r < 2; ++r) {
      static Radiation rad;
      calibrated(rad, d, rates[r], fit);
      const int K = rad.modeCount();
      std::string ident;  // the name as an identifier ("Double Bass" -> DoubleBass)
      for (const char* c = fitName(d, fit); *c; ++c)
        if (std::isalnum(static_cast<unsigned char>(*c))) ident += *c;
      const std::string id = ident + std::to_string(static_cast<int>(rates[r]));
      for (int pass = 0; pass < 2; ++pass) {
        std::printf("constexpr float kCalib%s%s[%d] = {", id.c_str(), pass ? "Smooth" : "Amp", K);
        for (int k = 0; k < K; ++k) {
          char t[32];
          std::snprintf(t, sizeof t, "%.9g", pass ? rad.modeAmpSmooth(k) : rad.modeAmp(k));
          std::printf("%s%s%sf", k % 6 ? " " : "\n  ", t, (std::strchr(t, '.') || std::strchr(t, 'e')) ? "" : ".");
          std::printf(",");
        }
        std::printf("\n};\n");
      }
      char t[32];
      std::snprintf(t, sizeof t, "%.9g", rad.normalisation());
      std::printf("constexpr RadiationCalib kCalib%s{%.1ff, %d, kCalib%sAmp, kCalib%sSmooth, %s%sf};\n\n", id.c_str(), rates[r], K,
                  id.c_str(), id.c_str(), t, (std::strchr(t, '.') || std::strchr(t, 'e')) ? "" : ".");
      names.push_back(std::string(fitName(d, fit)) + "|" + id);
    }
  }
  std::printf("// The calibration for an instrument (by name) at a rate, or none.\n"
              "inline const RadiationCalib* radiationCalib(const char* name, float fs) {\n");
  for (const auto& entry : names) {
    const std::size_t bar = entry.find('|');
    const std::string nm = entry.substr(0, bar), id = entry.substr(bar + 1), rate = id.substr(id.size() - 5);
    std::printf("  if (!std::strcmp(name, \"%s\") && fs == %s.f) return &kCalib%s;\n", nm.c_str(), rate.c_str(), id.c_str());
  }
  std::printf("  return nullptr;\n}\n\n}  // namespace sm::data\n");
  return 0;
}

static int calibCheck() {
  int bad = 0;
  for (int i = 0; i < kInstrumentCount; ++i) {
    const InstrumentDef& d = instrumentDef(i);
    for (int fit = 0; fit < (d.altFit ? 2 : 1); ++fit)
    for (float fs : {44100.f, 48000.f}) {
      static Radiation rad;
      calibrated(rad, d, fs, fit);
      const RadiationCalib* c = data::radiationCalib(fitName(d, fit), fs);
      bool ok = c && c->count == rad.modeCount() && c->norm == rad.normalisation();
      for (int k = 0; ok && k < rad.modeCount(); ++k) ok = c->amp[k] == rad.modeAmp(k) && c->ampSmooth[k] == rad.modeAmpSmooth(k);
      std::printf("%s %.0f Hz: %s\n", fitName(d, fit), fs, ok ? "current" : "STALE");
      bad += !ok;
    }
  }
  if (bad) std::printf("regenerate: ./build/radiation_lab calib > model/data/RadiationCalib.h\n");
  return bad ? 1 : 0;
}

int main(int argc, char** argv) {
  if (argc > 1 && !std::strcmp(argv[1], "calib")) return calib();
  if (argc > 1 && !std::strcmp(argv[1], "calib-check")) return calibCheck();
  if (argc > 1 && !std::strcmp(argv[1], "character")) return character(argc, argv);
  if (argc > 1 && !std::strcmp(argv[1], "directivity")) return directivity();
  const float fs = argc > 1 ? static_cast<float>(std::atof(argv[1])) : 48000.f;
  Radiation rad;
  prepareLabRadiation(rad, fs);
  std::printf("%d modes at %.0f Hz\n  band   target   model   L-R rms   fine-structure sd (L)\n", rad.modeCount(), fs);
  for (int b = labInstrument().shape.lowestHz < 100.f ? -13 : -9; b <= 10; ++b) {
    const float c = 1000.f * std::pow(2.f, b / 3.f);
    if (c > 0.45f * fs) break;
    double pw = 0, tw = 0, lr = 0, s1 = 0, s2 = 0;
    int n = 0;
    for (float f = c * std::pow(2.f, -1.f / 6); f < c * std::pow(2.f, 1.f / 6); f *= std::pow(2.f, 1.f / 96)) {
      const float l = rad.responseDb(f, 0), r = rad.responseDb(f, 1);
      pw += 0.5 * (std::pow(10.0, l / 10) + std::pow(10.0, r / 10));
      tw += std::pow(10.0, rad.targetDb(f) / 10);
      lr += static_cast<double>(l - r) * (l - r);
      s1 += l; s2 += static_cast<double>(l) * l;
      ++n;
    }
    const double mean = s1 / n;
    std::printf("%6.0f  %+6.1f  %+6.1f   %5.1f dB   %5.1f dB\n", c, 10 * std::log10(tw / n), 10 * std::log10(pw / n),
                std::sqrt(lr / n), std::sqrt(std::max(0.0, s2 / n - mean * mean)));
  }
}
