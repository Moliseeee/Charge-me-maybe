# -*- coding: utf-8 -*-
"""
★ 图 7-2 修复：解决柱值与线值标注重叠
根因：电量与枪数完全成正比（归一化位置差 0.000），柱顶与线点同高


修法：蓝字（电量）放柱内顶部，红字（枪数）放折线上方
"""
import sys, io, os, json
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8', errors='replace')
import numpy as np
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.ticker import MaxNLocator

plt.rcParams.update({
    'font.sans-serif': ['Microsoft YaHei'],
    'font.size': 9, 'axes.unicode_minus': False,
    'axes.labelsize': 9.5, 'xtick.labelsize': 8.5, 'ytick.labelsize': 8.5,
    'legend.fontsize': 8.5, 'figure.dpi': 300, 'savefig.dpi': 300,
    'pdf.fonttype': 42, 'ps.fonttype': 42,
    'axes.linewidth': 0.8, 'axes.edgecolor': '#333333',
    'grid.color': '#DDDDDD', 'grid.linewidth': 0.5, 'grid.alpha': 0.8,
})

FIG = r'D:\tmp\report\figs'
S = json.load(open(r'D:\tmp\full\scenario_economics.json', encoding='utf-8'))
ds = S['demand_scenario']
yrs = [str(r['year']) for r in ds]
kwh = [r['kwh']/10000 for r in ds]
guns = [S['gun_need'][str(r['year'])] for r in ds]

fig, ax1 = plt.subplots(figsize=(5.6, 3.1))
x = np.arange(len(yrs))
mxk, mxg = max(kwh), max(guns)

ax1.bar(x, kwh, width=.5, color='#9EC5F8', edgecolor='#2F5FA8',
        linewidth=.7, label='公共补能电量（万 kWh/日）', zorder=3)
ax1.set_xlabel('年份'); ax1.set_ylabel('公共补能电量（万 kWh/日）', color='#1F4E9C')
ax1.tick_params(axis='y', labelcolor='#1F4E9C')
ax1.set_xticks(x); ax1.set_xticklabels(yrs)
ax1.set_xlim(-0.62, len(yrs)-0.38)
ax1.set_ylim(0, mxk*1.30)
ax1.yaxis.set_major_locator(MaxNLocator(5))
# ★ 蓝字放【柱内顶部】，避免与线上红字打架
for xi, v in zip(x, kwh):
    ax1.text(xi, v - mxk*0.045, '%.1f' % v, ha='center', va='top',
             fontsize=8.5, color='#0D3B7A', fontweight='bold', zorder=4)

ax2 = ax1.twinx()
ax2.plot(x, guns, marker='o', markersize=5.5, color='#C62828', linewidth=1.5,
         markerfacecolor='white', markeredgewidth=1.4,
         label='需快充枪数（把）', zorder=6)
ax2.set_ylabel('需快充枪数（把）', color='#C62828')
ax2.tick_params(axis='y', labelcolor='#C62828')
ax2.set_ylim(0, mxg*1.30)
ax2.grid(False)
# ★ 红字放【折线上方】（比蓝字更高）
for xi, v in zip(x, guns):
    ax2.text(xi, v + mxg*0.055, '%.0f' % v, ha='center', va='bottom',
             fontsize=8.5, color='#C62828', fontweight='bold', zorder=7)

h1, l1 = ax1.get_legend_handles_labels()
h2, l2 = ax2.get_legend_handles_labels()
ax1.legend(h1+h2, l1+l2, loc='upper left', framealpha=.95, fontsize=8)
ax1.set_axisbelow(True)
plt.tight_layout()

fig.savefig(os.path.join(FIG, 'staging.pdf'), bbox_inches='tight', facecolor='white')
fig.savefig(os.path.join(FIG, 'staging.png'), bbox_inches='tight', facecolor='white', dpi=300)
plt.close(fig)

# 验证：两个标注不再重叠
import fitz
d = fitz.open(os.path.join(FIG, 'staging.pdf'))
p = d[0]
notes = []
for b in p.get_text('dict')['blocks']:
    if 'lines' not in b: continue
    for l in b['lines']:
        t = ''.join(s['text'] for s in l['spans']).strip()
        if t.replace('.','').replace(',','').isdigit():
            notes.append((l['bbox'], t))
print("数字标注 %d 个:" % len(notes))
for bb, t in sorted(notes, key=lambda z: (round(z[0][0]), z[0][1])):
    print("  x=%6.1f y=%6.1f~%6.1f | %s" % (bb[0], bb[1], bb[3], t))
# 检查同 x 的标注是否 y 重叠
byx = {}
for bb, t in notes:
    byx.setdefault(round(bb[0]/10), []).append((bb, t))
ov = 0
for k, v in byx.items():
    if len(v) > 1:
        v.sort(key=lambda z: z[0][1])
        for i in range(len(v)-1):
            if v[i][0][3] > v[i+1][0][1] + 1:
                print("  ❌ 重叠: %s 与 %s" % (v[i][1], v[i+1][1])); ov += 1
print("\n→ %s" % ("✅ 无重叠" if ov==0 else "❌ %d 处重叠" % ov))
print("文件 %.1f KB" % (os.path.getsize(os.path.join(FIG,'staging.pdf'))/1024))
