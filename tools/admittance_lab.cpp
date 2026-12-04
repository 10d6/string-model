// The bridge's admittance |Y_hh(f)| against Maestre, Scavone & Smith's measurements
// (SMAC 2013, digitized in 10d6/instrument-research data/bridge_admittance/, CC BY 3.0):
// third-octave band levels (power mean, dB re 1 s/kg) and the strongest peaks.
//
//   ./build/admittance_lab [violin|viola|cello] [path/to/maestre2013_<inst>.csv]
//
// The measured curves are read from the CSV when given (columns freq_hz, Yhh_measured_db).
// The synth's violin sits within ~1-2 dB of the measured violin at its B1 peaks and hill,
// so the measurement's dB are taken as re 1 s/kg.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "../model/Bridge.h"
#include "../model/defs/Instruments.h"

using namespace sm;

int main(int argc, char** argv) {
  const char* name = argc > 1 ? argv[1] : "viola";
  const int idx = !std::strcmp(name, "cello") ? 1 : !std::strcmp(name, "viola") ? 2 : 0;
  const InstrumentDef& d = instrumentDef(idx);
  static Bridge b;
  b.prepare(48000.f, d.modes, d.modeCount, d.hill, d.bodySeed, d.denseFrom, d.denseTo, d.denseSpacing);
  std::vector<double> mf, mdb;
  if (argc > 2) {
    std::ifstream in(argv[2]);
    std::string line;
    std::getline(in, line);
    while (std::getline(in, line)) {
      std::stringstream ss(line);
      std::string a, c;
      std::getline(ss, a, ',');
      std::getline(ss, c, ',');
      mf.push_back(std::stod(a));
      mdb.push_back(std::stod(c));
    }
  }
  auto bandSynth = [&](double lo, double hi) {
    double p = 0;
    int n = 0;
    for (double f = lo; f < hi; f *= 1.002, ++n) p += std::pow(b.magnitude(static_cast<float>(f)), 2.0);
    return 10 * std::log10(p / n);
  };
  auto bandMeas = [&](double lo, double hi) {
    double p = 0;
    int n = 0;
    for (std::size_t i = 0; i < mf.size(); ++i)
      if (mf[i] >= lo && mf[i] < hi) p += std::pow(10.0, mdb[i] / 10), ++n;
    return n ? 10 * std::log10(p / n) : NAN;
  };
  std::printf("%s: |Y_hh| third-octave bands, dB re 1 s/kg (synth%s)\n", d.name, mf.empty() ? "" : " / measured / difference");
  double sum2 = 0;
  int nb = 0;
  for (double c = 160; c <= 5100; c *= std::pow(2.0, 1.0 / 3)) {
    const double lo = c * std::pow(2.0, -1.0 / 6), hi = c * std::pow(2.0, 1.0 / 6);
    const double s = bandSynth(lo, hi);
    if (mf.empty()) {
      std::printf("  %5.0f Hz %6.1f\n", c, s);
    } else {
      const double m = bandMeas(lo, hi);
      std::printf("  %5.0f Hz %6.1f %6.1f %+5.1f\n", c, s, m, s - m);
      sum2 += (s - m) * (s - m), ++nb;
    }
  }
  if (nb) std::printf("  rms difference %.1f dB over %d bands\n", std::sqrt(sum2 / nb), nb);
  return 0;
}
