# PO-33 FX playback measurements

[FX storage and identity](PO33_FX.md) · [Retained state](PO33_EFFECTS_STATE.md)

This note contributes additional playback observations from PO-33 line-out
comparisons made in November 2026 and a physical FX14 key-hold video recorded
on December 1. The signals were original tones, chirps and identifiable step
markers. No song samples, private recordings or application implementation are
included. The original captures are retained by the contributor, rather than
being available as a public regression corpus.

Effect numbers below are the physical/user-facing FX choices used for these
experiments. Generated saved-effect banks used the candidate nibble ordering
in the FX map. Playback measurements do not independently prove which nibble
each physical key writes; keep the existing raw-code evidence qualifications.
These observations concern PO-33, not an independently tested PO-133.

## Comparison protocol

Use SY0, fixed output/interface gain, no input processing and a dry reference
for every affected source. The line-out calibration runs used master volume
12. Keep sound allocation, trim, note/control data and preceding pattern
history identical between paired dry/wet sections. Record at least two full
passes. Record live gestures separately from saved automation.

A linear chirp can encode source time with
`x(t) = A sin(2 pi (f0 t + k t^2 / 2))`, so measured frequency gives the
approximate source coordinate `(f - f0) / k`. A 3.95-second chirp using
`f0 = 180 Hz`, `k = 220 Hz/s`, and `A = 0.20` was used for saved entry
comparisons. For source identity instead, use sixteen distinct damped tones,
`f_i = 240 + 60 i Hz` for zero-based slice i, with equal envelopes and levels.

Align each capture to dry marker onsets and fit its clock drift. Do not align
by the effect's own repeat events or assume that the sound card clock equals
the nominal sequencer clock. Exclude quiet/reversal windows from dominant-
frequency estimates, report missing energy separately, and avoid treating
correlated FFT windows as additional independent device tests.

## Loop 1-4

Isolated saved-effect chirps at 60 BPM support these source-reader timings:

| Choice | Observed behavior in the tested source/history |
| --- | --- |
| 1 | About 250 ms between resets, four repeats before the read window advances |
| 2 | About 333.33 ms between resets, three repeats before the read window advances |
| 3 | A new source is captured every two original sixteenths, with four half-step-spaced hits |
| 4 | About 83.33 ms between resets in the isolated long-source case |

Short sources may end before a reset and remain silent instead of looping a
whole audio buffer indefinitely. A later note and an already-ringing source
must therefore be distinguished. Mixed-source probes also distinguish a
source-start reset from a restart of the song's transport/chain.

Saved entry sweeps started a four-step effect window on successive steps.
For Loop1 at 60 BPM, entering at step 2 produced source IDs
`1,2,2,2,2,6,7,8,9,10,11,12,13,14,15,16` in the step-interior observations.
This is one measured entry case, not a universal source-selection table.
The corresponding dry grid was used to identify source IDs and clock phase.

Further source-window sweeps at 90 and 137 BPM used source durations
55, 80, 95, 105, 115, 130, 150 and 175 ms. Their results depend on duration
and history: multiplying a single 60-BPM period is not sufficient to predict
every short-source outcome. Keep these cases separate from fractional live
key-entry timing, which the automatic step-boundary probes do not establish.

## Unison 5/6

Harmonic and fixed-tone sources resolve four detuned frequency bands for
Unison5, and a low-frequency family plus near-original bands for Unison6.
As an example, an 880-Hz dry harmonic had measured bands around
865.70, 874.79, 883.87 and 892.79 Hz in the initial isolated comparison.
This supports a layered response, not a particular oscillator/voice algorithm.

Longer multi-note and fixed-tone comparisons distinguish fresh-note Unison
from entering an effect on an already-ringing source. Simultaneous source
admission and effect switching also affect short-window level. Do not infer
a universal wet/dry gain from one equal-pitch segment, or introduce per-step
gain compensation solely to match a single RMS window. Relative phase,
source history and finite note gates belong in the comparison context.

