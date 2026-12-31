// Poly's extra players keep one instrument each and are re-set to another
// instrument type on the audio thread (docs/MODEL.md "Poly"): once prepared
// through every type, Instrument::prepare and a Radiation copy must not
// allocate. Nor may String Rate, changed while a note is held (docs/MODEL.md
// "Lighter strings"), which must also neither click nor lose the note.
// The instruments of the Instrument switch take turns with two sets of strings'
// memory (docs/MODEL.md "Memory"): handing it over must not allocate, and must
// sound exactly as if each had its own.
// Counts every heap allocation while they run; CI runs it.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
#include "../model/Instrument.h"
#include "../model/Radiation.h"
#include "../model/data/RadiationCalib.h"
#include "../model/defs/Instruments.h"

static long gAllocs = 0;
static bool gCounting = false;
void* operator new(std::size_t n) {
  if (gCounting) ++gAllocs;
  if (void* p = std::malloc(n ? n : 1)) return p;
  throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

static void buildRadiation(sm::Radiation& r, int k, double sr, bool alt) {
  const sm::InstrumentDef& d = sm::instrumentDef(k);
  const bool a = alt && d.altFit;
  r.prepare(static_cast<float>(sr), a ? d.altFit->radiationHz : d.radiationHz, a ? d.altFit->radiationDb : d.radiationDb,
            a ? d.altFit->radiationCount : d.radiationCount, d.bodySeed ^ 0x9e3779b9u, d.hill.hz, d.radiationLowCut, d.shape,
            sm::data::radiationCalib(a ? d.altFit->name : d.name, static_cast<float>(sr)));
}

int main() {
  int failed = 0;
  {
    // The counter itself: a fresh instrument's first prepare allocates.
    sm::Instrument fresh;
    gAllocs = 0;
    gCounting = true;
    fresh.prepare(48000.0, sm::instrumentDef(0));
    gCounting = false;
    std::printf("%s  the counter sees a first prepare's %ld allocations\n", gAllocs > 0 ? "PASS" : "FAIL", gAllocs);
    failed += gAllocs == 0;
  }
  for (double sr : {44100.0, 48000.0, 96000.0}) {
    sm::Radiation built[sm::kInstrumentCount], builtAlt[sm::kInstrumentCount];
    for (int k = 0; k < sm::kInstrumentCount; ++k) {
      buildRadiation(built[k], k, sr, false);
      if (sm::instrumentDef(k).altFit) buildRadiation(builtAlt[k], k, sr, true);
    }
    // As the synth's prepare does: through every type once (capacities grow).
    sm::Instrument inst;
    sm::Radiation rad, radAlt;
    for (int k = 0; k < sm::kInstrumentCount; ++k) {
      inst.prepare(sr, sm::instrumentDef(k));
      rad = built[k];
      if (sm::instrumentDef(k).altFit) radAlt = builtAlt[k];
    }
    // Then every switch, in every order, on the audio thread.
    gAllocs = 0;
    gCounting = true;
    for (int a = 0; a < sm::kInstrumentCount; ++a)
      for (int b = 0; b < sm::kInstrumentCount; ++b) {
        inst.prepare(sr, sm::instrumentDef(a));
        rad = built[a];
        inst.prepare(sr, sm::instrumentDef(b));
        rad = built[b];
        if (sm::instrumentDef(b).altFit) radAlt = builtAlt[b];
        inst.seed(9);
        inst.silence();
      }
    gCounting = false;
    std::printf("%s  %.0f Hz: %ld allocations re-setting instruments and radiations\n", gAllocs ? "FAIL" : "PASS", sr, gAllocs);
    failed += gAllocs != 0;
  }
  // String Rate, Full <-> Half under a held note, and asleep.
  for (int k = 0; k < sm::kInstrumentCount; ++k) {
    const float sr = 48000.f;
    static constexpr int kNote[sm::kInstrumentCount] = {74, 50, 62, 40};
    sm::Instrument inst;
    inst.forgetRate();
    inst.prepare(sr, sm::instrumentDef(k));
    sm::PerformerControls pc;
    sm::InstrumentControls ic;
    inst.performer().noteOn(kNote[k], 0.7f, pc);
    double held = 0, after[6] = {}, stepHeld = 0, stepSwap = 0;
    float last = 0.f;
    bool finite = true, rate = false, took = true;
    gAllocs = 0;
    gCounting = true;
    const int s1 = static_cast<int>(sr);
    for (int i = 0; i < 8 * s1; ++i) {
      if (i >= 2 * s1 && (i - 2 * s1) % s1 == 0) {  // each second from 2 s
        took = took && inst.halfRate() == rate;
        rate = !rate;
        inst.setHalfRate(rate);
      }
      const float y = inst.process(pc, ic);
      finite = finite && std::isfinite(y);
      const double step = std::fabs(static_cast<double>(y) - last);
      last = y;
      if (i >= s1 && i < 2 * s1) held += static_cast<double>(y) * y, stepHeld = std::max(stepHeld, step);
      if (i >= 2 * s1) {
        const int n = (i - 2 * s1) / s1, at = (i - 2 * s1) % s1;
        if (at < s1 / 50) stepSwap = std::max(stepSwap, step);  // the 10 ms fade and the restart
        if (at >= s1 / 2) after[n] += 2.0 * static_cast<double>(y) * y;
      }
    }
    bool awake = false;
    inst.setHalfRate(!rate);
    for (int i = 0; i < 64; ++i) inst.process(pc, ic, awake);
    gCounting = false;
    double worst = 0;
    for (double a : after) worst = std::max(worst, std::fabs(10 * std::log10(a / held)));
    const bool ok = gAllocs == 0 && finite && took && worst < 4 && stepSwap < 1.5 * stepHeld;
    std::printf("%s  %s: String Rate changed 6 times under a held note: %ld allocations, level back within %.1f dB, largest step %.2f x the note's own\n",
                ok ? "PASS" : "FAIL", sm::instrumentDef(k).name, gAllocs, worst, stepSwap / stepHeld);
    failed += !ok;
  }
  // Two sets of strings' memory handed round the instruments, each taking the
  // set the last one isn't using, against instruments with memory of their
  // own. String Rate changes on the way: at half rate a line uses less of its
  // memory, and the next at full rate must still find all of it at rest.
  for (double sr : {48000.0, 192000.0}) {
    sm::StringMemory mem[2];
    for (auto& m : mem)
      for (int k = 0; k < sm::kInstrumentCount; ++k) sm::Instrument::fitMemory(m, sr, sm::instrumentDef(k));
    sm::Instrument lent[sm::kInstrumentCount], own[sm::kInstrumentCount];
    for (int k = 0; k < sm::kInstrumentCount; ++k) {
      lent[k].lendMemory(&mem[0]);
      lent[k].prepare(sr, sm::instrumentDef(k));
      own[k].prepare(sr, sm::instrumentDef(k));
    }
    sm::PerformerControls pc;
    sm::InstrumentControls ic;
    static constexpr int kNote[sm::kInstrumentCount] = {74, 50, 62, 31};
    long differ = 0;
    double energy = 0;
    int set = 0;
    gAllocs = 0;
    gCounting = true;
    for (int turn = 0; turn < 12; ++turn) {
      const int k = (turn * 3) % sm::kInstrumentCount;
      set ^= 1;
      lent[k].moveStrings(mem[set]);
      for (auto* i : {&lent[k], &own[k]}) i->performer().noteOn(kNote[k], 0.8f, pc);
      const int n = static_cast<int>(0.4 * sr);
      for (int i = 0; i < n; ++i) {
        if (i == n / 2)
          for (auto* x : {&lent[k], &own[k]}) x->setHalfRate(turn % 3 == 0);
        const float a = lent[k].process(pc, ic), b = own[k].process(pc, ic);
        differ += a != b;
        energy += static_cast<double>(a) * a;
      }
      lent[k].reset();
      own[k].reset();
    }
    gCounting = false;
    const bool ok = gAllocs == 0 && differ == 0 && energy > 0;
    std::printf("%s  %.0f Hz: instruments taking turns with two sets of memory: %ld allocations, %ld samples differ from their own\n",
                ok ? "PASS" : "FAIL", sr, gAllocs, differ);
    failed += !ok;
  }
  return failed;
}
