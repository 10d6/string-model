# Data

Everything here is CC0 or derived only from sources that are CC0 or free of restrictions (VSCO-2-CE,
the University of Iowa MIS; KB §13, Tier A), so it can ship, except where a row below says otherwise
(the Good-sounds fits: CC BY 3.0, credited in README).

| File | What | Source |
|---|---|---|
| `violin/violin_solo_ir_{left,right,mono_smooth}_48000.wav` | library-mic impulse responses (bridge force → recording) | 10d6/instrument-research `data/library_mic_responses`, derived from VSCO-2-CE (Versilian Studios, CC0) |
| `violin/violin_solo_response.csv` | the same responses as curves (1/24 octave) | as above |
| `violin/force_tilt.csv` | this synth's bridge force vs 1/n per 1/3 octave | `tools/force_tilt.py` on this synth's own renders |
| `violin/radiation_measured.csv` | real minus synth per harmonic band (body + radiation + the library's mics and room) | `tools/radiation_target.py`: VSCO-2-CE solo violin "Arco Vib" (CC0) vs this synth's Pickup output |
| `violin/radiation_target.csv` | the Modelled output's calibration target | `tools/combine_target.py` (library curve below 800 Hz, the measurement above) |
| `violin/violin_goodsounds_response.csv`, `violin/violin_goodsounds_ir_{left,right,mono_smooth}_48000.wav` | Body Fit's second violin body: library-mic response and IRs, close Neumann (two players) on both channels at 1/12 octave, smooth = 1/6 | instrument-research `body_response.py` and `export_ir.py` on the 141 Good-sounds violin notes MTG released on Freesound, [Violin single notes](https://freesound.org/people/MTG/packs/20224/) (**CC BY 3.0**, not CC0) |
| `violin/radiation_measured_goodsounds.csv`, `violin/radiation_target_goodsounds.csv` | the same for the Modelled output: real minus synth, and the target | `tools/radiation_target.py --goodsounds ~/data/goodsounds violin`, `tools/combine_target.py` (as above; CC BY 3.0) |
| `cello/cello_solo_response.csv`, `cello/cello_solo_ir_{left,right,mono_smooth}_48000.wav` | the cello's library-mic response and IRs (8.5): solo, anechoic, mono (left = right) | fitted from the University of Iowa MIS cello arco (free of restrictions) with 10d6/instrument-research `tools/analysis/body_response.py` (all 24 runs, `60 1100`) and `export_ir.py`; `tools/gen_ir.py data/cello cello src/ir/CelloIR.h --iowa` |
| `cello/cello_section_response.csv` | the cello section's library-mic response (8.1-8.4; kept for reference) | 10d6/instrument-research `data/library_mic_responses`, derived from VSCO-2-CE (Versilian Studios, CC0) |
| `cello/radiation_target.csv` | the cello's calibration target | `tools/combine_target.py cello/cello_solo_response.csv <measured> … --from=60 --residual=<Modelled residual>`; measured and residual: `tools/radiation_target.py --iowa <Iowa arco> build/stringmodel_render <csv> [3]`; then `tools/gen_radiation.py … Cello model/data/CelloRadiation.h --iowa` |
| `viola/viola_solo_response.csv`, `viola/viola_solo_ir_{left,right,mono_smooth}_48000.wav` | the viola's library-mic response and IRs (10.1): solo, anechoic, stereo | 10d6/instrument-research `data/library_mic_responses/viola_solo`, fitted from the University of Iowa MIS viola 2012 ff arco (free of restrictions) with its `body_response.py` and `export_ir.py`; `tools/gen_ir.py data/viola viola src/ir/ViolaIR.h --iowa` |
| `viola/radiation_measured.csv`, `viola/radiation_residual.csv` | real minus synth per harmonic band: the Pickup output (measured) and the Modelled output with the 10.4 target before its residual step (residual) | `tools/radiation_target.py --iowa <Iowa viola 2012 arco> build/stringmodel_render <csv> [3]` (the University of Iowa MIS viola, free of restrictions) |
| `viola/radiation_target.csv` | the viola's calibration target (10.4) | `tools/combine_target.py data/viola/viola_solo_response.csv data/viola/radiation_measured.csv data/viola/radiation_target.csv --from=100 --residual=data/viola/radiation_residual.csv`; `tools/gen_radiation.py … Viola model/data/ViolaRadiation.h --iowa` |

| `bass/bass_solo_response.csv`, `bass/bass_solo_ir_{left,right,mono_smooth}_48000.wav` | the double bass's library-mic response and IRs (11.1): solo, anechoic, stereo; below its fitted range (55 Hz) extended by the measured weakness of the lowest fundamentals (bass doc §7.4) | 10d6/instrument-research `data/library_mic_responses/double_bass_solo`, fitted from the University of Iowa MIS 2012 bass ff arco (free of restrictions); `python3 -I tools/extend_low.py <its response.csv> data/bass/bass_solo_response.csv 30:-40 35:-32 41:-25 48.4:-24 51.4:-2`, then its `export_ir.py … 48000 16384`; `tools/gen_ir.py data/bass bass src/ir/BassIR.h --iowa --max=8192` |
| `bass/radiation_target.csv` | the bass's calibration target (11.4; 11.1's was the library curve alone) | `tools/combine_target.py data/bass/bass_solo_response.csv data/bass/radiation_measured.csv data/bass/radiation_target.csv --from=30 --residual=data/bass/radiation_residual.csv`; `tools/gen_radiation.py … Bass model/data/BassRadiation.h --iowa --library` |
| `bass/radiation_measured.csv`, `bass/radiation_residual.csv` | the Pickup's measure (above 800 Hz) and the Modelled output's residual (below), each the mean of the Iowa Krutz singles and runs. After 11.6 (smoothShare 0.4 → 0.1): the residual below 800 Hz shifted by the new residual's median change over 60–700 Hz (−2.46 dB), the new residual (mean of both sets) added to the measure from 850 Hz up. After the E and A's period-doubling fix (December 2026, their bow further from the bridge): the residual below 800 Hz shifted by −3.2 dB (the median change over 60–700 Hz, both sets), then −1.0 dB more (the remaining median) | `tools/radiation_target.py --iowa ~/data/iowa/bass/wav/arco build/stringmodel_render <csv> [3]` and the same on `~/data/iowa/bass-runs/wav/arco`, averaged per band |

