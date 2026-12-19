# Xphasorh: harmonic phasor instructions for protection relays (RISC-V)

Xphasorh ("Xphasor-H") is a RISC-V custom extension for the front end of transformer
differential protection. One instruction per channel and sample updates the exact one-cycle
phasors of three harmonic orders, by default the fundamental, the 2nd harmonic (magnetizing
inrush) and the 5th harmonic (overexcitation). A small core then evaluates the
harmonic-restraint element with a few reads and integer comparisons.

    phh.push rd, rs1, rs2   sample rs1 of channel rs2: three exact sliding DFTs, rd = old sample
    phh.tick rd             end of the sample period
    phh.rd   rd, rs1, rs2   read a phasor (48-bit, lo/hi, re/im) or an info word
    phh.sync rd, rs1        set the three orders (0 -> 1, 2, 5) and clear the state

CUSTOM-0, `funct7 = 0000011` (Xcrcind 0000000, Xsatlink 0000001, Xphasor 0000010).
Specification: `docs/spec.md`. Summary in Portuguese: `docs/LEIAME.md`.

**DOI:** [10.5281/zenodo.25167805](https://doi.org/10.5281/zenodo.25167805) · **Paper:** [10.5281/zenodo.25419214](https://doi.org/10.5281/zenodo.25419214)

All results are from simulation (GHDL) and synthesis reports (Yosys/nextpnr, Lattice ECP5).
Nothing here was measured on an FPGA board or on silicon, and there is no power figure.

## Results

2-winding transformer differential front end (6 terminal currents, 3 differential currents with
fundamental, 2nd and 5th harmonic), 80 samples per cycle, one call over 160 samples or the last 80
(ExtenSilica server, NEORV32 v1.13.8.2, ECP5 LFE5U-45F, five place-and-route seeds):

| task | side | cycles | time |
|---|---|---:|---:|
| every phasor up to date at every sample | C, 15 exact sliding DFTs | 187,453 | 2,302.728 µs |
| | **Xphasorh** (9 `phh.push` + `phh.tick`) | **23,806** | **296.040 µs** |
| only the last phasors | C, folded DFTs of the last cycle | 35,737 | 438.666 µs |
| | **Xphasorh** | **12,448** | **154.595 µs** |

A relay decides at every sample: there the extension is **7.8× faster** in time than the fastest
software we know. When only the last phasors are used, it is **2.8× faster**. Times are at the
median Fmax of each core, and the cycles include an empty call of 34. The software has no tables
besides 320 bytes of DFT coefficients. Both sides are in [`examples/server/`](examples/server/).
Earlier versions of this page showed 3.7×. That comparison used software that was not the fastest one we know; the erratum is on the [extension page](https://extensilica.com/package/xphasorh).
Phasors equal bit for bit between the two.

- **Verification:** golden model with self-checks; 5,227 + 707 vectors on the RTL (two
  configurations), 6 reserved encodings rejected; 8 planted RTL bugs, all caught; on the
  NEORV32, 917 checks with 0 errors and a relay demo identical to the host model.
- **Quality** (`docs/quality.md`): exact at nominal frequency; with fixed sampling at 57–63 Hz,
  up to 7 % spurious 2nd harmonic on a pure tone and ±1/3 swing of a 20 % ratio; inrush and
  overexcitation-like test currents stay blocked at every evaluation.
- **Area** (ECP5, same SoC): +1,769 LUT4, +1,219 FF, +2 block RAMs, +6 multipliers; median Fmax
  80.30 MHz against 81.39 MHz without the CFU, inside the spread between seeds.

## What is in the package

| path | |
|---|---|
| `docs/spec.md` | encoding, state, semantics, use in a differential element, prior art |
| `tests/xphasorh_ref.py` | golden model (bit-exact) with self-checks |
| `tests/gen_vectors.py` | golden vectors for the RTL, the C model and the firmware |
| `tests/run.sh`, `tests/mutations.sh` | full test entry; eight planted RTL bugs |
| `rtl/xphasorh_core.vhd` | portable core (generics NS, NCH), 5-cycle latency |
| `rtl/neorv32/` | NEORV32 CFU adapter and generated drop-ins (v1.13.8.2+ and `legacy/`) |
| `rtl/tb/` | GHDL testbench and vectors |
| `sw/xphasorh.h` | intrinsics, bit-exact software model, restraint helpers |
| `sw/test_host.c` | C tests (vectors, baseline equivalence, ratio and restraint) |
| `examples/relay_demo.h`, `examples/demo.c` | relay demo: inrush, internal fault, overexcitation |
| `examples/relay_sw.h` | plain-C software baseline (same arithmetic) |
| `examples/neorv32/` | NEORV32 self-test, demo and benchmark; raw result log |
| `study/` | quality study (off-nominal frequency, DC offset, decisions) |
| `fpga/` | synthesis scripts and reports (unit alone, NEORV32 SoC) |
| `docs/benchmarks.md`, `docs/quality.md`, `docs/synthesis.md` | the numbers above, in detail |
| `paper/` | preprint (PDF, LaTeX source, figure script and its raw data) |

## Run and test

    sh sim/run.sh       # relay demo on the bit-exact software model (host C compiler)
    sh tests/run.sh     # golden model, generated files, C model, demo, RTL testbench, mutation

`tests/run.sh` needs python3, a C compiler and GHDL; a missing tool makes its stages SKIPPED and
the result PARTIAL PASS, which is not a full validation.

## Use it on the NEORV32

1. Copy `rtl/neorv32/neorv32_cpu_alu_cfu.vhd` over `rtl/core/neorv32_cpu_alu_cfu.vhd` of
   NEORV32 v1.13.8.2 or later (`rtl/neorv32/legacy/` for older versions).
2. Enable the CFU: `RISCV_ISA_Xcfu => true` (and `RISCV_ISA_M`).
3. Include `sw/xphasorh.h`; see `examples/neorv32/` for a complete program.

The drop-in uses NS = 80 and NCH = 16 (60 Hz at 4800 samples/s, or 50 Hz at 4000 samples/s;
up to 16 channels, e.g. 6 terminal + 3 differential currents of a 2-winding transformer).

## Status

Version 0.1.0. Verified in simulation and synthesis only. The package computes phasors and the
restraint comparison; it is not a relay, and the settings in the demo are illustrations, not
protection advice. License: Apache-2.0.
