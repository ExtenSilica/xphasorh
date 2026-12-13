#!/bin/sh
# tests/mutations.sh - plant one bug at a time in rtl/xphasorh_core.vhd and check that the RTL
# testbench (rtl/tb/run_ghdl.sh) fails for every one. Needs python3 and GHDL.
# Usage: sh tests/mutations.sh            (prints "caught" or "MISSED" per bug; exit 1 if any missed)
set -u
cd "$(dirname "$0")/.."
missed=0
try() {
  name="$1"; from="$2"; to="$3"
  m="$(mktemp -d)"; cp -r rtl "$m/"
  python3 - "$m/rtl/xphasorh_core.vhd" "$from" "$to" <<'PY'
import sys
p, a, b = sys.argv[1:4]; s = open(p).read()
assert a in s, "pattern not found: " + a
open(p, "w").write(s.replace(a, b, 1))
PY
  python3 "$m/rtl/gen_dropin.py" > /dev/null
  if sh "$m/rtl/tb/run_ghdl.sh" > /dev/null 2>&1; then echo "MISSED: $name"; missed=1; else echo "caught: $name"; fi
  rm -rf "$m"
}
try "clear flag never released" "        zs(ch_r) <= '0';" "        null;"
try "twiddle index wrap off by one" "if sum >= NS then" "if sum > NS then"
try "order >= NS not reduced" "if to_integer(unsigned(f)) < NS then" "if to_integer(unsigned(f)) <= NS then"
try "order 2 imaginary uses cos" "pr_r(2 * j + 1) <= d_r * signed(tw_r(j)(15 downto 0));" "pr_r(2 * j + 1) <= d_r * signed(tw_r(j)(15 downto 0)); if j = 2 then pr_r(5) <= d_r * signed(tw_r(j)(31 downto 16)); end if;"
try "high word zero-extended" "res_r <= std_ulogic_vector(resize(sel(47 downto 32), 32));" "res_r <= std_ulogic_vector(resize(unsigned(sel(47 downto 32)), 32));"
try "window full one tick early" "if fill_r = NS then full_r <= '1'; else full_r <= '0'; end if;" "if fill_r >= NS - 1 then full_r <= '1'; else full_r <= '0'; end if;"
try "sync keeps old orders on zero" "if rs1_i(23 downto 0) = x\"000000\" then k_r <= KD;" "if rs1_i(23 downto 0) = x\"000000\" then null;"
try "sync does not reset the indices" "m_r <= (others => '0'); ix_r <= (others => (others => '0'));" "m_r <= (others => '0');"
exit $missed
