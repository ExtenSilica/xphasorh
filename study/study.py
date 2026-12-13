#!/usr/bin/env python3
"""Xphasorh quality study on the golden model (bit-exact with the RTL).

Sampling fixed at NS = 80 per nominal 60 Hz cycle (4800 Hz); the relay does not track
frequency. After the one-cycle window has filled, the phasors are evaluated at every sample.
  1. off-nominal frequency, 57..63 Hz: |I1| error and I2/I1 of a current with 20 % 2nd harmonic
  2. leakage: I2/I1 and I5/I1 of a pure sinusoid (internal fault without harmonics), 57..63 Hz
  3. decaying DC offset (fully offset fault, tau = 20..200 ms): spurious I2/I1 per cycle, the
     classic cause of delayed trips with harmonic blocking (relays add a DC filter in front)
  4. inrush (100 degree conduction pulses) and overexcitation-like (45 % 5th) at 57..63 Hz:
     the decision of the blocking element (PCT2 = 15 %, PCT5 = 35 %) must not change
Output: study/results.json, study/summary.md
"""
import json, math, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "tests"))
from xphasorh_ref import Unit, rnd

NS, F0 = 80, 60.0
HERE = Path(__file__).resolve().parent


def run(sig, n_samples):
    """sig(n) -> int sample; returns list of (|I1| amplitude, I2/I1, I5/I1) after fill."""
    u = Unit(NS, 1); u.sync(0)
    out = []
    for n in range(n_samples):
        x = max(-32768, min(32767, sig(n)))
        u.push(x & 0xFFFF, 0); u.tick()
        if u.fill == NS:
            f, h2, h5 = (abs(u.phasor(0, b)) for b in range(3))
            out.append((2 * f / (NS * 32767), h2 / f if f else 0, h5 / f if f else 0))
    return out


def tone(f, a1=12000, r2=0.0, r5=0.0, ph=0.3):
    w = 2 * math.pi * f / (F0 * NS)
    return lambda n: rnd(a1 * (math.cos(w * n + ph) + r2 * math.cos(2 * w * n - 1.0) + r5 * math.cos(5 * w * n + 0.5)))


def main():
    res = {}
    freqs = [57.0, 58.0, 59.0, 59.5, 60.0, 60.5, 61.0, 62.0, 63.0]
    # 1 and 2
    rows = []
    for f in freqs:
        a = run(tone(f, r2=0.20), 6 * NS)
        b = run(tone(f), 6 * NS)
        rows.append(dict(f=f,
                         mag_err_max=max(abs(x[0] / 12000 - 1) for x in a),
                         r2_min=min(x[1] for x in a), r2_max=max(x[1] for x in a),
                         leak2_max=max(x[1] for x in b), leak5_max=max(x[2] for x in b)))
    res["offnominal"] = rows
    # 3: fully offset fault current i = A (cos(wt) - exp(-t/tau)), worst spurious I2/I1 per cycle
    dc = []
    for tau_ms in (20, 50, 100, 200):
        tau = tau_ms / 1000 * F0 * NS                  # in samples
        w = 2 * math.pi / NS
        a = run(lambda n: rnd(12000 * (math.cos(w * n) - math.exp(-n / tau))), 8 * NS)
        per = [max(x[1] for x in a[k * NS:(k + 1) * NS]) for k in range(6)]
        first_below = next((k + 1 for k, v in enumerate(per) if v < 0.15), None)
        dc.append(dict(tau_ms=tau_ms, r2_max_per_cycle=per, first_cycle_below_15pct=first_below))
    res["dc_offset"] = dc
    # 4: decisions at off-nominal frequency
    dec = []
    ca = math.cos(math.radians(100))
    for f in freqs:
        w = 2 * math.pi * f / (F0 * NS)
        inr = run(lambda n: rnd(20000 * max(0.0, math.cos(w * n) - ca)), 6 * NS)
        ovx = run(tone(f, a1=8000, r5=0.45), 6 * NS)
        dec.append(dict(f=f, inrush_r2_min=min(x[1] for x in inr), inrush_blocked_all=all(x[1] >= 0.15 for x in inr),
                        overexc_r5_min=min(x[2] for x in ovx), overexc_blocked_all=all(x[2] >= 0.35 for x in ovx)))
    res["decisions"] = dec
    (HERE / "results.json").write_text(json.dumps(res, indent=1) + "\n")

    L = ["# Xphasorh quality study (golden model, NS = 80, fixed 4800 Hz sampling)", "",
         "Phasors evaluated at every sample after the one-cycle window filled.", "",
         "## 1-2. Off-nominal frequency", "",
         "| f (Hz) | max abs(I1) error | I2/I1 range (true 0.200) | leakage I2/I1, pure tone | leakage I5/I1 |",
         "|---:|---:|---:|---:|---:|"]
    for r in rows:
        L.append(f"| {r['f']:.1f} | {100 * r['mag_err_max']:.2f} % | {r['r2_min']:.3f} .. {r['r2_max']:.3f} | "
                 f"{r['leak2_max']:.4f} | {r['leak5_max']:.4f} |")
    L += ["", "## 3. Decaying DC offset (fully offset fault, no harmonics)", "",
          "| tau (ms) | worst spurious I2/I1 in cycles 1..6 | first cycle below 15 % |", "|---:|---|---:|"]
    for d in dc:
        L.append(f"| {d['tau_ms']} | " + ", ".join(f"{v:.3f}" for v in d["r2_max_per_cycle"]) +
                 f" | {d['first_cycle_below_15pct']} |")
    L += ["", "## 4. Blocking decisions at off-nominal frequency (PCT2 = 15 %, PCT5 = 35 %)", "",
          "| f (Hz) | inrush: min I2/I1 | always blocked | overexcitation: min I5/I1 | always blocked |",
          "|---:|---:|:---:|---:|:---:|"]
    for d in dec:
        L.append(f"| {d['f']:.1f} | {d['inrush_r2_min']:.3f} | {'yes' if d['inrush_blocked_all'] else 'NO'} | "
                 f"{d['overexc_r5_min']:.3f} | {'yes' if d['overexc_blocked_all'] else 'NO'} |")
    (HERE / "summary.md").write_text("\n".join(L) + "\n")
    print("\n".join(L))


if __name__ == "__main__":
    main()
