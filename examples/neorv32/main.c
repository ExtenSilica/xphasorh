/* SPDX-License-Identifier: Apache-2.0  Copyright 2026 ExtenSilica
 *
 * Xphasorh on the NEORV32: self-test + benchmark.
 *  1. golden vectors (the firmware sequence, 2 active channels, reaches a full window)
 *  2. reserved encodings (funct3 = 1xx, CUSTOM-1) must trap and must not change the state
 *  3. the relay demo (examples/relay_demo.h) on the hardware: same lines and checksum as the
 *     software model (tests/expected.txt)
 *  4. benchmark, 2-winding transformer differential front end, 80 samples/cycle:
 *       sw    examples/relay_sw.h: 6 terminal currents (fundamental) + 3 differential currents
 *             (fundamental, 2nd, 5th) = 15 sliding DFTs, 64-bit accumulators (RV32IMC)
 *       xphh  9 phh.push + 1 phh.tick per sample (the unit computes 3 orders on every channel)
 *     both must end with identical phasors; plus the cost of one decision (3 phases)
 * Requires RISCV_ISA_Xcfu = true and this package's CFU (see Makefile). */
#include <neorv32.h>
#define XPHH_VEC_FW_ONLY
#include "xphasorh.h"
#include "xphasorh_vectors.h"
#define RL_PRINTF neorv32_uart0_printf
#include "../relay_demo.h"

#define BAUD_RATE 19200
#define EXPECTED_CHECKSUM 0x9c5a575eu          /* tests/expected.txt */
#define NSAMP (2 * XPHH_NS)

static unsigned checks, errors;
static volatile unsigned illegal_traps;
static void expect(const char *what, uint32_t got, uint32_t want) {
  checks++;
  if (got != want) { errors++; neorv32_uart0_printf("FAIL %s: got 0x%x expected 0x%x\n", what, got, want); }
}
static void expect64(const char *what, int64_t got, int64_t want) {
  expect(what, (uint32_t)got, (uint32_t)want);
  expect(what, (uint32_t)((uint64_t)got >> 32), (uint32_t)((uint64_t)want >> 32));
}
static void illegal_handler(void) { illegal_traps++; }   /* RTE skips the instruction */
static inline uint32_t cyc(void) { return (uint32_t)neorv32_cpu_get_cycle(); }

static rl_t R;
static int16_t adc[NSAMP][6];

static void __attribute__((noinline)) step_hw(const int16_t *x6) {
  int16_t x9[9];
  rl_diff(x6, x9);
  for (uint32_t c = 0; c < 9; c++) xphh_push(x9[c], c);
  xphh_tick();
}
static void __attribute__((noinline)) step_sw(const int16_t *x6) { rl_step(&R, x6); }

