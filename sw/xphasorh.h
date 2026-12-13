/* xphasorh.h - Xphasorh harmonic phasor instructions for protection relays: intrinsics,
 * bit-exact software model and the harmonic-restraint helpers.
 *
 *   phh.push rd, rs1, rs2   per channel and sample: three one-cycle sliding DFTs (orders k0..k2)
 *   phh.tick rd             end of the sample period: phase index and twiddle indices
 *   phh.rd   rd, rs1, rs2   read a phasor (48-bit, lo or hi word, re or im) or an info word
 *   phh.sync rd, rs1        set the harmonic orders (0 -> 1, 2, 5) and clear the state
 * Encoding: CUSTOM-0, R-type, funct7 = 0000011, funct3 = 0..3 (4..7 reserved).
 * Semantics: docs/spec.md; golden model: tests/xphasorh_ref.py.
 *
 * Build with -DXPHH_SOFT for the host model (same results as the hardware, NS = XPHH_NS,
 * NCH = XPHH_NCH, defaults 80 and 16). The intrinsics use .insn, so stock GCC/Clang work.
 *
 * Copyright 2026 ExtenSilica. SPDX-License-Identifier: Apache-2.0 */
#ifndef XPHASORH_H
#define XPHASORH_H
#include <stdint.h>

#ifndef XPHH_NS
#define XPHH_NS 80           /* samples per nominal cycle (must match the RTL generic) */
#endif
#ifndef XPHH_NCH
#define XPHH_NCH 16          /* channels, power of two (must match the RTL generic) */
#endif
#define XPHH_Q 32767         /* twiddle scale: |S| = A * NS * 32767 / 2 for amplitude A */

/* phh.rd selectors: bin in bits 2:1 */
#define XPHH_BIN(b)  ((uint32_t)(b) << 1)
#define XPHH_IM      1u
#define XPHH_HI      8u
#define XPHH_INFO    6u      /* rd = NS | NCH << 16 | ready << 31 */
#define XPHH_STATE   7u      /* rd = m | k0 << 8 | k1 << 16 | k2 << 24 */
/* phh.sync operand */
#define XPHH_ORDERS(k0, k1, k2) ((uint32_t)(k0) | (uint32_t)(k1) << 8 | (uint32_t)(k2) << 16)
#define XPHH_DEFAULT 0u      /* orders 1, 2, 5 */

