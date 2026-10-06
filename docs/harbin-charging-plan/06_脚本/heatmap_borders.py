# -*- coding: utf-8 -*-
"""
★ 热力图 + 分区边界（细线版，与热力场协调）
边界线：白色/浅灰细虚线（在深色热力上可见，不抢视觉）
方法：用"最近分区"栅格（Voronoi 式）在热力覆盖区内生成连续分区边界
      → 边界天然连续、无缝、且严格贴合分区归属
"""
import sys, io, json, math
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8', errors='replace')
import numpy as np
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.collections import LineCollection
from matplotlib.colors import LinearSegmentedColormap
from scipy.ndimage import gaussian_filter, binary_dilation, binary_closing
from scipy.spatial import cKDTree

plt.rcParams['font.sans-serif'] = ['Microsoft YaHei']
plt.rcParams['axes.unicode_minus'] = False
plt.rcParams['figure.dpi'] = 300

OUT = r'D:\tmp\full'
IMG = r'D:\tmp\交付_哈尔滨真实参数\01_报告\图表'

ANCHOR = (126.67769264285714, 45.7542875)
R = 6371000.0; f = math.pi/180*R
xscale = f*math.cos(math.radians(45.75556))
ox, oy = ANCHOR[0]*xscale, ANCHOR[1]*f
def xy(lon, lat): return ((lon*xscale-ox)/1000, (lat*f-oy)/1000)

D = json.load(open(OUT + r'\scene_full.json', encoding='utf-8'))
zones = D['zones']
EV = json.load(open(OUT + r'\ev_regions.json', encoding='utf-8'))
evmap = {int(k): v for k, v in EV['ev_by_taz'].items()}
R2 = json.load(open(OUT + r'\ev_regions_v2.json', encoding='utf-8'))
regions = R2['regions']
BM = json.load(open(OUT + r'\basemap_raw.json', encoding='utf-8'))

zx = np.array([z['centre'][0] for z in zones])/1000
zy = np.array([z['centre'][1] for z in zones])/1000
ev = np.array([evmap.get(int(z['taz_id']), 0.0) for z in zones])
zmap = {int(z['taz_id']): z for z in zones}

# ── 热力场（同 v2）──
N = 500
X0, X1 = zx.min()-3, zx.max()+3
Y0, Y1 = zy.min()-3, zy.max()+3
gx = (zx - X0)/(X1-X0)*(N-1)
gy = (zy - Y0)/(Y1-Y0)*(N-1)
spl = 2.2; rad = int(np.ceil(spl*2.5))
off = np.arange(-rad, rad+1)
OXm, OYm = np.meshgrid(off, off)
wgt = np.exp(-(OXm**2 + OYm**2)/(2*spl**2))
grid = np.zeros((N, N))
for k in range(len(gx)):
    cx, cy = int(round(gx[k])), int(round(gy[k]))
    x0, x1 = max(0, cx-rad), min(N, cx+rad+1)
    y0, y1 = max(0, cy-rad), min(N, cy+rad+1)
    wx0, wy0 = x0-(cx-rad), y0-(cy-rad)
    grid[y0:y1, x0:x1] += ev[k]*wgt[wy0:wy0+(y1-y0), wx0:wx0+(x1-x0)]
grid *= (ev.sum()/grid.sum())
sigma = 7.0
dens = gaussian_filter(grid, sigma=sigma)
cover = binary_closing(binary_dilation(dens > dens.max()*0.012, iterations=4), iterations=6)
dens_m = np.ma.masked_where(~cover, dens)

# ── ★ 分区归属栅格（最近点法）+ 边界提取 ──
# 每个小区有自己的分区号；栅格按最近小区继承其分区号
reg_of_taz = {}
for i, r in enumerate(regions):
    for t in r:
        reg_of_taz[int(t)] = i

pts = np.column_stack([gx, gy])
tree = cKDTree(pts)
XI, YI = np.meshgrid(np.arange(N), np.arange(N))
q = np.column_stack([XI.ravel(), YI.ravel()])
_, idx = tree.query(q, k=1)
owner = np.array([reg_of_taz.get(int(zones[i]['taz_id']), -1) for i in idx]).reshape(N, N)

