# -*- coding: utf-8 -*-
"""
★ 地图类图重出：矢量文字/线条 + 栅格热力层
（地图类图的正确做法：文字、路网、边界、散点全部矢量；
  仅热力密度场保留为栅格 —— 因为那本身就是连续场数据）
"""
import sys, io, json, math, os
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8', errors='replace')
import numpy as np
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.collections import LineCollection
from matplotlib.colors import LinearSegmentedColormap
from scipy.ndimage import gaussian_filter, binary_dilation, binary_closing
from scipy.spatial import cKDTree

plt.rcParams.update({
    'font.sans-serif': ['Microsoft YaHei'],
    'axes.unicode_minus': False,
    'pdf.fonttype': 42,      # ★ TrueType 嵌入（矢量文字）
    'ps.fonttype': 42,
    'figure.dpi': 300, 'savefig.dpi': 300,
})

OUT = r'D:\tmp\full'
FIG = r'D:\tmp\report\figs'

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
zmap = {int(z['taz_id']): z for z in zones}
zx = np.array([z['centre'][0] for z in zones])/1000
zy = np.array([z['centre'][1] for z in zones])/1000
ev = np.array([evmap.get(int(z['taz_id']), 0.0) for z in zones])

N = 420
X0, X1 = zx.min()-3, zx.max()+3
Y0, Y1 = zy.min()-3, zy.max()+3

# 热力（栅格层）
gx = (zx-X0)/(X1-X0)*(N-1); gy = (zy-Y0)/(Y1-Y0)*(N-1)
spl = 2.2; rad = int(np.ceil(spl*2.5))
off = np.arange(-rad, rad+1)
OXm, OYm = np.meshgrid(off, off)
wgt = np.exp(-(OXm**2+OYm**2)/(2*spl**2))
grid = np.zeros((N, N))
for k in range(len(gx)):
    cx, cy = int(round(gx[k])), int(round(gy[k]))
    x0, x1 = max(0, cx-rad), min(N, cx+rad+1)
    y0, y1 = max(0, cy-rad), min(N, cy+rad+1)
    wx0, wy0 = x0-(cx-rad), y0-(cy-rad)
    grid[y0:y1, x0:x1] += ev[k]*wgt[wy0:wy0+(y1-y0), wx0:wx0+(x1-x0)]
grid *= (ev.sum()/grid.sum())
dens = gaussian_filter(grid, sigma=7.0)
cover = binary_closing(binary_dilation(dens > dens.max()*0.012, iterations=4), iterations=6)
dens_m = np.ma.masked_where(~cover, dens)
print("热力层就绪 (峰值 %.1f)" % dens.max())

# 底图（矢量线条）
def clip(raw, kinds):
    out = []
    for item in raw:
        if item[0] not in kinds: continue
        seg = []
        for lon, lat in item[1]:
            x, y = xy(lon, lat)
            if X0-2 <= x <= X1+2 and Y0-2 <= y <= Y1+2: seg.append((x, y))
            else:
                if len(seg) >= 2: out.append(seg)
                seg = []
        if len(seg) >= 2: out.append(seg)
    return out
road_sec = clip(BM['roads'], {'primary','secondary'})
road_maj = clip(BM['roads'], {'motorway','trunk'})
water = clip(BM['water'], {'river','canal','water'})
print("底图: 主干%d 次干%d 水系%d (矢量)" % (len(road_maj), len(road_sec), len(water)))

CMAP = LinearSegmentedColormap.from_list('ev',
    ['#FFF5EB','#FEE6CE','#FDD0A2','#FDAE6B','#F16913','#D94801','#8C2D04','#3F0A00'])

def draw_base(ax):
    if road_sec:
        ax.add_collection(LineCollection(road_sec, colors='#B4BBC4', linewidths=.30,
                                         zorder=3, alpha=.45))          # 矢量
    if road_maj:
        ax.add_collection(LineCollection(road_maj, colors='#929AA5', linewidths=.52,
                                         zorder=3.5, alpha=.5))        # 矢量
    if water:
        ax.add_collection(LineCollection(water, colors='#4E9BC9', linewidths=1.4,
                                         zorder=4, alpha=.65))         # 矢量

