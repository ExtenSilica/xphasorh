#!/usr/bin/env python3
"""Xphasorh golden model (bit-exact reference for the RTL and the C soft model).

Harmonic phasors for protection relays: per channel and sample, one exact integer
one-cycle sliding DFT for each of three harmonic orders (default 1, 2, 5: fundamental,
inrush and overexcitation restraint of transformer differential protection).

State (generics NS = samples per nominal cycle, NCH = channels, power of two):
  m          phase index 0..NS-1          fill  ticks since sync, saturates at NS
  k[0..2]    harmonic orders, each 0..NS-1 (reset and sync default: 1, 2, 5; >= NS -> 0)
  idx[0..2]  twiddle indices, always (m * k[b]) mod NS
  per channel: ring[NS] (int16), S[0..2] (re, im): 48-bit two's complement

Instructions (CUSTOM-0, funct7 = 0000011):
  f3=0 phh.push rd, rs1, rs2   x = sext(rs1[15:0]), ch = rs2 mod NCH
         old = ring[ch][m] if fill == NS else 0;  ring[ch][m] = x;  d = x - old
         S[ch][b] += d * T[idx[b]]  for b = 0, 1, 2;   rd = sext(old)
  f3=1 phh.tick rd             m = (m+1) mod NS; idx[b] = (idx[b] + k[b]) mod NS;
                               fill = min(fill+1, NS); rd = m (new). rs1, rs2 ignored.
  f3=2 phh.rd   rd, rs1, rs2   ch = rs2 mod NCH; b = rs1[2:1]; rs1[0]: imag; rs1[3]: high word
         b < 3:  rs1[3] = 0: rd = S[ch][b][31:0]; rs1[3] = 1: rd = sext(S[ch][b][47:32])
         b = 3:  rs1[0] = 0: rd = NS | NCH << 16 | (fill == NS) << 31
                 rs1[0] = 1: rd = m | k[0] << 8 | k[1] << 16 | k[2] << 24
  f3=3 phh.sync rd, rs1        rd = k[0] | k[1] << 8 | k[2] << 16 (previous orders)
         k = (1, 2, 5) if rs1[23:0] == 0 else (rs1[7:0], rs1[15:8], rs1[23:16]); an order >= NS
         becomes 0; m = 0, idx = 0, fill = 0, all S = 0 (ring reads as zeros until refilled)
  f3=4..7 reserved (illegal instruction)
Twiddles: T[i] = (rnd(32767 cos(2 pi i / NS)), rnd(-32767 sin(2 pi i / NS))), rnd = half away from zero.
"""
import math, random, sys

ACC_BITS = 48
MASK48 = (1 << ACC_BITS) - 1
M32 = 0xFFFFFFFF
NB = 3
K_DEFAULT = (1, 2, 5)


def rnd(v):
    return int(math.floor(abs(v) + 0.5)) * (1 if v >= 0 else -1)


def twiddles(ns):
    return [(rnd(32767 * math.cos(2 * math.pi * i / ns)), rnd(-32767 * math.sin(2 * math.pi * i / ns)))
            for i in range(ns)]


def wrap48(v):
    v &= MASK48
    return v - (1 << ACC_BITS) if v >> (ACC_BITS - 1) else v


def s16(v):
    v &= 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


class Unit:
    def __init__(self, ns=80, nch=8):
        assert 2 <= ns <= 256 and nch in (1, 2, 4, 8, 16)
        self.ns, self.nch, self.T = ns, nch, twiddles(ns)
        self.ring = [[0x5A5A - 0x10000] * ns for _ in range(nch)]   # power-on: don't care (masked)
        self.k = [kk if kk < ns else 0 for kk in K_DEFAULT]
        self._clear()

    def _clear(self):
        self.m = 0; self.fill = 0; self.idx = [0] * NB
        self.s = [[[0, 0] for _ in range(NB)] for _ in range(self.nch)]

    def push(self, rs1, rs2):
        x = s16(rs1); ch = rs2 % self.nch
        old = self.ring[ch][self.m] if self.fill == self.ns else 0
        self.ring[ch][self.m] = x
        d = x - old
        for b in range(NB):
            tr, ti = self.T[self.idx[b]]
            acc = self.s[ch][b]
            acc[0] = wrap48(acc[0] + d * tr); acc[1] = wrap48(acc[1] + d * ti)
        return old & M32

    def tick(self, rs1=0, rs2=0):
        self.m = (self.m + 1) % self.ns
        self.idx = [(self.idx[b] + self.k[b]) % self.ns for b in range(NB)]
        self.fill = min(self.fill + 1, self.ns)
        return self.m

    def rd(self, rs1, rs2):
        ch = rs2 % self.nch; b = (rs1 >> 1) & 3; im = rs1 & 1; hi = (rs1 >> 3) & 1
        if b == 3:
            if im:
                return self.m | (self.k[0] << 8) | (self.k[1] << 16) | (self.k[2] << 24)
            return (self.ns | (self.nch << 16) | ((1 << 31) if self.fill == self.ns else 0)) & M32
        v = self.s[ch][b][im]
        return ((v >> 32) & M32) if hi else (v & M32)

    def sync(self, rs1, rs2=0):
        prev = self.k[0] | (self.k[1] << 8) | (self.k[2] << 16)
        req = K_DEFAULT if (rs1 & 0xFFFFFF) == 0 else ((rs1 & 0xFF), (rs1 >> 8) & 0xFF, (rs1 >> 16) & 0xFF)
        self.k = [kk if kk < self.ns else 0 for kk in req]
        self._clear()
        return prev

    def exec(self, f3, rs1, rs2):
        rs1 &= M32; rs2 &= M32
        return (self.push, self.tick, self.rd, self.sync)[f3](rs1, rs2)

    def phasor(self, ch, b):
        return complex(*self.s[ch][b])


