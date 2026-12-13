# Measurement quality for harmonic restraint

`python3 study/study.py` runs the golden model (bit-exact with the RTL) and writes
`study/results.json` and `study/summary.md`. Sampling is fixed at NS = 80 per nominal 60 Hz
cycle (4800 Hz): the study does **not** track frequency, which is the worst case for a
fixed-window DFT. Phasors are evaluated at every sample once the one-cycle window has filled.

There is no public conformance test for harmonic restraint comparable to the synchrophasor
standard, so this study measures the arithmetic against known signals; it is not a type test of
a relay.

## Results

### Off-nominal frequency (57–63 Hz)

| f (Hz) | max error of abs(I1) | I2/I1 over a cycle (true 0.200) | leakage I2/I1, pure tone | leakage I5/I1 |
|---:|---:|---:|---:|---:|
| 57.0 | 3.72 % | 0.133 .. 0.264 | 0.063 | 0.020 |
| 58.0 | 2.48 % | 0.155 .. 0.244 | 0.043 | 0.014 |
| 59.0 | 1.26 % | 0.177 .. 0.223 | 0.022 | 0.007 |
| 60.0 | 0.00 % | 0.200 .. 0.200 | 0.000 | 0.000 |
| 61.0 | 1.30 % | 0.176 .. 0.223 | 0.023 | 0.007 |
| 62.0 | 2.63 % | 0.151 .. 0.247 | 0.046 | 0.014 |
| 63.0 | 3.99 % | 0.125 .. 0.272 | 0.071 | 0.022 |

(59.5 and 60.5 Hz in `study/summary.md`.) At nominal frequency the ratios are exact to the
arithmetic. Off nominal, a fixed one-cycle window leaks: the measured 2nd-harmonic ratio of a
20 % signal swings by about ±1/3 of its value at ±3 Hz, and a pure sinusoid shows up to 7 %
spurious 2nd harmonic. Relays that must work far from 60 Hz track the frequency (resample, or
retune NS); with Xphasorh that is done outside the unit, by the sample clock.

### Decaying DC offset (fully offset fault, no harmonics)

Worst spurious I2/I1 per cycle after the window filled: 9.2 % in the first cycle at
τ = 20 ms, 4.5 % at 50 ms, 2.5 % at 100 ms, 1.3 % at 200 ms, all below a 15 % blocking level.
(The window that straddles the fault inception is a different matter: it contains a step, which
reads as 2nd harmonic; see the demo and `docs/spec.md` §5.)

### Blocking decisions (PCT2 = 15 %, PCT5 = 35 %), 57–63 Hz

| | lowest ratio seen | blocked at every evaluation |
|---|---:|:---:|
| inrush (100° conduction pulses, 33 % 2nd at 60 Hz) | I2/I1 = 0.261 (63 Hz) | yes, all frequencies |
| overexcitation-like (45 % 5th) | I5/I1 = 0.377 (63 Hz) | yes, all frequencies |

## What the numbers say

- The unit computes the textbook one-cycle phasors exactly; what limits accuracy is the window,
  not the arithmetic.
- With these synthetic signals, frequency deviations of ±3 Hz do not flip the blocking
  decision, but margins shrink (inrush 0.261 against a 0.15 setting; overexcitation 0.377 against
  0.35). Real relays add frequency tracking, cross-phase blocking and other logic that this
  package does not provide.
- Settings (15 %, 35 %) are common defaults used for illustration, not advice.