int main(void) {
  neorv32_rte_setup();
  neorv32_uart0_setup(BAUD_RATE, 0, 0);
#ifdef SIM
  NEORV32_UART0->CTRL |= (1u << UART_CTRL_TX_SIM_EN);
#endif
  neorv32_uart0_printf("\nXphasorh on NEORV32\n");
  if ((neorv32_cpu_csr_read(CSR_MXISA) & (1u << CSR_MXISA_XCFU)) == 0) {
    neorv32_uart0_printf("ERROR: CFU (Xcfu) not implemented\n");
    return 1;
  }
  uint32_t info = xphh_rd(XPHH_INFO, 0);
  neorv32_uart0_printf("info: NS=%u NCH=%u\n", info & 0xFFFFu, (info >> 16) & 0xFFu);
  expect("info NS/NCH", info & 0x00FFFFFFu, (uint32_t)XPHH_NS | ((uint32_t)XPHH_NCH << 16));

  /* 1. golden vectors */
  for (unsigned i = 0; i < XPHH_FW_VEC_COUNT; i++) {
    const xphh_vec_t *v = &XPHH_FW_VECTORS[i];
    uint32_t r = v->f3 == 0 ? (uint32_t)xphh_push((int32_t)v->rs1, v->rs2) : v->f3 == 1 ? xphh_tick()
               : v->f3 == 2 ? xphh_rd(v->rs1, v->rs2) : xphh_sync(v->rs1);
    expect("vector", r, v->rd);
  }
  neorv32_uart0_printf("vectors: %u run\n", (unsigned)XPHH_FW_VEC_COUNT);

  /* 2. reserved encodings */
  neorv32_rte_handler_install(TRAP_CODE_I_ILLEGAL, illegal_handler);
  uint32_t st_before = xphh_rd(XPHH_STATE, 0), dummy = 0, t0, c_res = 0, c_dec = 0;
  for (int i = 0; i < 3; i++) {
    t0 = cyc();
    __asm__ volatile(".insn r CUSTOM_0, 4, 3, %0, %1, %2" : "=r"(dummy) : "r"(1), "r"(2));
    c_res = cyc() - t0;
  }
  __asm__ volatile(".insn r CUSTOM_0, 7, 3, %0, %1, %2" : "=r"(dummy) : "r"(1), "r"(2));
  __asm__ volatile(".insn r CUSTOM_1, 1, 3, %0, x0, x0" : "=r"(dummy));             /* tick on CUSTOM-1 */
  __asm__ volatile(".insn r CUSTOM_1, 3, 3, %0, %1, x0" : "=r"(dummy) : "r"(0x0304)); /* sync on CUSTOM-1 */
  (void)dummy;
  expect("reserved encodings trap", illegal_traps, 6);
  expect("phase and orders unchanged", xphh_rd(XPHH_STATE, 0), st_before);
  for (int i = 0; i < 3; i++) { t0 = cyc(); __asm__ volatile(".word 0x0000007F"); c_dec = cyc() - t0; }
  neorv32_uart0_printf("illegal-instruction trap: reserved encoding %u cycles, decode-time %u cycles\n", c_res, c_dec);

  /* single instruction cost (warm) */
  uint32_t c_nop = 0, c_push = 0, c_tick = 0, c_rd = 0;
  xphh_sync(XPHH_DEFAULT);
  for (int i = 0; i < 3; i++) {
    t0 = cyc(); __asm__ volatile("nop"); c_nop = cyc() - t0;
    t0 = cyc(); (void)xphh_push(1234, 0); c_push = cyc() - t0;
    t0 = cyc(); (void)xphh_tick(); c_tick = cyc() - t0;
    t0 = cyc(); (void)xphh_rd(XPHH_BIN(1), 0); c_rd = cyc() - t0;
  }
  neorv32_uart0_printf("cycles per measured block: nop %u, push %u, tick %u, rd %u\n", c_nop, c_push, c_tick, c_rd);

  /* 3. relay demo on the hardware */
  t0 = cyc();
  uint32_t chk = rl_demo_run();
  uint32_t c_demo = cyc() - t0;
  expect("demo checksum = software model", chk, EXPECTED_CHECKSUM);

  /* 4. benchmark */
  uint32_t s = 12345;
  for (int n = 0; n < NSAMP; n++)
    for (int c = 0; c < 6; c++) { s = s * 1103515245u + 12345u; adc[n][c] = (int16_t)(s >> 17); }
  rl_init(&R);
  t0 = cyc();
  for (int n = 0; n < NSAMP; n++) step_sw(adc[n]);
  uint32_t c_sw = cyc() - t0;
  (void)xphh_sync(XPHH_DEFAULT);
  t0 = cyc();
  for (int n = 0; n < NSAMP; n++) step_hw(adc[n]);
  uint32_t c_hw = cyc() - t0;
  for (int c = 0; c < RL_CH; c++)
    for (int b = 0; b < RL_NB[c]; b++) {
      xphh_phasor_t p = xphh_phasor((uint32_t)b, (uint32_t)c);
      expect64("phasor re sw = hw", p.re, R.s[c][b][0]);
      expect64("phasor im sw = hw", p.im, R.s[c][b][1]);
    }
  /* decision cost: 3 phases, read fundamental, 2nd, 5th of Id, two restraint checks each */
  volatile int sink = 0;
  t0 = cyc();
  for (uint32_t p = 0; p < 3; p++) {
    xphh_phasor_t f = xphh_phasor(0, 6 + p), h2 = xphh_phasor(1, 6 + p), h5 = xphh_phasor(2, 6 + p);
    sink += xphh_restrain(f, h2, RL_PCT2) | xphh_restrain(f, h5, RL_PCT5) << 1;
  }
  uint32_t c_dec3 = cyc() - t0;
  neorv32_uart0_printf("BENCH sw   %u cycles  %u.%u per sample (15 DFTs)\n", c_sw, c_sw / NSAMP, (10 * (c_sw % NSAMP)) / NSAMP);
  neorv32_uart0_printf("BENCH xphh %u cycles  %u.%u per sample (9 push + tick)\n", c_hw, c_hw / NSAMP, (10 * (c_hw % NSAMP)) / NSAMP);
  neorv32_uart0_printf("BENCH decision (3 phases, 2nd and 5th restraint) %u cycles\n", c_dec3);
  neorv32_uart0_printf("BENCH demo run (3 cases x 4 cycles, incl. signal generation and prints) %u cycles\n", c_demo);
  neorv32_uart0_printf("XPHASORH NEORV32 TEST: %s (%u checks, %u errors)\n", errors ? "FAIL" : "PASS", checks, errors);
  return 0;
}
