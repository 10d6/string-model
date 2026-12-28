// String Model: a physically modelled bowed string instrument: violin, cello,
// viola and double bass behind the Instrument switch.
//
// The whole instrument (strings, bow, gesture layer) is one object in the
// synth, run in processGlobal: the strings will share a bridge (sympathetic
// ringing, wolf notes), which per-note voices can't do sample by sample.
// processEvents routes the keys; the notes, the kit's arpeggiator's among
// them, reach the instrument from ctx.events() in processGlobal; the kit's
// voices are silent placeholders that only track them. See docs/MODEL.md
// and, for how a key event is routed, model/Keys.h and docs/MODEL.md "Keys".
#include <memory>
#if !defined(__wasi__)
#include <mutex>
#endif
#include <synthkit/synth.h>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <vector>

#ifdef SM_KEYCHECK_STRICT
#include <cstdio>
#include <cstdlib>
#endif
#include "../model/Instrument.h"
#include "../model/Keys.h"
#include "../model/Meter.h"
#include "../model/Radiation.h"
#include "../model/data/RadiationCalib.h"
#include "ir/BassIR.h"
#include "ir/CelloIR.h"
#include "ir/ViolaIR.h"
#include "ir/ViolinIR.h"
#include "ir/ViolinGsIR.h"

using namespace sk;

struct StringModel;

// The kit's voices only follow the keys (for the page's meter and lit keys);
// they make no sound. The instrument plays every note itself. They get the
// same keys the instrument does (model/Keys.h) and never the sustain or
// sostenuto pedal (processEvents), which the instrument ignores: a voice is
// held exactly while its key is down.
//
// They also carry the mod matrix's per-note values (docs/MODEL.md
// "Modulation"): render() hands the instrument each destination as this note
// modulates it. One render more after the key-up brings release.vel.
struct SilentVoice : Voice {
  explicit SilentVoice(StringModel& s) : synth(s) {}
  void start(const NoteOn&, const StartInfo&) override { held = last = true; }
  void release() override { held = false; }
  void render(VoiceContext& ctx, Buffer&) override;
  bool active() const override { return held || last; }
  StringModel& synth;
  bool held = false, last = false;
};

namespace {

// Resample an impulse response with a windowed sinc (prepare time only).
std::vector<float> resampleIr(const float* x, int n, double from, double to) {
  if (std::fabs(from - to) < 1.0) return std::vector<float>(x, x + n);
  const double ratio = to / from;
  const int m = static_cast<int>(std::ceil(n * ratio));
  std::vector<float> y(static_cast<std::size_t>(m), 0.f);
  const double cutoff = std::min(1.0, ratio) * 0.97;  // of the lower Nyquist
  const int half = 32;
  // Whole-number rates in a small ratio (48 -> 44.1 kHz: 160/147): the output
  // positions fall on q phases between source samples, so each phase's 64
  // weights are computed once (the browser prepares every instrument's IRs
  // when audio starts, and this was most of it at 44.1 kHz). The same sum;
  // the weights differ from the direct form's only in the last bits.
  const long long fi = std::llround(from), ti = std::llround(to);
  if (std::fabs(from - static_cast<double>(fi)) < 1e-9 && std::fabs(to - static_cast<double>(ti)) < 1e-9) {
    const long long g = std::gcd(fi, ti), p = fi / g, q = ti / g;  // t = i p / q source samples
    if (q <= 4096) {
      std::vector<double> wt(static_cast<std::size_t>(q) * 2 * half);
      for (long long r = 0; r < q; ++r)
        for (int j = 0; j < 2 * half; ++j) {
          const double d = static_cast<double>(r) / static_cast<double>(q) + (half - 1 - j);  // t - k, k = c - half + 1 + j
          const double arg = 3.141592653589793 * d * cutoff;
          const double sinc = d == 0 ? 1.0 : std::sin(arg) / arg;
          const double w = 0.5 + 0.5 * std::cos(3.141592653589793 * d / half);
          wt[static_cast<std::size_t>(r * 2 * half + j)] = sinc * w * cutoff;
        }
      for (int i = 0; i < m; ++i) {
        const long long ip = static_cast<long long>(i) * p;
        const int c = static_cast<int>(ip / q);
        const double* wr = &wt[static_cast<std::size_t>((ip % q) * 2 * half)];
        double acc = 0;
        for (int j = 0; j < 2 * half; ++j) {
          const int k = c - half + 1 + j;
          if (k < 0 || k >= n) continue;
          acc += x[k] * wr[j];
        }
        y[static_cast<std::size_t>(i)] = static_cast<float>(acc);
      }
      return y;
    }
  }
  for (int i = 0; i < m; ++i) {
    const double t = i / ratio;  // position in source samples
    const int c = static_cast<int>(std::floor(t));
    double acc = 0;
    for (int k = c - half + 1; k <= c + half; ++k) {
      if (k < 0 || k >= n) continue;
      const double d = t - k;
      const double arg = 3.141592653589793 * d * cutoff;
      const double sinc = d == 0 ? 1.0 : std::sin(arg) / arg;
      const double w = 0.5 + 0.5 * std::cos(3.141592653589793 * d / half);
      acc += x[k] * sinc * w * cutoff;
    }
    y[static_cast<std::size_t>(i)] = static_cast<float>(acc);
  }
  return y;
}

}  // namespace

struct StringModel : Synth {
  Param coupling, chordWindow, rollTime, hill, mute, resonance, a0, nasal, brilliance, softness, voice, width, releaseMode, slideNoise, stringSel, keyswitches, artic, tremRate, intonStyle, vibShape, metric, portamento;
  Param instrument, dynamics, velSens, pressure, atPressure, contact, bite, legato, bowChange, noise, friction;
  Param vibDepth, vibRate, vibDelay, shiftTime, intonation, output, roomMix, roomSpace;
  Param slurRange;
  Param micAngle, micElevation, micDistance;
  Param attackSwell;
  Param avoidOpen;
  Param bendRange, a4;
  Param wolf;
  Param bowCatch;
  Param bowNoise;
  Param player, timingSpread, tuningSpread, vibVariation, habitVariation;
  Param releaseRing, wander, pitchWander, stringColour, bodyFit;
  Param poly;
  Param polyLoad;
  Param stringRate, sympathy;
  Param pontStyle;
  Param tilt;
  Param keyLevel, seqLevel, seqKeyOn;  // the sequencer's levels, and whether its keys sound (hear())
  Param arpOn;                    // the kit's arpeggiator / sequencer (0 Off, 1 Arp, 2 Sequencer)
  Param pitchOffset, voiceLevel;  // the mod matrix's own (sk.pitch, sk.level)
  Param eqOn, eqHp, eqHpSlope, eqLp, eqLpSlope;  // the instrument's EQ (instrumentEq)
  Param eqFreqLow, eqFreqMid, eqFreqHigh, eqGainLow, eqGainMid, eqGainHigh, eqQLow, eqQMid, eqQHigh;

  // The mod matrix's destinations (docs/MODEL.md "Modulation"), with their
  // ranges as defineParams gives them. In the order of the enum.
  enum Dst : int {
    kD_dynamics, kD_pressure, kD_contact, kD_pontStyle, kD_tilt, kD_bite, kD_attackSwell,
    kD_bowChange, kD_releaseRing, kD_wander, kD_tremRate, kD_vibDepth, kD_vibRate, kD_vibDelay,
    kD_vibShape, kD_shiftTime, kD_portamento, kD_pitchWander, kD_noise, kD_bowCatch, kD_bowNoise,
    kD_slideNoise, kD_coupling, kD_wolf, kD_hill, kD_resonance, kD_a0, kD_nasal, kD_brilliance,
    kD_softness, kD_voice, kD_stringColour, kD_width, kD_micAngle, kD_micElevation, kD_micDistance,
    kD_roomMix, kD_pitchOffset, kD_voiceLevel,
    kD_eqHp, kD_eqLp, kD_eqFreq, kD_eqGain = kD_eqFreq + dsp::kEqBands, kD_eqQ = kD_eqGain + dsp::kEqBands,
    kD_eqLast = kD_eqQ + dsp::kEqBands - 1,  // (three each: low, mid, high)
    kDstCount
  };
  struct DstInfo {
    Param StringModel::*param;
    float lo, hi;
  };
  static const DstInfo kDst[kDstCount];

