"""A perceptual distance between a synthesized note and a recording, for instruments whose
notes don't line up in time with any recording (bowed strings, winds, voices).

A copy of 10d6/instrument-research tools/evaluation/earmodel.py (its docs/evaluation/README.md
has the survey, the checks and the results against VSCO, Iowa and the Philharmonia samples).
Change it there and copy it here, so the two stay the same.

The ear model is 10d6/piano's (tools/measure/perceptual.py) and 10d6/string-model's
(tools/perceptual.py): ERB-spaced 4th-order gammatone bands, power smoothed over 8 ms and read
every 2 ms, Zwicker-form specific loudness above the threshold of hearing, a ~1 dB tolerance.
What's new is how the sustained part is compared (docs/evaluation/README.md):

  attack   0-80 ms after each signal's own onset, frame by frame (as string-model), in % of
           the held note's loudness over as many frames
  early    80-250 ms, frame by frame, likewise
  sustain  the time-averaged loudness pattern (as string-model): the spectrum
  common   how much the whole note's loudness fluctuates (2-32 Hz): the bow's unsteadiness,
           a player's swells, tremolo. dB, synth re recording.
  diff     how much bands fluctuate *against* the whole note, per band, weighted by loudness.
           Vibrato sweeping partials across the body's peaks and dips puts its energy here
           (4-8 Hz), so this is where the body's fine resonances show even though the ERB bands
           are wider than the peaks. dB, synth re recording.
  rate     where in rate (half-octave bands, 2-32 Hz) the differential fluctuation sits: the
           total-variation distance between the two distributions, %. A 6.5 Hz vibrato
           against a 5.5 Hz one, or bow wobble where the recording has vibrato.

attack, early and sustain are in % of the recording's loudness, like the piano's distance;
common and diff are scored as |dB| and also reported signed (common_signed, diff_signed,
vib_signed for 4-8 Hz alone: + means the synth fluctuates more). Comparing statistics makes
the sustain terms independent of where the vibrato and the bow's wobble happen to be
(instrument-research tools/evaluation/vibrato_alignment.py, check_earmodel.py).

Library use:
    import earmodel as E
    a = E.analyse(x, sr)                  # mono float array
    b = E.analyse(y, sr)
    E.compare(a, b)                       # {'attack', 'early', 'sustain', 'common', 'diff', 'rate', …}
    E.compare(a, b, sus=(1.0, 4.0), sus_m=(1.0, 4.0))   # explicit sustain windows (s after onset)

License: MIT.
"""
import numpy as np
import scipy.signal as sig

HOP = 0.002
SMOOTH = 0.008
TOL = 0.05
# half-octave rate bands, 2-32 Hz: octave bands can't tell a 5.5 Hz vibrato from a 6.5 Hz one
RATES = [(2 * 2 ** (i / 2), 2 * 2 ** ((i + 1) / 2)) for i in range(8)]
REGIONS = [("low", 0, 500), ("mid", 500, 4000), ("high", 4000, 1e9)]


def erb_centres(lo=40.0, hi=15000.0, step=1.0):
    e = lambda f: 21.4 * np.log10(1 + 0.00437 * f)
    inv = lambda E: (10 ** (E / 21.4) - 1) / 0.00437
    return inv(np.arange(e(lo), e(hi) + 1e-9, step))


def threshold_db(f):
    """Threshold of hearing (dB SPL, Terhardt)."""
    k = f / 1000.0
    return 3.64 * k ** -0.8 - 6.5 * np.exp(-0.6 * (k - 3.3) ** 2) + 1e-3 * k ** 4


def band_powers(x, sr, centres):
    """Each band's power per frame (frames, bands); a full-scale sine at fc → 0.5."""
    x = np.asarray(x, float)
    n = len(x)
    step, L = int(HOP * sr), int(SMOOTH * sr)
    idx = np.arange(0, n - L, step)
    t = np.arange(n) / sr
    out = []
    for fc in centres:
        erb = 24.7 * (4.37e-3 * fc + 1)
        a = np.exp(-2 * np.pi * 1.019 * erb / sr)
        y = x * np.exp(-2j * np.pi * fc * t)
        for _ in range(4):
            y = sig.lfilter([1 - a], [1, -a], y)
        c = np.concatenate([[0.0], np.cumsum(np.abs(y) ** 2 / 2)])
        out.append((c[idx + L] - c[idx]) / L)
    return np.array(out).T


