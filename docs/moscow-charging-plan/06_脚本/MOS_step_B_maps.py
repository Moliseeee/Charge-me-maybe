# -*- coding: utf-8 -*-
"""
MOS_step_B_maps.py — 部署地图（赛题第 1 项）
map-based visualization of the proposed deployment model

输出：
  图1 部署地图（需求热力 + 建成站 + 电网状态）
  图2 利用率热力图
  图3 邻站负荷分配
  图4 电网容量与状态
"""
from __future__ import annotations
import csv, json, math, os, sys
from pathlib import Path
from collections import Counter
import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import Circle
from matplotlib.collections import LineCollection

# ★ Windows 中文字体铁律（禁用 Noto 可变字体）
plt.rcParams["font.sans-serif"] = ["Microsoft YaHei", "SimHei", "DejaVu Sans"]
plt.rcParams["axes.unicode_minus"] = False
plt.rcParams["figure.dpi"] = 150

sys.stdout = open(sys.stdout.fileno(), mode="w", encoding="utf-8", errors="replace", closefd=False)

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent   # 02_程序 → Moscow_Charging_Sim
DATA, OUT = ROOT / "01_数据", ROOT / "03_输出"
RAW, CLEAN, MINPUT = DATA / "原始", DATA / "清洗", DATA / "模型输入"
RES, FIG, AUD = OUT / "结果", OUT / "图表", OUT / "审计"
for d in (FIG,):
    d.mkdir(parents=True, exist_ok=True)
V = "v1.0.0"


def load_csv(p):
    with open(p, encoding="utf-8-sig") as f:
        return list(csv.DictReader(f))


def fnum(v):
    try:
        return float(str(v).replace(",", "."))
    except (TypeError, ValueError):
        return None


print("=" * 78)
print("  B. 部署地图（赛题第 1 项）")
print("=" * 78)

dep = load_csv(RES / f"MOS_deployment_{V}.csv")
pop = {int(r["taz_id"]): (float(r["lon"]), float(r["lat"]), float(r["pop_300m_radius"] or 0))
       for r in load_csv(MINPUT / "MOS_taz_population.csv")}
ps = load_csv(CLEAN / "MOS_PS_capacity.csv")
print(f"  建成站 {len(dep)}  网格 {len(pop)}  电网 {len(ps)}")


def status_norm(s):
    s = (s or "").lower()
    return "green" if "зелен" in s else "yellow" if "желт" in s else \
           "red" if "красн" in s else "unknown"


# ═══ 图1：部署地图 ═══
fig, ax = plt.subplots(figsize=(11, 10))
px = [v[0] for v in pop.values()]
py = [v[1] for v in pop.values()]
pp = [v[2] for v in pop.values()]
ppn = np.array(pp) / max(pp) if max(pp) else np.ones(len(pp))
sc = ax.scatter(px, py, c=ppn, s=6, cmap="YlOrRd", alpha=0.55,
                label=f"需求格（人口权重，n={len(pop)}）")
plt.colorbar(sc, ax=ax, label="相对人口权重", shrink=0.7)

bx = [float(r["lon"]) for r in dep]
by = [float(r["lat"]) for r in dep]
ax.scatter(bx, by, marker="^", s=90, c="#1f77b4", edgecolors="white",
           linewidths=1.2, zorder=5, label=f"模型建议建成站（n={len(dep)}）")

# ★ 电网点（用 OSM 变电站坐标 + Rosseti 状态）
sub = load_csv(MINPUT / "MOS_substations.csv")
sub_pts = [(fnum(r.get("lon")), fnum(r.get("lat")), (r.get("name") or "").strip())
           for r in sub if fnum(r.get("lon")) and fnum(r.get("lat"))]
# 建 Rosseti 站名→状态索引
cap_by_name = {}
import re as _re
for r in ps:
    if "Москва" not in r.get("location", ""):
        continue
    nm = _re.sub(r"^ПС [\d/,\s]+кВ\s*", "", r.get("name", "")).strip().lower()
    if nm:
        cap_by_name[nm] = status_norm(r.get("status"))
for st, col, lab in [("green", "#2ca02c", "电网 绿色（开放接入）"),
                     ("yellow", "#ff7f0e", "电网 黄色（受限）"),
                     ("red", "#d62728", "电网 红色（关闭）")]:
    xs, ys = [], []
    for lon, lat, nm in sub_pts:
        if cap_by_name.get(nm.lower()) == st:
            xs.append(lon); ys.append(lat)
    if xs:
        ax.scatter(xs, ys, marker="s", s=22, c=col, alpha=0.75,
                   edgecolors="none", zorder=3, label=f"{lab}（{len(xs)}）")
n_plotted = sum(1 for lon, lat, nm in sub_pts if cap_by_name.get(nm.lower()))
print(f"  ★ 电网点：OSM 匹配到 {n_plotted} 个（Rosseti 官方莫斯科市 138 个中，"
      f"能匹配 OSM 坐标的）")

# 建成站的电网状态标记
gs_built = [r.get("grid_status", "") for r in dep]
n_g = sum(1 for s in gs_built if s == "green")
n_y = sum(1 for s in gs_built if s == "yellow")

ax.set_xlabel("经度 (°E)")
ax.set_ylabel("纬度 (°N)")
ax.set_title(f"图1 莫斯科公共充电站部署地图\n"
             f"（需求热力 + 模型建议站 {len(dep)} 座：绿网 {n_g} / 黄网 {n_y}）\n"
             f"★★ 可达性为欧氏 3km 代理（D 级，非真实路时）",
             fontsize=12, pad=14)