## Octave 7/8, shutter 9/10 and quantization 13

A held-source octave comparison showed an approximately 260-ms pitch
transition rather than an instantaneous universal 2x/0.5x rate jump. Changing
7 to 8 restarted the transition from the base rate in that procedure. This
is an acoustic approximation, not a measured firmware update interval.

The shutter comparisons at 120 BPM support about 8 and 6 amplitude-gate
cycles/s, respectively, with roughly half-cycle on time. The source does
not acquire the source-start chirps seen with a retriggering reader. Gate
edge shape and all-tempo duty-cycle behavior are separate questions.

An uneven-note quantization probe selected the first three sixteenths of
each four-step beat and spread their onsets into thirds, giving twelve
hits per bar. An evenly spaced or sustained source is insufficient to
distinguish this behavior from a no-op. This supplements, rather than
changes, the raw-C null result for the earlier tested rhythm.

## Scratch 11/12

Time-asymmetric chirps distinguish forward/reverse reading from simply
retriggering a short forward sample. Scratch12 has about half Scratch11's
full cycle duration in the tested 60-BPM cases. Starting a fresh voice,
entering on a ringing voice and reaching a trimmed source boundary are
separate states; one phase-independent looping oscillator does not describe
all three.

A saved drum comparison selected the first slice's source despite a different
note slice in the pattern. The effect-off continuation retained the source
that was actually sounding. Shared-pool and separately allocated comparisons
were used to avoid assigning that observation to an accidental sample alias.
A reverse reader that had ended at the source origin did not restart merely
because the effect was released in that case.

Saved four-step entry windows at 60 BPM also showed strongly position-
dependent wet/dry energy. For example, the step-2 Scratch11 entry had about
-7.26 dB wet/dry energy and 0.205 audible fraction, while step-3 entry had
about -0.36 dB and 0.990 audible fraction under the same analysis. This is
why an apparently quieter entry is not by itself evidence for a fixed gain
error. These are saved-automation windows, not a physical live-key gain law.

## Physical held FX14

A 60-BPM physical FX+14 video supplies a different kind of evidence: embedded
AAC/room audio and visible key operation, not an interface line-out capture.
Four successive four-second windows identified the source-step phrase

`1,2,3,4,1,2,3,4,1,2,3,4,3,4,1,2`.

The final four ticks distinguish this observed phrase from a plain modulo-4
repeat. Release returned to the progressing background sequence. The video
supports source identity and repeated hold behavior, not waveform/gain
calibration, exact independent key-release timestamps, or the same phrase
for every entry phase. Do not substitute this live observation for the
semantics of a saved raw-D event.

## Repeating the saved-effect experiment with existing tools

First prepare and back up a known test bank with a dry marker pattern,
all FX cleared, and the source/trim/parameter settings recorded. Work on a
copy. The decoder emits zero-based `pattern-00.bin` etc. For example:

```sh
./build/core/po33_decode_capture test-bank.wav decoded-test
./build/core/po33_encode_capture decoded-test/frame.bin dry.wav
./build/core/po33_encode_capture decoded-test/frame.bin scratch-window.wav \
  --pattern-byte 0 1026 0xaa --pattern-byte 0 1027 0xaa \
  --pattern-byte 0 1028 0xaa --pattern-byte 0 1029 0xaa
```

With the other footer bytes still FF, this sets raw A on one-based steps
5-12 of pattern 1, using the established high-first storage order. Substitute
another raw nibble, or use a mixed-nibble byte to move an edge by one step.
A raw nibble is not a newly confirmed physical-button mapping. Output names
must be fresh. Decode each generated WAV and check that only the intended
pattern bytes changed before running it on hardware. Archive an immediate
readback and a post-playback readback separately. Playback, byte preservation
and physical key-write identity are three distinct validations.