  void defineParams(ParamBuilder& b) override {
    // The arpeggiator's phrase ends as the last key comes up: the kit's 50 ms
    // tail is a fade, which only its voices hear, and a step inside it would
    // play one more note at full strength. Notes most of a step long.
    b.kitDefault("arp.phraseRelease", 0.002);
    b.kitDefault("arp.gate", 85);
    instrument = b.add("instrument").name("Instrument").choices({"Violin", "Cello", "Viola", "Double Bass"}).group("Instrument");
    artic = b.add("artic").name("Articulation").choices({"Arco", "Martelé", "Spiccato", "Tremolo", "Pizzicato", "Harmonics", "Sautillé"}).def(0).group("Instrument");
    tremRate = b.add("artic.tremRate").modulatable().name("Tremolo Rate").range(6, 18).def(12.2).unit("/s").smoothing(0).group("Bow");
    dynamics = b.add("bow.dynamics").modulatable().name("Dynamics").range(0, 1).def(0.55).smoothing(0).group("Bow").cc(11);
    velSens = b.add("bow.velSens").name("Velocity → Dynamics").range(0, 1).def(0.7).smoothing(0).group("Bow");
    pressure = b.add("bow.pressure").modulatable().name("Pressure").range(-1, 1).def(0).smoothing(0).group("Bow");
    atPressure = b.add("bow.atPressure").name("Aftertouch → Pressure").range(0, 1).def(0.5).smoothing(0).group("Bow");
    contact = b.add("bow.contact").modulatable().name("Contact Point").range(-1, 1).def(0).smoothing(0).group("Bow").cc(74);
    bite = b.add("bow.bite").modulatable().name("Attack Bite").range(0, 1).def(0.3).smoothing(0).group("Bow");
    legato = b.add("bow.legato").name("Legato Slurs").toggle().def(0).group("Bow");
    bowChange = b.add("bow.change").modulatable().name("Bow Change").range(0.008, 0.2).def(0.02).unit("s").smoothing(0).group("Bow");
    releaseMode = b.add("bow.release").name("Release").choices({"Auto (Key-Up Speed)", "Lift", "Stop on String", "Finger Off"}).def(0).group("Bow");
    noise = b.add("bow.noise").modulatable().name("Rosin Noise").range(0, 0.5).def(0.12).smoothing(0).group("Bow");
    friction = b.add("bow.friction").name("Friction Model").choices({"Thermal", "Classic", "Enhanced Thermal"}).def(2).group("Bow");
    chordWindow = b.add("chord.window").name("Chord Window").range(0, 0.08).def(0.035).unit("s").smoothing(0).group("Bow");
    rollTime = b.add("chord.roll").name("Chord Roll").range(0.02, 0.2).def(0.06).unit("s").smoothing(0).group("Bow");
    vibDepth = b.add("vib.depth").modulatable().name("Vibrato Depth").range(0, 60).def(26).unit("ct").smoothing(0).group("Left Hand");
    vibRate = b.add("vib.rate").modulatable().name("Vibrato Rate").range(3, 9).def(5.5).unit("Hz").smoothing(0).group("Left Hand");
    vibDelay = b.add("vib.delay").modulatable().name("Vibrato Delay").range(0, 1).def(0.2).unit("s").smoothing(0).group("Left Hand");
    shiftTime = b.add("finger.shift").modulatable().name("Shift Time").range(0, 0.3).def(0.04).unit("s").smoothing(0).group("Left Hand");
    // Strings lowest to highest: violin G D A E, viola and cello C G D A,
    // bass E A D G (named by position: the instruments' names differ).
    stringSel = b.add("string.select").name("String").choices({"Auto", "Lowest", "Second", "Third", "Highest"}).def(0).group("Left Hand");
    keyswitches = b.add("string.keys").name("Keyswitches").toggle().def(1).group("Left Hand");
    slideNoise = b.add("finger.noise").modulatable().name("Slide Noise").range(0, 1).def(0.4).smoothing(0).group("Left Hand");
    intonation = b.add("finger.intonation").name("Intonation").range(0, 1).def(0.8).smoothing(0).group("Left Hand");
    coupling = b.add("body.coupling").modulatable().name("Body Coupling").range(0, 2).def(1).smoothing(0).group("Instrument");
    hill = b.add("body.hill").modulatable().name("Bridge Hill").range(1800, 3400).log().def(2600).unit("Hz").smoothing(0).group("Instrument");
    mute = b.add("body.mute").name("Mute").toggle().def(0).group("Instrument");
    resonance = b.add("body.resonance").modulatable().name("Body Resonance").range(0, 1).def(1).smoothing(0).group("Instrument");
    output = b.add("out.mode").name("Output").choices({"Library Mic", "Library Mic (Smooth)", "Pickup", "Modelled"}).def(3).group("Output");
    width = b.add("out.width").modulatable().name("Stereo Width").range(0, 1).def(1).smoothing(0).group("Output");
    roomMix = b.add("room.mix").modulatable().name("Room").range(0, 100).def(20).unit("%").group("Output");
    roomSpace = b.add("room.space").name("Space").choices({"Room", "Chamber", "Hall", "Cathedral", "Plate"}).def(2).group("Output");
    // Body character (KB §5.8): offsets from the measured violin, in dB.
    a0 = b.add("body.a0").modulatable().name("Air Resonance").range(-9, 9).def(0).unit("dB").smoothing(0).group("Body");
    nasal = b.add("body.nasal").modulatable().name("Nasality").range(-9, 9).def(0).unit("dB").smoothing(0).group("Body");
    brilliance = b.add("body.brilliance").modulatable().name("Brilliance").range(-9, 9).def(0).unit("dB").smoothing(0).group("Body");
    softness = b.add("body.softness").modulatable().name("Softness").range(-6, 12).def(0).unit("dB").smoothing(0).group("Body");
    voice = b.add("body.voice").modulatable().name("Voice").range(-10, 10).def(0).unit("%").smoothing(0).group("Body");
    // Player habits (instrument-research player_technique_and_responsiveness.md).
    intonStyle = b.add("finger.style").name("Intonation Style").range(0, 1).def(0.7).smoothing(0).group("Left Hand");
    vibShape = b.add("vib.shape").modulatable().name("Vibrato Shaping").range(0, 1).def(0.7).smoothing(0).group("Left Hand");
    metric = b.add("bow.metric").name("Metric Emphasis").range(0, 1).def(0.5).smoothing(0).group("Bow");
    portamento = b.add("finger.portamento").modulatable().name("Portamento").range(0, 1).def(0.3).smoothing(0).group("Left Hand");
    slurRange = b.add("bow.slurRange").name("Slur Range").range(1, 24).integer().def(12).unit("st").group("Bow");
    // Phase 7a: where the mic pair is (Modelled output), in the player's frame.
    micAngle = b.add("mic.angle").modulatable().name("Mic Angle").range(-180, 180).def(0).unit("°").group("Output");
    micElevation = b.add("mic.elevation").modulatable().name("Mic Elevation").range(-30, 90).def(30).unit("°").group("Output");
    // Phase 7b: the pair's distance (far field from 0.4 m until the near field, 7c).
    micDistance = b.add("mic.distance").modulatable().name("Mic Distance").range(0.05, 10).log().def(3).unit("m").group("Output");
    // A player habit (the Philharmonia recordings): bowed notes grow into their level.
    attackSwell = b.add("bow.swell").modulatable().name("Attack Swell").range(0, 1).def(0.22).smoothing(0).group("Bow");
    // A player habit: notes that would be open strings are stopped on the
    // string below, so they can take vibrato.
    avoidOpen = b.add("finger.avoidOpen").name("Avoid Open Strings").choices({"Off", "On"}).def(1).group("Left Hand");
    // Phase 8.2: a wolf eliminator on the cello's main body mode (KB §5.4).
    wolf = b.add("body.wolf").modulatable().name("Wolf Eliminator").range(0, 1).def(0).smoothing(0).group("Instrument");
    // The recorded onsets (cello): a real bow's catch and scratch at each stroke.
    bowCatch = b.add("bow.catch").modulatable().name("Bow Catch").range(0, 2).def(1).smoothing(0).group("Bow");
    // The held tone's bow noise (cello): the measured part the friction's own noise lacks.
    bowNoise = b.add("bow.hairNoise").modulatable().name("Bow Noise").range(0, 2).def(0.2).smoothing(0).group("Bow");
    // Phase 9 (M5): who plays this voice (docs/MODEL.md "Players"). Player 1
    // is the reference player, today's sound; 2-8 are other players of the
    // same instrument, each with their own random choices and habits, a
    // little late and a little out of tune by the amounts below, so two or
    // three voices of one preset sound like a section, not a copy.
    player = b.add("player.number").name("Player").range(1, 8).integer().def(1).group("Player");
    timingSpread = b.add("player.timing").name("Timing Spread").range(0, 50).def(20).unit("ms").smoothing(0).group("Player");
    tuningSpread = b.add("player.tuning").name("Tuning Spread").range(0, 20).def(4).unit("ct").smoothing(0).group("Player");
    vibVariation = b.add("player.vibrato").name("Vibrato Variation").range(0, 100).def(50).unit("%").smoothing(0).group("Player");
    habitVariation = b.add("player.habits").name("Habit Variation").range(0, 100).def(50).unit("%").smoothing(0).group("Player");
    // How freely the strings ring after the bow lifts (docs/MODEL.md "Release").
    releaseRing = b.add("bow.releaseRing").modulatable().name("Release Ring").range(0, 100).def(100).unit("%").smoothing(0).group("Bow");
    // The held tone's slow life: bow and fingers drift (docs/MODEL.md "Tone wander").
    wander = b.add("bow.wander").modulatable().name("Tone Wander").range(0, 100).def(25).unit("%").smoothing(0).group("Bow");
    // Each finger's own slow pitch drift (docs/MODEL.md "Tone wander").
    pitchWander = b.add("finger.wander").modulatable().name("Pitch Wander").range(0, 100).def(6).unit("%").smoothing(0).group("Left Hand");
    // Each string's own colour, fitted per string (docs/MODEL.md "String colour").
    stringColour = b.add("body.stringColour").modulatable().name("String Colour").range(0, 100).def(100).unit("%").smoothing(0).group("Body");
    // Which recordings the violin's body is fitted to (docs/MODEL.md "Body fit").
    bodyFit = b.add("body.fit").name("Body Fit").choices({"VSCO", "Good-sounds"}).def(1).group("Body");
    // Polyphony (docs/MODEL.md "Poly"): Solo is one player (slurs, double
    // stops, rolled chords); Poly gives each key its own player, up to kPoly.
    poly = b.add("chord.poly").name("Polyphony").choices({"Solo", "Poly"}).def(0).group("Bow");
    // Poly's processing load (docs/MODEL.md "Poly"): Light shares one body
    // radiation among the players and keeps players 2-4's untouched strings
    // still (no sympathetic ringing of their own).
    polyLoad = b.add("chord.polyLoad").name("Poly Load").choices({"Full", "Light"}).def(0).group("Bow");
    // Toward the bridge (Contact Point > 0): 0 ordinario (Helmholtz: louder, the same colour), 1 glassy
    // (multiple slipping: the fundamental down, a score's "sul pont."); pont doc §1, §4 (Phase 12.2).
    pontStyle = b.add("bow.pontStyle").modulatable().name("Ponticello Style").range(0, 1).def(1).smoothing(0).group("Bow");
    // Bow Tilt (Phase 12.5; pont doc §1.3): 0 flat hair (a wide ribbon, the force spread: fuller, a
    // little darker, crisper bounce) .. 1 tilted toward the fingerboard (~45 degrees: a narrow ribbon on
    // its edge, brighter near the bridge, softer bounce). 0.5 is the bow before Phase 12.5.
    tilt = b.add("bow.tilt").modulatable().name("Bow Tilt").range(0, 1).def(0.5).smoothing(0).group("Bow");
    // The instrument's EQ (docs/MODEL.md "EQ"): between the body and the mics.
    // The names are what the kit's eq control looks for (API.md §8c).
    eqOn = b.add("eq.on").name("EQ On").toggle().def(0).group("EQ");
    const std::vector<std::string> slopes(std::begin(dsp::kEqSlopeNames), std::end(dsp::kEqSlopeNames));
    eqHp = b.add("eq.hp").modulatable().name("EQ High-pass").range(20, 5000).log().def(20).unit("Hz").smoothing(0).group("EQ");
    eqHpSlope = b.add("eq.hp.slope").name("EQ High-pass Slope").choices(slopes).def(1).group("EQ");
    eqLp = b.add("eq.lp").modulatable().name("EQ Low-pass").range(100, 20000).log().def(20000).unit("Hz").smoothing(0).group("EQ");
    eqLpSlope = b.add("eq.lp.slope").name("EQ Low-pass Slope").choices(slopes).def(1).group("EQ");
    static constexpr const char* kIds[dsp::kEqBands] = {"low", "mid", "high"};
    static constexpr const char* kNames[dsp::kEqBands] = {"Low", "Mid", "High"};
    static constexpr double kHz[dsp::kEqBands] = {250, 1200, 5000};
    Param* const freqs[dsp::kEqBands] = {&eqFreqLow, &eqFreqMid, &eqFreqHigh};
    Param* const gains[dsp::kEqBands] = {&eqGainLow, &eqGainMid, &eqGainHigh};
    Param* const qs[dsp::kEqBands] = {&eqQLow, &eqQMid, &eqQHigh};
    for (int k = 0; k < dsp::kEqBands; ++k) {
      const std::string id = std::string("eq.") + kIds[k], name = std::string("EQ ") + kNames[k];
      *freqs[k] = b.add(id + ".freq").modulatable().name(name + " Freq").range(20, 20000).log().def(kHz[k]).unit("Hz").smoothing(0).group("EQ");
      *gains[k] = b.add(id + ".gain").modulatable().name(name + " Gain").range(-18, 18).def(0).unit("dB").smoothing(0).group("EQ");
      *qs[k] = b.add(id + ".q").modulatable().name(name + " Q").range(0.3, 12).log().def(0.7).smoothing(0).group("EQ");
    }
    // Lighter strings (docs/MODEL.md "Lighter strings"): the strings at the
    // host's rate instead of twice it, and no sympathetic ringing.
    stringRate = b.add("string.rate").name("String Rate").choices({"Full", "Half"}).def(0).group("Instrument");
    sympathy = b.add("string.sympathy").name("Sympathetic Ringing").toggle().def(1).group("Instrument");
  }

  // The key check (checkKeys): the engine tells the page when a rule about
  // the keys breaks (ui/custom.js shows it).
  MessageId keyCheck;
  // Its findings, one per bit of checkKeys' code: Performer::audit's six,
  // then stray, extra voices, pressed again.
  static constexpr int kFindings = 9, kFindRepress = 8;
  static constexpr const char* kFindingNames[kFindings] = {
      "bow.tooManyStrings", "bow.countWrong", "bow.noKey", "bow.stopTooLong", "bow.notHeld",
      "keys.heldTwice",     "keys.stray",     "keys.extraVoices", "keys.repress"};
  DiagId diag_[kFindings];
  void defineMessages(MessageBuilder& b) override {
    keyCheck = b.add("keys.check");
    // The key check's findings, in the kit's diagnostics report too (API.md
    // §10a), in order with the events that led to them: one per bit of
    // checkKeys' code (Performer::audit's six, then stray, extra voices,
    // pressed again). Their names are part of the report: don't rename.
    for (int i = 0; i < kFindings; ++i) diag_[i] = b.diag(kFindingNames[i]);
  }

  std::unique_ptr<Voice> makeVoice() override { return std::make_unique<SilentVoice>(*this); }

  // Version 2: the mod wheel reaches Dynamics through a matrix route instead
  // of a fixed mapping (CC 11 keeps its own). A sound saved before gets the
  // route: the wheel at rest leaves Dynamics where the sound has it, and at the
  // top takes it to full.
  void migratePatch(int from, PatchData& p) override {
    if (from >= 2) return;
    const double amt = std::clamp(1.0 - p.param("bow.dynamics", 0.55), 0.0, 1.0);
    Json route = Json::object();
    route["src"] = "modwheel";
    route["dst"] = "bow.dynamics";
    route["amt"] = std::round(amt * 1e4) / 1e4;
    Json routes = Json::array();
    routes.push(route);
    p.json()["mod"] = routes;
  }

  void prepare(const PrepareInfo& info) override {
    sr_ = info.sampleRate;
    bendRange = info.param("bendRange");
    a4 = info.param("sk.a4");
    pitchOffset = info.param("sk.pitch");
    voiceLevel = info.param("sk.level");
    arpOn = info.param("arp.on");
    keyLevel = info.param("arp.keyLevel");
    seqLevel = info.param("arp.seqLevel");
    seqKeyOn = info.param("arp.keyOn");
    retuned_ = false;
    keysMuted_ = false;
    for (bool& m : muted_) m = false;
    for (float& b : bendOwn_) b = 0.f;
    for (int s = 0; s < kPoly; ++s) curveTo_[s] = curveNow_[s] = 0.f;
    bendLo_ = bendHi_ = bendLast_ = 0.f;
    bendStill_ = 0;
    for (auto& h : noteMod_) h = NoteMod{};
    rendered_ = live_ = 0;
    for (int s = 0; s < kPoly; ++s) {
      levelTo_[s] = levelNow_[s] = 1.f;
      pitchTo_[s] = pitchNow_[s] = 0.f;
    }
    mixOff_ = 0.f;
    // Every instrument is prepared here, so the Instrument switch needs no
    // allocation: it fades one out and the other in (processGlobal).
    for (int k = 0; k < sm::kInstrumentCount; ++k) {
      Body& b = body_[k];
      const sm::InstrumentDef& d = sm::instrumentDef(k);
      b.inst.forgetRate();
      b.inst.prepare(sr_, d);
      b.rad = preparedRadiation(k, sr_);
      // The CC0 library-mic responses (bridge force -> recording): the solo
      // violin, the cello section (KB §12.7). Loaded once per process.
      const LoadedIrs& irs = preparedIrs(k, sr_);
      b.stereoIr.shareImpulse(irs.stereo);
      b.smoothIr.shareImpulse(irs.smooth);
      b.hasAlt = d.altFit != nullptr;
      b.alt = false;
      if (b.hasAlt) {
        b.radAlt = preparedRadiation(k, sr_, 1);
        const LoadedIrs& alt = preparedIrs(k, sr_, 1);
        b.stereoIrAlt.shareImpulse(alt.stereo);
        b.smoothIrAlt.shareImpulse(alt.smooth);
      }
    }
    // Poly's extra players (docs/MODEL.md "Poly"): whole instruments, every
    // instrument type prepared like body_, so neither switch allocates. Their
    // radiations are copies; the Library Mic and the room stay one per voice.
    // Each keeps one instrument and one radiation, of the current type: put
    // through every type here so their buffers are big enough for any, then
    // re-set on the audio thread when the type changes, without allocating
    // (tests/reprepare_tests.cpp).
    for (int k = 0; k < sm::kInstrumentCount; ++k) {
      prepRad_[k] = &preparedRadiation(k, sr_);
      prepRadAlt_[k] = body_[k].hasAlt ? &preparedRadiation(k, sr_, 1) : nullptr;
    }
    for (auto& x : extra_) {
      x.inst.forgetRate();
      for (int k = 0; k < sm::kInstrumentCount; ++k) {
        x.inst.prepare(sr_, sm::instrumentDef(k));
        x.rad = *prepRad_[k];
        if (prepRadAlt_[k]) x.radAlt = *prepRadAlt_[k];
      }
      // Ready as the first type (the default); another is set in the first
      // blocks, by the Instrument switch's path.
      x.inst.prepare(sr_, sm::instrumentDef(0));
      x.rad = *prepRad_[0];
      if (prepRadAlt_[0]) x.radAlt = *prepRadAlt_[0];
      x.def = 0;
      x.pending = false;
      x.switchFade = -1;
    }
    for (auto& st : slot_) st = Slot{};
    for (auto& o : slotOf_) o = -1;
    polyOn_ = polyRun_ = false;
    polyNow_ = 0;
    decayFadeLen_ = std::max(1, static_cast<int>(kDecayedFade * sr_));
    for (int k = 0; k < sm::kInstrumentCount; ++k)
      peakHpA_[k] = std::exp(-2.f * 3.14159265f * sm::instrumentDef(k).radiationLowCut / static_cast<float>(sr_));
    cur_ = 0;
    old_ = -1;
    fade_ = 0;
    fadeLen_ = std::max(1, static_cast<int>(kSwitchFade * sr_));
    tailLen_ = static_cast<int>(kSwitchTail * sr_);
    muteSmooth_ = 0.f;
    radTick_ = 0;
    eqMics_.prepare(static_cast<float>(sr_));
    eqRoom_.prepare(static_cast<float>(sr_));
    eqFx_.prepare(static_cast<float>(sr_));
    eqFx_.reset(false);
    reverb_.prepare(sr_, 1200);  // the kit builds the spaces once per process (API.md §8b)
    queued_ = 0;
    lastDue_ = 0;
    markers_ = 0;
    for (auto& d : noteDelay_) d = 0;
    player_ = 0;  // applied again at the first block
    pc_.noteCents = 0.f;
    blockPos_ = 0;
    clock_ = 0;
    keys_.clear();
    sounding_.clear();
    pedal_ = false;
    arpType_ = 0;
    for (int n = 0; n < 128; ++n) pedalled_[n] = false, keyArp_[n] = 0;
    cutLen_ = std::max(1, static_cast<int>(kCutFade * sr_));
    cut_ = -1;
    checkBad_ = 0;
    extraVoices_ = 0;
    sinceReport_ = 1 << 30;
    repressed_ = -1;
    pitchBend_ = 0.f;
    pressureAt_ = 0.f;
    for (float& g : keyGain_) g = -1.f;
    gainTarget_ = gainNow_ = 1.f;
    gainRate_ = 1.f - std::exp(-1.f / (0.003f * static_cast<float>(sr_)));
  }

