# -*- coding: utf-8 -*-
"""
MOS_step_E_pareto.py — Pareto 前沿图（赛题第 7 项可视化）
three-objective trade-off: cost vs coverage vs capacity-service
"""
from __future__ import annotations
import csv, sys
from pathlib import Path
import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

plt.rcParams["font.sans-serif"] = ["Microsoft YaHei", "SimHei", "DejaVu Sans"]
plt.rcParams["axes.unicode_minus"] = False
plt.rcParams["figure.dpi"] = 150
sys.stdout = open(sys.stdout.fileno(), mode="w", encoding="utf-8", errors="replace", closefd=False)

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
RES, FIG = ROOT / "03_输出" / "结果", ROOT / "03_输出" / "图表"
V = "v1.1.0"

rows = list(csv.DictReader(open(RES / f"MOS_sensitivity_{V}.csv", encoding="utf-8-sig")))
print(f"  敏感性方案 {len(rows)} 个")

inv = np.array([float(r["capex_MRUB"]) for r in rows])
cov = np.array([float(r["coverage_pct"]) for r in rows])
cap = np.array([int(r["stations_cap_limited"]) for r in rows])
pb = np.array([float(r["payback_y"]) for r in rows])
nm = [f"N={r['N_max']},上={r['units_per_site_cap']}" for r in rows]

fig, axes = plt.subplots(1, 3, figsize=(19, 6))

# ★ 图 A：投资 vs 覆盖率（主要 Pareto）
ax = axes[0]
sc = ax.scatter(inv, cov, c=cap, s=220, cmap="RdYlGn_r", edgecolors="black", linewidths=1.2, zorder=5)
for i, t in enumerate(nm):
    ax.annotate(t, (inv[i], cov[i]), fontsize=7.5, xytext=(5, 5), textcoords="offset points")
plt.colorbar(sc, ax=ax, label="容量不足的站数（越绿越好）")
ax.set_xlabel("投资 (百万 RUB)")
ax.set_ylabel("需求覆盖率 (%)")
ax.set_title("图A 投资 vs 覆盖率（颜色=容量不足站数）\n★ Pareto 前沿：覆盖率≥99.93% 时投资 1,188–2,274 MRUB", fontsize=11)
ax.grid(alpha=0.3, ls="--")

# ★ 图 B：投资 vs 回收期
ax = axes[1]
sc2 = ax.scatter(inv, pb, c=cap, s=220, cmap="RdYlGn_r", edgecolors="black", linewidths=1.2, zorder=5)
for i, t in enumerate(nm):
    ax.annotate(t, (inv[i], pb[i]), fontsize=7.5, xytext=(5, 5), textcoords="offset points")
plt.colorbar(sc2, ax=ax, label="容量不足站数")
ax.axhline(5.058, color="red", ls="--", lw=1.5, label="论文单单元 5.058y（条件算例）")
ax.set_xlabel("投资 (百万 RUB)")
ax.set_ylabel("简单回收期 (年)")
ax.set_title("图B 投资 vs 回收期\n★ 全城规模回收期 3.93–10.20y（≠论文条件算例 5.058y）", fontsize=11)
ax.legend(fontsize=8); ax.grid(alpha=0.3, ls="--")

# ★ 图 C：三目标雷达（代表方案）
ax = axes[2]
sel_names = ["N=72,上=3", "N=100,上=6", "N=100,上=9"]
sel_idx = [nm.index(s) for s in sel_names if s in nm]
labels = ["覆盖率\n(归一)", "成本效率\n(1/投资 归一)", "容量满足\n(1-受截比 归一)"]
for k, i in enumerate(sel_idx):
    v_cov = cov[i] / 100
    v_cost = min(inv) / inv[i]
    v_cap = 1 - cap[i] / max(cap)
    vals = [v_cov, v_cost, v_cap] + [v_cov]
    ang = np.linspace(0, 2 * np.pi, len(labels) + 1)
    ax.plot(ang, vals, "o-", lw=2, label=nm[i])
    ax.fill(ang, vals, alpha=0.12)
ax.set_xticks(np.linspace(0, 2 * np.pi, len(labels), endpoint=False))
ax.set_xticklabels(labels, fontsize=9)
ax.set_ylim(0, 1.05)
ax.set_title("图C 三目标权衡（归一化）\n★ 提高容量满足 → 成本效率下降", fontsize=11)
ax.legend(fontsize=8, loc="lower right"); ax.grid(alpha=0.3)

p = FIG / "fig5_pareto_frontier.png"
plt.tight_layout(); plt.savefig(p, bbox_inches="tight"); plt.close()
print(f"  ✅ {p}")