def specific_loudness(P, centres, spl=100.0):
    thr = 10 ** (threshold_db(centres) / 10)
    E = P * 2 * 10 ** (spl / 10)
    return np.maximum(0.08 * thr ** 0.23 * ((0.5 + 0.5 * E / thr) ** 0.23 - 1), 0)


def marks(P):
    """Onset (first frame within 25 dB of the peak, 4 ms earlier) and release (last frame
    within 10 dB of the peak), in frames (as string-model)."""
    tot = 10 * np.log10(P.sum(axis=1) + 1e-20)
    mx = tot.max()
    on = max(int(np.argmax(tot > mx - 25)) - 2, 0)
    rel = int(np.where(tot > mx - 10)[0][-1])
    return on, rel


class Analysis:
    def __init__(self, P, centres, on, rel):
        self.P, self.centres, self.on, self.rel = P, centres, on, rel


def analyse(x, sr, hi=15000.0):
    """Band powers and envelope marks of a mono signal."""
    centres = erb_centres(hi=min(hi, 0.45 * sr))
    P = band_powers(x, sr, centres)
    on, rel = marks(P)
    return Analysis(P, centres, on, rel)


def _fr(s):
    return int(round(s / HOP))


def held_power(a, i0=None, i1=None):
    i0 = a.on if i0 is None else i0
    i1 = max(a.rel, i0 + 1) if i1 is None else i1
    return a.P[i0:i1].sum(axis=1).mean()


DEPTH_FLOOR = 0.01   # loudness-modulation rms treated as zero; under AM detection thresholds [T]


def modulation(N):
    """Fluctuation of a loudness segment (frames, bands), linear trends removed, as modulation
    depths (rms over mean, unitless):
      common (rates,)        the total loudness's relative fluctuation per rate band
      diff   (rates, bands)  each band's fluctuation against the whole note's, over its mean"""
    m = N.mean(axis=0)
    tot = N.sum(axis=1)
    rel = sig.detrend(tot / tot.mean() - 1)
    D = sig.detrend(N - np.outer(tot / tot.mean(), m), axis=0)
    w = np.hanning(len(N))
    fm = np.fft.rfftfreq(len(N), HOP)
    norm = (w ** 2).sum()

    def bandms(F):
        return np.array([2 * F[(fm >= a) & (fm < b)].sum(axis=0) / norm for a, b in RATES])

    common = np.sqrt(bandms(np.abs(np.fft.rfft(rel * w)) ** 2))
    diff = np.sqrt(bandms(np.abs(np.fft.rfft(D * w[:, None], axis=0)) ** 2)) / np.maximum(m, 1e-9)
    return common, diff, m


def usable_rates(seconds, cycles=2.0):
    """Rate bands whose lower edge fits `cycles` periods in a window this long."""
    return [i for i, (a, b) in enumerate(RATES) if a * seconds >= cycles]


def modulation_distance(Mr, Mm, sel=slice(None)):
    """Signed dB terms from two modulation() results (synth fluctuates more: +):
      common_db  total common depth (rates in sel), synth re recording
      diff_db    per band, total differential depth, synth re recording, weighted by the
                 band's share of the recording's loudness
      rate_tv    where the differential fluctuation sits in rate: the total-variation distance
                 (%) between the two loudness-weighted rate distributions (a vibrato 5.5 vs
                 6.5 Hz, or bow wobble against vibrato)"""
    (cr, dr, mr), (cm, dm, _) = Mr, Mm
    f2 = DEPTH_FLOOR ** 2
    db = lambda a, b: 10 * np.log10((a + f2) / (b + f2))
    common = db((cm[sel] ** 2).sum(), (cr[sel] ** 2).sum())
    wb = mr / mr.sum()
    diff = (wb * db((dm[sel] ** 2).sum(axis=0), (dr[sel] ** 2).sum(axis=0))).sum()
    pr = (wb * dr ** 2).sum(axis=1)
    pm = (wb * dm ** 2).sum(axis=1)
    pr, pm = pr[sel], pm[sel]
    tv = 50 * np.abs(pm / pm.sum() - pr / pr.sum()).sum() if pr.sum() > 0 and pm.sum() > 0 else float("nan")
    return float(common), float(diff), float(tv)