The cello's recorded onsets, `model/data/CelloOnsets.h`, are generated by `tools/make_onsets.py`
from the Karoryfer x bigcat cello (CC0 1.0; `git clone --depth 1
https://github.com/sfzinstruments/karoryfer-bigcat.cello`): each bowed sustain's first 0.2 s with
its harmonics removed. Credit: "derived from the Karoryfer x bigcat cello (CC0)".

The cello's held-tone noise table, `model/data/CelloBowNoise.h`, is generated by `tools/bow_noise.py`:
numbers only (dB per string, dynamic and octave band), measured from the University of Iowa MIS
cello arco (free of restrictions) and the Karoryfer x bigcat cello (CC0) against this synth.

Generated headers: `src/ir/ViolinIR.h`, `src/ir/CelloIR.h`, `src/ir/ViolaIR.h`, `src/ir/BassIR.h` (`tools/gen_ir.py`), `model/data/ViolinRadiation.h`, `model/data/CelloRadiation.h`, `model/data/ViolaRadiation.h`, `model/data/BassRadiation.h` (`tools/gen_radiation.py`, from `radiation_target.csv`).

The VSCO recordings themselves aren't kept here. Fetch them with
10d6/instrument-research's `tools/fetch_vsco.sh` (or sparse-check-out
`Strings/Solo Violin/Arco Vib/` from https://github.com/sgossner/VSCO-2-CE).

Credit: "derived from VSCO-2-CE (Versilian Studios, CC0)".

**Phase 12.4 (the friction's heat change):** `violin/radiation_target.csv`,
`violin/radiation_target_goodsounds.csv` and `cello/radiation_target.csv` were moved
by the change's own effect, not re-derived: each band's residual
(`tools/radiation_target.py`, VSCO Arco Vib for the violin, the Iowa arco for the
cello) on the build before minus after, smoothed over three half-octave bands (bands
with ≥ 20 notes, ≥ 8 for VSCO), interpolated in log frequency onto the target's grid
and added; then `gen_radiation.py` as above and `radiation_lab calib`. The cello's
residual came back within ±0.6 dB of the build before in every band.
