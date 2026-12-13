#!/usr/bin/env python3
"""Figures for the Xphasorh preprint, generated from the package's raw results (data/)."""
import json, re
from pathlib import Path
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

D = Path(__file__).with_name("data")
plt.rcParams.update({"font.family": "serif", "font.size": 8, "axes.linewidth": 0.6,
                     "xtick.major.width": 0.6, "ytick.major.width": 0.6, "pdf.fonttype": 42})
W = 3.45  # IEEE column width (in)
GREEN = "#0B6E4F"

# ---- Fig. ratio: measured I2/I1 band and pure-tone leakage vs frequency -------------------
R = json.loads((D / "quality_results.json").read_text())
off = R["offnominal"]
f = [r["f"] for r in off]
fig, ax = plt.subplots(figsize=(W, 2.25))
ax.fill_between(f, [r["r2_min"] for r in off], [r["r2_max"] for r in off], color=GREEN, alpha=0.25, lw=0,
                label="I2/I1 measured, signal with 20 % 2nd (min–max)")
ax.plot(f, [0.20] * len(f), color=GREEN, lw=0.9, label="true I2/I1 = 0.20")
ax.plot(f, [r["leak2_max"] for r in off], color="#333333", lw=0.9, marker="o", ms=2.2,
        label="spurious I2/I1, pure sinusoid (max)")
ax.axhline(0.15, color="#B84A17", lw=0.8, ls="--")
ax.text(57.1, 0.157, "15 % blocking level", fontsize=6.5, color="#B84A17")
ax.set_xlim(57, 63); ax.set_ylim(0, 0.30)
ax.set_xlabel("signal frequency (Hz), sampling fixed at 4,800 Hz")
ax.set_ylabel("I2 / I1")
for s in ("top", "right"):
    ax.spines[s].set_visible(False)
ax.grid(alpha=0.25, lw=0.5)
ax.legend(fontsize=6.2, frameon=False, loc="lower center", ncol=1, bbox_to_anchor=(0.5, 1.0))
fig.tight_layout(pad=0.3)
fig.savefig("fig_ratio.pdf")

# ---- Fig. load: CPU share of a 100 MHz core vs samples per cycle --------------------------
txt = (D / "neorv32_run.txt").read_text()
sw = float(re.search(r"BENCH sw\s+\d+ cycles\s+([\d.]+)", txt).group(1))
hw = float(re.search(r"BENCH xphh\s+\d+ cycles\s+([\d.]+)", txt).group(1))
dec = float(re.search(r"BENCH decision \(3 phases, 2nd and 5th restraint\) (\d+)", txt).group(1))
spcs = [16, 32, 80]
ev = dec * 8 * 60 / 1e6                    # 8 evaluations per cycle, % of 100 MHz
fig, ax = plt.subplots(figsize=(W, 1.6))
y = 0
ticks, labels = [], []
for spc in spcs:
    for name, per, col in (("Xphasorh", hw, GREEN), ("C", sw, "#BDBDBD")):
        a = per * spc * 60 / 1e6
        ax.barh(y, a, color=col, edgecolor="#333333", lw=0.4, height=0.7)
        ax.barh(y, ev, left=a, color="white", edgecolor="#333333", lw=0.4, height=0.7, hatch="////")
        ax.text(a + ev + 0.25, y, f"{a + ev:.1f} %", va="center", fontsize=6.6)
        ticks.append(y); labels.append(f"{spc} spc, {name}")
        y += 1
    y += 0.5
ax.set_yticks(ticks, labels, fontsize=6.6)
ax.invert_yaxis()
ax.set_xlim(0, 20)
ax.set_xlabel("CPU share at 60 Hz, 100 MHz core (%)")
for s in ("top", "right"):
    ax.spines[s].set_visible(False)
fig.tight_layout(pad=0.3)
fig.savefig("fig_load.pdf")
print(dict(sw=sw, hw=hw, dec=dec, ev=round(ev, 3)))