def save(fig, name):
    fig.savefig(os.path.join(FIG, name+'.pdf'), bbox_inches='tight', facecolor='white')
    fig.savefig(os.path.join(FIG, name+'.png'), bbox_inches='tight', facecolor='white', dpi=300)
    plt.close(fig)
    print("  ✓ %-16s %.0f KB" % (name+'.pdf', os.path.getsize(os.path.join(FIG,name+'.pdf'))/1024))

# ── 图 3-1：EV 热力图 ──
fig, ax = plt.subplots(figsize=(7.6, 7.0))
draw_base(ax)
im = ax.imshow(dens_m, origin='lower', extent=[X0,X1,Y0,Y1], cmap=CMAP,
               interpolation='bilinear', zorder=5, alpha=.92, aspect='auto')
ax.scatter(zx, zy, s=0.6, c='#333333', alpha=.25, zorder=6, linewidths=0)  # 矢量点
cb = plt.colorbar(im, ax=ax, shrink=.66, pad=.02)
cb.set_label('新能源汽车保有量密度（相对量）', fontsize=10)
ax.set_xlabel('东向距离（km）', fontsize=10.5)
ax.set_ylabel('北向距离（km）', fontsize=10.5)
ax.set_xlim(X0, X1); ax.set_ylim(Y0, Y1); ax.set_aspect('equal')
ax.text(.012,.012,'底图：OpenStreetMap 路网与水系', transform=ax.transAxes,
        fontsize=7.5, color='#555555')
plt.tight_layout(); save(fig, 'ev_heatmap')

# ── 图 6-1：功能分区 ──
reg_of_taz = {}
for i, r in enumerate(regions):
    for t in r: reg_of_taz[int(t)] = i
pts = np.column_stack([gx, gy])
tree = cKDTree(pts)
XI, YI = np.meshgrid(np.arange(N), np.arange(N))
_, idx = tree.query(np.column_stack([XI.ravel(), YI.ravel()]), k=1)
owner = np.array([reg_of_taz.get(int(zones[i]['taz_id']), -1) for i in idx]).reshape(N, N)
edge = np.zeros((N,N), bool)
edge[:, :-1] |= (owner[:,:-1]!=owner[:,1:]) & (owner[:,:-1]>=0) & (owner[:,1:]>=0)
edge[:-1, :] |= (owner[:-1,:]!=owner[1:,:]) & (owner[:-1,:]>=0) & (owner[1:,:]>=0)
edge &= cover
segs = []
for i in range(N):
    for j in range(N-1):
        if edge[i,j] and edge[i,j+1]:
            xa = X0+(j+.5)/(N-1)*(X1-X0); ya = Y0+i/(N-1)*(Y1-Y0)
            segs.append([(xa,ya),(xa,ya+(Y1-Y0)/(N-1))])
for i in range(N-1):
    for j in range(N):
        if edge[i,j] and edge[i+1,j]:
            xa = X0+j/(N-1)*(X1-X0); ya = Y0+(i+.5)/(N-1)*(Y1-Y0)
            segs.append([(xa,ya),(xa+(X1-X0)/(N-1),ya)])
print("分区边界线段 %d 条（矢量）" % len(segs))

fig, ax = plt.subplots(figsize=(7.6, 7.0))
draw_base(ax)
im = ax.imshow(dens_m, origin='lower', extent=[X0,X1,Y0,Y1], cmap=CMAP,
               interpolation='bilinear', zorder=5, alpha=.92, aspect='auto')
if segs:
    ax.add_collection(LineCollection(segs, colors='black', linewidths=1.5,
                                     zorder=7, alpha=.95))     # ★ 矢量边界
for i, r in enumerate(regions):
    rr = [t for t in r if t in zmap]
    mx = np.mean([zmap[t]['centre'][0] for t in rr])/1000
    my = np.mean([zmap[t]['centre'][1] for t in rr])/1000
    ax.text(mx, my, '区%d' % i, fontsize=15, fontweight='bold', color='#111111',
            ha='center', va='center', zorder=10,
            bbox=dict(boxstyle='round,pad=0.30', fc='white', ec='black', lw=.8, alpha=.88))
