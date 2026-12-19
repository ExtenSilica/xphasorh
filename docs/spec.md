> Medições históricas do SoC anterior; os números atuais estão no README e na página da extensão.
>
> Historical measurements of the previous SoC; the current numbers are in the README and on the extension page.

# Xphasorh specification, version 0.1.0

Xphasorh ("Xphasor-H") adds four instructions that let a small RISC-V core compute, for every
channel and every sample, the one-cycle phasors of three harmonic orders of a current or voltage:
by default the fundamental, the 2nd and the 5th harmonic. Those are the quantities of the
harmonic-restraint (or harmonic-blocking) transformer differential element: the 2nd harmonic
detects magnetizing inrush, the 5th detects overexcitation.

It is a sibling of Xphasor (synchrophasors), not a superset: Xphasor computes one order with the
two-cycle P-class window of a PMU; Xphasorh computes three orders with the one-cycle Fourier
window of a protection relay.

The golden model is `tests/xphasorh_ref.py`. Where this text and the model disagree, the model
is right and this text is a bug.

## 1. Encoding

R-type, major opcode CUSTOM-0 (`0001011`), `funct7 = 0000011`.

| funct3 | mnemonic | operands | |
|---|---|---|---|
| 000 | `phh.push` | rd, rs1, rs2 | sample of one channel |
| 001 | `phh.tick` | rd | end of the sample period |
| 010 | `phh.rd` | rd, rs1, rs2 | read a phasor or an info word |
| 011 | `phh.sync` | rd, rs1 | set the harmonic orders, clear the state |
| 1xx | reserved | | illegal instruction |

Xcrcind uses `funct7 = 0000000`, Xsatlink `0000001`, Xphasor `0000010`.

## 2. Parameters

| name | range | NEORV32 drop-in | meaning |
|---|---|---|---|
| NS | 2..256 | 80 | samples per nominal cycle (4800 Hz at 60 Hz, 4000 Hz at 50 Hz) |
| NCH | 1, 2, 4, 8, 16 | 16 | channels |

`phh.rd` with the info selector returns both, so software can check them.

## 3. State

| state | size | reset |
|---|---|---|
| `m` | phase index 0..NS-1 | 0 |
| `fill` | ticks since the last sync, saturates at NS | 0 |
| `k[0..2]` | harmonic orders, each 0..NS-1 | 1, 2, 5 (an order >= NS becomes 0) |
| `idx[0..2]` | twiddle indices, always `(m · k[b]) mod NS` | 0 |
| `ring[ch][0..NS-1]` | delay line, 16 bit | reads as zeros until refilled |
| `S[ch][b]` | phasor of order `k[b]`, real and imaginary, 48-bit two's complement | 0 |

Twiddles: `T[i] = (rnd(32767·cos(2πi/NS)), rnd(−32767·sin(2πi/NS)))`, `rnd` rounds half away
from zero (a ROM in the hardware).

## 4. Instructions

### 4.1 `phh.push rd, rs1, rs2`

    x   = sext(rs1[15:0])              ch = rs2 mod NCH
    old = ring[ch][m] if fill == NS else 0
    ring[ch][m] = x
    d   = x − old
    S[ch][b] += d · T[idx[b]]          for b = 0, 1, 2 (48-bit wrap)
    rd  = sext(old)

After the window has filled, `S[ch][b]` equals the direct DFT of the last NS samples at order
`k[b]`, `Σ x[j] · T[(j · k[b]) mod NS]`, exactly (integers: no recursive drift). For a
sinusoid of amplitude A at harmonic order `k` (0 < k < NS/2), `|S| = A · NS · 32767 / 2`.

### 4.2 `phh.tick rd`

    m = (m + 1) mod NS;   idx[b] = (idx[b] + k[b]) mod NS;   fill = min(fill + 1, NS)
    rd = m (new value)

`rs1` and `rs2` are ignored. Issue once per sample period, after the pushes of all channels.

### 4.3 `phh.rd rd, rs1, rs2`

    ch = rs2 mod NCH;   b = rs1[2:1];   im = rs1[0];   hi = rs1[3]
    b < 3:  hi = 0 -> rd = S[ch][b].(re|im)[31:0]
            hi = 1 -> rd = sext(S[ch][b].(re|im)[47:32])
    b = 3:  im = 0 -> rd = NS | NCH << 16 | (fill == NS) << 31     (ready flag)
            im = 1 -> rd = m | k[0] << 8 | k[1] << 16 | k[2] << 24