# ------------------------------------------------------------------ self-checks
def _check():
    fails = 0

    def ok(c, msg):
        nonlocal fails
        if not c:
            print("FAIL:", msg); fails += 1
    rng = random.Random(1)
    # 1. twiddle anchors
    T = twiddles(80)
    ok(T[0] == (32767, 0) and T[20] == (0, -32767) and T[40] == (-32767, 0), "twiddle anchors")
    # 2. invariant: after fill, S[b] == sum_i ring[i] * T[(i * k_b) mod NS] (direct DFT), random orders
    for ns, nch in ((80, 8), (15, 4), (256, 1), (2, 2)):
        for trial in range(3):
            u = Unit(ns, nch)
            ks = [rng.randrange(ns) for _ in range(NB)]
            u.sync(ks[0] | (ks[1] << 8) | (ks[2] << 16) if any(ks) else 0)
            for n in range(2 * ns + rng.randrange(ns) + 1):
                for c in range(nch):
                    u.push(rng.randrange(-32768, 32768), c)
                u.tick()
            for c in range(nch):
                for b in range(NB):
                    kk = u.k[b]
                    sr = sum(u.ring[c][i] * u.T[(i * kk) % ns][0] for i in range(ns))
                    si = sum(u.ring[c][i] * u.T[(i * kk) % ns][1] for i in range(ns))
                    ok((wrap48(sr), wrap48(si)) == tuple(u.s[c][b]), f"direct-DFT invariant ns={ns} ch={c} b={b}")
            ok(u.idx == [(u.m * u.k[b]) % ns for b in range(NB)], f"idx == m*k mod NS (ns={ns})")
    # 3. harmonic magnitudes and the 2nd/5th ratios of an inrush-like current
    ns = 80; u = Unit(ns, 1); u.sync(0)
    a1, r2, r5 = 20000, 0.20, 0.05
    for n in range(3 * ns):
        t = 2 * math.pi * n / ns
        u.push(rnd(a1 * math.cos(t + 0.3) + r2 * a1 * math.cos(2 * t - 1.0) + r5 * a1 * math.cos(5 * t + 2.0)) & 0xFFFF, 0)
        u.tick()
    mag = [abs(u.phasor(0, b)) * 2 / (ns * 32767) for b in range(NB)]
    ok(abs(mag[0] - a1) < 1.0, "fundamental magnitude")
    ok(abs(mag[1] / mag[0] - r2) < 2e-4 and abs(mag[2] / mag[0] - r5) < 2e-4, "2nd and 5th ratios")
    # 4. orders: default, explicit, invalid (>= NS -> 0), info words, sync return value
    u = Unit(80, 8)
    ok(u.rd(0b111, 0) == (0 | 1 << 8 | 2 << 16 | 5 << 24), "reset orders 1, 2, 5")
    ok(u.sync(3 | 4 << 8 | 90 << 16) == (1 | 2 << 8 | 5 << 16), "sync returns previous orders")
    ok(u.k == [3, 4, 0], "order >= NS becomes 0")
    ok(u.sync(0xFF000000) == (3 | 4 << 8) and u.k == [1, 2, 5], "rs1[23:0] == 0 -> defaults")
    ok(Unit(4, 1).k == [1, 2, 0], "defaults reduced for small NS")
    ok(u.rd(0b110, 0) == 80 | (8 << 16), "info before fill")
    for _ in range(83):
        u.tick()
    ok(u.rd(0b110, 0) >> 31 == 1 and u.rd(0b111, 0) & 0xFF == 3, "info after fill, m")
    ok(u.idx == [3, 6, 15], "twiddle indices after 83 ticks")
    # 5. 48-bit wrap and hi/lo read
    u = Unit(16, 1); u.sync(0); u.s[0][1][0] = wrap48((1 << 47) - 1)
    u.push(0, 0)
    ok(u.rd(0b1010, 0) == 0x7FFF and u.rd(0b0010, 0) == 0xFFFFFFFF, "hi/lo read")
    u.ring[0] = [0] * 16; u.fill = 16
    u.push(1, 0)                                  # idx = 0 -> +32767 into re of every bin
    ok(u.s[0][1][0] < 0 and u.s[0][1][0] == wrap48((1 << 47) - 1 + 32767), "48-bit wrap")
    # 6. fill: the delay line reads as zero until NS ticks after sync
    u = Unit(8, 1); u.sync(0)
    ok(u.push(123, 0) == 0, "old = 0 during fill")
    for _ in range(8):
        u.tick()
    ok(u.push(5, 0) == 123, "old = ring after fill")
    print("golden model self-checks:", "PASS" if fails == 0 else f"FAIL ({fails})")
    return fails


if __name__ == "__main__":
    sys.exit(1 if _check() else 0)