#ifndef XPHH_SOFT
/* ------------------------------------------------------------------ hardware intrinsics */
static inline int32_t xphh_push(int32_t x, uint32_t ch) {
  int32_t rd;
  __asm__ volatile(".insn r CUSTOM_0, 0, 3, %0, %1, %2" : "=r"(rd) : "r"(x), "r"(ch));
  return rd;
}
static inline uint32_t xphh_tick(void) {
  uint32_t rd;
  __asm__ volatile(".insn r CUSTOM_0, 1, 3, %0, x0, x0" : "=r"(rd));
  return rd;
}
static inline uint32_t xphh_rd(uint32_t sel, uint32_t ch) {
  uint32_t rd;
  __asm__ volatile(".insn r CUSTOM_0, 2, 3, %0, %1, %2" : "=r"(rd) : "r"(sel), "r"(ch));
  return rd;
}
static inline uint32_t xphh_sync(uint32_t orders) {
  uint32_t rd;
  __asm__ volatile(".insn r CUSTOM_0, 3, 3, %0, %1, x0" : "=r"(rd) : "r"(orders));
  return rd;
}
#else
/* ------------------------------------------------------------------ bit-exact software model */
#include <math.h>
typedef struct {
  int16_t ring[XPHH_NCH][XPHH_NS];
  int64_t s[XPHH_NCH][3][2];
  int16_t tw[XPHH_NS][2];
  uint32_t m, fill, k[3], ix[3], init;
} xphh_model_t;
static xphh_model_t xphh_m;
static inline int64_t xphh_wrap48(int64_t v) { return (int64_t)((uint64_t)v << 16) >> 16; }
static inline double xphh_rnd(double v) { return v >= 0 ? floor(v + 0.5) : -floor(-v + 0.5); }
static void xphh_clear(void) {
  xphh_m.m = xphh_m.fill = 0;
  for (int b = 0; b < 3; b++) xphh_m.ix[b] = 0;
  for (int c = 0; c < XPHH_NCH; c++)
    for (int b = 0; b < 3; b++) xphh_m.s[c][b][0] = xphh_m.s[c][b][1] = 0;
}
static void xphh_set_orders(uint32_t rs1) {
  static const uint32_t def[3] = {1, 2, 5};
  for (int b = 0; b < 3; b++) {
    uint32_t k = (rs1 & 0xFFFFFFu) == 0 ? def[b] : (rs1 >> (8 * b)) & 0xFFu;
    xphh_m.k[b] = k < XPHH_NS ? k : 0;
  }
}
static void xphh_model_init(void) {
  const double pi = 3.14159265358979323846;
  for (int i = 0; i < XPHH_NS; i++) {
    xphh_m.tw[i][0] = (int16_t)xphh_rnd(32767.0 * cos(2.0 * pi * i / XPHH_NS));
    xphh_m.tw[i][1] = (int16_t)xphh_rnd(-32767.0 * sin(2.0 * pi * i / XPHH_NS));
  }
  xphh_set_orders(0);
  xphh_clear();
  xphh_m.init = 1;
}
static inline int32_t xphh_push(int32_t x32, uint32_t ch) {
  if (!xphh_m.init) xphh_model_init();
  int32_t x = (int16_t)(uint16_t)x32;
  ch &= XPHH_NCH - 1;
  int32_t old = xphh_m.fill == XPHH_NS ? xphh_m.ring[ch][xphh_m.m] : 0;
  xphh_m.ring[ch][xphh_m.m] = (int16_t)x;
  int64_t d = (int64_t)x - old;
  for (int b = 0; b < 3; b++) {
    const int16_t *t = xphh_m.tw[xphh_m.ix[b]];
    xphh_m.s[ch][b][0] = xphh_wrap48(xphh_m.s[ch][b][0] + d * t[0]);
    xphh_m.s[ch][b][1] = xphh_wrap48(xphh_m.s[ch][b][1] + d * t[1]);
  }
  return old;
}
static inline uint32_t xphh_tick(void) {
  if (!xphh_m.init) xphh_model_init();
  xphh_m.m = (xphh_m.m + 1) % XPHH_NS;
  for (int b = 0; b < 3; b++) xphh_m.ix[b] = (xphh_m.ix[b] + xphh_m.k[b]) % XPHH_NS;
  if (xphh_m.fill < XPHH_NS) xphh_m.fill++;
  return xphh_m.m;
}
static inline uint32_t xphh_rd(uint32_t sel, uint32_t ch) {
  if (!xphh_m.init) xphh_model_init();
  ch &= XPHH_NCH - 1;
  uint32_t b = (sel >> 1) & 3u, im = sel & 1u;
  if (b == 3u)
    return im ? xphh_m.m | xphh_m.k[0] << 8 | xphh_m.k[1] << 16 | xphh_m.k[2] << 24
              : (uint32_t)XPHH_NS | ((uint32_t)XPHH_NCH << 16) | (xphh_m.fill == XPHH_NS ? 0x80000000u : 0u);
  int64_t v = xphh_m.s[ch][b][im];
  return (sel & XPHH_HI) ? (uint32_t)(int32_t)(v >> 32) : (uint32_t)(uint64_t)v;
}
static inline uint32_t xphh_sync(uint32_t orders) {
  if (!xphh_m.init) xphh_model_init();
  uint32_t prev = xphh_m.k[0] | xphh_m.k[1] << 8 | xphh_m.k[2] << 16;
  xphh_set_orders(orders);
  xphh_clear();
  return prev;
}
#endif