  // Every incoming key is routed here, through Keys (model/Keys.h), which
  // decides whether it's a keyswitch, a note or nothing. What passes goes on
  // to the kit's arpeggiator and sequencer (off, they change nothing) and
  // from there to the silent voices and, by ctx.events() in processGlobal
  // (hear()), to the instrument: both hear the same notes.
  void processEvents(EventContext& ctx) override {
    blockPos_ = 0;
    const int pl = std::clamp(static_cast<int>(std::lround(ctx.get(player))), 1, 8);
    setPlayer(pl);
    spreadMs_ = ctx.get(timingSpread);
    late_ = pl > 1 && spreadMs_ > 0.f;
    // Keyswitches: the keys the kit marks (synth.json "keyswitches", C0-B0, the
    // keys as played: Transpose and Scale leave them alone; API.md §4).
    const bool keyswitchesOn = ctx.on(keyswitches);
    transport_ = ctx.transport();
    const int arpNow = ctx.choice(arpOn);
    if (arpNow != arpType_) {
      pedalUp(ctx, 0);  // keys only the pedal held don't carry over
      arpType_ = arpNow;
    }
    // Is the scale a retuned one? A note says only its own pitch, and the
    // scale's root is at the piano's; the kit doesn't tell (SYNTHKIT-PROPOSALS
    // S15). But an event made here gets the scale's pitch for its note (API.md
    // §4c), so twelve on keys no voice can have (-13..-2: -1 is the kit's "no
    // pitch yet"), ahead of the notes, show the whole octave (hear()).
    bool notes = arpNow != 0;
    for (auto& e : ctx.in()) notes = notes || e.isNoteOn();
    if (notes)
      for (int k = kProbeLo; k <= kProbeHi; ++k) {
        MidiEvent m;
        m.type = MidiEvent::Type::PolyPressure;
        m.note = k;
        m.tag = kProbeTag;
        ctx.out(m);
      }
    for (auto& e : ctx.in()) {
      if (e.isNoteOn() || e.isNoteOff()) {
        // A multi's zone by note (highest, lowest) gave this note to another key
        // or voice after its key went up, with the pedal holding it for the
        // arpeggiator (below): it goes now (API.md §5b, MidiEvent::moved).
        if (e.isNoteOff() && e.moved && pedalled_[e.note & 127]) {
          pedalled_[e.note & 127] = false;
          ctx.out(e);
          continue;
        }
        const double t = static_cast<double>(clock_ + e.sample) / sr_;
        int replaced = -1;
        const auto route = e.isNoteOn() ? keys_.press(e.note, e.channel, t, keyswitchesOn && e.keyswitch, &replaced) : keys_.release(e.note, e.channel);
        if (route == sm::Keys::Route::Keyswitch) {
          // Keyswitches set a parameter (the page and host follow) and don't sound:
          // C0 Auto, C#0 to E0 the strings lowest to highest (String);
          // F0 Arco, F#0 Martelé, G0 Spiccato, G#0 Tremolo, A0 Pizzicato, A#0 Harmonics, B0 Sautillé.
          // A late Player's instrument takes the switch in its place among its
          // late notes (a marker), so a note pressed before it plays as pressed.
          // The marker goes the notes' way, to keep its place among them.
          if (e.isNoteOn()) {
            const int k = e.note - sm::Keys::kKeyswitchLow;
            if (k < 5) ctx.setParam(stringSel, static_cast<float>(k));
            else ctx.setParam(artic, static_cast<float>(k - 5));
            if (late_ || markers_ > 0) {
              ctx.out(marker(k, e.sample));
              ++markers_;
            }
          }
          continue;
        }
        if (route == sm::Keys::Route::Ignore) continue;
        const int n = e.note & 127;
        if (route == sm::Keys::Route::Repress) {
          // A key pressed again while down: its release never arrived (or two
          // sources overlap). The voices let go of the earlier press, so the
          // page shows one; the instrument restrikes (hear() skips this
          // note-off, by its tag); the key check reports it.
          MidiEvent off = NoteOff{e.note, replaced};
          off.tag = kRepressTag;
          off.sample = e.sample;
          ctx.out(off);
          // (Two keys a scale locks onto one note look the same from here;
          // the page leaves those out: ui/custom.js.)
          repressed_ = e.note;
          ctx.diag(diag_[kFindRepress], e.note, keys_.downCount(), e.channel);
        }
        if (e.isNoteOn()) {
          // A key the pedal held for the arpeggiator, pressed again: its
          // waiting note-off goes once the new press is in, so the phrase
          // carries on. The sequencer's key sounds itself: it ends first.
          const bool waiting = pedalled_[n];
          pedalled_[n] = false;
          MidiEvent off = pedalOff_[n];
          off.sample = e.sample;
          if (waiting && arpType_ != 1) ctx.out(off);
          ctx.out(e);
          if (waiting && arpType_ == 1) ctx.out(off);
          keyArp_[n] = static_cast<uint8_t>(arpType_);
        } else if (pedal_ && !e.moved && arpType_ != 0 && keyArp_[n] == arpType_) {
          pedalled_[n] = true;  // the pedal holds it (below), unless it moved to another key
          pedalOff_[n] = e;
        } else {
          ctx.out(e);
        }
        continue;
      }
      // The instrument has no pedals: keep them from the silent voices too, or
      // the page would show keys held that the instrument has let go. The
      // sustain pedal does hold the arpeggiator's and sequencer's keys, as in
      // the kit (API.md §4b): their note-offs wait here until it comes up.
      if (e.isCC(64)) {
        const bool down = e.value >= 0.5f;
        if (pedal_ && !down) pedalUp(ctx, e.sample);
        pedal_ = down;
        continue;
      }
      if (e.isCC(66)) continue;
      if (e.isCC(120) || e.isCC(123)) {
        keys_.clear();  // the kit lets its voices go too
        for (bool& p : pedalled_) p = false;
      }
      ctx.out(e);
    }
  }

  // The sustain pedal comes up (or the arpeggiator changes): the keys it held go.
  void pedalUp(EventContext& ctx, int sample) {
    for (int n = 0; n < 128; ++n)
      if (pedalled_[n]) {
        pedalled_[n] = false;
        MidiEvent off = pedalOff_[n];
        off.sample = sample;
        ctx.out(off);
      }
  }

  // A late Player's keyswitch on its way to the queue: pressure on no note,
  // which no voice hears. k: 0-4 String, 5-11 Articulation.
  static constexpr uint32_t kSwitchTag = 0x534d4b53, kRepressTag = 0x534d5250, kProbeTag = 0x534d5043, kExactTag = 0x534d4558;
  static constexpr int kProbeLo = -13, kProbeHi = -2;
  static MidiEvent marker(int k, int sample) {
    MidiEvent m;
    m.type = MidiEvent::Type::PolyPressure;
    m.note = -1;
    m.tag = kSwitchTag;
    m.cc = k;
    m.sample = sample;
    return m;
  }

  // The events the voices were just given (API.md §4a), at this block's first
  // sample: they go on queue_, which processGlobal plays at each one's own time.
  // The queue keeps due times in samples since prepare (due_), so a Player's
  // late notes can wait past this block; an undelayed event is due now.
  void hear(const MidiEvent& e) {
    if (e.type == MidiEvent::Type::PolyPressure && e.tag == kProbeTag) {  // the scale's pitch for a key (processEvents)
      if (e.note == kProbeLo) probe_ = false;
      probe_ = probe_ || std::fabs(e.pitch - e.note) > 1e-4;
      if (e.note == kProbeHi) retuned_ = probe_;
      return;
    }
    if (e.type == MidiEvent::Type::PolyPressure && e.tag == kSwitchTag) {
      MidiEvent m = e;
      m.note = e.cc;
      if (!enqueue(m, std::max(clock_, lastDue_), e.cc < 5 ? kKindString : kKindArtic)) --markers_;
      return;
    }
    if (e.isNoteOn() || e.isNoteOff()) {
      const int n = e.note & 127;
      // A late Player's note starts (and ends) its delay after the key or the
      // step; the voices follow at once. Nothing overtakes: each event is due
      // no earlier than the one queued before it.
      if (e.isNoteOn()) {
        // The arpeggiator, turned off, hands back the keys still down. One
        // that isn't (only the pedal held it) doesn't sound.
        if (!e.input && !e.arp && !keys_.down(n)) return;
        MidiEvent g = e;
        g.tag = retuned_ ? kExactTag : 0;
        if (!e.arp) {
          keyEvent_[n] = g;
          muted_[n] = keysMuted_;
          if (keysMuted_) return;  // the sequencer's held keys are switched off
        }
        startNote(g);
        return;
      } else {
        if (e.tag == kRepressTag) return;  // the earlier press of a Repress: the instrument restrikes
        if (!e.arp && muted_[n]) {
          muted_[n] = false;
          return;
        }
        if (!sounding_.off(n, e.arp)) return;
      }
      enqueue(e, std::max(clock_ + noteDelay_[n], lastDue_));
      return;
    }
    if (e.isCC(120) || e.isCC(123)) {
      sounding_.clear();
      for (bool& m : muted_) m = false;
      dropLateNotes();  // a late Player's waiting notes go too
    }
    if (e.type == MidiEvent::Type::PitchBend) {  // where the wheel has been (bendCurve)
      bendLast_ = e.value;
      bendLo_ = std::min(bendLo_, e.value);
      bendHi_ = std::max(bendHi_, e.value);
      bendStill_ = 0;
    }
    enqueue(e, std::max(clock_, lastDue_));
  }
  // A note on its way to the instrument, a late Player's after its delay.
  void startNote(MidiEvent e) {
    const int n = e.note & 127;
    sounding_.on(n, e.arp);
    noteDelay_[n] = late_ ? lateness(spreadMs_) : 0;
    if (arpType_ == 2) {
      // The sequencer's Key and Seq Level, which the kit gives its voices:
      // here the note's level, as a zone's gain is (noteGain).
      const float db = seqDb_[e.arp ? 1 : 0];
      e.gain *= db <= -60.f ? 0.f : std::pow(10.f, 0.05f * db);
    }
    enqueue(e, std::max(clock_ + noteDelay_[n], lastDue_));
  }
  // The sequencer's Key Sound switch (arp.keyOn), which the kit gives its
  // voices as a fade. Here a key that is off isn't bowed at all, so the
  // player has only the sequence; switched while keys are held, they end or
  // start as if let go or pressed.
  void muteKeys(bool mute) {
    if (mute == keysMuted_) return;
    keysMuted_ = mute;
    for (int n = 0; n < 128; ++n) {
      if (mute && sounding_.keyDown(n)) {
        muted_[n] = true;
        if (sounding_.off(n, false)) enqueue(NoteOff{n, keyEvent_[n].channel}, std::max(clock_ + noteDelay_[n], lastDue_));
      } else if (!mute && muted_[n]) {
        muted_[n] = false;
        startNote(keyEvent_[n]);
      }
    }
  }
  int mutedKeys() const {
    int k = 0;
    for (bool m : muted_) k += m;
    return k;
  }

  // Queue an event for the instrument, in sample order (stable: events at the
  // same sample keep their order). Full (512 events in one host block, which
  // shouldn't happen): a note-off takes the place of the latest event that
  // isn't one, so no key is left down; anything else is dropped.
  bool enqueue(const MidiEvent& e, int64_t due, uint8_t kind = kKindMidi) {
    int at = queued_;
    if (queued_ == kQueue) {
      if (!(kind == kKindMidi && e.isNoteOff())) return false;
      for (at = queued_ - 1; at >= 0 && kind_[at] == kKindMidi && queue_[at].isNoteOff(); --at) {}
      if (at < 0) return false;
      if (kind_[at] != kKindMidi) --markers_;
      for (int k = at; k + 1 < queued_; ++k) move(k + 1, k);
      at = --queued_;
    }
    while (at > 0 && due_[at - 1] > due) {
      move(at - 1, at);
      --at;
    }
    queue_[at] = e;
    due_[at] = due;
    kind_[at] = kind;
    ++queued_;
    lastDue_ = std::max(lastDue_, due);
    return true;
  }
  void move(int from, int to) {
    queue_[to] = queue_[from];
    due_[to] = due_[from];
    kind_[to] = kind_[from];
  }
  // Stop all sound / All notes off: a late Player's waiting notes are
  // dropped (their keys are already up); switches and controllers stay.
  void dropLateNotes() {
    int w = 0;
    lastDue_ = clock_;
    for (int k = 0; k < queued_; ++k) {
      if (kind_[k] == kKindMidi && (queue_[k].isNoteOn() || queue_[k].isNoteOff())) continue;
      move(k, w);
      lastDue_ = std::max(lastDue_, due_[w]);
      ++w;
    }
    queued_ = w;
  }

  void handle(const MidiEvent& e, uint8_t kind = kKindMidi) {
    if (kind != kKindMidi) {  // a late Player's keyswitch, in its place
      if (kind == kKindString) strView_ = e.note;
      else articView_ = e.note - 5;
      pc_.forcedString = strView_ - 1;
      pc_.articulation = articView_;
      --markers_;
      return;
    }
    if (polyOn_ && (e.isNoteOn() || e.isNoteOff())) {
      if (e.isNoteOn() && cut_ >= 0) finishCut();
      polyNote(e);
      return;
    }
    auto& p = body_[cur_].inst.performer();
    if (e.isNoteOn()) {
      if (cut_ >= 0) finishCut();  // a note straight after Stop all sound plays
      // The meter only while a transport plays (the kit's clock always runs).
      const auto& t = transport_;
      p.setMeter(t.playing ? sm::metricStrength(e.beat - t.barStart, t.timeSigNum, t.timeSigDen) : -1.f);
      pc_.noteCents = noteError();
      // The note starts with its own modulated settings, and at its own pitch
      // offset unless the bow is already on a string.
      playerControls(pc_, e.note, 0);
      instrumentControls(e.note);
      if (!p.bowing()) pc_.pitchMod = pitchNow_[0] = pitchTo_[0];
      if (!p.bowing()) curveNow_[0] = curveTo_[0];
      p.noteOn(e.note, e.vel, pc_, static_cast<float>(e.pitch), e.tag == kExactTag);
      noteGain(e.note, e.gain);
    } else if (e.isNoteOff()) {
      playerControls(pc_, p.followingWithout(e.note), 0);  // back to a key still down: that note's settings
      p.noteOff(e.note, e.type == MidiEvent::Type::NoteOff && e.vel > 0.f ? e.vel : 64.f / 127.f, pc_);
      noteGain(e.note, -1.f);
    } else if (e.type == MidiEvent::Type::PitchBend) {
      pitchBend_ = e.value;
    } else if (e.type == MidiEvent::Type::ChannelPressure || e.type == MidiEvent::Type::PolyPressure) {
      pressureAt_ = e.value;
    } else if (e.isCC(123)) {
      p.allNotesOff();  // All notes off: the bow lifts, the strings ring on
      polyAllOff();
      for (float& g : keyGain_) g = -1.f;
    } else if (e.isCC(120)) {
      for (float& g : keyGain_) g = -1.f;
      // Stop all sound: the strings fade over kCutFade, then are reset (the
      // body and room ring out their short tails).
      p.allNotesOff();
      polyAllOff();
      if (cut_ < 0) cut_ = 0;
    }
  }

