# -*- coding: utf-8 -*-
"""
MOS_run_all.py — 一键运行入口

用法：
  python MOS_run_all.py            # 全流程
  python MOS_run_all.py --steps 0,A  # 只跑指定步

步：
  0  数据准备
  A  选址定容（电网约束）
  B  部署地图
  C  vs 传统对照
  D  审计
"""
from __future__ import annotations
import argparse, subprocess, sys, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
STEPS = {
    "0": "MOS_step_0_prepare_data.py",
    "A": "MOS_step_A_siting.py",
    "B": "MOS_step_B_maps.py",
    "C": "MOS_step_C_benchmark.py",
    "D": "MOS_step_D_scenario.py",
}


def run(step):
    f = HERE / STEPS[step]
    print("\n" + "█" * 78)
    print(f"█  步骤 {step}: {f.name}")
    print("█" * 78)
    t0 = time.time()
    r = subprocess.run([sys.executable, str(f)], cwd=str(HERE))
    print(f"  退出码 {r.returncode}  用时 {time.time()-t0:.1f}s")
    return r.returncode == 0


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--steps", default="0,A,B,C,D")
    args = ap.parse_args()
    order = [s.strip() for s in args.steps.split(",") if s.strip()]
    ok = 0
    for s in order:
        if s not in STEPS:
            print(f"  ⚠ 未知步骤 {s}")
            continue
        if run(s):
            ok += 1
    print("\n" + "═" * 78)
    print(f"  完成 {ok}/{len(order)} 步")
    print("═" * 78)
