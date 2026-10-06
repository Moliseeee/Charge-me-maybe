# -*- coding: utf-8 -*-
"""
★★ 重出所有图表为【真矢量 PDF】（修正位图伪装成 PDF 的 bug）

原 bug：用 PIL 把 PNG 存成 PDF → 位图容器，文字丢失、放大模糊
修正：matplotlib 直接 savefig('*.pdf') → 真矢量（文字可搜、无损放大）
设置：pdf.fonttype=42（TrueType 嵌入，确保中文字体正确嵌入）
"""
import sys, io, os, json
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8', errors='replace')
import numpy as np
import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.ticker import MaxNLocator

# ★ 关键：PDF 字体嵌入为 TrueType(42)，避免 Type3 位图字体
plt.rcParams.update({
    'font.sans-serif': ['Microsoft YaHei'],
    'font.size': 9,
    'axes.unicode_minus': False,
    'axes.labelsize': 9.5,
    'xtick.labelsize': 8.5,
    'ytick.labelsize': 8.5,
    'legend.fontsize': 8.5,
    'figure.dpi': 300,
    'savefig.dpi': 300,
    'pdf.fonttype': 42,          # ★ TrueType 嵌入
    'ps.fonttype': 42,
    'axes.linewidth': 0.8,
    'axes.edgecolor': '#333333',
    'grid.color': '#DDDDDD',
    'grid.linewidth': 0.5,
    'grid.alpha': 0.8,
    'legend.frameon': True,
    'legend.framealpha': 0.95,
})

OUT = r'D:\tmp\full'
FIG = r'D:\tmp\report\figs'
os.makedirs(FIG, exist_ok=True)
def L(n):
    p = os.path.join(OUT, n)
    return json.load(open(p, encoding='utf-8')) if os.path.exists(p) else None

def save(fig, name):
    """★ 同时存矢量 PDF（LaTeX 用）与 PNG（预览用）"""
    fig.savefig(os.path.join(FIG, name + '.pdf'), bbox_inches='tight',
                facecolor='white')          # ← 真矢量
    fig.savefig(os.path.join(FIG, name + '.png'), bbox_inches='tight',
                facecolor='white', dpi=300)
    plt.close(fig)
    pf = os.path.join(FIG, name + '.pdf')
    print("  ✓ %-16s %.1f KB" % (name + '.pdf', os.path.getsize(pf)/1024))

# ══════════════════════════════════════
# 图 7-2：需求增长与分期建设节奏（双轴）
# ══════════════════════════════════════
S = L('scenario_economics.json')
if S:
    ds = S['demand_scenario']
    yrs = [str(r['year']) for r in ds]
    kwh = [r['kwh']/10000 for r in ds]
    guns = [S['gun_need'][str(r['year'])] for r in ds]
    fig, ax1 = plt.subplots(figsize=(5.4, 3.0))
    x = np.arange(len(yrs))
    ax1.bar(x, kwh, width=.5, color='#5B8FF9', edgecolor='#2F5FA8',
            linewidth=.6, label='公共补能电量', zorder=3)
    ax1.set_xlabel('年份'); ax1.set_ylabel('公共补能电量（万 kWh/日）')
    ax1.set_xticks(x); ax1.set_xticklabels(yrs)
    ax1.set_xlim(-0.6, len(yrs)-0.4)
    ax1.set_ylim(0, max(kwh)*1.25)
    ax1.yaxis.set_major_locator(MaxNLocator(5))
    for xi, v in zip(x, kwh):
        ax1.text(xi, v*1.02 + max(kwh)*0.02, '%.1f' % v, ha='center',
                 va='bottom', fontsize=8, color='#2F5FA8', zorder=4)
    ax2 = ax1.twinx()
    ax2.plot(x, guns, marker='o', markersize=5, color='#C62828', linewidth=1.4,
             markerfacecolor='white', markeredgewidth=1.2, label='需快充枪数', zorder=5)
    ax2.set_ylabel('需快充枪数（把）', color='#C62828')
    ax2.tick_params(axis='y', labelcolor='#C62828')
    ax2.set_ylim(0, max(guns)*1.25)
    ax2.grid(False)
    for xi, v in zip(x, guns):
        ax2.text(xi, v + max(guns)*0.03, '%.0f' % v, ha='center', va='bottom',
                 fontsize=8, color='#C62828', zorder=6)
    h1, l1 = ax1.get_legend_handles_labels()
    h2, l2 = ax2.get_legend_handles_labels()
    ax1.legend(h1+h2, l1+l2, loc='upper left', framealpha=.95)
    ax1.set_axisbelow(True)
    plt.xlabel('年份')     # ★ 确保 x 轴标签用中文
    plt.tight_layout()
    save(fig, 'staging')

