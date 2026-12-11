# Additional PO-33 control calibration

[Controlled playback evidence](PO33_CONTROLS.md) · [Raw fields](PO33.md#pattern-parameters-and-controls)

These additional observations used original calibration signals and a PO-33
line-out through one interface, with device master volume 12. They complement
the existing controlled measurements without changing the raw C codecs. The
source recordings remain privately retained by the contributor; the numerical
summaries below do not constitute an independently accessible capture corpus.
No PO-133 equivalence or firmware implementation is inferred.

## Melodic key reference

With the pitch knob unchanged, the sixteen physical key choices had these
semitone offsets relative to key 5 in the sampled melodic procedure:

| Key | Offset | Key | Offset |
| ---: | ---: | ---: | ---: |
| 1 | +7 | 9 | -5 |
| 2 | +8 | 10 | -4 |
| 3 | +10 | 11 | -2 |
| 4 | +11 | 12 | -1 |
| 5 | 0 | 13 | -12 |
| 6 | +2 | 14 | -10 |
| 7 | +3 | 15 | -9 |
| 8 | +5 | 16 | -7 |

This is a keyboard/source playback reference, not a definition of the q0
parameter word, the exact control-nibble encoding, or the settling of the
first note after a parameter change. Those are separate experiments.

## Additional volume points

A generated level-code sweep yielded these amplitude ratios, normalized to
code 36. Values are relative source-line amplitudes, not device master-volume
settings, UI percentages or absolute acoustic levels:

| Nonzero level code | Gain / code 36 | dB / code 36 |
| ---: | ---: | ---: |
| 1 | 0.15753292 | -16.053 |
| 9 | 0.21094985 | -13.516 |
| 18 | 0.36893778 | -8.661 |
| 27 | 0.63193977 | -3.986 |
| 36 | 1.00000000 | 0.000 |
| 45 | 1.47812984 | 3.394 |
| 54 | 2.06844442 | 6.313 |
| 63 | 2.74944881 | 8.785 |

A least-squares square-plus-offset fit found an offset near 239.14. The
simpler descriptive approximation

`G(c) / G(36) = (c*c + 240) / (36*36 + 240)`

stays within 0.1 dB at these eight measured points. This is an empirical
interpolation aid, not a proven firmware law. Code zero is deliberately
excluded: the separate controlled experiment in PO33_CONTROLS.md observed
retention after one predecessor, not silence. Do not normalize raw zero to a
mute command, replace retained fields with this curve, or extrapolate a
universal response from one interface/source/history.

The older table uses code 32 as its reference and a different signal/context.
Convert reference levels before comparing tables, retain the measured
variation, and do not silently average the two experiments. Independent
repeat captures and unchanged parameter readbacks would strengthen the fit.

## Lowest filter endpoint

A 60-BPM multisine sweep at raw filter code 1 and raw resonance code 1 gave
these dry-normalized magnitude observations in usable bins:

| Frequency (Hz) | Relative magnitude (dB) |
| ---: | ---: |
| 79.996 | -36.78001 |
| 109.995 | -35.48752 |
| 149.993 | -38.11038 |
| 219.989 | -38.32124 |
| 329.983 | -42.94530 |
| 439.978 | -44.56989 |
| 659.967 | -49.44153 |

The source frequencies are not rounded musical-note labels. The test signal
used known, separated sinusoidal components; steady windows were compared
against their own dry reference. Deep stopband/noise-limited components and
the first cell after a large cutoff jump were excluded from steady fitting.

The strong attenuation at this endpoint should be retained as a measured
special case rather than replaced with a convenient generic low-pass
cutoff. A fitted biquad can approximate magnitudes without identifying the
device's filter architecture. These measurements do not establish phase,
sub-60-Hz response, other resonance settings, or a universal bypass code.

## Reproduction and reporting

Prepare a known bank with a sustained sine for pitch and volume and a
multisine for filters. Keep FX off, the sound/control selection fixed and
parameter history documented. Use separate blocks for every code, with dry
references before and after each block; allow settling after large jumps.
Record two passes, check clipping and drift, and estimate gain from matching
spectral lines when broadband RMS includes a recording floor.

For volume, report both the reference code and `20 log10(A_test/A_reference)`.
For pitch, report `1200 log2(f_test/f_reference)` and separate first-event
settling from steady notes. For filters, report each usable frequency/bin and
its dry-normalized ratio instead of only a fitted cutoff/Q. Raw word values,
control bytes and parameter-only rows should remain in the saved evidence.
Hardware measurements can motivate a playback approximation without changing
what a lossless decoder/encoder preserves.
