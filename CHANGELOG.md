# Changelog

All notable changes to this package are documented here. The format follows
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the package uses
[Semantic Versioning](https://semver.org/).

## [0.1.0] - Initial release

### Added
- Four instructions on CUSTOM-0, `funct7 = 0000011`: `phh.push`, `phh.tick`, `phh.rd`,
  `phh.sync` (docs/spec.md); `funct3 = 1xx` reserved.
- Golden model `tests/xphasorh_ref.py` with self-checks (direct-DFT invariant for random orders
  and generics, harmonic magnitudes and ratios, orders and info words, 48-bit wrap, fill).
- Portable VHDL core `rtl/xphasorh_core.vhd` (generics NS, NCH; fixed 5-cycle latency) and the
  NEORV32 CFU adapter; generated drop-ins for v1.13.8.2+ and older versions.
- RTL testbench with golden vectors (NS = 80 / NCH = 16 drop-in, NS = 15 / NCH = 4 core), reserved
  encodings, and `tests/mutations.sh` (eight planted bugs, all caught).
- `sw/xphasorh.h`: intrinsics, bit-exact software model, `xphh_restrain`, `xphh_ratio_q16`.
- Relay demo (inrush, internal fault, overexcitation-like), identical on the host model and on
  the NEORV32 hardware; NEORV32 self-test and benchmark against a plain-C baseline.
- Quality study (off-nominal frequency, DC offset, blocking decisions) and ECP5 synthesis
  reports (unit alone and inside the NEORV32 SoC).

### Not included
- Frequency tracking, ratio/phase compensation of the windings, cross-phase blocking and any
  other relay logic beyond the phasors and the restraint comparison.
- Measurements on hardware (FPGA board or silicon) and power figures.