/* ------------------------------------------------------------------ phasor read */
typedef struct { int64_t re, im; } xphh_phasor_t;
static inline int64_t xphh_read48(uint32_t sel, uint32_t ch) {
  uint32_t lo = xphh_rd(sel, ch);
  int32_t hi = (int32_t)xphh_rd(sel | XPHH_HI, ch);
  return (int64_t)((uint64_t)(int64_t)hi << 32 | lo);
}
static inline xphh_phasor_t xphh_phasor(uint32_t bin, uint32_t ch) {
  xphh_phasor_t p = {xphh_read48(XPHH_BIN(bin), ch), xphh_read48(XPHH_BIN(bin) | XPHH_IM, ch)};
  return p;
}

/* ------------------------------------------------------------------ harmonic restraint
 * Returns 1 when |h| >= pct * |f|, pct in Q15 (e.g. 15 % -> 4915). Integer only: both phasors
 * are shifted by the same amount so that every component fits 30 bits, then
 * |h|^2 * 2^30 >= pct^2 * |f|^2 is evaluated as |h|^2 >= (pct^2 * (|f|^2 >> 30)) with 64-bit
 * products. A zero fundamental restrains whenever the harmonic is nonzero. */
static inline uint64_t xphh_abs64(int64_t v) { return v < 0 ? (uint64_t)(-v) : (uint64_t)v; }
static inline int xphh_restrain(xphh_phasor_t f, xphh_phasor_t h, uint32_t pct_q15) {
  uint64_t mx = xphh_abs64(f.re) | xphh_abs64(f.im) | xphh_abs64(h.re) | xphh_abs64(h.im);
  int s = 0;
  while ((mx >> s) >= (1ull << 30)) s++;
  int64_t fr = f.re >> s, fi = f.im >> s, hr = h.re >> s, hi = h.im >> s;
  uint64_t f2 = (uint64_t)(fr * fr) + (uint64_t)(fi * fi);   /* < 2^61 */
  uint64_t h2 = (uint64_t)(hr * hr) + (uint64_t)(hi * hi);
  uint64_t p2 = (uint64_t)pct_q15 * pct_q15;                  /* Q30, < 2^30 */
  return h2 >= p2 * (f2 >> 30) + ((p2 * (f2 & 0x3FFFFFFFu)) >> 30) && h2 != 0;
}
/* Ratio |h| / |f| in Q16 (host and reports; uses one 64-bit division and an integer sqrt). */
static inline uint32_t xphh_isqrt64(uint64_t v) {
  uint64_t r = 0, bit = 1ull << 62;
  while (bit > v) bit >>= 2;
  while (bit) {
    if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; } else r >>= 1;
    bit >>= 2;
  }
  return (uint32_t)r;
}
static inline uint32_t xphh_ratio_q16(xphh_phasor_t f, xphh_phasor_t h) {
  uint64_t mx = xphh_abs64(f.re) | xphh_abs64(f.im) | xphh_abs64(h.re) | xphh_abs64(h.im);
  int s = 0;
  while ((mx >> s) >= (1ull << 30)) s++;
  int64_t fr = f.re >> s, fi = f.im >> s, hr = h.re >> s, hi = h.im >> s;
  uint64_t f2 = (uint64_t)(fr * fr) + (uint64_t)(fi * fi);
  uint64_t h2 = (uint64_t)(hr * hr) + (uint64_t)(hi * hi);
  if (f2 == 0) return h2 ? 0xFFFFFFFFu : 0;
  while (h2 >= (1ull << 31)) { h2 >>= 2; f2 >>= 2; }      /* keep h2 << 32 in 64 bits */
  if (f2 == 0) return 0xFFFFFFFFu;
  uint64_t q = (h2 << 32) / f2;                            /* (|h|/|f|)^2 in Q32 */
  return xphh_isqrt64(q);                                  /* |h|/|f| in Q16 */
}
#endif
