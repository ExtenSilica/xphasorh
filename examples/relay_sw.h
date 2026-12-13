/* relay_sw.h - software baseline for a 2-winding transformer differential relay front end:
 * the same exact one-cycle sliding DFTs that Xphasorh computes, in plain RV32IM C.
 *   channels 0..5  terminal currents (winding 1: A B C, winding 2: A B C), fundamental only
 *   channels 6..8  differential currents (i1 + i2) / 2, fundamental + 2nd + 5th harmonic
 * Ratio and phase compensation of the windings is assumed done (same CT ratio, Yy0).
 * Results equal Xphasorh's bit for bit for those channels and bins (tests: sw/test_host.c).
 * Copyright 2026 ExtenSilica. SPDX-License-Identifier: Apache-2.0 */
#ifndef RELAY_SW_H
#define RELAY_SW_H
#include <stdint.h>
#include <string.h>
#include "relay_tables.h"

#define RL_CH 9
typedef struct {
  int16_t ring[RL_CH][RL_NS];
  int64_t s[RL_CH][3][2];
  uint32_t m, fill;
} rl_t;
static const uint8_t RL_NB[RL_CH] = {1, 1, 1, 1, 1, 1, 3, 3, 3};   /* bins per channel */
static const uint8_t RL_K[3] = {1, 2, 5};
static uint8_t RL_IDX[3][RL_NS];                                  /* (m * k) mod NS */

static inline void rl_init(rl_t *r) {
  for (int b = 0; b < 3; b++)
    for (int m = 0; m < RL_NS; m++) RL_IDX[b][m] = (uint8_t)((m * RL_K[b]) % RL_NS);
  memset(r, 0, sizeof *r);
}

static inline void rl_diff(const int16_t *x6, int16_t *x9) {
  for (int c = 0; c < 6; c++) x9[c] = x6[c];
  for (int p = 0; p < 3; p++) x9[6 + p] = (int16_t)(((int32_t)x6[p] + x6[3 + p]) >> 1);
}

static inline void rl_step(rl_t *r, const int16_t *x6) {
  int16_t x[RL_CH];
  rl_diff(x6, x);
  uint32_t m = r->m;
  for (int c = 0; c < RL_CH; c++) {
    int32_t old = (r->fill == RL_NS) ? r->ring[c][m] : 0;
    int32_t d = x[c] - old;
    r->ring[c][m] = x[c];
    for (int b = 0; b < RL_NB[c]; b++) {
      uint32_t i = RL_IDX[b][m];
      r->s[c][b][0] += (int64_t)d * RL_TR[i];
      r->s[c][b][1] += (int64_t)d * RL_TI[i];
    }
  }
  r->m = (m + 1 == RL_NS) ? 0 : m + 1;
  if (r->fill < RL_NS) r->fill++;
}
#endif
