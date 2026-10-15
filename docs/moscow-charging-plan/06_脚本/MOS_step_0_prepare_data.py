# -*- coding: utf-8 -*-
"""MOS_step_0_prepare_data.py — 数据准备（把原始数据复制/清洗到规范位置）
原始 → 清洗 → 模型输入
"""
from __future__ import annotations
import csv, json, os, shutil, sys
from pathlib import Path

sys.stdout = open(sys.stdout.fileno(), mode="w", encoding="utf-8", errors="replace", closefd=False)

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent   # 02_程序 → Moscow_Charging_Sim
DATA = ROOT / "01_数据"
RAW, CLEAN, MINPUT = DATA / "原始", DATA / "清洗", DATA / "模型输入"
for d in (RAW, CLEAN, MINPUT):
    d.mkdir(parents=True, exist_ok=True)

SRC = {
    "osm": Path(r"D:\data\osm_moscow"),
    "taz": Path(r"D:\tmp\hyc\data\taz"),
    "ghsl": Path(r"D:\data\ghsl"),
    "sites": Path(r"D:\data\moscow_sites"),
    "rosseti": Path(r"D:\data\rosseti"),
}
ASOF = "20261014"


def banner(t):
    print("\n" + "=" * 78)
    print(f"  {t}")
    print("=" * 78)


banner("0. 数据准备")

# ── 原始层：OSM
n = 0
for f in ["moscow_parking.csv", "moscow_mall.csv", "moscow_hotel.csv",
          "moscow_hospital.csv", "moscow_supermarket.csv", "moscow_bus_station.csv",
          "moscow_airport.csv", "moscow_charging_stations.csv",
          "moscow_substations.csv", "moscow_grid_package.csv", "osm_counts.json"]:
    s = SRC["osm"] / f
    if s.exists():
        shutil.copy2(s, RAW / f"Moscow_OSM_{f.replace('moscow_','')}")
        n += 1
print(f"  原始 OSM: {n} 个文件 → {RAW}")

# Rosseti 官方报告
r = SRC["rosseti"] / "reports"
if r.exists():
    for f in r.glob("*.pdf"):
        shutil.copy2(f, RAW / f"Moscow_Rosseti_{f.name}")
    print(f"  原始 Rosseti PDF: {len(list(r.glob('*.pdf')))} 个")

# ── 清洗层
shutil.copy2(SRC["rosseti"] / "MOS_PS_capacity_2026Q1.csv", CLEAN / "MOS_PS_capacity.csv")
shutil.copy2(SRC["rosseti"] / "MOS_PC_capacity_2026Q2.csv", CLEAN / "MOS_PC_capacity.csv")
print(f"  清洗: MOS_PS_capacity.csv / MOS_PC_capacity.csv")

for f in ["MOS_M1b_parking_grid.csv", "MOS_M2_extended.csv", "MOS_M1_parking_full.csv",
          "MOS_M0_existing_charging.csv", "MOS_audit_trail.csv", "summary.json"]:
    s = SRC["sites"] / f
    if s.exists():
        shutil.copy2(s, CLEAN / f"Moscow_sites_{f.replace('MOS_','')}")
print(f"  清洗: 候选场地")

# ── 模型输入层
shutil.copy2(SRC["taz"] / "Moscow_taz_node.csv", MINPUT / "MOS_taz_node.csv")
shutil.copy2(SRC["taz"] / "Moscow_taz_link.csv", MINPUT / "MOS_taz_link.csv")
shutil.copy2(SRC["ghsl"] / "moscow_grid_population.csv", MINPUT / "MOS_taz_population.csv")
shutil.copy2(SRC["sites"] / "MOS_M1b_parking_grid.csv", MINPUT / "MOS_M1b_parking_grid.csv")
shutil.copy2(SRC["sites"] / "MOS_M2_extended.csv", MINPUT / "MOS_M2_extended.csv")
shutil.copy2(SRC["osm"] / "moscow_substations.csv", MINPUT / "MOS_substations.csv")
shutil.copy2(SRC["osm"] / "moscow_charging_stations.csv", MINPUT / "MOS_existing_chargers.csv")
print(f"  模型输入: 7 个文件")

# params
P = {
    "meta": {"city": "Moscow", "city_cn": "莫斯科", "asof": ASOF, "version": "v1.0.0",
             "currency": "RUB", "boundary": "论文旧矩形+T AZ 范围"},
    "demand": {"private_MWh_d": 41.369, "taxi_MWh_d": 50.211,
               "basis": "论文 §7.3（已验证误差 0.001%）", "evidence": "A车辆/D用途"},
    "pools": {"private": 30, "taxi": 42, "total": 72,
              "ports_per_pool": 6, "units_per_pool": 3,
              "basis": "论文能力池（每池=3台150kW双枪整机=6端口）"},
    "gun": {"fast_kW": 150.0, "eta": 0.96, "nameplate_per_pool_kW": 450.0,
            "basis": "Парус ЭСЭМ-37М-150К-2（C级：厂家规格）"},
    "service": {"theta_N": 0.90, "theta_taxi": 1.00, "window_min": 30,
                "basis": "论文+赛题（出租车最小等待）"},
    "economics": {"capex_per_pool_RUB": 18000000, "fixed_per_pool_RUB_y": 900000,
                  "sell_RUB_kWh": 20.0, "buy_RUB_kWh": 8.0, "aux_kW": 2.0,
                  "discount_rate": 0.08, "hours_y": 8760.0,
                  "basis": "论文 §7.6 单单元口径"},
    "growth": {"low": 0.10, "base": 0.25, "high": 0.40, "basis": "论文 §7.3.3"},
    "accessibility": {"mode": "euclidean", "max_km": 3.0, "k_near": 3,
                      "evidence": "D（代理；缺真实路网路时）",
                      "caveat": "非真实路时，须做 2/3/5km 敏感性"},
}
json.dump(P, open(MINPUT / "MOS_params.json", "w", encoding="utf-8"),
          ensure_ascii=False, indent=2)
print(f"  模型输入: MOS_params.json")

banner("完成")
print(f"  原始 {len(list(RAW.iterdir()))} 个")
print(f"  清洗 {len(list(CLEAN.iterdir()))} 个")
print(f"  模型输入 {len(list(MINPUT.iterdir()))} 个")