# 边界 = 相邻像素分区号不同
edge = np.zeros((N, N), bool)
edge[:, :-1] |= (owner[:, :-1] != owner[:, 1:]) & (owner[:, :-1] >= 0) & (owner[:, 1:] >= 0)
edge[:-1, :] |= (owner[:-1, :] != owner[1:, :]) & (owner[:-1, :] >= 0) & (owner[1:, :] >= 0)
edge &= cover                       # 只在热力覆盖区内画
print("分区边界像元 %d (%.2f%%)" % (edge.sum(), 100*edge.mean()))

# 转成线段（供 LineCollection）
segs = []
for i in range(N):
    for j in range(N-1):
        if edge[i, j] and edge[i, j+1]:
            xa = X0 + (j+0.5)/(N-1)*(X1-X0); ya = Y0 + i/(N-1)*(Y1-Y0)
            segs.append([(xa, ya), (xa, ya + (Y1-Y0)/(N-1))])
for i in range(N-1):
    for j in range(N):
        if edge[i, j] and edge[i+1, j]:
            xa = X0 + j/(N-1)*(X1-X0); ya = Y0 + (i+0.5)/(N-1)*(Y1-Y0)
            segs.append([(xa, ya), (xa + (X1-X0)/(N-1), ya)])
print("边界线段 %d 条" % len(segs))

# ── 底图 ──
def clip(raw, kinds):
    out = []
    for item in raw:
        if item[0] not in kinds: continue
        seg = []
        for lon, lat in item[1]:
            x, y = xy(lon, lat)
            if X0-2 <= x <= X1+2 and Y0-2 <= y <= Y1+2:
                seg.append((x, y))
            else:
                if len(seg) >= 2: out.append(seg)
                seg = []
        if len(seg) >= 2: out.append(seg)
    return out

road_major = clip(BM['roads'], {'motorway','trunk'})
road_sec = clip(BM['roads'], {'primary','secondary'})
water = clip(BM['water'], {'river','canal','water'})

CMAP = LinearSegmentedColormap.from_list('ev',
    ['#FFF5EB','#FEE6CE','#FDD0A2','#FDAE6B','#F16913','#D94801','#8C2D04','#3F0A00'])

fig, ax = plt.subplots(figsize=(8.8, 8.2))
if road_sec:
    ax.add_collection(LineCollection(road_sec, colors='#B4BBC4', linewidths=.30, zorder=3, alpha=.45))
if road_major:
    ax.add_collection(LineCollection(road_major, colors='#929AA5', linewidths=.52, zorder=3.5, alpha=.5))
if water:
    ax.add_collection(LineCollection(water, colors='#4E9BC9', linewidths=1.4, zorder=4, alpha=.65))
im = ax.imshow(dens_m, origin='lower', extent=[X0, X1, Y0, Y1], cmap=CMAP,
               interpolation='bilinear', zorder=5, alpha=.92, aspect='auto')
# ★ 分区边界：黑色实线（醒目、正式）
if segs:
    ax.add_collection(LineCollection(segs, colors='black', linewidths=1.5,
                                     linestyles='solid', zorder=7, alpha=.95))
# 分区编号
for i, r in enumerate(regions):
    rr = [t for t in r if t in zmap]
    mx = np.mean([zmap[t]['centre'][0] for t in rr])/1000
    my = np.mean([zmap[t]['centre'][1] for t in rr])/1000
    ax.text(mx, my, '区%d' % i, fontsize=15, fontweight='bold', color='#1A1A1A',
            ha='center', va='center', zorder=10,
            bbox=dict(boxstyle='round,pad=0.30', fc='white', ec='none', alpha=.85))
cb = plt.colorbar(im, ax=ax, shrink=.66, pad=.02)
cb.set_label('新能源汽车保有量密度（相对量）', fontsize=10)
ax.set_xlim(X0, X1); ax.set_ylim(Y0, Y1)
ax.set_xlabel('东向距离（km）', fontsize=10.5)
ax.set_ylabel('北向距离（km）', fontsize=10.5)
ax.set_title('哈尔滨市新能源汽车保有量热力分布与功能大区划分\n'
             '白色虚线为功能大区边界（区域内 EV 差异最小 + 规模均衡）', fontsize=12.5, pad=11)
ax.set_aspect('equal')
ax.text(.012, .012, '底图：OpenStreetMap 路网与水系', transform=ax.transAxes,
        fontsize=7.5, color='#555555')
plt.tight_layout(); plt.savefig(IMG + r'\图6_功能分区图.png', bbox_inches='tight'); plt.close()
print("✓ 图6（热力 + 分区边界虚线）")