def compare(r, m, sus=None, sus_m=None, level_match=True, spl=100.0):
    """The distance of m (the synth) from r (the recording), both Analysis.

    sus / sus_m: the sustain window (s after each one's onset); default 0.25 s after the onset
    to 50 ms before the release. With level_match the synth is scaled so its held part has
    the recording's power: this measures how it sounds, not how loud (as string-model)."""
    Pm = m.P
    if level_match:
        Pm = Pm * (held_power(r) / max(held_power(m), 1e-30))
    Nr, Nm = specific_loudness(r.P, r.centres, spl), specific_loudness(Pm, m.centres, spl)
    res = {}

    def add(name, R, M, ref=None):
        ref = R.sum() if ref is None else ref
        if ref <= 0:
            return
        diff = M - R
        aud = np.maximum(np.abs(diff) - TOL * np.maximum(R, M), 0)
        res[name] = round(float(100 * aud.sum() / ref), 2)
        for rn, f0, f1 in REGIONS:
            b = (r.centres >= f0) & (r.centres < f1)
            res[f"{name}_{rn}"] = round(float(100 * diff[..., b].sum() / ref), 2)

    # attack and early are scored against the held note's loudness, not their own window's: a
    # soft start (the Philharmonia violas swell for 150-200 ms) has almost no loudness of its
    # own, and dividing by it gave hundreds of percent (string-model docs/EVALUATION.md)
    h0, h1 = r.on + _fr(0.25), r.rel - _fr(0.05)
    held = Nr[h0:h1] if h1 - h0 > _fr(0.1) else Nr[r.on:max(r.rel, r.on + 1)]
    per_frame = held.sum(axis=1).mean()

    def framewise(name, t0, t1):
        a0, a1 = r.on + _fr(t0), m.on + _fr(t0)
        n = min(_fr(t1 - t0), len(Nr) - a0, len(Nm) - a1)
        if n > 2:
            add(name, Nr[a0:a0 + n], Nm[a1:a1 + n], n * per_frame)

    framewise("attack", 0.0, 0.08)
    framewise("early", 0.08, 0.25)

    def window(a, w):
        if w is None:
            return a.on + _fr(0.25), a.rel - _fr(0.05)
        return a.on + _fr(w[0]), min(a.on + _fr(w[1]), len(a.P))

    s0r, s1r = window(r, sus)
    s0m, s1m = window(m, sus_m if sus_m is not None else sus)
    if s1r - s0r > _fr(0.3) and s1m - s0m > _fr(0.3):
        R, M = Nr[s0r:s1r], Nm[s0m:s1m]
        add("sustain", R.mean(axis=0, keepdims=True), M.mean(axis=0, keepdims=True))
    # the fluctuation terms use only the rates of which the shorter window holds two cycles
    T = min(s1r - s0r, s1m - s0m) * HOP
    sel = usable_rates(T)
    if sel and s1r - s0r > _fr(0.3) and s1m - s0m > _fr(0.3):
        Mr, Mm = modulation(R), modulation(M)
        c, d, tv = modulation_distance(Mr, Mm, sel)
        vib = [i for i in sel if RATES[i][0] >= 3.9 and RATES[i][1] <= 8.1]   # 4-8 Hz
        dv = modulation_distance(Mr, Mm, vib)[1] if vib else float("nan")
        res["mod_from_hz"] = round(RATES[sel[0]][0], 2)
        res.update(common=round(abs(c), 2), diff=round(abs(d), 2), rate=round(tv, 1),
                   common_signed=round(c, 2), diff_signed=round(d, 2), vib_signed=round(dv, 2))
    return res