  // A zone's gain (MidiEvent::gain, API.md §5b: a multi's fades and zone
  // levels): plain volume, the owner's choice, so it never touches the bow
  // (less force would change the tone). Each key down keeps its note-on's
  // gain (-1: up), and the instrument's output, the bridge force before the
  // body (so the room follows), is scaled by the loudest key down's, ramped
  // over ~3 ms between overlapping notes (gainNow_), set at once for a note
  // with no other key down. With no key down it keeps the last: a ringing
  // string stays at its note's level. Outside a multi every gain is 1 and the
  // ramp stays exactly at 1.
  void noteGain(int note, float gain) {
    if (note < 0 || note > 127) return;
    float before = -1.f;  // the loudest other key down
    for (int n = 0; n < 128; ++n)
      if (n != note) before = std::max(before, keyGain_[n]);
    keyGain_[note] = gain;
    const float most = std::max(before, gain);
    if (most < 0.f) return;
    gainTarget_ = most;
    // A note with no other key down starts at its own level (no ramp into
    // its attack); between overlapping notes the level ramps.
    if (gain >= 0.f && before < 0.f) gainNow_ = gain;
  }

  // The end of Stop all sound: the strings (and the performer) start afresh.
  void finishCut() {
    body_[cur_].inst.reset();
    for (auto& x : extra_) x.inst.reset();
    cut_ = -1;
  }

  // The key check, once per control block: rules that hold however the
  // keys are played (the notes sounding needn't match the keys down: a
  // slur, a rolled chord, a ringing string all differ).
  // - the performer's own (Performer::audit): the bow on at most two
  //   strings, never with no key down, on notes that are keys down;
  // - the two listeners agree: every note the instrument holds is sounding
  //   (Keys::strayHeld, once every queued event has been played), and the
  //   page shows no more voices than presses
  //   routed to it, for more than kExtraVoicesFor (the voices follow each
  //   event at its own sample, so they can lag for up to a host block).
  // - a key pressed again while down (Keys' Repress): its release never
  //   arrived, or two sources overlap; already handled (the earlier press
  //   ends), reported because a lost release is what made the note stick.
  // A new break is posted to the page (keys.check: code, note, keys down,
  // voices shown; at most once a second) and, where it's safe, repaired: a
  // stray key is let go, a bow left on with no key down is lifted. The
  // tests (key_tests, performer_fuzz) run the same rules and never trip
  // them, so a report means a path no test reaches: tell Claude.
  enum : int { kCheckStray = 64, kCheckExtraVoices = 128, kCheckRepress = 256 };
  void checkKeys(GlobalContext& ctx, int frames) {
    // Each player's own rules (in Solo, the one player); in Poly a key a
    // player was taken from is down but held by none, which is no break.
    const int players = polyRun_ ? kPoly : 1;
    int note = -1, bad = 0, stray = -1, strayAt = 0, auditBad[kPoly] = {};
    for (int s = 0; s < players; ++s) {
      auto& p = inst(s).performer();
      int n = -1;
      auditBad[s] = p.audit(n);
      if (auditBad[s] != 0) bad |= auditBad[s], note = n;
      // sounding_ has a late Player's notes before the performer does
      // (queue_): compare them only once the queue has caught up.
      const int st = queued_ == 0 ? sounding_.strayHeld(p) : -1;
      if (st >= 0 && stray < 0) stray = st, strayAt = s;
    }
    if (stray >= 0) bad |= kCheckStray, note = stray;
    if (repressed_ >= 0) bad |= kCheckRepress, note = repressed_;
    const int shown = ctx.activeVoices();
    extraVoices_ = shown > sounding_.voices() + mutedKeys() ? std::min(extraVoices_ + frames, 1 << 30) : 0;
    if (extraVoices_ > static_cast<int>(kExtraVoicesFor * sr_)) bad |= kCheckExtraVoices;
    sinceReport_ = std::min(sinceReport_ + frames, 1 << 30);
    // Each new finding into the kit's report (the repress was logged where it
    // happened, in processEvents). value: keys down, or voices shown.
    for (int i = 0; i < kFindRepress; ++i)
      if ((bad & ~checkBad_ & (1 << i)) != 0)
        ctx.diag(diag_[i], note, (1 << i) == kCheckExtraVoices ? shown : keys_.downCount(), 0);
    if ((bad & ~checkBad_) != 0 && sinceReport_ > static_cast<int>(sr_)) {
      ctx.post(keyCheck, {static_cast<float>(bad), static_cast<float>(note), static_cast<float>(keys_.downCount()),
                          static_cast<float>(shown)});
      sinceReport_ = 0;
      repressed_ = -1;  // reported (a repress waits for the next report otherwise)
    }
#ifdef SM_KEYCHECK_STRICT
    // Test builds only (CMakeLists.txt): a break stops the render, so the
    // stress test fails on it. A re-press is about the input (a sequencer's
    // overlapping notes make them), not a bug, so it doesn't count.
    if ((bad & ~kCheckRepress) != 0) {
      std::fprintf(stderr, "key check: rules 0x%x broken (note %d)\n", bad, note);
      std::abort();
    }
#endif
    checkBad_ = bad;
    if (stray >= 0) {
      inst(strayAt).performer().noteOff(stray, 64.f / 127.f, pcOf(strayAt));
      if (polyRun_ && slotOf_[stray] == strayAt) slotOf_[stray] = -1, slot_[strayAt].key = -1;
    }
    for (int s = 0; s < players; ++s)
      if (auditBad[s] & (sm::Performer::kAuditBowWithoutKey | sm::Performer::kAuditStopTooLong)) inst(s).performer().allNotesOff();
  }

  void processGlobal(GlobalContext& ctx, Buffer& io) override {
    seqDb_[0] = ctx.get(keyLevel);
    seqDb_[1] = ctx.get(seqLevel);
    muteKeys(arpType_ == 2 && !ctx.on(seqKeyOn));
    for (const auto& e : ctx.events()) hear(e);
    // The instrument's inputs have no kit smoothing (smoothing(0)): they step
    // at the controller's own sample, the same for any host block size, and
    // the performer smooths them on its own fixed clock. Bowing is chaotic
    // enough that block-dependent smoothing would change the notes.
    // The Instrument switch: held notes stop; the old instrument's sound fades
    // over kSwitchFade and its body (library mic or radiation) rings out
    // over kSwitchTail, then it is reset, ready for next time. A switch
    // during a fade waits for it.
    const int want = std::clamp(ctx.choice(instrument), 0, sm::kInstrumentCount - 1);
    if (want != cur_ && old_ < 0) {
      old_ = cur_;
      body_[old_].inst.performer().allNotesOff();
      // Poly's extra players keep one instrument each: one still sounding
      // fades over kSwitchFade (where player 0's old instrument rings out),
      // then each is set to the new type, one a block (switchExtras). The
      // keys still down don't sound on the new one (their releases are ignored).
      for (int s = 1; s < kPoly; ++s) {
        Extra& x = extra_[s - 1];
        x.inst.performer().allNotesOff();
        if (polyRun_ && !slot_[s].asleep) x.switchFade = 0;
        x.pending = true;
      }
      if (polyRun_) {
        slot_[0].oldOn = !slot_[0].asleep;
        for (int s = 0; s < kPoly; ++s) {
          slot_[s].asleep = s == 0 || extra_[s - 1].switchFade < 0;  // player 0's new instrument is at rest
          slot_[s].quiet = 0;
          slot_[s].key = -1;
        }
        for (auto& o : slotOf_) o = -1;
      }
      cur_ = want;
      fade_ = 0;
      trim_ = 0.f;
    }
    switchExtras();
    // Polyphony: switching stops the held notes (as the Instrument switch
    // does); the players' strings ring on. Poly's loop runs while Poly is on
    // or an extra player still sounds, so Solo runs exactly as before.
    polyLight_ = ctx.choice(polyLoad) == 1;
    const bool half = ctx.choice(stringRate) == 1, ring = ctx.on(sympathy);
    for (Body& b : body_) {
      b.inst.setHalfRate(half);
      b.inst.setSympathy(ring);
    }
    for (auto& x : extra_) {
      x.inst.setHalfRate(half);
      x.inst.setSympathy(ring && !polyLight_);
    }
    const bool wantPoly = ctx.choice(poly) == 1;
    if (wantPoly != polyOn_) {
      polyOn_ = wantPoly;
      for (int s = 0; s < kPoly; ++s) inst(s).performer().allNotesOff();
      for (auto& st : slot_) st.key = -1;
      for (auto& o : slotOf_) o = -1;
      for (float& g : keyGain_) g = -1.f;
      if (polyOn_ && !polyRun_) {
        polyRun_ = true;
        slot_[0].asleep = asleep_;
        slot_[0].quiet = quiet_;
        slot_[0].gain = gainTarget_;
        slot_[0].gainNow = gainNow_;
        slot_[0].oldOn = old_ >= 0;
      }
    }
    bendStill_ = std::min(bendStill_ + io.frames, 1 << 30);
    if (bendStill_ > static_cast<int>(kBendMemory * sr_)) bendLo_ = bendHi_ = bendLast_;
    noteModulation(ctx);
    const int lead = leadNote();
    atAdd_ = ctx.get(atPressure) * pressureAt_;
    pc_.velSens = ctx.get(velSens);
    pc_.avoidOpen = ctx.choice(avoidOpen) != 0;
    pc_.legato = ctx.on(legato);
    pc_.slurRange = ctx.get(slurRange);
    pc_.releaseMode = ctx.choice(releaseMode);
    // String and Articulation as the instrument has them: a late Player takes
    // keyswitches in order among its waiting notes (handle()), so its view
    // follows the parameters only when no switch is waiting.
    if (markers_ == 0) {
      strView_ = ctx.choice(stringSel);
      articView_ = ctx.choice(artic);
    }
    pc_.forcedString = strView_ - 1;
    pc_.articulation = articView_;
    intonStyle_ = ctx.get(intonStyle);
    pc_.metric = ctx.get(metric);
    pc_.chordWindow = ctx.get(chordWindow);
    pc_.rollTime = ctx.get(rollTime);
    pc_.a4 = ctx.get(a4);
    setPlayer(std::clamp(static_cast<int>(std::lround(ctx.get(player))), 1, 8));
    tuningSpread_ = ctx.get(tuningSpread);
    vibVary_ = 0.01f * ctx.get(vibVariation);
    habitVary_ = 0.01f * ctx.get(habitVariation);
    playerControls(pc_, polyRun_ ? slot_[0].last : lead, 0);
    if (polyRun_)
      for (int s = 1; s < kPoly; ++s) playerControls(polyPc_[s], slot_[s].last, s);
    instrumentControls(lead);
    static constexpr sm::FrictionModel kModels[3] = {sm::FrictionModel::Thermal, sm::FrictionModel::Classic, sm::FrictionModel::Enhanced};
    ic_.friction = kModels[std::clamp(ctx.choice(friction), 0, 2)];
    ic_.intonation = ctx.get(intonation);
    ic_.intonStyle = ctx.get(intonStyle);
    {
      // Body Fit: the newly chosen radiation starts from rest.
      const bool alt = ctx.get(bodyFit) >= 0.5f;
      for (int k = 0; k < sm::kInstrumentCount; ++k) {
        Body& b = body_[k];
        if (b.hasAlt && b.alt != alt) {
          b.alt = alt;
          b.radiation().reset();
          for (auto& x : extra_)
            if (x.def == k) (alt ? x.radAlt : x.rad).reset();
        }
      }
    }
    // The mute goes on over ~80 ms (it's put on by hand), on the samples'
    // own clock below.
    const float muteTarget = ctx.on(mute) ? 1.f : 0.f;
    sm::RadiationSettings rs;
    rs.hillHz = ic_.hillHz;
    rs.resonance = modulated(lead, kD_resonance);
    rs.width = modulated(lead, kD_width);
    rs.micAz = modulated(lead, kD_micAngle);
    rs.micEl = modulated(lead, kD_micElevation);
    rs.micDist = modulated(lead, kD_micDistance);
    rs.a0 = modulated(lead, kD_a0);
    rs.nasal = modulated(lead, kD_nasal);
    rs.brilliance = modulated(lead, kD_brilliance);
    rs.softness = modulated(lead, kD_softness);
    rs.voice = 0.01f * modulated(lead, kD_voice);
    const int mode = ctx.choice(output);
    const float bendSt = ctx.get(bendRange);
    Body& cb = body_[cur_];
    const float gain = cb.inst.def().outputGain;
    Body* ob = old_ >= 0 ? &body_[old_] : nullptr;

    int qi = 0;
    if (polyRun_) {
      qi = polyLoop(io, rs, mode, bendSt, muteTarget);
    } else
    for (int i = 0; i < io.frames; ++i) {
      const int pos = blockPos_ + i;
      while (qi < queued_ && due_[qi] <= clock_ + i) {
        handle(queue_[qi], kind_[qi]);
        ++qi;
      }
      bendSmooth_ += (pitchBend_ - bendSmooth_) * 0.004f;
      curveNow_[0] += (curveTo_[0] - curveNow_[0]) * 0.004f;
      pc_.bend = bendSmooth_ * bendSt + curveNow_[0] * bendSt;
      pitchNow_[0] += (pitchTo_[0] - pitchNow_[0]) * 0.004f;
      pc_.pitchMod = pitchNow_[0];
      if (radTick_ == 0) {
        muteSmooth_ += (muteTarget - muteSmooth_) * 0.18f;  // per 16 samples: ~80 ms at 48 kHz
        if (std::fabs(muteTarget - muteSmooth_) < 1e-3f) muteSmooth_ = muteTarget;
        ic_.mute = muteSmooth_;
        rs.mute = muteSmooth_;
        cb.radiation().control(swayed(rs, cb.inst.performer()));
        if (ob) ob->radiation().control(swayed(rs, ob->inst.performer()));
      }
      radTick_ = (radTick_ + 1) & 15;
      // Asleep (below): the instrument runs its performer only, and wakes
      // itself on the sample anything touches a string.
      bool awake = !asleep_;
      float force = cb.inst.process(pc_, ic_, awake) * gain;
      if (!awake) {
        feedL_[i & 31] = feedR_[i & 31] = 0.f;
        continue;
      }
      asleep_ = false;
      gainNow_ += (gainTarget_ - gainNow_) * gainRate_;
      force *= gainNow_;
      levelNow_[0] += (levelTo_[0] - levelNow_[0]) * gainRate_;
      force *= levelNow_[0];
      if (cut_ >= 0) {
        // Stop all sound: a raised-cosine fade of the strings, then a reset.
        force *= 0.5f + 0.5f * std::cos(3.14159265f * static_cast<float>(cut_) / static_cast<float>(cutLen_));
        if (++cut_ >= cutLen_) finishCut();
      }
      float l = 0.f, r = 0.f;
      play(cb, mode, force, l, r, feedL_[i & 31], feedR_[i & 31]);
      if (ob) {
        // The old instrument: its force fades (a raised cosine), then its
        // body rings out with no input.
        float of = 0.f;
        if (fade_ < fadeLen_) {
          const float g = 0.5f + 0.5f * std::cos(3.14159265f * static_cast<float>(fade_) / static_cast<float>(fadeLen_));
          of = ob->inst.process(pc_, ic_) * ob->inst.def().outputGain * g;
        }
        float ol = 0.f, orr = 0.f, fa = 0.f, fb = 0.f;
        play(*ob, mode, of, ol, orr, fa, fb);
        l += ol;
        r += orr;
        feedL_[i & 31] += fa;
        feedR_[i & 31] += fb;
        if (++fade_ >= fadeLen_ + tailLen_) {
          ob->inst.reset();
          ob->rad.reset();
          if (ob->hasAlt) ob->radAlt.reset();
          old_ = -1;
          ob = nullptr;
        }
      }
      io.left[i] += l;
      io.right[i] += r;
    }
    // Drop the events handled in this sub-block.
    if (qi > 0) {
      for (int k = qi; k < queued_; ++k) move(k, k - qi);
      queued_ -= qi;
    }
    blockPos_ += io.frames;
    clock_ += io.frames;
    checkKeys(ctx, io.frames);
    if (polyRun_) polySlots(io.frames);
    eqFx_.set(ctx.on(eqOn) && !ctx.fxBypassed());
    // Still asleep at the end of the sub-block: it was silent throughout, and
    // so is the room's tail (it fell asleep under kSleepLevel), so there's no
    // room or trim to run.
    if (asleep_) {
      eqFx_.skip(io.frames);
      return;
    }
    instrumentEq(ctx, io, lead, mode);

    // Room. The Modelled output feeds it the violin's power response (the
    // radiation's room channels, KB §12.3e: what the room hears is the sound
    // radiated every way, smoother and darker than the mic's view); the other
    // outputs feed it what they play. In a multi playing into the shared
    // room (API.md §5b, ctx.bus().shared) that feed goes to the kit's bus
    // instead, and the voice's own reverb only rings out what it had.
    const BusInfo bus = ctx.bus();
    const bool shared = bus.shared;
    // The lead note's own share of the Room's modulation goes on top of the
    // ramp every voice sees.
    const Ramp mixAll = ctx.ramp(roomMix);
    const float mix0 = mixOff_;
    mixOff_ = modulated(lead, kD_roomMix) - global_[kD_roomMix];
    const struct {
      const Ramp& r;
      float a, d;
      float at(int i) const { return a == 0.f && d == 0.f ? r.at(i) : std::clamp(r.at(i) + a + d * static_cast<float>(i + 1), 0.f, 100.f); }
    } mix{mixAll, mix0, (mixOff_ - mix0) / static_cast<float>(std::max(1, io.frames))};
    const int n = std::min(io.frames, 32);
    const int space = shared ? std::clamp(bus.space, 0, 4) : ctx.choice(roomSpace);
    bool on = false;
    for (int i = 0; i < n; ++i) {
      dryL_[i] = mode == 3 ? feedL_[i] : io.left[i];
      dryR_[i] = mode == 3 ? feedR_[i] : io.right[i];
      wetL_[i] = wetR_[i] = 0.f;
      on = on || (!shared && mix.at(i) > 0);
    }
    dsp::Reverb::Settings st{ctx.choice(roomSpace), 1.f, 1.f, 50.f, 8.f, 0.f, 90.f, 11000.f, on};
    if (reverb_.process(st, dryL_, dryR_, wetL_, wetR_, n))
      for (int i = 0; i < n; ++i) {
        io.left[i] += mix.at(i) * 0.01f * kWet * wetL_[i];
        io.right[i] += mix.at(i) * 0.01f * kWet * wetR_[i];
      }
    // Distance (Modelled): the direct sound fell as 1/r in the radiation, the
    // room didn't. Re-gain the total as an engineer would, so the loudness
    // stays about the same and only the balance moves: power (d0^2 + W m^2)
    // / (d^2 + W m^2), d = the direct gain re the reference distance, m the
    // room level as a fraction of Room 100%, W the space's wet/direct power
    // at 100% (measured, kRoomPower). In the shared room, m is the bus's
    // level in those terms (kSend: its default is Room 20%) and W scales with
    // its Decay (the tail's energy goes as its length). The part's send isn't
    // in BusInfo, so the trim takes it as 0 dB: a send moves the balance.
    float g0 = 1.f, g1 = 1.f;
    if (mode == 3) {
      const float d = cb.radiation().directGain();
      float wm0, wm1;
      if (shared) {
        const float m = 0.2f * bus.wetGain / kBusWetDefault;
        wm0 = wm1 = kRoomPower[cur_][space] * std::max(bus.decay, 0.f) * m * m;
      } else {
        const float w = kRoomPower[cur_][space];
        wm0 = w * 0.0001f * mix.at(0) * mix.at(0);
        wm1 = w * 0.0001f * mix.at(n - 1) * mix.at(n - 1);
      }
      const float t0 = std::sqrt((1.f + wm0) / (d * d + wm0)), t1 = std::sqrt((1.f + wm1) / (d * d + wm1));
      g0 = trim_ > 0.f ? trim_ : t0;
      g1 = t1;
      trim_ = t1;
    } else {
      trim_ = 0.f;
    }
    // The shared room's feed: the room's input, at the level that makes the
    // bus at its default as wet as Room 20% (kSend, kBusTrimDb), trimmed like the
    // direct sound.
    // The kit applies the voice's level, pan, mute, solo and send to it.
    if (shared) {
      Buffer sb = ctx.send();
      const float level = kSend * std::pow(10.f, kBusTrimDb[cur_][space] / 20.f);
      for (int i = 0; i < n; ++i) {
        const float g = level * (g0 + (g1 - g0) * static_cast<float>(i + 1) / static_cast<float>(n));
        sb.add(i, g * dryL_[i], g * dryR_[i]);
      }
    }
    if (mode == 3)
      for (int i = 0; i < n; ++i) {
        const float g = g0 + (g1 - g0) * static_cast<float>(i + 1) / static_cast<float>(n);
        io.left[i] *= g;
        io.right[i] *= g;
      }
    if (polyRun_) polySleep(io);
    else sleepCheck(io);
  }

