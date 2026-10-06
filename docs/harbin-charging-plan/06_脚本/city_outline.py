# -*- coding: utf-8 -*-
"""
★ 构建哈尔滨市区边界轮廓（这才是"看得出哪里是哈尔滨"的关键）
方法：以 3,450 个交通小区中心为基础
  ① 凸包（整体边界，粗）
  ② 凹包/缓冲-融合（真实不规则边界，细）
  ③ 剔除离群点后取边界
"""
import sys, io, json, math
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding='utf-8', errors='replace')
import numpy as np
from shapely.geometry import MultiPoint, Point, Polygon
from shapely.ops import unary_union
from shapely import concave_hull

OUT = r'D:\tmp\full'
D = json.load(open(OUT + r'\scene_full.json', encoding='utf-8'))
pts = np.array([[z['centre'][0], z['centre'][1]] for z in D['zones']]) / 1000.0
print("小区中心 %d 个" % len(pts))
print("范围 X %.1f~%.1f | Y %.1f~%.1f km" % (
    pts[:,0].min(), pts[:,0].max(), pts[:,1].min(), pts[:,1].max()))

mp = MultiPoint([Point(x, y) for x, y in pts])

# ① 凸包
hull = mp.convex_hull
print("\n① 凸包: %s | 面积 %.0f km²" % (hull.geom_type, hull.area))

# ② 凹包（shapely 2.x 内置 concave_hull，ratio 越小越贴合）
ch = concave_hull(mp, ratio=0.02)
print("② 凹包(ratio=0.02): %s | 面积 %.0f km² | 顶点 %d" % (
    ch.geom_type, ch.area, len(ch.exterior.coords) if ch.geom_type == 'Polygon' else -1))

# ③ 缓冲区融合（对每个点做小圆并集，再取外边界）
buf = unary_union([Point(x, y).buffer(1.2) for x, y in pts])
print("③ 缓冲融合(r=1.2km): %s | 面积 %.0f km²" % (buf.geom_type, buf.area))
if buf.geom_type == 'MultiPolygon':
    # 取主连通块 + 面积>1km² 的块
    polys = [p for p in buf.geoms if p.area > 1.0]
    polys.sort(key=lambda p: -p.area)
    print("   主要块数: %d（最大 %.0f km²）" % (len(polys), polys[0].area))

def to_xy_list(poly):
    if poly.geom_type == 'Polygon':
        return [[round(x,1), round(y,1)] for x, y in poly.exterior.coords]
    return []

out = {
  "hull": to_xy_list(hull),
  "concave": to_xy_list(ch) if ch.geom_type == 'Polygon' else
             [to_xy_list(g) for g in ch.geoms] if hasattr(ch, 'geoms') else [],
  "buffer_union": [to_xy_list(p) for p in sorted(buf.geoms, key=lambda p: -p.area)[:8]]
                  if buf.geom_type == 'MultiPolygon' else to_xy_list(buf),
}
json.dump(out, open(OUT + r'\city_outline.json', 'w', encoding='utf-8'))
print("\n已存: city_outline.json")
print("  凸包点数 %d | 凹包点数 %d" % (
    len(out['hull']), len(out['concave']) if isinstance(out['concave'], list) and out['concave'] and isinstance(out['concave'][0], list) and out['concave'][0] and not isinstance(out['concave'][0][0], list) else -1))