ax.legend(loc="upper left", fontsize=9, framealpha=0.9)
ax.grid(alpha=0.25, linestyle="--")
ax.set_aspect(1 / math.cos(math.radians(55.75)))
p1 = FIG / "fig1_deployment_map.png"
plt.tight_layout(); plt.savefig(p1, bbox_inches="tight"); plt.close()
print(f"  ✅ {p1}")

# ═══ 图2：利用率 ═══
fig, axes = plt.subplots(1, 2, figsize=(15, 6))
utils = [float(r["utilization"]) * 100 for r in dep]
axes[0].hist(utils, bins=25, color="#4c72b0", edgecolor="white")
axes[0].axvline(np.median(utils), color="red", ls="--",
                label=f"中位 {np.median(utils):.2f}%")
axes[0].set_xlabel("站点利用率 (%)"); axes[0].set_ylabel("站点数")
axes[0].set_title(f"图2a 站点利用率分布（n={len(dep)}）")
axes[0].legend(); axes[0].grid(alpha=0.25)

sc2 = axes[1].scatter(bx, by, c=utils, s=80, cmap="RdYlGn_r",
                      edgecolors="white", linewidths=0.8)
plt.colorbar(sc2, ax=axes[1], label="利用率 (%)", shrink=0.8)
axes[1].set_xlabel("经度 (°E)"); axes[1].set_ylabel("纬度 (°N)")
axes[1].set_title("图2b 利用率空间分布")
axes[1].set_aspect(1 / math.cos(math.radians(55.75)))
p2 = FIG / "fig2_utilization.png"
plt.tight_layout(); plt.savefig(p2, bbox_inches="tight"); plt.close()
print(f"  ✅ {p2}")

# ═══ 图3：邻站负荷分配 ═══
KM_LON = 111.32 * math.cos(math.radians(55.75))
KM_LAT = 110.57
bp = np.array([[float(r["lon"]), float(r["lat"])] for r in dep])
Dbb = np.sqrt(((bp[:, 0:1] - bp[None, :, 0]) * KM_LON) ** 2 +
              ((bp[:, 1:2] - bp[None, :, 1]) * KM_LAT) ** 2)
np.fill_diagonal(Dbb, np.inf)
nn = Dbb.argmin(axis=1)

fig, ax = plt.subplots(figsize=(11, 10))
# 画配对线（按距离着色）
segs, cols = [], []
for i, j in enumerate(nn):
    if i == int(j):
        continue
    segs.append([bp[i], bp[int(j)]])
    cols.append(Dbb[i, int(j)])
lc = LineCollection(segs, cmap="plasma", linewidths=1.2, alpha=0.7)
lc.set_array(np.array(cols))
ax.add_collection(lc)
plt.colorbar(lc, ax=ax, label="站间距 (km)", shrink=0.7)
ax.scatter(bx, by, s=60, c="#1f77b4", edgecolors="white", zorder=5,
           label=f"建成站（n={len(dep)}）")
ax.set_xlabel("经度 (°E)"); ax.set_ylabel("纬度 (°N)")
ax.set_title("图3 邻站负荷分配（最近邻配对）\n★ 供赛题第 4 项：load distribution between neighboring stations",
             fontsize=12, pad=12)
ax.legend(); ax.grid(alpha=0.25)
ax.set_aspect(1 / math.cos(math.radians(55.75)))
p3 = FIG / "fig3_neighbor_load.png"
plt.tight_layout(); plt.savefig(p3, bbox_inches="tight"); plt.close()
print(f"  ✅ {p3}")

# ═══ 图4：电网容量与状态 ═══
fig, axes = plt.subplots(1, 2, figsize=(15, 6))
mo_ps = [r for r in ps if "Москва" in r.get("location", "")]
stc = Counter(status_norm(r.get("status")) for r in mo_ps)
labels = ["绿色(开放)", "黄色(受限)", "红色(关闭)"]
vals = [stc.get("green", 0), stc.get("yellow", 0), stc.get("red", 0)]
colors = ["#2ca02c", "#ff7f0e", "#d62728"]
axes[0].bar(labels, vals, color=colors)
for i, v in enumerate(vals):
    axes[0].text(i, v + 0.5, str(v), ha="center", fontweight="bold")
axes[0].set_ylabel("变电站数")
axes[0].set_title(f"图4a 莫斯科市电网状态（n={len(mo_ps)}，Rosseti 官方 2026Q1）")
axes[0].grid(alpha=0.25, axis="y")

avail = [fnum(r.get("allowed_MVA")) for r in mo_ps]
avail = [a for a in avail if a is not None]
axes[1].hist(avail, bins=25, color="#55a868", edgecolor="white")
axes[1].axvline(np.median(avail), color="red", ls="--",
                label=f"中位 {np.median(avail):.1f} MVA")
axes[1].set_xlabel("可用接入容量 (MVA)"); axes[1].set_ylabel("变电站数")
axes[1].set_title(f"图4b 可用接入容量分布（合计 {sum(avail):,.0f} MVA）")
axes[1].legend(); axes[1].grid(alpha=0.25)
p4 = FIG / "fig4_grid_capacity.png"
plt.tight_layout(); plt.savefig(p4, bbox_inches="tight"); plt.close()
print(f"  ✅ {p4}")

print("\n  ✅ B 完成（4 张图）")
