#!/bin/sh
# sim/run.sh - entry point for `xsil run`: build and run the relay demo on the bit-exact
# software model (host C compiler). The output equals tests/expected.txt and the NEORV32 run.
set -eu
cd "$(dirname "$0")/.."
CC="${CC:-cc}"
mkdir -p sim/bin
"$CC" -O2 -DXPHH_SOFT -Isw -Iexamples -o sim/bin/demo examples/demo.c -lm
sim/bin/demo