 private:
  // Players (docs/MODEL.md "Players"; Phase 9 M5). Player 1 is the reference
  // player: nothing here touches it. Another player has its own random
  // generators (Instrument::seed), fixed traits from its number (traits_:
  // offsets in -1..1 for vibrato rate and width and three habits, and how
  // late it tends to be), and per-note lateness and tuning error from its own
  // stream. The settings scale them: Vibrato and Habit Variation, Timing and
  // Tuning Spread. Spread of onsets between players: tens of ms (Rasch 1979;
  // 49 ms SD in a string trio, Wing et al. 2014); performers differ mostly in
  // how strongly each habit is applied (player doc §4, KTH rules).
  void playerStyle(sm::PerformerControls& c, const float* t) const {
    const float vv = vibVary_, hv = habitVary_;
    c.vibRate = std::max(0.5f, c.vibRate + 0.6f * vv * t[0]);              // ±0.6 Hz at 100%
    c.vibDepth = c.vibDepth * std::max(0.f, 1.f + 0.3f * vv * t[1]);      // ±30%
    c.intonStyle = std::clamp(c.intonStyle + 0.3f * hv * t[2], 0.f, 1.f);  // ±0.3 of each habit
    c.vibShape = std::clamp(c.vibShape + 0.3f * hv * t[3], 0.f, 1.f);
    c.portamento = std::clamp(c.portamento + 0.3f * hv * t[4], 0.f, 1.f);
  }
  float vibVary_ = 0.f, habitVary_ = 0.f, intonStyle_ = 0.7f, atAdd_ = 0.f;

  // ---- Modulation (docs/MODEL.md "Modulation") ----
  // The kit evaluates the matrix per voice (a note's velocity, its own LFO...)
  // and globally (those counting as 0). The instrument plays in
  // processGlobal, so each silent voice leaves its note's values here. Once
  // a key is up its voice is gone, but the string may ring on: the note keeps
  // what was its own (the difference from the global values as the voice ended),
  // and global sources go on moving under it.
  struct NoteMod {
    float v[kDstCount] = {};    // as the note's voice has them, while live
    float own[kDstCount] = {};  // v less the global value
    bool live = false, any = false;
  };
  NoteMod noteMod_[128];
  float global_[kDstCount] = {};
  static constexpr int kMaxRendered = 64;
  uint8_t renderedNotes_[kMaxRendered] = {}, liveNotes_[kMaxRendered] = {};
  int rendered_ = 0, live_ = 0;
  float levelTo_[4] = {1.f, 1.f, 1.f, 1.f}, levelNow_[4] = {1.f, 1.f, 1.f, 1.f};  // Voice Level, per player
  float pitchTo_[4] = {}, pitchNow_[4] = {};                                       // Pitch Offset, semitones
  float mixOff_ = 0.f;  // the lead note's own part of Room, %

 public:
  // From a silent voice's render: before processGlobal in the same block.
  void noteValues(VoiceContext& ctx) {
    const int n = ctx.key() & 127;
    if (rendered_ >= kMaxRendered) return;
    for (int k = 0; k < kDstCount; ++k) noteMod_[n].v[k] = ctx.get(this->*kDst[k].param);
    bendSeen_[n] = ctx.bend();
    renderedNotes_[rendered_++] = static_cast<uint8_t>(n);
  }

 private:
  // Once per block: the global values, and which notes have a voice.
  void noteModulation(GlobalContext& ctx) {
    for (int k = 0; k < kDstCount; ++k) global_[k] = ctx.get(this->*kDst[k].param);
    for (int i = 0; i < live_; ++i) noteMod_[liveNotes_[i]].live = false;
    for (int i = 0; i < rendered_; ++i) {
      NoteMod& m = noteMod_[renderedNotes_[i]];
      m.live = true;
      m.any = false;
      for (int k = 0; k < kDstCount; ++k) {
        m.own[k] = m.v[k] - global_[k];
        m.any = m.any || m.own[k] != 0.f;
      }
      liveNotes_[i] = renderedNotes_[i];
      bendCurve(renderedNotes_[i]);
    }
    live_ = rendered_;
    rendered_ = 0;
  }
  // An automation curve in the bend wheel's place (sk.bend, API.md §4b) moves
  // no event: only the note's voice sees it, in ctx.bend(), which is otherwise
  // the wheel, smoothed. So a bend the wheel hasn't been near lately
  // (kBendMemory) is a curve's, and this note keeps the difference, also as it
  // rings on after its voice.
  void bendCurve(int n) {
    const float b = bendSeen_[n];
    bendOwn_[n] = b < bendLo_ - 1e-3f || b > bendHi_ + 1e-3f ? b - bendLast_ : 0.f;
  }
  static constexpr double kBendMemory = 0.05;  // s: the kit's smoothing (~4 ms) has settled well within it
  // A destination as a note has it (-1: no note, the global value).
  float modulated(int note, int k) const {
    if (note < 0) return global_[k];
    const NoteMod& m = noteMod_[note & 127];
    if (m.live) return m.v[k];
    return m.any ? std::clamp(global_[k] + m.own[k], kDst[k].lo, kDst[k].hi) : global_[k];
  }
  // The note that sets what the whole instrument shares (body, mics, room,
  // noises): Solo's player's, or Poly's last pressed.
  int leadNote() {
    if (!polyRun_) return body_[cur_].inst.performer().following();
    int best = 0;
    for (int s = 1; s < kPoly; ++s)
      if (slot_[s].last >= 0 && (slot_[best].last < 0 || slot_[s].pressT > slot_[best].pressT)) best = s;
    return slot_[best].last;
  }
  // What a player (s: 0, or Poly's 1..3) plays its note with: the settings as
  // the note modulates them, then the player's own style. Everything else in
  // the controls is the voice's (pc_).
  void playerControls(sm::PerformerControls& c, int note, int s) {
    if (s > 0) {
      const float cents = c.noteCents, bend = c.bend, pitch = c.pitchMod;
      c = pc_;
      c.noteCents = cents;
      c.bend = bend;
      c.pitchMod = pitch;
    }
    c.dynamics = modulated(note, kD_dynamics);
    c.pressure = std::clamp(modulated(note, kD_pressure) + atAdd_, -1.f, 1.f);
    c.contact = modulated(note, kD_contact);
    c.pontStyle = modulated(note, kD_pontStyle);
    c.tilt = modulated(note, kD_tilt);
    c.bite = modulated(note, kD_bite);
    c.swell = modulated(note, kD_attackSwell);
    c.bowChange = modulated(note, kD_bowChange);
    c.releaseRing = modulated(note, kD_releaseRing) * 0.01f;
    c.wander = modulated(note, kD_wander) * 0.01f;
    c.pitchWander = modulated(note, kD_pitchWander) * 0.01f;
    c.tremoloRate = modulated(note, kD_tremRate);
    c.vibDepth = modulated(note, kD_vibDepth);
    c.vibRate = modulated(note, kD_vibRate);
    c.vibDelay = modulated(note, kD_vibDelay);
    c.vibShape = modulated(note, kD_vibShape);
    c.shiftTime = modulated(note, kD_shiftTime);
    c.portamento = modulated(note, kD_portamento);
    c.intonStyle = intonStyle_;
    if (player_ != 1) playerStyle(c, traits_);
    if (s > 0) playerStyle(c, slot_[s].traits);
    pitchTo_[s] = modulated(note, kD_pitchOffset);
    curveTo_[s] = note >= 0 ? bendOwn_[note & 127] : 0.f;
    levelTo_[s] = modulated(note, kD_voiceLevel);
  }
  // What the instrument's players share, as the lead note has it.
  void instrumentControls(int note) {
    ic_.noise = modulated(note, kD_noise);
    ic_.stringColour = modulated(note, kD_stringColour) * 0.01f;
    ic_.coupling = modulated(note, kD_coupling);
    ic_.slideNoise = modulated(note, kD_slideNoise);
    ic_.wolf = modulated(note, kD_wolf);
    ic_.bowCatch = modulated(note, kD_bowCatch);
    ic_.bowNoise = modulated(note, kD_bowNoise);
    // Bridge Hill is the violin's hill frequency; other instruments scale
    // it to their own (the cello's ~1.6 kHz at the default).
    ic_.hillHz = modulated(note, kD_hill) * (body_[cur_].inst.def().hill.hz / 2600.f);
  }

