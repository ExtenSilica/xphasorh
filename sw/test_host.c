/* Host tests of the C side of Xphasorh (build with -DXPHH_SOFT):
 *   1. every golden vector (default and firmware sequences) through the software model
 *   2. the software baseline (examples/relay_sw.h) equals the model bit for bit on relay signals
 *   3. xphh_ratio_q16 and xphh_restrain against double precision on random phasors
 *   4. harmonic ratios of clean signals (2nd and 5th) and the fill/ready flag
 * Copyright 2026 ExtenSilica. SPDX-License-Identifier: Apache-2.0 */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "xphasorh.h"
#include "xphasorh_vectors.h"
#include "relay_sw.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)
static const double PI = 3.14159265358979323846;
static uint32_t lcg = 12345u;
static uint32_t rnd32(void) { lcg = lcg * 1664525u + 1013904223u; return lcg; }

static uint32_t exec_vec(const xphh_vec_t *v) {
  return v->f3 == 0 ? (uint32_t)xphh_push((int32_t)v->rs1, v->rs2) : v->f3 == 1 ? xphh_tick()
       : v->f3 == 2 ? xphh_rd(v->rs1, v->rs2) : xphh_sync(v->rs1);
}

int main(void) {
  /* 1 ------------------------------------------------------------------ vectors */
  xphh_model_init();
  for (int i = 0; i < XPHH_VEC_COUNT; i++) {
    uint32_t r = exec_vec(&XPHH_VECTORS[i]);
    CHECK(r == XPHH_VECTORS[i].rd, "default vector %d: f3=%u got %08X expected %08X", i, XPHH_VECTORS[i].f3, r, XPHH_VECTORS[i].rd);
    if (fails > 5) return 1;
  }
  xphh_model_init();
  for (int i = 0; i < XPHH_FW_VEC_COUNT; i++) {
    uint32_t r = exec_vec(&XPHH_FW_VECTORS[i]);
    CHECK(r == XPHH_FW_VECTORS[i].rd, "firmware vector %d: got %08X expected %08X", i, r, XPHH_FW_VECTORS[i].rd);
    if (fails > 5) return 1;
  }
  printf("vectors: %d + %d checked\n", XPHH_VEC_COUNT, XPHH_FW_VEC_COUNT);

  /* 2 ------------------------------------------------------------------ software baseline */
  static rl_t R;
  rl_init(&R);
  xphh_sync(XPHH_DEFAULT);
  for (int n = 0; n < 5 * XPHH_NS + 17; n++) {
    int16_t x6[6], x9[9];
    for (int c = 0; c < 6; c++) {
      double t = 2 * PI * 60.3 * n / (60.0 * XPHH_NS);
      double v = 12000 * cos(t + c) + 3000 * cos(2 * t - c) + 1500 * cos(5 * t) + (double)((int32_t)(rnd32() >> 20) - 2048);
      x6[c] = (int16_t)lrint(v);
    }
    if (n == 2 * XPHH_NS + 3) x6[0] = -32768;
    rl_step(&R, x6);
    rl_diff(x6, x9);
    for (uint32_t c = 0; c < 9; c++) xphh_push(x9[c], c);
    xphh_tick();
    if (n % 37 == 36 || n == 5 * XPHH_NS + 16)
      for (int c = 0; c < RL_CH; c++)
        for (int b = 0; b < RL_NB[c]; b++) {
          xphh_phasor_t p = xphh_phasor((uint32_t)b, (uint32_t)c);
          CHECK(p.re == R.s[c][b][0] && p.im == R.s[c][b][1], "baseline != model n=%d ch=%d bin=%d", n, c, b);
        }
  }
  printf("software baseline: equal to the model\n");

  /* 3 ------------------------------------------------------------------ ratio and restraint */
  double worst = 0; int disagree = 0;
  for (int i = 0; i < 200000; i++) {
    int sh = (int)(rnd32() % 46);
    xphh_phasor_t f = {(int64_t)(int32_t)rnd32() << (sh > 16 ? 16 : sh) >> 2, (int64_t)(int32_t)rnd32() << (sh > 16 ? 16 : sh) >> 2};
    double scale = ldexp(1.0, -(int)(rnd32() % 12));
    xphh_phasor_t h = {(int64_t)(f.re * scale * ((int32_t)(rnd32() >> 16) / 32768.0)), (int64_t)(f.im * scale)};
    if (i < 3) { h.re = h.im = 0; }
    double ff = hypot((double)f.re, (double)f.im), hh = hypot((double)h.re, (double)h.im);
    if (ff < 1e6) continue;
    double ratio = hh / ff;
    double got = xphh_ratio_q16(f, h) / 65536.0;
    if (ratio < 4) { double e = fabs(got - ratio); if (e > worst) worst = e; }
    for (int k = 0; k < 2; k++) {
      double pct = k ? 0.35 : 0.15;
      uint32_t q = k ? 11469u : 4915u;
      int want = hh >= (q / 32768.0) * ff && hh > 0, have = xphh_restrain(f, h, q);
      if (want != have && fabs(ratio - pct) > 2e-6) disagree++;
    }
  }
  CHECK(worst < 5e-5, "ratio worst error %.3g", worst);
  CHECK(disagree == 0, "restraint disagrees with double precision %d times", disagree);
  printf("ratio: worst error %.2g (Q16), restraint: %d disagreements away from the threshold\n", worst, disagree);

  /* 4 ------------------------------------------------------------------ clean signals */
  xphh_sync(XPHH_DEFAULT);
  CHECK((xphh_rd(XPHH_INFO, 0) >> 31) == 0, "ready before fill");
  for (int n = 0; n < 2 * XPHH_NS; n++) {
    double t = 2 * PI * n / XPHH_NS;
    xphh_push((int32_t)lrint(20000 * cos(t + 0.4) + 4000 * cos(2 * t + 1.0) + 7000 * cos(5 * t - 2.0)), 3);
    xphh_tick();
    if (n == XPHH_NS - 2) CHECK((xphh_rd(XPHH_INFO, 0) >> 31) == 0, "ready one tick early");
  }
  CHECK((xphh_rd(XPHH_INFO, 0) >> 31) == 1, "ready after fill");
  double r2 = xphh_ratio_q16(xphh_phasor(0, 3), xphh_phasor(1, 3)) / 65536.0;
  double r5 = xphh_ratio_q16(xphh_phasor(0, 3), xphh_phasor(2, 3)) / 65536.0;
  CHECK(fabs(r2 - 0.20) < 2e-4 && fabs(r5 - 0.35) < 2e-4, "ratios %.5f %.5f", r2, r5);
  printf("clean signal: I2/I1 = %.5f (0.2), I5/I1 = %.5f (0.35)\n", r2, r5);

  printf("%s (%d failures)\n", fails ? "FAIL" : "PASS", fails);
  return fails != 0;
}
