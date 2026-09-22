"""
裁剪哈尔滨人口栅格 + 统计
从 657MB 的全国数据中裁出哈尔滨 bbox 范围
"""
import rasterio
from rasterio.mask import mask
import numpy as np
import json
import os

SRC = r"D:\OSM_China\population\chn_ppp_2020_constrained.tif"
OUT = r"D:\OSM_China\population\harbin_pop_2020.tif"

# 哈尔滨 bbox（与路网一致）
MINLON, MINLAT, MAXLON, MAXLAT = 126.30, 45.55, 127.10, 46.05

print("=" * 78)
print("1. 读取源文件信息")
print("=" * 78)
with rasterio.open(SRC) as src:
    print(f"  尺寸: {src.width} x {src.height}")
    print(f"  波段数: {src.count}")
    print(f"  CRS: {src.crs}")
    print(f"  分辨率: {src.res}")
    print(f"  范围: {src.bounds}")

    print()
    print("=" * 78)
    print("2. 按哈尔滨 bbox 窗口读取")
    print("=" * 78)
    from rasterio.windows import from_bounds
    # 注意：源可能是 EPSG:4326，需经纬度
    win = from_bounds(MINLON, MINLAT, MAXLON, MAXLAT, src.transform)
    print(f"  窗口: {win}")

    data = src.read(1, window=win)
    print(f"  读出形状: {data.shape}")
    print(f"  数据类型: {data.dtype}")
    print(f"  范围: min={np.nanmin(data):.2f}  max={np.nanmax(data):.2f}")
    print(f"  总和: {np.nansum(data):,.0f} 人")
    print(f"  非零像素: {np.count_nonzero(data):,} / {data.size:,}")

    # 保存裁剪结果
    profile = src.profile.copy()
    profile.update({
        "height": data.shape[0],
        "width": data.shape[1],
        "transform": src.window_transform(win),
        "compress": "lzw",
    })
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with rasterio.open(OUT, "w", **profile) as dst:
        dst.write(data, 1)
    print(f"\n[OK] 已保存: {OUT}")
    print(f"    大小: {os.path.getsize(OUT)/1024/1024:.2f} MB")

print()
print("=" * 78)
print("3. 统计亮点（高人口密度区）")
print("=" * 78)
with rasterio.open(OUT) as src:
    d = src.read(1)
    # 找出人口最高的若干像素位置
    flat = d.flatten()
    idx = np.argsort(flat)[::-1][:10]
    rows, cols = np.unravel_index(idx, d.shape)
    tr = src.transform
    print("  人口最密集的 10 个像元:")
    for i, (r, c) in enumerate(zip(rows, cols)):
        lon, lat = tr * (c + 0.5, r + 0.5)
        print(f"    [{i+1}] lon={lon:.5f} lat={lat:.5f}  人口={d[r, c]:.0f}")