  // A new Player number: its generators and traits (fixed by the number).
  void setPlayer(int pl) {
    if (pl != player_) {
      player_ = pl;
      for (auto& b : body_) b.inst.seed(static_cast<uint32_t>(pl - 1));
      // Poly's extra players: seeds past the Player numbers' (0-7), so no
      // two players of any voice share one, and a style of their own each.
      for (int s = 1; s < kPoly; ++s) {
        const uint32_t sd = 8u + static_cast<uint32_t>((pl - 1) * (kPoly - 1) + (s - 1));
        extra_[s - 1].seed = sd;
        extra_[s - 1].inst.seed(sd);
        uint32_t g = sd * 0x85ebca6bu ^ 0x27d4eb2fu;
        auto u = [&g]() {
          g ^= g >> 16;
          g *= 0x7feb352du;
          g ^= g >> 15;
          g *= 0x846ca68bu;
          g ^= g >> 16;
          return static_cast<float>(g >> 8) * (1.f / 16777216.f);
        };
        for (float& t : slot_[s].traits) t = 2.f * u() - 1.f;
        slot_[s].tuneLean = 2.f * u() - 1.f;
        slot_[s].rng = g | 1u;
      }
      uint32_t h = static_cast<uint32_t>(pl) * 0x85ebca6bu ^ 0xc2b2ae35u;
      auto uni = [&h]() {
        h ^= h >> 16;
        h *= 0x7feb352du;
        h ^= h >> 15;
        h *= 0x846ca68bu;
        h ^= h >> 16;
        return static_cast<float>(h >> 8) * (1.f / 16777216.f);
      };
      for (float& t : traits_) t = 2.f * uni() - 1.f;
      lean_ = 0.25f + 0.35f * uni();  // how late this player tends to be, 0.25..0.6 of the spread
      tuneLean_ = 2.f * uni() - 1.f;  // and which way their tuning leans
      rngP_ = h | 1u;
    }
  }
  float playerUni() {
    rngP_ = rngP_ * 1664525u + 1013904223u;
    return static_cast<float>(rngP_ >> 8) * (1.f / 16777216.f);
  }
  // How late this note starts, in samples: within 0..Timing Spread, around the
  // player's own lean (a triangular spread of ±half the range about it).
  int64_t lateness(float spreadMs) {
    const float u = playerUni() + playerUni() - 1.f;
    const float f = std::clamp(lean_ + 0.5f * u, 0.f, 1.f);
    return static_cast<int64_t>(f * spreadMs * 0.001f * static_cast<float>(sr_) + 0.5f);
  }
  // This note's tuning error, cents: within about ±Tuning Spread (triangular)
  // plus a quarter of it the player's way.
  float noteError() {
    if (player_ == 1 || tuningSpread_ <= 0.f) return 0.f;
    const float u = playerUni() + playerUni() - 1.f;
    return tuningSpread_ * (u + 0.25f * tuneLean_);
  }
  int player_ = 0;  // 0: not yet applied (prepare)

  // ---- Poly (docs/MODEL.md "Poly") ----
  // Polyphony Poly: each key its own player, up to kPoly. Player 0 is the
  // voice's own instrument (body_), so Solo is untouched; players 1..3 are
  // whole instruments of their own (extra_), each with its own radiation
  // (the Modelled output's sway follows each player). The Library Mic, the
  // Pickup and the room are linear and the same for every player, so they
  // take the players' sum once per voice.
  static constexpr int kPoly = 4;
  struct Extra {
    sm::Instrument inst;            // of type `def` (-1: not yet set)
    sm::Radiation rad, radAlt;      // its radiation; radAlt: Body Fit's second (the violin)
    int def = -1;
    bool pending = true;            // to be set to the current type (switchExtras)
    int switchFade = -1;            // samples into its fade at an Instrument switch (-1: none)
    uint32_t seed = 8;              // its random generators' seed (setPlayer)
  };
  const sm::Radiation* prepRad_[sm::kInstrumentCount] = {};     // the prepared radiations (preparedRadiation), copied from
  const sm::Radiation* prepRadAlt_[sm::kInstrumentCount] = {};
  struct Slot {
    int key = -1;        // the key this player holds (-1: none)
    int last = -1;       // the note it last played
    double pressT = 0.0, releaseT = 0.0;  // when (s, the voice's clock)
    float gain = 1.f, gainNow = 1.f;      // its key's zone gain, ramped
    bool asleep = true, oldOn = false;    // at rest; its old instrument fading (the Instrument switch)
    int quiet = 0;                        // samples quiet
    float peak = 0.f;                     // its loudest sample this block
    float notePeak = 0.f;                 // its loudest sample since its last note-on
    int below = 0;                        // samples its note has been kDecayedDb under its peak, released
    int fade = -1;                        // samples into its fade to sleep (-1: none)
    float traits[5] = {};                 // style: vibrato rate, width, three habits (as a Player's)
    bool shareRad = false;                // plays through player 0's radiation (Poly Load Light, set at its note-on)
    float hpX = 0.f, hpY = 0.f, hpX2 = 0.f, hpY2 = 0.f;  // its force above the body's low cut, two poles (its level while sharing)
    int radTail = 0;                      // samples left of its own radiation ringing out (after it began sharing)
    float tuneLean = 0.f;
    uint32_t rng = 1;
  };
  Extra extra_[kPoly - 1];
  Slot slot_[kPoly];
  int8_t slotOf_[128];  // the player holding each key (-1: none)
  sm::PerformerControls polyPc_[kPoly];  // players 1..3's controls (player 0 plays pc_)
  bool polyOn_ = false;   // Polyphony is Poly
  bool polyRun_ = false;  // Poly's loop runs (Poly, or an extra player still sounds)
  bool polyLight_ = false;  // Poly Load is Light
  float peakHpA_[sm::kInstrumentCount] = {};  // per instrument: a one-pole high-pass's coefficient at its radiation's low cut
  int64_t polyNow_ = 0;   // the sample being played (for the players' press and release times)
  int decayFadeLen_ = 960;  // samples: a died-away player's fade to sleep (kDecayedFade)

  // A player's instrument and its type (player 0: the voice's, body_).
  sm::Instrument& inst(int s) { return s == 0 ? body_[cur_].inst : extra_[s - 1].inst; }
  int defOf(int s) const { return s == 0 ? cur_ : extra_[s - 1].def; }
  const sm::PerformerControls& pcOf(int s) const { return s == 0 ? pc_ : polyPc_[s]; }
  sm::Radiation& radOf(int s) {
    if (s == 0) return body_[cur_].radiation();
    const Extra& x = extra_[s - 1];
    return body_[x.def].alt && prepRadAlt_[x.def] ? extra_[s - 1].radAlt : extra_[s - 1].rad;
  }
  // One sample of a player's bridge force through its own radiation (play()'s
  // Modelled branch, per player).
  void radiate(int s, float force, float& l, float& r, float& ra, float& rb) {
    radOf(s).process(force * radGain(s), l, r, ra, rb);
  }
  float radGain(int s) const {
    const int k = defOf(s);
    const sm::InstrumentDef& d = body_[k].inst.def();
    return body_[k].alt && d.altFit ? d.altFit->radiationGain : d.radiationGain;
  }
  // An extra player not of the current type (an Instrument switch, or
  // never set) is set to it once any fade is over: one a block, so the work
  // (a few hundred microseconds) is spread out. Allocation-free: its buffers
  // were sized for every type in prepare.
  void switchExtras() {
    for (int s = 1; s < kPoly; ++s) {
      Extra& x = extra_[s - 1];
      if (!x.pending || x.switchFade >= 0) continue;
      if (x.def != cur_) {
        x.inst.prepare(sr_, sm::instrumentDef(cur_));
        x.inst.seed(x.seed);
        x.rad = *prepRad_[cur_];
        if (prepRadAlt_[cur_]) x.radAlt = *prepRadAlt_[cur_];
        x.def = cur_;
      }
      x.pending = false;
      slot_[s].asleep = true;
      slot_[s].last = -1;
      slot_[s].radTail = 0;
      return;
    }
  }
  bool ready(int s) const { return s == 0 || (!extra_[s - 1].pending && extra_[s - 1].switchFade < 0); }

  // A player's tuning error for its next note, cents: as a Player's
  // (noteError), from its own stream.
  float slotNoteError(int s) {
    if (tuningSpread_ <= 0.f) return 0.f;
    Slot& st = slot_[s];
    auto uni = [&st]() {
      st.rng = st.rng * 1664525u + 1013904223u;
      return static_cast<float>(st.rng >> 8) * (1.f / 16777216.f);
    };
    const float u = uni() + uni() - 1.f;
    return tuningSpread_ * (u + 0.25f * st.tuneLean);
  }
  // Which player takes a key: one that holds no key, the one whose last note
  // is nearest (the same note first: that player plays it again; a line
  // stays with its player; ties: the latest to let go); else the one holding
  // the oldest key, which it leaves for this one.
  int pickSlot(int note) {
    int best = -1, bestD = 0;
    for (int s = 0; s < kPoly; ++s) {
      const Slot& st = slot_[s];
      if (st.key >= 0 || !ready(s)) continue;
      const int d = st.last < 0 ? 1000 : std::abs(st.last - note);
      if (best < 0 || d < bestD || (d == bestD && st.releaseT > slot_[best].releaseT)) best = s, bestD = d;
    }
    if (best >= 0) return best;
    best = 0;
    for (int s = 1; s < kPoly; ++s)
      if (ready(s) && slot_[s].pressT < slot_[best].pressT) best = s;
    return best;
  }
  // A note-on or note-off in Poly.
  void polyNote(const MidiEvent& e) {
    const int n = e.note & 127;
    const double t = static_cast<double>(polyNow_) / sr_;
    if (e.isNoteOn()) {
      int s = slotOf_[n];
      if (s < 0) s = pickSlot(n);
      Slot& st = slot_[s];
      auto& p = inst(s).performer();
      if (st.key >= 0 && st.key != n) {
        // Taken from the oldest key: the player leaves it (the bow lifts as at
        // a key-up; the string rings) and plays the new one. The key stays
        // down, held by no one: its release goes nowhere.
        p.noteOff(st.key, 64.f / 127.f, pcOf(s));
        slotOf_[st.key] = -1;
      }
      const auto& tr = transport_;
      p.setMeter(tr.playing ? sm::metricStrength(e.beat - tr.barStart, tr.timeSigNum, tr.timeSigDen) : -1.f);
      sm::PerformerControls& c = s == 0 ? pc_ : polyPc_[s];
      c.noteCents = s == 0 ? noteError() : slotNoteError(s);
      playerControls(c, n, s);  // the note starts with its own modulated settings
      instrumentControls(n);
      if (!p.bowing()) c.pitchMod = pitchNow_[s] = pitchTo_[s];
      if (!p.bowing()) curveNow_[s] = curveTo_[s];
      p.noteOn(n, e.vel, pcOf(s), static_cast<float>(e.pitch), e.tag == kExactTag);
      // Poly Load, from this note: Light plays an extra player through player
      // 0's radiation, its own ringing out what it had (kSwitchTail).
      if (s > 0 && st.shareRad != polyLight_) {
        st.radTail = polyLight_ && !st.asleep ? tailLen_ : 0;
        st.shareRad = polyLight_;
      }
      // Zone gain, per player: at once for a player at rest, ramped otherwise.
      st.gain = e.gain >= 0.f ? e.gain : 1.f;
      if (st.asleep) st.gainNow = st.gain;
      st.key = n;
      st.last = n;
      st.pressT = t;
      st.notePeak = 0.f;
      st.below = 0;
      st.fade = -1;
      slotOf_[n] = static_cast<int8_t>(s);
    } else {
      const int s = slotOf_[n];
      if (s < 0) return;  // taken by another key, or never played
      inst(s).performer().noteOff(n, e.type == MidiEvent::Type::NoteOff && e.vel > 0.f ? e.vel : 64.f / 127.f, pcOf(s));
      slotOf_[n] = -1;
      slot_[s].key = -1;
      slot_[s].releaseT = t;
    }
  }
  // All notes off / Stop all sound: every player lets go.
  void polyAllOff() {
    for (int s = 1; s < kPoly; ++s) extra_[s - 1].inst.performer().allNotesOff();
    for (auto& st : slot_) st.key = -1;
    for (auto& o : slotOf_) o = -1;
  }