### 4.4 `phh.sync rd, rs1`

    rd = k[0] | k[1] << 8 | k[2] << 16                         (previous orders)
    k  = (1, 2, 5) if rs1[23:0] == 0 else (rs1[7:0], rs1[15:8], rs1[23:16])
    an order >= NS becomes 0;  rs1[31:24] is ignored
    m = 0;  idx = 0;  fill = 0;  S = 0 for all channels (the delay line reads as zeros)

Order 0 is the DC component; orders above NS/2 are the negative frequencies of NS − k.

### 4.5 Latency and timing

Every instruction completes 5 cycles after issue in the unit (fixed latency), one in flight.
On the NEORV32 a measured `push` block costs 6 cycles more than a `nop` block.

## 5. Use in a transformer differential element

Per sample: compute the differential currents (after ratio and phase compensation, in software),
push the terminal currents and the differential currents, tick. At each protection evaluation
(for example 8 times per cycle), read the phasors of the differential currents and compare
`|I2| ≥ PCT2 · |I1|` and `|I5| ≥ PCT5 · |I1|` (`xphh_restrain` in `sw/xphasorh.h`, integer
only). The window is one cycle long: a fault that starts inside the window is seen fully one
cycle later, and the window that straddles the inception contains a step, which reads as 2nd
harmonic (the demo shows it: the trip comes in the cycle after the inception). This is a
property of every one-cycle Fourier filter, not of this implementation.

## 6. Software side (`sw/xphasorh.h`)

- intrinsics with `.insn` (stock GCC/Clang), and a bit-exact software model with `-DXPHH_SOFT`
- `xphh_phasor(bin, ch)`: 48-bit phasor read (four `phh.rd`)
- `xphh_restrain(f, h, pct_q15)`: `|h| ≥ pct·|f|` with 64-bit integer arithmetic
- `xphh_ratio_q16(f, h)`: `|h|/|f|` in Q16 (one 64-bit division and an integer square root)

## 7. Reserved encodings and errors

- `funct3 = 1xx` with `funct7 = 0000011`: reserved. The NEORV32 integration never completes
  them, so the CPU raises an illegal-instruction exception after its co-processor timeout
  (about 1,000 cycles on v1.13.8.2 against about 500 for a decode-time illegal instruction).
  They do not change the state.
- Channel numbers wrap (`rs2 mod NCH`): software must keep them below NCH.
- Accumulators cannot overflow in use: after the fill, `|S| ≤ NS · 32768 · 32767 < 2³⁸` at NS = 256.

## 8. Prior art and what is new

Nothing in the signal processing is new, and this package does not claim it is:

- **Harmonic restraint and blocking** with the 2nd harmonic (inrush) and the 5th harmonic
  (overexcitation) is the standard design of transformer differential relays, described in
  patents for decades (for example US 5,172,329, a microprocessor relay with second- and
  fifth-harmonic restraint, and US 6,483,680).
- **One-cycle Fourier (full-cycle DFT) phasor estimation** of the fundamental and harmonics is
  the textbook relay filter; computing it as a sliding DFT with the modulation folded into the
  twiddle index is the modulated sliding DFT (K. Duda, IEEE Signal Processing Magazine, 2010).
- **An instruction-set extension for harmonic measurement** exists: an ASIP thesis extended a
  low-end digital signal controller to speed up the FFT of a smart-grid harmonic measurement
  system (thesis by S. I. Md Salim, available on core.ac.uk). That is block FFT for power
  quality, not per-sample sliding phasors for protection.
- **Xphasor** (ExtenSilica) is the same interface idea for synchrophasors, with one order and the
  P-class window.

What we did not find, in an open-web search (not a formal patent search): a processor
instruction-set extension whose instruction updates, per sample and per channel, the exact
one-cycle phasors of several selectable harmonic orders, so that a small RISC-V core runs the
front end of a harmonic-restraint differential element at a fraction of its time. The
contribution is that interface, its exact integer semantics, and the measurements in
`docs/quality.md`, `docs/benchmarks.md` and `docs/synthesis.md`. It is an evolution of
Xphasor, and the novelty is narrow.
