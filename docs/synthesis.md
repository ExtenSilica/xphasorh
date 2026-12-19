> Medições históricas do SoC anterior; os números atuais estão no README e na página da extensão.
>
> Historical measurements of the previous SoC; the current numbers are in the README and on the extension page.

# Synthesis: cost on a Lattice ECP5

Out-of-context synthesis and place-and-route with open tools (GHDL, Yosys `synth_ecp5`,
nextpnr-ecp5; the yowasp builds), device LFE5U-45F, CABGA381, speed grade 6, 100 MHz target,
three placement seeds. No board was used: these are tool reports, not measurements on silicon,
and there is no power figure.

## The unit alone

`sh fpga/core_alone.sh` (raw reports: `fpga/core_alone_stat*.txt`, `fpga/core_alone_fmax*.txt`).

| | LUT4 | FF | CCU2C | DP16KD | MULT18X18D | DPR16X4 | Fmax (3 seeds) |
|---|---:|---:|---:|---:|---:|---:|---|
| Xphasorh, NS = 80, NCH = 8 | 1,023 | 1,079 | 173 | 4 | 6 | 72 | 90.7, 91.9, 92.2 MHz |
| Xphasorh, NS = 80, NCH = 16 (drop-in) | 2,085 | 1,089 | 173 | 5 | 6 | 72 | 91.2, 92.2, 92.3 MHz |
| Xphasor, NS = 80, NCH = 8 (for reference) | 1,303 | 859 | 175 | 2 | 2 | 72 | 93.6, 95.6, 95.7 MHz |

Six 18×18 multipliers do the three complex products of a push in parallel; the three twiddle
ROM ports and the delay line take the block RAMs; the accumulators (NCH × 288 bits) sit in
distributed RAM. Going from 8 to 16 channels doubles the LUTs, not the registers or the
multipliers; the growth is in multiplexer cells (L6MUX21 35 → 412, PFUMX 178 → 841).

## Inside the NEORV32 SoC (v1.13.8.2)

`sh fpga/ecp5-compare/compare.sh /path/to/neorv32` builds the same SoC three times
(`fpga/ecp5-compare/results.txt`):

| variant | LUT4 | CCU2C | FF | DP16KD | MULT18 | Fmax MHz (3 seeds) |
|---|---:|---:|---:|---:|---:|---|
| base (no CFU, RV32IMC) | 3,782 | 414 | 1,853 | 14 | 4 | 82.7, 82.0, 81.1 |
| stock (NEORV32's example CFU) | 4,215 | 510 | 2,145 | 14 | 4 | 70.0, 79.4, 78.2 |
| **xphasorh (NS = 80, NCH = 16)** | **4,778** | **587** | **2,976** | **19** | **10** | **79.8, 78.1, 81.6** |

Against the base SoC: +996 LUT4 (+26 %), +1,123 FF, +5 block RAMs, +6 multipliers. The
maximum frequency stays within the seed-to-seed spread of the base (78–82 MHz against 81–83 MHz):
the unit is not on the critical path. The base and stock rows are the same as in the Xphasor
package (same NEORV32 version, wrapper and tools).

For scale: the 2-winding relay front end of `docs/benchmarks.md` costs about 3,000 cycles per
sample in software on this core; the area above is what moves that work into the unit.