  // Poly's sample loop (processGlobal's, for every player). Returns the
  // events handled.
  int polyLoop(Buffer& io, sm::RadiationSettings& rs, int mode, float bendSt, float muteTarget) {
    int qi = 0;
    Body& cb = body_[cur_];
    Body* ob = old_ >= 0 ? &body_[old_] : nullptr;
    for (int i = 0; i < io.frames; ++i) {
      polyNow_ = clock_ + i;
      while (qi < queued_ && due_[qi] <= clock_ + i) {
        handle(queue_[qi], kind_[qi]);
        ++qi;
      }
      bendSmooth_ += (pitchBend_ - bendSmooth_) * 0.004f;
      const float wheel = bendSmooth_ * bendSt;
      for (int s = 0; s < kPoly; ++s) {
        pitchNow_[s] += (pitchTo_[s] - pitchNow_[s]) * 0.004f;
        curveNow_[s] += (curveTo_[s] - curveNow_[s]) * 0.004f;
        sm::PerformerControls& c = s == 0 ? pc_ : polyPc_[s];
        c.bend = wheel + curveNow_[s] * bendSt;
        c.pitchMod = pitchNow_[s];
      }
      // Poly Load Light (latched per player at its note-on): the sharing
      // players and player 0 play through player 0's radiation, once.
      bool sharing = false, sharerAwake = false;
      for (int s = 1; s < kPoly; ++s)
        if (slot_[s].shareRad) {
          sharing = true;
          sharerAwake = sharerAwake || !slot_[s].asleep;
        }
      if (radTick_ == 0) {
        muteSmooth_ += (muteTarget - muteSmooth_) * 0.18f;
        if (std::fabs(muteTarget - muteSmooth_) < 1e-3f) muteSmooth_ = muteTarget;
        ic_.mute = muteSmooth_;
        rs.mute = muteSmooth_;
        for (int s = 0; s < kPoly; ++s) {
          const Slot& st = slot_[s];
          if (defOf(s) < 0) continue;
          const bool run = s == 0 ? !st.asleep || sharerAwake : st.shareRad ? st.radTail > 0 : !st.asleep;
          if (run) radOf(s).control(swayed(rs, inst(s).performer()));
        }
        if (ob && slot_[0].oldOn) ob->radiation().control(swayed(rs, ob->inst.performer()));
      }
      radTick_ = (radTick_ + 1) & 15;
      float cutGain = 1.f;
      if (cut_ >= 0) cutGain = 0.5f + 0.5f * std::cos(3.14159265f * static_cast<float>(cut_) / static_cast<float>(cutLen_));
      float l = 0.f, r = 0.f, fa = 0.f, fb = 0.f, sum = 0.f, oldSum = 0.f, shared = 0.f;
      bool any = false, sharedOn = false;
      for (int s = 0; s < kPoly; ++s) {
        Slot& st = slot_[s];
        Extra* x = s > 0 ? &extra_[s - 1] : nullptr;
        if (x && x->def < 0) continue;                       // never set: nothing to play yet
        if (x && x->pending && x->switchFade < 0) continue;  // waiting to be set to the new type, at rest
        bool awake = !st.asleep;
        float f = inst(s).process(pcOf(s), ic_, awake) * body_[defOf(s)].inst.def().outputGain;
        if (awake) {
          if (st.asleep) st.gainNow = st.gain;
          st.asleep = false;
          any = true;
          st.gainNow += (st.gain - st.gainNow) * gainRate_;
          f *= st.gainNow * cutGain;
          levelNow_[s] += (levelTo_[s] - levelNow_[s]) * gainRate_;
          f *= levelNow_[s];
          if (st.fade >= 0) f *= 0.5f + 0.5f * std::cos(3.14159265f * static_cast<float>(st.fade) / static_cast<float>(decayFadeLen_));
          if (x && x->switchFade >= 0)
            f *= 0.5f + 0.5f * std::cos(3.14159265f * static_cast<float>(x->switchFade) / static_cast<float>(fadeLen_));
          float pk;
          if (mode == 3 && sharing && (s == 0 || st.shareRad)) {
            shared += f * radGain(s);
            sharedOn = true;
            // Its level (for its sleep) without a radiation of its own: the
            // force above the body's low cut, where the radiation passes it
            // (else a low open string's strong fundamental in the force, which
            // the body hardly radiates, keeps it awake much longer).
            const float a = peakHpA_[defOf(s)];
            st.hpY = a * (st.hpY + f - st.hpX);
            st.hpX = f;
            st.hpY2 = a * (st.hpY2 + st.hpY - st.hpX2);
            st.hpX2 = st.hpY;
            pk = std::fabs(st.hpY2);
          } else if (mode == 3) {
            float sl = 0.f, sr = 0.f, sa = 0.f, sb = 0.f;
            radiate(s, f, sl, sr, sa, sb);
            l += sl, r += sr, fa += sa, fb += sb;
            pk = std::max(std::fabs(sl), std::fabs(sr));
          } else {
            sum += f;
            pk = std::fabs(f);
          }
          st.peak = std::max(st.peak, pk);
          bool rest = false;
          if (st.fade < 0) {
            st.notePeak = std::max(st.notePeak, pk);
          } else if (++st.fade >= decayFadeLen_) {
            rest = true;  // died away and faded out
          }
          if (x && x->switchFade >= 0 && ++x->switchFade >= fadeLen_) {
            rest = true;  // the Instrument switch: faded out, to be set to the new type
            x->switchFade = -1;
          }
          if (rest) {
            // Its strings to rest and its radiation with them; it sleeps, its
            // performer carrying on.
            inst(s).silence();
            // (a radiation others play through rings on: Poly Load Light)
            if (!(s == 0 ? sharing : st.shareRad)) radOf(s).reset();
            st.asleep = true;
            st.fade = -1;
            st.below = st.quiet = 0;
            st.hpX = st.hpY = st.hpX2 = st.hpY2 = 0.f;
          }
        }
        if (x && st.radTail > 0) {
          // Its own radiation rings out what it had (it plays through player
          // 0's now).
          if (mode == 3) {
            float sl = 0.f, sr = 0.f, sa = 0.f, sb = 0.f;
            radOf(s).process(0.f, sl, sr, sa, sb);
            l += sl, r += sr, fa += sa, fb += sb;
          }
          if (--st.radTail == 0) radOf(s).reset();
        }
        if (s == 0 && ob && st.oldOn) {
          // Player 0's old instrument (body_): the force fades (a raised
          // cosine), then its radiation rings out with no input.
          float of = 0.f;
          if (fade_ < fadeLen_) {
            const float g = 0.5f + 0.5f * std::cos(3.14159265f * static_cast<float>(fade_) / static_cast<float>(fadeLen_));
            of = ob->inst.process(pc_, ic_) * ob->inst.def().outputGain * g;
          }
          if (mode == 3) {
            float ol = 0.f, orr = 0.f, oa = 0.f, obb = 0.f;
            play(*ob, 3, of, ol, orr, oa, obb);
            l += ol, r += orr, fa += oa, fb += obb;
          } else {
            oldSum += of;
          }
        }
      }
      if (any) asleep_ = false;
      if (sharedOn) {
        float sl = 0.f, sr = 0.f, sa = 0.f, sb = 0.f;
        radOf(0).process(shared, sl, sr, sa, sb);
        l += sl, r += sr, fa += sa, fb += sb;
      }
      if (mode != 3) {
        // The Library Mic and the Pickup take every player's sum (an extra
        // player fading out of the old type plays through the new type's:
        // 30 ms).
        if (any) play(cb, mode, sum, l, r, fa, fb);
        if (ob) {
          float ol = 0.f, orr = 0.f, oa = 0.f, obb = 0.f;
          play(*ob, mode, oldSum, ol, orr, oa, obb);
          l += ol, r += orr;
        }
      }
      if (cut_ >= 0 && ++cut_ >= cutLen_) finishCut();
      if (ob && ++fade_ >= fadeLen_ + tailLen_) {
        ob->inst.reset();
        slot_[0].oldOn = false;
        ob->rad.reset();
        if (ob->hasAlt) ob->radAlt.reset();
        old_ = -1;
        ob = nullptr;
      }
      feedL_[i & 31] = fa;
      feedR_[i & 31] = fb;
      io.left[i] += l;
      io.right[i] += r;
    }
    return qi;
  }
  // Each player sleeps on its own (as the voice does, Sleep): its sound under
  // kSleepLevel for kSleepAfter, no key, no bow. Once Poly is off and every
  // extra player sleeps, Solo's loop takes over again.
  void polySlots(int frames) {
    bool extrasAsleep = true;
    for (int s = 0; s < kPoly; ++s) {
      Slot& st = slot_[s];
      const bool released = st.key < 0 && !inst(s).performer().bowing() && cut_ < 0;
      const bool quiet = st.peak < kSleepLevel && released;
      // (Voice Level's dips, a tremolo's, aren't the note dying away.)
      // Released and died away: kDecayedDb under its note's peak for
      // kDecayedFor, it fades out (kDecayedFade) and sleeps, long before
      // kSleepLevel (seconds sooner on the cello's open strings).
#ifndef SM_NO_SLEEP
      const bool decayed = released && !st.asleep && st.notePeak > 0.f && st.peak < st.notePeak * kDecayedRatio * std::min(1.f, levelNow_[s]);
      st.below = decayed ? st.below + frames : 0;
      if (st.fade < 0 && st.below >= static_cast<int>(kDecayedFor * sr_)) st.fade = 0;
#endif
      st.peak = 0.f;
      st.quiet = quiet ? std::min(st.quiet + frames, 1 << 30) : 0;
#ifndef SM_NO_SLEEP
      if (st.quiet >= static_cast<int>(kSleepAfter * sr_)) st.asleep = true;
#endif
      if (s > 0 && (!st.asleep || st.oldOn || st.radTail > 0)) extrasAsleep = false;
    }
    if (!polyOn_ && extrasAsleep && !slot_[0].oldOn) {
      polyRun_ = false;
      asleep_ = slot_[0].asleep;
      quiet_ = slot_[0].quiet;
      gainTarget_ = gainNow_ = slot_[0].gainNow;
    }
  }
  // The voice sleeps once every player does and its room has gone quiet.
  void polySleep(const Buffer& io) {
    float peak = 0.f;
    for (int i = 0; i < io.frames; ++i) peak = std::max(peak, std::max(std::fabs(io.left[i]), std::fabs(io.right[i])));
    bool all = true;
    for (const Slot& st : slot_) all = all && st.asleep && !st.oldOn && st.radTail == 0;
    const bool quiet = all && peak < kSleepLevel && keys_.downCount() == 0 && sounding_.voices() == 0 && old_ < 0 && cut_ < 0 && queued_ == 0;
    quiet_ = quiet ? std::min(quiet_ + io.frames, 1 << 30) : 0;
#ifndef SM_NO_SLEEP
    if (quiet_ >= static_cast<int>(kSleepAfter * sr_)) asleep_ = true;
#endif
  }
  float traits_[5] = {};
  float lean_ = 0.f, tuneLean_ = 0.f, tuningSpread_ = 0.f;
  uint32_t rngP_ = 1;
  // The queue's events: due time and kind (a MIDI event, or a late Player's
  // String or Articulation switch).
  static constexpr uint8_t kKindMidi = 0, kKindString = 1, kKindArtic = 2;
  int64_t lastDue_ = 0;
  int64_t noteDelay_[128] = {};
  int markers_ = 0;  // keyswitch markers on their way or queued
  bool late_ = false;
  float spreadMs_ = 0.f;
  // The arpeggiator: the notes sounding, and the keys the pedal holds for it.
  sm::Sounding sounding_;
  int arpType_ = 0;
  float seqDb_[2] = {};         // Key Level, Seq Level
  bool pedal_ = false;
  bool pedalled_[128] = {};     // up, its note-off waiting for the pedal
  MidiEvent pedalOff_[128];
  uint8_t keyArp_[128] = {};    // arp.on as each key was pressed
  int strView_ = 0, articView_ = 0;

  // A radiation as prepared (its modes built and calibrated: a quarter of a
  // part's start-up) depends only on the instrument and the sample rate, so
  // every part of a multi, and every plugin instance, copies one built once.
  // prepare() may lock and allocate (API.md §4a); this is its only lock.
  // fit 1: the instrument's second body fit (InstrumentDef::altFit).
  static const sm::Radiation& preparedRadiation(int k, double sr, int fit = 0) {
    struct Entry {
      int k, fit;
      double sr;
      std::unique_ptr<sm::Radiation> rad;
    };
#if !defined(__wasi__)  // the page's engine is single-threaded (no std::mutex there)
    static std::mutex lock;
    std::lock_guard<std::mutex> hold(lock);
#endif
    static std::vector<Entry> built;
    for (const Entry& e : built)
      if (e.k == k && e.fit == fit && e.sr == sr) return *e.rad;
    const sm::InstrumentDef& d = sm::instrumentDef(k);
    auto rad = std::make_unique<sm::Radiation>();
    // (its calibration computed ahead at 44.1 and 48 kHz: model/data/RadiationCalib.h)
    const bool alt = fit == 1 && d.altFit;
    rad->prepare(static_cast<float>(sr), alt ? d.altFit->radiationHz : d.radiationHz, alt ? d.altFit->radiationDb : d.radiationDb,
                 alt ? d.altFit->radiationCount : d.radiationCount, d.bodySeed ^ 0x9e3779b9u, d.hill.hz, d.radiationLowCut, d.shape,
                 sm::data::radiationCalib(alt ? d.altFit->name : d.name, static_cast<float>(sr)));
    built.push_back({k, fit, sr, std::move(rad)});
    return *built.back().rad;
  }

  // The library-mic responses, loaded (IRs resampled, partitions
  // transformed): the same for every voice, so loaded once per process, and
  // each voice's convolvers share them (wa::Convolver::shareImpulse, API.md
  // §8a: read-only, with state of their own).
  struct LoadedIrs {
    int k, fit;
    double sr;
    wa::Convolver stereo, smooth;
  };
  static const LoadedIrs& preparedIrs(int k, double sr, int fit = 0) {
#if !defined(__wasi__)
    static std::mutex lock;
    std::lock_guard<std::mutex> hold(lock);
#endif
    static std::vector<std::unique_ptr<LoadedIrs>> built;
    for (const auto& e : built)
      if (e->k == k && e->fit == fit && e->sr == sr) return *e;
    auto made = std::make_unique<LoadedIrs>();
    LoadedIrs& e = *made;
    e.k = k;
    e.fit = fit;
    e.sr = sr;
    {
      // The CC0 library-mic responses (bridge force -> recording): the solo
      // violin, the cello section (KB §12.7).
      const LibraryIr& ir = fit == 1 && kLibraryIrAlt[k].left ? kLibraryIrAlt[k] : kLibraryIr[k];
      auto l = resampleIr(ir.left, ir.leftLen, ir.rate, sr);
      auto r = resampleIr(ir.right, ir.rightLen, ir.rate, sr);
      auto m = resampleIr(ir.smooth, ir.smoothLen, ir.rate, sr);
      // The IRs are peak-normalised; scale so their sum keeps a level that is
      // independent of the sample rate.
      const float rateGain = static_cast<float>(48000.0 / sr);
      for (auto* v : {&l, &r, &m})
        for (float& x : *v) x *= rateGain;
      const std::size_t n = std::max(l.size(), r.size());
      l.resize(n, 0.f);
      r.resize(n, 0.f);
      const float* st[2] = {l.data(), r.data()};
      e.stereo.setImpulse(st, 2, static_cast<int>(n), sr, false);
      const float* mo[1] = {m.data()};
      e.smooth.setImpulse(mo, 1, static_cast<int>(m.size()), sr, false);
    }
    built.push_back(std::move(made));
    return *built.back();
  }

