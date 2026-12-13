# Xphasorh quality study (golden model, NS = 80, fixed 4800 Hz sampling)

Phasors evaluated at every sample after the one-cycle window filled.

## 1-2. Off-nominal frequency

| f (Hz) | max abs(I1) error | I2/I1 range (true 0.200) | leakage I2/I1, pure tone | leakage I5/I1 |
|---:|---:|---:|---:|---:|
| 57.0 | 3.72 % | 0.133 .. 0.264 | 0.0630 | 0.0204 |
| 58.0 | 2.48 % | 0.155 .. 0.244 | 0.0428 | 0.0137 |
| 59.0 | 1.26 % | 0.177 .. 0.223 | 0.0218 | 0.0069 |
| 59.5 | 0.63 % | 0.188 .. 0.211 | 0.0110 | 0.0035 |
| 60.0 | 0.00 % | 0.200 .. 0.200 | 0.0000 | 0.0000 |
| 60.5 | 0.64 % | 0.188 .. 0.212 | 0.0112 | 0.0035 |
| 61.0 | 1.30 % | 0.176 .. 0.223 | 0.0227 | 0.0071 |
| 62.0 | 2.63 % | 0.151 .. 0.247 | 0.0463 | 0.0143 |
| 63.0 | 3.99 % | 0.125 .. 0.272 | 0.0708 | 0.0216 |

## 3. Decaying DC offset (fully offset fault, no harmonics)

| tau (ms) | worst spurious I2/I1 in cycles 1..6 | first cycle below 15 % |
|---:|---|---:|
| 20 | 0.092, 0.040, 0.017, 0.007, 0.003, 0.001 | 1 |
| 50 | 0.045, 0.033, 0.023, 0.017, 0.012, 0.009 | 1 |
| 100 | 0.025, 0.021, 0.018, 0.015, 0.013, 0.011 | 1 |
| 200 | 0.013, 0.012, 0.011, 0.010, 0.009, 0.008 | 1 |

## 4. Blocking decisions at off-nominal frequency (PCT2 = 15 %, PCT5 = 35 %)

| f (Hz) | inrush: min I2/I1 | always blocked | overexcitation: min I5/I1 | always blocked |
|---:|---:|:---:|---:|:---:|
| 57.0 | 0.280 | yes | 0.378 | yes |
| 58.0 | 0.298 | yes | 0.410 | yes |
| 59.0 | 0.315 | yes | 0.434 | yes |
| 59.5 | 0.324 | yes | 0.443 | yes |
| 60.0 | 0.332 | yes | 0.450 | yes |
| 60.5 | 0.320 | yes | 0.443 | yes |
| 61.0 | 0.309 | yes | 0.434 | yes |
| 62.0 | 0.285 | yes | 0.410 | yes |
| 63.0 | 0.261 | yes | 0.377 | yes |