# ══════════════════════════════════════
# 图 7-3：回收期曲线
# ══════════════════════════════════════
E = L('economics_v2.json')
if E:
    us = [r['util']*100 for r in E['util_table']]
    pb = [r['payback'] for r in E['util_table']]
    fig, ax = plt.subplots(figsize=(5.4, 3.0))
    ax.plot(us, pb, marker='o', markersize=5, color='#C62828', linewidth=1.5,
            markerfacecolor='white', markeredgewidth=1.2, zorder=4)
    for u, p in zip(us, pb):
        ax.annotate('%.1f' % p, (u, p), textcoords='offset points',
                    xytext=(0, 9), ha='center', fontsize=8, color='#8B1A1A')
    ax.axhline(5, color='#777777', ls='--', lw=.9, zorder=2)
    ax.text(min(us), 5.18, '通常可接受上限 5 年', fontsize=8, color='#555555')
    ax.axvline(15, color='#5B8FF9', ls=':', lw=1.0, zorder=2)
    ax.text(15.4, max(pb)*0.90, '目标利用率 15%', fontsize=8, color='#2F5FA8')
    ax.set_xlabel('站点利用率（%）'); ax.set_ylabel('投资回收期（年）')
    ax.set_xlim(min(us)-1.5, max(us)+1.5)
    ax.set_ylim(0, max(pb)*1.18)
    ax.set_axisbelow(True)
    plt.tight_layout()
    save(fig, 'payback')

# ══════════════════════════════════════
# 图 7-4：方案对比
# ══════════════════════════════════════
OLD = L('city_global.json'); NEW = L('result_new_regions.json')
if OLD and NEW:
    fig, axes = plt.subplots(1, 2, figsize=(6.4, 2.9))
    labels = ['常规分区', '保有量\n热力分区']
    fast = [OLD['fast_guns'], NEW['fast_guns']]
    slow = [OLD['slow_guns'], NEW['slow_guns']]
    x = np.arange(2)
    axes[0].bar(x, fast, .46, label='快充', color='#C62828',
                edgecolor='#8B1A1A', linewidth=.6, zorder=3)
    axes[0].bar(x, slow, .46, bottom=fast, label='慢充', color='#2E7D32',
                edgecolor='#1B5E20', linewidth=.6, zorder=3)
    axes[0].set_xticks(x); axes[0].set_xticklabels(labels)
    axes[0].set_ylabel('枪数（把）')
    axes[0].set_ylim(0, max(np.array(fast)+np.array(slow))*1.22)
    for i, (f, s) in enumerate(zip(fast, slow)):
        axes[0].text(i, f+s+28, '共 %.0f 把' % (f+s), ha='center', va='bottom', fontsize=8.5)
    axes[0].legend(loc='upper right')
    axes[0].set_axisbelow(True)
    inv = [OLD['objective'], NEW['objective']]
    axes[1].bar(x, inv, .46, color='#5B8FF9', edgecolor='#2F5FA8', linewidth=.6, zorder=3)
    axes[1].set_xticks(x); axes[1].set_xticklabels(labels)
    axes[1].set_ylabel('投资目标值（万元）')
    axes[1].set_ylim(0, max(inv)*1.22)
    for i, v in enumerate(inv):
        axes[1].text(i, v*1.02, '%.1f' % (v/10000), ha='center', va='bottom', fontsize=8.5)
    axes[1].set_axisbelow(True)
    plt.tight_layout()
    save(fig, 'compare')

print("\n★ 矢量 PDF 已重出")
# 验证是矢量
import fitz
for n in ['staging', 'payback', 'compare']:
    p = os.path.join(FIG, n + '.pdf')
    if not os.path.exists(p): continue
    d = fitz.open(p)
    txt = d[0].get_text().strip()
    print("  %-14s 文本%d字 | 图片%d | 绘图%d %s" % (
        n + '.pdf', len(txt), len(d[0].get_images()), len(d[0].get_drawings()),
        '✅矢量' if txt else '❌仍位图'))