  // Sleep (docs/MODEL.md "Sleep"): once the instrument's whole sound (strings,
  // body, room) has stayed under kSleepLevel for kSleepAfter with no key down,
  // no bow on a string, no Instrument switch fading and no Stop all sound in
  // progress, it sleeps: only the performer runs, until something touches a
  // string. An idle voice of a multi then costs next to nothing, and so does
  // a silent single instrument.
  static constexpr float kSleepLevel = 3.2e-6f;  // -110 dBFS
  // Poly: a released player's note counts as died away 60 dB under its own
  // peak (its reverberation-time point), held for kDecayedFor; then it fades
  // over kDecayedFade and sleeps (docs/MODEL.md "Poly").
  static constexpr float kDecayedRatio = 1e-3f;  // -60 dB
  static constexpr double kDecayedFor = 0.05;    // s
  static constexpr double kDecayedFade = 0.02;   // s
  static constexpr double kSleepAfter = 0.5;   // s
  // The instrument's EQ (docs/MODEL.md "EQ"): on what leaves the body, before
  // the mics and the room. The body is linear and nothing after it reaches
  // the strings, so filtering the force and filtering each thing that hears it
  // are the same: here the mics' two channels and (Modelled) the room's two,
  // once for every player. The Library Mic's and the Pickup's room hears what
  // they play, which has been through it already.
  void instrumentEq(GlobalContext& ctx, Buffer& io, int lead, int mode) {
    if (eqFx_.stopped()) {
      eqMics_.reset();
      eqRoom_.reset();
    }
    if (!eqFx_.active()) return;
    dsp::Eq::Settings st;
    st.lowCutHz = modulated(lead, kD_eqHp);
    st.lowCutSlope = ctx.choice(eqHpSlope);
    st.highCutHz = modulated(lead, kD_eqLp);
    st.highCutSlope = ctx.choice(eqLpSlope);
    for (int k = 0; k < dsp::kEqBands; ++k)
      st.band[k] = {modulated(lead, kD_eqFreq + k), modulated(lead, kD_eqGain + k), modulated(lead, kD_eqQ + k)};
    const int n = std::min(io.frames, 32);
    float g[32], dry[4][32];
    float* const ch[4] = {io.left, io.right, feedL_, feedR_};
    const int channels = mode == 3 ? 4 : 2;
    for (int i = 0; i < n; ++i) g[i] = eqFx_.next();
    for (int c = 0; c < channels; ++c) std::copy(ch[c], ch[c] + n, dry[c]);
    eqMics_.process(st, io.left, io.right, n);
    if (mode == 3) eqRoom_.process(st, feedL_, feedR_, n);
    for (int c = 0; c < channels; ++c)
      for (int i = 0; i < n; ++i) ch[c][i] = dry[c][i] + (ch[c][i] - dry[c][i]) * g[i];
  }
  dsp::Eq eqMics_, eqRoom_;
  dsp::FxSwitch eqFx_;

  void sleepCheck(const Buffer& io) {
    float peak = 0.f;
    for (int i = 0; i < io.frames; ++i) peak = std::max(peak, std::max(std::fabs(io.left[i]), std::fabs(io.right[i])));
    const bool quiet = peak < kSleepLevel && keys_.downCount() == 0 && sounding_.voices() == 0 && old_ < 0 && cut_ < 0 && queued_ == 0 &&
                       !body_[cur_].inst.performer().bowing();
    quiet_ = quiet ? std::min(quiet_ + io.frames, 1 << 30) : 0;
#ifndef SM_NO_SLEEP
    if (quiet_ >= static_cast<int>(kSleepAfter * sr_)) asleep_ = true;
#endif
  }
  bool asleep_ = false;
  int quiet_ = 0;

  // One instrument with its own body outputs.
  // Tone Wander's sway: the player turns against the mic. Quantised to
  // 0.25 degrees, so the radiation re-evaluates its patterns only when the
  // sway has moved (a few times a second), not every control tick.
  static sm::RadiationSettings swayed(sm::RadiationSettings rs, const sm::Performer& p) {
    rs.micAz += 0.05f * std::round(20.f * p.swayAz());
    rs.micEl += 0.05f * std::round(20.f * p.swayEl());
    return rs;
  }
  struct Body {
    sm::Instrument inst;
    sm::Radiation rad;
    wa::Convolver stereoIr, smoothIr;
    // Body Fit (docs/MODEL.md "Body fit"): the second fit, prepared only for
    // an instrument that has one; `alt` picks it (set in processGlobal).
    sm::Radiation radAlt;
    wa::Convolver stereoIrAlt, smoothIrAlt;
    bool hasAlt = false, alt = false;
    sm::Radiation& radiation() { return alt ? radAlt : rad; }
  };
  struct LibraryIr {
    const float *left, *right, *smooth;
    int leftLen, rightLen, smoothLen;
    double rate;
  };
  static constexpr LibraryIr kLibraryIr[sm::kInstrumentCount] = {
      {sm::ir::kViolinLeft, sm::ir::kViolinRight, sm::ir::kViolinMonoSmooth, sm::ir::kViolinLeftLen, sm::ir::kViolinRightLen,
       sm::ir::kViolinMonoSmoothLen, sm::ir::kViolinRate},
      {sm::ir::kCelloLeft, sm::ir::kCelloRight, sm::ir::kCelloMonoSmooth, sm::ir::kCelloLeftLen, sm::ir::kCelloRightLen,
       sm::ir::kCelloMonoSmoothLen, sm::ir::kCelloRate},
      {sm::ir::kViolaLeft, sm::ir::kViolaRight, sm::ir::kViolaMonoSmooth, sm::ir::kViolaLeftLen, sm::ir::kViolaRightLen,
       sm::ir::kViolaMonoSmoothLen, sm::ir::kViolaRate},
      {sm::ir::kBassLeft, sm::ir::kBassRight, sm::ir::kBassMonoSmooth, sm::ir::kBassLeftLen, sm::ir::kBassRightLen,
       sm::ir::kBassMonoSmoothLen, sm::ir::kBassRate},
  };
  // Body Fit's second Library Mic responses (none: the instrument has no second fit).
  static constexpr LibraryIr kLibraryIrAlt[sm::kInstrumentCount] = {
      {sm::ir::kViolinGsLeft, sm::ir::kViolinGsRight, sm::ir::kViolinGsMonoSmooth, sm::ir::kViolinGsLeftLen,
       sm::ir::kViolinGsRightLen, sm::ir::kViolinGsMonoSmoothLen, sm::ir::kViolinGsRate},
      {nullptr, nullptr, nullptr, 0, 0, 0, 0.0},
      {nullptr, nullptr, nullptr, 0, 0, 0, 0.0},
      {nullptr, nullptr, nullptr, 0, 0, 0, 0.0},
  };

  // One sample of bridge force through the chosen output.
  static void play(Body& b, int mode, float force, float& l, float& r, float& roomA, float& roomB) {
    if (mode == 3) {
      if (b.alt)
        b.radAlt.process(force * b.inst.def().altFit->radiationGain, l, r, roomA, roomB);
      else
        b.rad.process(force * b.inst.def().radiationGain, l, r, roomA, roomB);
    } else if (mode == 0) {
      (b.alt ? b.stereoIrAlt : b.stereoIr).processMono(force, l, r);
    } else if (mode == 1) {
      (b.alt ? b.smoothIrAlt : b.smoothIr).processMono(force, l, r);
    } else {
      l = r = 0.5f * force;
    }
  }

  static constexpr int kQueue = 512;
  static constexpr float kSwitchFade = 0.03f;  // s: the old instrument fades out
  static constexpr float kSwitchTail = 0.25f;  // s: then its body rings out (the longest library IR is ~0.17 s)
  static constexpr float kCutFade = 0.005f;   // s: Stop all sound's fade of the strings
  static constexpr float kExtraVoicesFor = 0.25f;  // s: more voices than presses this long is a report
  static constexpr float kWet = 0.12f;
  // The shared room (API.md §5b) at its defaults sounds as wet as a voice's
  // own room at its default (Room 20%). Its wet gain at 0 dB is kBusWet
  // (0.25) and its default level is -6 dB (BusInfo says so; API.md doesn't:
  // SYNTHKIT-PROPOSALS S12), so a feed scaled by kSend makes the default bus
  // as wet as Room 20%: kBusWetDefault * kSend = 0.2 * kWet.
  static constexpr float kBusWetDefault = 0.25f * 0.501187f;  // -6 dB
  static constexpr float kSend = 0.2f * kWet / kBusWetDefault;
  // ...and what the bus's own levelling and damping change from that, per
  // instrument and Space (measured: tools/room_power.py --bus; rerun after
  // changing the room or the radiation's room feed).
  static constexpr float kBusTrimDb[sm::kInstrumentCount][5] = {
      {-1.47f, -1.35f, -1.49f, -1.46f, -1.68f},   // violin
      {-2.17f, -1.73f, -2.02f, -2.00f, -2.07f},   // cello
      {-1.47f, -1.35f, -1.49f, -1.46f, -1.68f},   // viola: the violin's (room_power.py --bus --instrument viola: within 0.11 dB)
      {-2.89f, -3.44f, -4.21f, -3.88f, -4.67f}};  // bass (room_power.py --bus --instrument bass; 11.4, smoothShare 0.1)
  // Each space's wet/direct power ratio at Room 100% (Modelled output, the
  // reference distance; tools/room_power.py).
  static constexpr float kRoomPower[sm::kInstrumentCount][5] = {
      {0.326f, 0.160f, 0.200f, 0.192f, 0.200f},  // violin
      {0.231f, 0.247f, 0.288f, 0.171f, 0.172f},  // cello (tools/room_power.py --instrument cello; refitted with the Good-sounds target)
      {0.148f, 0.146f, 0.196f, 0.208f, 0.216f},  // viola (tools/room_power.py --instrument viola)
      {0.088f, 0.147f, 0.184f, 0.120f, 0.097f},  // bass (tools/room_power.py --instrument bass; 11.4, refitted with smoothShare 0.1)
  };
  double sr_ = 48000;
  Body body_[sm::kInstrumentCount];
  int cur_ = 0, old_ = -1;            // the instrument playing; the one fading out (-1: none)
  int fade_ = 0, fadeLen_ = 1440, tailLen_ = 12000;  // samples into the switch; its fade and tail
  sm::PerformerControls pc_;
  sm::InstrumentControls ic_;
  float muteSmooth_ = 0.f;
  int radTick_ = 0;
  dsp::Reverb reverb_;
  MidiEvent queue_[kQueue];
  int64_t due_[kQueue] = {};
  uint8_t kind_[kQueue] = {};
  Transport transport_{};
  int queued_ = 0, blockPos_ = 0;
  bool retuned_ = false, probe_ = false;  // the scale moves notes off the piano's pitches (hear())
  bool keysMuted_ = false, muted_[128] = {};  // the sequencer's Key Sound is off; keys held in silence by it
  MidiEvent keyEvent_[128];                   // each key's note-on, to start it when Key Sound comes on
  // The bend wheel's curves (bendCurve): the wheel's last value and where it
  // has been lately, what each note's voice saw, and each note's own share.
  float bendLast_ = 0.f, bendLo_ = 0.f, bendHi_ = 0.f, bendSeen_[128] = {}, bendOwn_[128] = {};
  int bendStill_ = 0;
  float curveTo_[4] = {}, curveNow_[4] = {};
  float pitchBend_ = 0.f, bendSmooth_ = 0.f, pressureAt_ = 0.f;
  float keyGain_[128];
  float gainTarget_ = 1.f, gainNow_ = 1.f, gainRate_ = 0.f;
  float dryL_[32]{}, dryR_[32]{}, wetL_[32]{}, wetR_[32]{};
  float feedL_[32]{}, feedR_[32]{};  // the radiation's room feed (Modelled)
  float trim_ = 0.f;                 // the distance trim at the end of the last block
  sm::Keys keys_;                    // which keys are down; where each key event goes
  int64_t clock_ = 0;                // samples since prepare (the start of this host block in processEvents)
  int cut_ = -1, cutLen_ = 240;      // Stop all sound: samples into the fade (-1: none); its length
  int checkBad_ = 0;                 // the key check: rules broken at the last control block
  int extraVoices_ = 0;              // samples the page has shown more voices than presses
  int sinceReport_ = 1 << 30;        // samples since the last keys.check message
  int repressed_ = -1;               // a key pressed again while down, to report (-1: none)
};

const StringModel::DstInfo StringModel::kDst[StringModel::kDstCount] = {
      {&StringModel::dynamics, 0.f, 1.f},
      {&StringModel::pressure, -1.f, 1.f},
      {&StringModel::contact, -1.f, 1.f},
      {&StringModel::pontStyle, 0.f, 1.f},
      {&StringModel::tilt, 0.f, 1.f},
      {&StringModel::bite, 0.f, 1.f},
      {&StringModel::attackSwell, 0.f, 1.f},
      {&StringModel::bowChange, 0.008f, 0.2f},
      {&StringModel::releaseRing, 0.f, 100.f},
      {&StringModel::wander, 0.f, 100.f},
      {&StringModel::tremRate, 6.f, 18.f},
      {&StringModel::vibDepth, 0.f, 60.f},
      {&StringModel::vibRate, 3.f, 9.f},
      {&StringModel::vibDelay, 0.f, 1.f},
      {&StringModel::vibShape, 0.f, 1.f},
      {&StringModel::shiftTime, 0.f, 0.3f},
      {&StringModel::portamento, 0.f, 1.f},
      {&StringModel::pitchWander, 0.f, 100.f},
      {&StringModel::noise, 0.f, 0.5f},
      {&StringModel::bowCatch, 0.f, 2.f},
      {&StringModel::bowNoise, 0.f, 2.f},
      {&StringModel::slideNoise, 0.f, 1.f},
      {&StringModel::coupling, 0.f, 2.f},
      {&StringModel::wolf, 0.f, 1.f},
      {&StringModel::hill, 1800.f, 3400.f},
      {&StringModel::resonance, 0.f, 1.f},
      {&StringModel::a0, -9.f, 9.f},
      {&StringModel::nasal, -9.f, 9.f},
      {&StringModel::brilliance, -9.f, 9.f},
      {&StringModel::softness, -6.f, 12.f},
      {&StringModel::voice, -10.f, 10.f},
      {&StringModel::stringColour, 0.f, 100.f},
      {&StringModel::width, 0.f, 1.f},
      {&StringModel::micAngle, -180.f, 180.f},
      {&StringModel::micElevation, -30.f, 90.f},
      {&StringModel::micDistance, 0.05f, 10.f},
      {&StringModel::roomMix, 0.f, 100.f},
      {&StringModel::pitchOffset, -12.f, 12.f},
      {&StringModel::voiceLevel, 0.f, 1.f},
      {&StringModel::eqHp, 20.f, 5000.f},
      {&StringModel::eqLp, 100.f, 20000.f},
      {&StringModel::eqFreqLow, 20.f, 20000.f},
      {&StringModel::eqFreqMid, 20.f, 20000.f},
      {&StringModel::eqFreqHigh, 20.f, 20000.f},
      {&StringModel::eqGainLow, -18.f, 18.f},
      {&StringModel::eqGainMid, -18.f, 18.f},
      {&StringModel::eqGainHigh, -18.f, 18.f},
      {&StringModel::eqQLow, 0.3f, 12.f},
      {&StringModel::eqQMid, 0.3f, 12.f},
      {&StringModel::eqQHigh, 0.3f, 12.f},
};

void SilentVoice::render(VoiceContext& ctx, Buffer&) {
  synth.noteValues(ctx);
  last = held;
}

SK_SYNTH(StringModel)
