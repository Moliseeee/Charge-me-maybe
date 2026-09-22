"""
修正：排除 NoData(-99999) 后重新统计哈尔滨人口
并生成按交通小区的聚合人口（供需求建模用）
"""
import rasterio
import numpy as np
import csv
import os
from rasterio.windows import from_bounds

SRC = r"D:\OSM_China\population\chn_ppp_2020_constrained.tif"
OUT = r"D:\OSM_China\population\harbin_pop_2020.tif"
TAZ = r"D:\OSM_China\taz\Harbin_taz_node.csv"
OUT_TAZ_POP = r"D:\OSM_China\population\harbin_taz_population.csv"

MINLON, MINLAT, MAXLON, MAXLAT = 126.30, 45.55, 127.10, 46.05

print("=" * 78)
print("1. 读取并排除 NoData")
print("=" * 78)
with rasterio.open(SRC) as src:
    nodata = src.nodata
    print(f"  源 NoData 值: {nodata}")

    win = from_bounds(MINLON, MINLAT, MAXLON, MAXLAT, src.transform)
    data = src.read(1, window=win)
    transform = src.window_transform(win)
    profile = src.profile.copy()

# 排除 NoData（-99999 及负数）
print(f"  裁剪形状: {data.shape}")
valid = data > 0
print(f"  有效像元: {valid.sum():,} / {data.size:,} ({valid.sum()/data.size*100:.1f}%)")

clean = np.where(valid, data, 0.0)
total_pop = clean.sum()
print(f"\n  ★ 哈尔滨 bbox 内总人口: {total_pop:,.0f} 人")
print(f"  人口密度峰值: {clean.max():.1f} 人/像元 (像元约 92m x 92m)")

# 保存清理后的数据
profile.update({
    "dtype": "float32",
    "nodata": 0.0,
    "compress": "lzw",
})
with rasterio.open(OUT, "w", **profile) as dst:
    dst.write(clean.astype("float32"), 1)
print(f"\n[OK] 已保存: {OUT}  ({os.path.getsize(OUT)/1024/1024:.2f} MB)")

# ===== 按交通小区聚合人口 =====
print()
print("=" * 78)
print("2. 按交通小区聚合人口（供需求建模）")
print("=" * 78)

# 读 TAZ 中心点
taz = []
with open(TAZ, encoding="utf-8") as f:
    for r in csv.DictReader(f):
        taz.append({
            "taz_id": int(r["taz_id"]),
            "lon": float(r["x"]),
            "lat": float(r["y"]),
        })
print(f"  交通小区数: {len(taz):,}")

# 用最近邻方式聚合（简单快速）
# 把栅格坐标转成数组索引
inv = ~transform  # 世界坐标 -> 像素坐标
arr = clean

hits = 0
for t in taz:
    px, py = inv * (t["lon"], t["lat"])
    col, row = int(px), int(py)
    if 0 <= row < arr.shape[0] and 0 <= col < arr.shape[1]:
        t["pop"] = float(arr[row, col])
        # 半径 3 像元内求和（约 280m 范围）
        r0, r1 = max(0, row-3), min(arr.shape[0], row+4)
        c0, c1 = max(0, col-3), min(arr.shape[1], col+4)
        t["pop_300m"] = float(arr[r0:r1, c0:c1].sum())
        hits += 1
    else:
        t["pop"] = 0.0
        t["pop_300m"] = 0.0

print(f"  成功匹配: {hits:,} / {len(taz):,}")

# 导出
with open(OUT_TAZ_POP, "w", newline="", encoding="utf-8") as f:
    wr = csv.writer(f)
    wr.writerow(["taz_id", "lon", "lat", "pop_center", "pop_300m_radius"])
    for t in taz:
        wr.writerow([t["taz_id"], f"{t['lon']:.7f}", f"{t['lat']:.7f}",
                     f"{t['pop']:.2f}", f"{t['pop_300m']:.2f}"])
print(f"\n[OK] 已保存: {OUT_TAZ_POP}  ({os.path.getsize(OUT_TAZ_POP)/1024:.1f} KB)")

# 统计
pops = [t["pop_300m"] for t in taz]
pops_nonzero = [p for p in pops if p > 0]
print(f"\n  小区人口统计（300m 半径）:")
print(f"    非零小区: {len(pops_nonzero):,} / {len(pops):,}")
if pops_nonzero:
    print(f"    最小: {min(pops_nonzero):.1f}")
    print(f"    中位: {sorted(pops_nonzero)[len(pops_nonzero)//2]:.1f}")
    print(f"    最大: {max(pops_nonzero):.1f}")
    print(f"    合计: {sum(pops):.0f} 人")

print()
print("=" * 78)
print("3. 人口最密集的小区 TOP10")
print("=" * 78)
for t in sorted(taz, key=lambda x: -x["pop_300m"])[:10]:
    print(f"    taz_id={t['taz_id']:<6} lon={t['lon']:.5f} lat={t['lat']:.5f}  "
          f"人口(300m)={t['pop_300m']:.0f}")
