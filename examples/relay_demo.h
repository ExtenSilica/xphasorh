/* relay_demo.h - transformer differential relay front end on Xphasorh (hardware or the
 * -DXPHH_SOFT model). Integer only, no libm: the same output on the host and on NEORV32.
 *
 * Three synthetic cases, 4 cycles each at 60 Hz, NS = 80 (4800 samples/s), 2 windings:
 *   inrush      energizing from winding 1 (winding 2 open): half-wave-like pulses with a
 *               100 degree conduction angle (2nd harmonic about 33 % of the fundamental),
 *               amplitude decaying cycle by cycle
 *   fault       through load (no differential current) until mid-cycle 1, then an internal
 *               fault fed from both windings: the one-cycle window sees it fully from cycle 2
 *   overexc     overexcitation-like current: fundamental + 45 % 5th harmonic (synthetic)
 * Per phase and at the end of each cycle with a full window: |Id| (differential fundamental),
 * I2/I1 and I5/I1 (per mille), and the decision of a harmonic-blocking differential element:
 * |Id| >= pickup, blocked when I2 >= 15 % or I5 >= 35 % of I1 (common default settings).
 * These are illustrations of the arithmetic, not protection settings advice.
 * Copyright 2026 ExtenSilica. SPDX-License-Identifier: Apache-2.0 */
#ifndef RELAY_DEMO_H
#define RELAY_DEMO_H
#include <stdint.h>
#include "xphasorh.h"
#include "relay_tables.h"
#include "relay_sw.h"

#ifndef RL_PRINTF                 /* NEORV32 printf: %s %c %d %u %x (%x always 8 digits) */
#include <stdio.h>
#define RL_PRINTF printf
#define RL_X8 "%08x"
#endif
#ifndef RL_X8
#define RL_X8 "%x"
#endif

#define RL_PCT2 4915u      /* 15 % in Q15 */
#define RL_PCT5 11469u     /* 35 % in Q15 */
#define RL_PICKUP 3000     /* |Id| pickup in sample units (amplitude) */

static int32_t rl_cos(uint32_t ph) {                 /* ph: 2^32 per turn -> Q15 */
  uint32_t q = ph >> 30, i = (ph >> 20) & 1023u, f = ph & 0xFFFFFu;
  int32_t v;
  if (q == 0 || q == 2) v = RL_COS_Q[i] + (int32_t)(((int64_t)(RL_COS_Q[i + 1] - RL_COS_Q[i]) * f) >> 20);
  else v = RL_COS_Q[1024 - i] + (int32_t)(((int64_t)(RL_COS_Q[1023 - i] - RL_COS_Q[1024 - i]) * f) >> 20);
  return (q == 1 || q == 2) ? -v : v;
}

#define RL_DPH 53687091u                               /* 2^32 / 80 (60 Hz at 4800 Hz) */
static const uint32_t RL_PHASE[3] = {0u, 2863311531u, 1431655765u};   /* 0, -120, +120 deg */

/* one sample of the 6 terminal currents for a case */
static const int32_t RL_DECAY[4] = {256, 218, 185, 157};           /* inrush decay per cycle /256 */
static void rl_case_sample(int cs, uint32_t n, int16_t *x6) {
  for (int p = 0; p < 3; p++) {
    uint32_t th = n * RL_DPH + RL_PHASE[p];
    int32_t c = rl_cos(th);
    int32_t w1 = 0, w2 = 0;
    if (cs == 0) {                                     /* inrush: winding 1 only, decaying */
      const int32_t ca = -5690;                        /* round(32767 cos 100 deg) */
      int32_t pulse = c > ca ? c - ca : 0;             /* 0 .. 38457 */
      int32_t amp = (p == 0 ? 192 : 64) * RL_DECAY[(n / XPHH_NS) & 3];
      w1 = (int32_t)(((int64_t)pulse * amp) >> 16);
    } else if (cs == 1) {                              /* through load, then internal fault */
      if (n < XPHH_NS + XPHH_NS / 2) { w1 = c >> 2; w2 = -(c >> 2); }
      else { w1 = (c * 3) >> 2; w2 = rl_cos(th + 178956971u) >> 2; }   /* infeed from both, +15 deg */
    } else {                                           /* overexcitation-like */
      int32_t c5 = rl_cos(5u * th + 1073741824u);      /* 5th, +90 deg */
      w1 = (c >> 1) + ((c5 * 45 / 100) >> 1);
    }
    x6[p] = (int16_t)w1; x6[3 + p] = (int16_t)w2;
  }
}

static uint32_t rl_mag(xphh_phasor_t f) {             /* |phasor| -> amplitude in sample units */
  /* |f| = isqrt(re^2 + im^2) with a common shift; amplitude = 2 |S| / (NS * 32767) */
  uint64_t mx = xphh_abs64(f.re) | xphh_abs64(f.im);
  int s = 0;
  while ((mx >> s) >= (1ull << 30)) s++;
  int64_t r = f.re >> s, i = f.im >> s;
  uint64_t m = (uint64_t)xphh_isqrt64((uint64_t)(r * r) + (uint64_t)(i * i)) << s;
  return (uint32_t)((2 * m + (uint64_t)XPHH_NS * XPHH_Q / 2) / ((uint64_t)XPHH_NS * XPHH_Q));
}

static uint32_t rl_demo_run(void) {
  static const char *names[3] = {"inrush", "fault", "overexc"};
  uint32_t check = 2166136261u;
  RL_PRINTF("Xphasorh relay demo: NS=%u, 60 Hz, 2 windings, PCT2=15%%, PCT5=35%%, pickup=%d\n",
            (unsigned)XPHH_NS, RL_PICKUP);
  for (int cs = 0; cs < 3; cs++) {
    xphh_sync(XPHH_DEFAULT);
    for (uint32_t n = 0; n < 4 * XPHH_NS; n++) {
      int16_t x6[6], x9[9];
      rl_case_sample(cs, n, x6);
      rl_diff(x6, x9);
      for (uint32_t c = 0; c < 9; c++) xphh_push(x9[c], c);
      xphh_tick();
      if (n % XPHH_NS == XPHH_NS - 1 && (xphh_rd(XPHH_INFO, 0) >> 31)) {
        for (uint32_t p = 0; p < 3; p++) {
          xphh_phasor_t f = xphh_phasor(0, 6 + p), h2 = xphh_phasor(1, 6 + p), h5 = xphh_phasor(2, 6 + p);
          uint32_t id = rl_mag(f);
          uint32_t r2 = (xphh_ratio_q16(f, h2) * 1000u + 32768u) >> 16;
          uint32_t r5 = (xphh_ratio_q16(f, h5) * 1000u + 32768u) >> 16;
          int b2 = xphh_restrain(f, h2, RL_PCT2), b5 = xphh_restrain(f, h5, RL_PCT5);
          const char *dec = id < RL_PICKUP ? "no-op" : b2 ? "BLOCK(2nd)" : b5 ? "BLOCK(5th)" : "TRIP";
          RL_PRINTF("%s cycle %u phase %c: Id=%u I2/I1=%u/1000 I5/I1=%u/1000 -> %s\n",
                    names[cs], (unsigned)(n / XPHH_NS), 'A' + (int)p, (unsigned)id, (unsigned)r2, (unsigned)r5, dec);
          check = (check ^ id) * 16777619u; check = (check ^ r2) * 16777619u;
          check = (check ^ r5) * 16777619u; check = (check ^ (uint32_t)(b2 | b5 << 1)) * 16777619u;
        }
      }
    }
  }
  RL_PRINTF("checksum " RL_X8 "\n", (unsigned)check);
  return check;
}
#endif
