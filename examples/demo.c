/* Host run of the relay demo on the bit-exact software model:
 *   cc -O2 -DXPHH_SOFT -Isw -Iexamples -o sim/bin/demo examples/demo.c -lm
 * The output must equal tests/expected.txt and the NEORV32 run (examples/neorv32).
 * Copyright 2026 ExtenSilica. SPDX-License-Identifier: Apache-2.0 */
#include "relay_demo.h"
int main(void) { rl_demo_run(); return 0; }
