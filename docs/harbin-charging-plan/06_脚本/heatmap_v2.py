# -*- coding: utf-8 -*-
"""
★★★ 真·热力图 v2（修正：让色块连成一片）

v1 问题：掩膜用 binary_dilation(点)，把连续场切成 845 个碎块
v2 修正：
  ① 栅格化时用【高斯溅射】——每个点按 ev 权重溅射到周围格点
  ② 掩膜改为「热力值超过阈值」+适度膨胀，天然连续
  ③ sigma 加大（更平滑的"一片"）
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
BM = json.load(open(OUT + r'\basemap_raw.json', encoding='utf-8'))
zx = np.array([z['centre'][0] for z in zones])/1000
zy = np.array([z['centre'][1] for z in zones])/1000
ev = np.array([evmap.get(int(z['taz_id']), 0.0) for z in zones])

N = 500
X0, X1 = zx.min()-3, zx.max()+3
Y0, Y1 = zy.min()-3, zy.max()+3
print("范围 %.0fx%.0f km, 栅格 %d" % (X1-X0, Y1-Y0, N))

# ── ① 高斯溅射栅格化（关键：不用 add.at 单点累加）──
gx = (zx - X0)/(X1-X0)*(N-1)
gy = (zy - Y0)/(Y1-Y0)*(N-1)
spl = 2.2                       # 每个点的溅射半径（像素）
rad = int(np.ceil(spl*2.5))
off = np.arange(-rad, rad+1)
OXm, OYm = np.meshgrid(off, off)
wgt = np.exp(-(OXm**2 + OYm**2)/(2*spl**2))
grid = np.zeros((N, N))
for k in range(len(gx)):
    cx, cy = int(round(gx[k])), int(round(gy[k]))
    x0, x1 = max(0, cx-rad), min(N, cx+rad+1)
    y0, y1 = max(0, cy-rad), min(N, cy+rad+1)
    wx0, wy0 = x0-(cx-rad), y0-(cy-rad)
    sub = wgt[wy0:wy0+(y1-y0), wx0:wx0+(x1-x0)]
    grid[y0:y1, x0:x1] += ev[k]*sub
grid *= (ev.sum()/grid.sum())
print("溅射后 峰值 %.1f | 合计 %.0f" % (grid.max(), grid.sum()))

# ── ② 高斯平滑（让色块连成一片）──
sigma = 7.0
dens = gaussian_filter(grid, sigma=sigma)
print("平滑(sigma=%.1f)后 峰值 %.1f" % (sigma, dens.max()))

# ── ③ 掩膜：按热力阈值，天然连续 ──
thr = dens.max()*0.012
cover = dens > thr
cover = binary_dilation(cover, iterations=4)
cover = binary_closing(cover, iterations=6)
dens_m = np.ma.masked_where(~cover, dens)
print("覆盖像元 %.1f%%" % (100*cover.mean()))

from scipy.ndimage import label
lab, n = label(cover)
sizes = np.bincount(lab.ravel())[1:]
print("掩膜连通块 %d 个 | >1000px 的 %d 个" % (n, (sizes > 1000).sum()))

# ── 底图 ──
def clip(raw, kinds):
    segs = []
    for item in raw:
        if item[0] not in kinds: continue
        seg = []
        for lon, lat in item[1]:
            x, y = xy(lon, lat)
            if X0-2 <= x <= X1+2 and Y0-2 <= y <= Y1+2:
                seg.append((x, y))
            else:
                if len(seg) >= 2: segs.append(seg)
                seg = []
        if len(seg) >= 2: segs.append(seg)
    return segs

road_major = clip(BM['roads'], {'motorway','trunk'})
road_sec = clip(BM['roads'], {'primary','secondary'})
water = clip(BM['water'], {'river','canal','water'})

CMAP = LinearSegmentedColormap.from_list('ev',
    ['#FFF5EB', '#FEE6CE', '#FDD0A2', '#FDAE6B', '#F16913', '#D94801', '#8C2D04', '#3F0A00'])

def draw(ax, title):
    if road_sec:
        ax.add_collection(LineCollection(road_sec, colors='#AAB2BC', linewidths=.32,
                                         zorder=3, alpha=.5))
    if road_major:
        ax.add_collection(LineCollection(road_major, colors='#8B939E', linewidths=.55,
                                         zorder=3.5, alpha=.55))
    if water:
        ax.add_collection(LineCollection(water, colors='#4E9BC9', linewidths=1.5,
                                         zorder=4, alpha=.7))
    im = ax.imshow(dens_m, origin='lower', extent=[X0, X1, Y0, Y1],
                   cmap=CMAP, interpolation='bilinear', zorder=5,
                   alpha=.93, aspect='auto')
    cb = plt.colorbar(im, ax=ax, shrink=.66, pad=.02)
    cb.set_label('新能源汽车保有量密度（相对量）', fontsize=10)
    ax.set_xlim(X0, X1); ax.set_ylim(Y0, Y1)
    ax.set_xlabel('东向距离（km）', fontsize=10.5)
    ax.set_ylabel('北向距离（km）', fontsize=10.5)
    ax.set_title(title, fontsize=13, pad=11)
    ax.set_aspect('equal')
    ax.text(.012, .012, '底图：OpenStreetMap 路网与水系', transform=ax.transAxes,
            fontsize=7.5, color='#555555')
    return im

fig, ax = plt.subplots(figsize=(8.8, 8.2))
draw(ax, '哈尔滨市新能源汽车保有量空间热力分布\n总量 18.6 万辆（2025 年末）')
plt.tight_layout(); plt.savefig(IMG + r'\图5_EV保有量热力图.png', bbox_inches='tight'); plt.close()
print("✓ 图5")

R2 = json.load(open(OUT + r'\ev_regions_v2.json', encoding='utf-8'))
regions = R2['regions']
zmap = {int(z['taz_id']): z for z in zones}
fig, ax = plt.subplots(figsize=(8.8, 8.2))
draw(ax, '哈尔滨市新能源汽车保有量热力分布\n总量 18.6 万辆（2025 年末）')
for i, r in enumerate(regions):
    rr = [t for t in r if t in zmap]
    mx = np.mean([zmap[t]['centre'][0] for t in rr])/1000
    my = np.mean([zmap[t]['centre'][1] for t in rr])/1000
    ax.text(mx, my, '区%d' % i, fontsize=16, fontweight='bold', color='#1A1A1A',
            ha='center', va='center', zorder=10,
            bbox=dict(boxstyle='round,pad=0.30', fc='white', ec='none', alpha=.82))
plt.tight_layout(); plt.savefig(IMG + r'\图6_功能分区图.png', bbox_inches='tight'); plt.close()
print("✓ 图6")