cb = plt.colorbar(im, ax=ax, shrink=.66, pad=.02)
cb.set_label('新能源汽车保有量密度（相对量）', fontsize=10)
ax.set_xlabel('东向距离（km）', fontsize=10.5)
ax.set_ylabel('北向距离（km）', fontsize=10.5)
ax.set_xlim(X0, X1); ax.set_ylim(Y0, Y1); ax.set_aspect('equal')
plt.tight_layout(); save(fig, 'regions')

# ── 图 7-1：布设方案 ──
RES = json.load(open(OUT + r'\result_new_regions.json', encoding='utf-8'))
park = D['parking']
def ll(j):
    if 0 <= j < len(park) and 'lon' in park[j]: return (park[j]['lon'], park[j]['lat'])
    return None
fig, ax = plt.subplots(figsize=(7.8, 7.2))
draw_base(ax)
im = ax.imshow(dens_m, origin='lower', extent=[X0,X1,Y0,Y1], cmap=CMAP,
               interpolation='bilinear', zorder=5, alpha=.55, aspect='auto')
if segs:
    ax.add_collection(LineCollection(segs, colors='black', linewidths=1.4,
                                     zorder=6, alpha=.9))
bx, by, bs, bc = [], [], [], []
for s in RES['built_sites']:
    g = ll(int(s['osm_id']))
    if not g: continue
    x, y = xy(g[0], g[1])
    bx.append(x); by.append(y); bs.append(s['fast']+s['slow'])
    bc.append('#C62828' if s['fast'] > .5 else '#1565C0')
bs = np.array(bs)
ax.scatter(bx, by, s=np.clip(bs*16, 30, 300), c='none', edgecolors=bc,
           linewidths=1.8, zorder=8)                     # ★ 矢量
ax.scatter(bx, by, s=np.clip(bs*3.2, 6, 60), c=bc, alpha=.85,
           edgecolors='white', linewidths=.3, zorder=8.5)
from matplotlib.lines import Line2D
leg = [Line2D([],[],marker='o',color='none',markerfacecolor='#C62828',
              markeredgecolor='#C62828',markersize=9,label='配备快充的场地'),
       Line2D([],[],marker='o',color='none',markerfacecolor='#1565C0',
              markeredgecolor='#1565C0',markersize=9,label='配置慢充的场地'),
       Line2D([],[],color='black',lw=1.4,label='功能大区边界')]
ax.legend(handles=leg, fontsize=9, loc='upper right', framealpha=.95)
for i, r in enumerate(regions):
    rr = [t for t in r if t in zmap]
    mx = np.mean([zmap[t]['centre'][0] for t in rr])/1000
    my = np.mean([zmap[t]['centre'][1] for t in rr])/1000
    pr = RES['per_region'].get(str(i), {})
    ax.text(mx, my, '区%d\n快充%.0f·慢充%.0f' % (i, pr.get('fast',0), pr.get('slow',0)),
            fontsize=10, fontweight='bold', color='#111111', ha='center', va='center',
            zorder=11, bbox=dict(boxstyle='round,pad=0.28', fc='white', ec='black',
                                 lw=.8, alpha=.88))
cb = plt.colorbar(im, ax=ax, shrink=.60, pad=.02)
cb.set_label('新能源汽车保有量密度（背景）', fontsize=9.5)
ax.set_xlabel('东向距离（km）', fontsize=10.5)
ax.set_ylabel('北向距离（km）', fontsize=10.5)
ax.set_xlim(X0, X1); ax.set_ylim(Y0, Y1); ax.set_aspect('equal')
ax.text(.012,.012,'底图：OpenStreetMap', transform=ax.transAxes, fontsize=7.5, color='#555555')
plt.tight_layout(); save(fig, 'deployment')

print("\n★ 地图类图已重出（矢量文字/线条 + 栅格热力层）")
import fitz
for n in ['ev_heatmap','regions','deployment']:
    p = os.path.join(FIG, n+'.pdf')
    d = fitz.open(p)
    print("  %-16s 文本%4d字 | 绘图%4d | %.0f KB" % (
        n+'.pdf', len(d[0].get_text().strip()), len(d[0].get_drawings()),
        os.path.getsize(p)/1024))
