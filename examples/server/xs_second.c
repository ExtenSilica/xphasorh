/* Xphasorh: 160 samples of 6 terminal currents, three derived residuals, 15 phasors.
 *
 * A relay decides at every sample, so both sides bring every phasor up to date at every
 * sample: S += (x[n] - x[n - 80]) * T[k m].
 * xs_ref: the sample that leaves the window is read from the input, the six twiddles of the
 * sample are loaded once and every product fits in 32 bits. A sum is kept in two words: the
 * sum modulo 2^32, and the sum of the products shifted right by 16. Each shift drops less
 * than 2^16, so the pair gives the exact 48-bit value for up to 65536 samples.
 * xs_acc: nine phh.push and one phh.tick per sample.
 * The output is the 15 phasors, real then imag, each an int64, 240 bytes. */
#include <stddef.h>
#include <stdint.h>
#include "relay_tables.h"
#include "xphasorh.h"
#include "xs.h"

#define NCH_IN 6
#define NSAMP (2 * RL_NS)

static int ready(size_t n_in) {
  return n_in >= (size_t)(NSAMP * NCH_IN * 2);
}

typedef struct { uint32_t lo; int32_t hi; } sum_t;

static inline __attribute__((always_inline)) void cycle(const int16_t *x, sum_t *s, int full) {
  const int16_t *tr = RL_TR, *ti = RL_TI;
  unsigned m2 = 0, m5 = 0;
#define ADD(i, d, t) do { int32_t p_ = (d) * (t); s[i].lo += (uint32_t)p_; s[i].hi += p_ >> 16; } while (0)
#define BOTH(i, d, r, j) do { ADD(i, d, r); ADD((i) + 1, d, j); } while (0)
  for (const int16_t *end = x + RL_NS * NCH_IN; x != end; x += NCH_IN, tr++, ti++) {
    int32_t a0 = x[0], a1 = x[1], a2 = x[2], b0 = x[3], b1 = x[4], b2 = x[5];
    int32_t r0 = (a0 + b0) >> 1, r1 = (a1 + b1) >> 1, r2 = (a2 + b2) >> 1;
    if (full) {
      const int16_t *y = x - RL_NS * NCH_IN;
      int32_t p0 = y[0], p1 = y[1], p2 = y[2], q0 = y[3], q1 = y[4], q2 = y[5];
      r0 -= (p0 + q0) >> 1; r1 -= (p1 + q1) >> 1; r2 -= (p2 + q2) >> 1;
      a0 -= p0; a1 -= p1; a2 -= p2; b0 -= q0; b1 -= q1; b2 -= q2;
    }
    int32_t c = *tr, d = *ti;
    BOTH(0, a0, c, d); BOTH(2, a1, c, d); BOTH(4, a2, c, d);
    BOTH(6, b0, c, d); BOTH(8, b1, c, d); BOTH(10, b2, c, d);
    BOTH(12, r0, c, d); BOTH(18, r1, c, d); BOTH(24, r2, c, d);
    c = RL_TR[m2]; d = RL_TI[m2];
    BOTH(14, r0, c, d); BOTH(20, r1, c, d); BOTH(26, r2, c, d);
    c = RL_TR[m5]; d = RL_TI[m5];
    BOTH(16, r0, c, d); BOTH(22, r1, c, d); BOTH(28, r2, c, d);
    m2 += 2; if (m2 == RL_NS) m2 = 0;
    m5 += 5; if (m5 == RL_NS) m5 = 0;
    __asm__ volatile("" : : : "memory");   /* the 15 phasors are in memory at every sample */
  }
}

__attribute__((noinline))
void xs_ref(const uint8_t *in, size_t n_in, uint8_t *out) {
  if (!ready(n_in)) return;
  const int16_t *x = (const int16_t *)(const void *)in;
  sum_t s[30];
  for (unsigned i = 0; i < 30; i++) s[i].lo = 0, s[i].hi = 0;
  cycle(x, s, 0);
  cycle(x + RL_NS * NCH_IN, s, 1);
  int64_t *o = (int64_t *)(void *)out;
  for (unsigned i = 0; i < 30; i++) {
    int64_t h = (int64_t)s[i].hi * 65536;
    o[i] = h + (int64_t)(uint32_t)(s[i].lo - (uint32_t)h);
  }
}

__attribute__((noinline))
void xs_acc(const uint8_t *in, size_t n_in, uint8_t *out) {
  if (!ready(n_in)) return;
  const int16_t *x = (const int16_t *)(const void *)in, *end = x + NSAMP * NCH_IN;
  (void)xphh_sync(XPHH_DEFAULT);
  for (; x != end; x += NCH_IN) {
    int32_t a0 = x[0], a1 = x[1], a2 = x[2], b0 = x[3], b1 = x[4], b2 = x[5];
    (void)xphh_push(a0, 0); (void)xphh_push(a1, 1); (void)xphh_push(a2, 2);
    (void)xphh_push(b0, 3); (void)xphh_push(b1, 4); (void)xphh_push(b2, 5);
    (void)xphh_push((a0 + b0) >> 1, 6); (void)xphh_push((a1 + b1) >> 1, 7); (void)xphh_push((a2 + b2) >> 1, 8);
    (void)xphh_tick();
  }
  int64_t *o = (int64_t *)(void *)out;
  for (uint32_t c = 0; c < 9; c++)
    for (uint32_t b = 0; b < (c < 6 ? 1u : 3u); b++) {
      xphh_phasor_t p = xphh_phasor(b, c);
      *o++ = p.re; *o++ = p.im;
    }
}
