> Medições históricas do SoC anterior; os números atuais estão no README e na página da extensão.
>
> Historical measurements of the previous SoC; the current numbers are in the README and on the extension page.

# Benchmarks: cycles on the NEORV32

NEORV32 v1.13.8.2, single core, RV32IMC with the fast multiplier, simulated in GHDL
(`examples/neorv32`, raw output in `examples/neorv32/results_neorv32_v1.13.8.2.txt`).
Cycles are read from `mcycle`. The NEORV32 is a multi-cycle core (several cycles per
instruction); on a pipelined core both columns would be lower and the ratio would change.

## What the firmware checks first

- `info`: NS = 80, NCH = 16.
- 853 golden vectors (the firmware sequence: two active channels, reaches a full window) on the
  real instructions: all equal.
- Reserved encodings (`funct3 = 1xx`, CUSTOM-1): six attempts, six illegal-instruction traps,
  phase index and orders unchanged. A reserved encoding costs 1,011 cycles (CFU timeout), a
  decode-time illegal instruction 500.
- The relay demo (`examples/relay_demo.h`) on the hardware prints the same 38 lines and checksum
  (`9c5a575e`) as the software model on the host (`tests/expected.txt`).
- After the benchmark, the 15 phasors of the software baseline and of the unit are equal, bit for bit.

Total: 917 checks, 0 errors.

## The task

Front end of a 2-winding transformer differential relay, 80 samples per cycle (60 Hz):
6 terminal currents need the fundamental; 3 differential currents ((i1 + i2)/2 per phase, after
compensation) need the fundamental, the 2nd and the 5th harmonic. 160 samples of pseudo-random
16-bit data.

- **sw**: `examples/relay_sw.h`, plain C, 15 exact sliding DFTs, 64-bit accumulators, index
  tables for `(m·k) mod NS`.
- **xphh**: differential currents in C, then 9 `phh.push` + 1 `phh.tick` (the unit computes the
  3 orders on every channel).

## Results

| implementation | cycles (160 samples) | per sample |
|---|---:|---:|
| sw | 495,213 | 3,095.0 |
| **xphh** | **56,648** | **354.0** |

These counts time only the per-sample loop. The gain of a whole call, measured on the ExtenSilica
server, is 3.7× in time (see the README). Before the hardware existed, a software-only
measurement and the Xphasor push cost led us to estimate about 286 cycles per sample (≈ 11×);
the real figure is 354, mostly because the differential currents and the loop stay in software.

One evaluation of the restraint element for 3 phases (read fundamental, 2nd and 5th phasors of
the differential currents, two `xphh_restrain` comparisons per phase) costs 4,054 cycles. It is
the same code in both implementations.

## What it means for a relay

60 Hz, 100 MHz core, restraint evaluated 8 times per cycle (a common protection processing rate;
the SEL-487E data sheet, for example, states 8 times per power system cycle):

| samples per cycle | front end, sw | front end, xphh | + evaluations | total sw | total xphh |
|---:|---:|---:|---:|---:|---:|
| 16 | 2.97 % | 0.34 % | 1.95 % | 4.9 % | 2.3 % |
| 32 | 5.94 % | 0.68 % | 1.95 % | 7.9 % | 2.6 % |
| 80 | 14.86 % | 1.70 % | 1.95 % | 16.8 % | 3.6 % |

The unit removes almost all of the per-sample work. Once it does, the evaluations (64-bit
magnitude comparisons in C) become the larger part; they were not optimized. Larger relays have
more inputs (the SEL-487E has 18 current inputs), which scales the per-sample column, not the
evaluations of the differential element.
