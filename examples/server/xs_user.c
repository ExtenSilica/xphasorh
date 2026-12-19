/* Xphasorh: 160 samples of 6 terminal currents, three derived residuals, 15 phasors.
 *
 * Only the phasors after the last sample are written, and they depend on the last cycle only,
 * so both sides process 80 samples.
 * xs_ref: a DFT of the block. The twiddles repeat with a sign at half a period and mirror around
 * it, so samples are added first and each product serves four or more of them.
 * xs_acc: nine phh.push and one phh.tick per sample.
 * xs_second.c is the case of a relay, with every phasor up to date at every sample.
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

#define FOLD(re, im, y, st, n, k) do { /* n points, order k: T repeats with a sign at n/2, n/2 - m, n - m */ \
    re += (int64_t)((int32_t)(y)[0] - (y)[(n) / 2 * (st)]) * RL_TR[0]; \
    im += (int64_t)((int32_t)(y)[(n) / 4 * (st)] - (y)[3 * (n) / 4 * (st)]) * RL_TI[RL_NS / 4]; \
    for (unsigned m = 1; m < (n) / 4; m++) { \
      int32_t u = (int32_t)(y)[m * (st)] - (y)[(m + (n) / 2) * (st)], v = (int32_t)(y)[((n) / 2 - m) * (st)] - (y)[((n) - m) * (st)]; \
      re += (int64_t)(u - v) * RL_TR[(k) * m]; im += (int64_t)(u + v) * RL_TI[(k) * m]; } } while (0)

__attribute__((noinline))
void xs_ref(const uint8_t *in, size_t n_in, uint8_t *out) {
  if (!ready(n_in)) return;
  const int16_t *x = (const int16_t *)(const void *)in + RL_NS * NCH_IN;
  int64_t *o = (int64_t *)(void *)out;
  for (unsigned c = 0; c < 6; c++, o += 2) {
    int64_t re = 0, im = 0;
    const int16_t *y = x + c;
    FOLD(re, im, y, NCH_IN, 80, 1);
    o[0] = re; o[1] = im;
  }
  for (unsigned p = 0; p < 3; p++, o += 6) {
    int16_t r[RL_NS]; int32_t h[40], z[16];
    const int16_t *y = x + p;
    for (unsigned m = 0; m < RL_NS; m++, y += NCH_IN) r[m] = (int16_t)((y[0] + y[3]) >> 1);
    for (unsigned m = 0; m < 40; m++) h[m] = r[m] + r[m + 40];
    for (unsigned m = 0; m < 16; m++) z[m] = r[m] + r[m + 16] + r[m + 32] + r[m + 48] + r[m + 64];
    int64_t re = 0, im = 0;
    FOLD(re, im, r, 1, 80, 1); o[0] = re; o[1] = im; re = im = 0;
    FOLD(re, im, h, 1, 40, 2); o[2] = re; o[3] = im; re = im = 0;
    FOLD(re, im, z, 1, 16, 5); o[4] = re; o[5] = im;
  }
}

__attribute__((noinline))
void xs_acc(const uint8_t *in, size_t n_in, uint8_t *out) {
  if (!ready(n_in)) return;
  const int16_t *x = (const int16_t *)(const void *)in, *end = x + NSAMP * NCH_IN;
  x += RL_NS * NCH_IN;   /* the last phasors depend on the last cycle only */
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
