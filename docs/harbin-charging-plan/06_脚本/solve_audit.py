# -*- coding: utf-8 -*-
"""
★★★ 求解结果回代校验模块（铁律：任何 MILP 结果必须过这一关）

背景：本项目因从未回代校验，连续四轮把「可行解」误判为
「不可行/不守恒/NP-hard 卡住」，浪费大量时间并写错论文。

用法：
    from solve_audit import audit_solution
    report = audit_solution(A, x, rlo, rup, rnames, keys, used_sites, params)
    print(report)

校验三件事：
  ① 约束满足：rlo - tol <= A@x <= rup + tol，逐条报告违例
  ② 变量边界：lo <= x <= up
  ③ 物理守恒：服务量 <= 枪数能力（独立于约束的最粗对账）
  ④ 整数性：整数变量是否取整
"""
import numpy as np


def audit_solution(A, x, rlo, rup, rnames, lo, up, integ,
                   keys=None, used_sites=None, params=None, tol=1e-6,
                   physical_check=None):
    """返回结构化校验报告"""
    x = np.asarray(x, dtype=float)
    if x.ndim != 1 or not np.isfinite(x).all():
        return {"feasible": False, "matrix_feasible": False,
                "physical_checked": False, "reason": "missing_or_nonfinite_solution"}
    Ax = A @ x
    rlo = np.asarray(rlo, dtype=float)
    rup = np.asarray(rup, dtype=float)
    lo = np.asarray(lo, dtype=float)
    up = np.asarray(up, dtype=float)
    integ = np.asarray(integ)

    rep = {"n_row": len(rlo), "n_var": len(x)}

    # ① 约束
    viol_lo = Ax < rlo - tol
    viol_up = Ax > rup + tol
    over = np.where(viol_up, Ax - rup, 0.0)
    under = np.where(viol_lo, rlo - Ax, 0.0)
    mag = over + under
    bad = np.where(mag > tol)[0]
    rep["n_viol"] = int(len(bad))
    rep["viol_detail"] = []
    if len(bad):
        order = bad[np.argsort(-mag[bad])]
        from collections import Counter
        cnt = Counter()
        for i in order:
            cnt[rnames[i] if rnames and i < len(rnames) else "?"] += 1
        rep["viol_by_type"] = dict(cnt)
        for i in order[:20]:
            rep["viol_detail"].append({
                "row": int(i),
                "name": rnames[i] if rnames and i < len(rnames) else "?",
                "Ax": float(Ax[i]), "lo": float(rlo[i]), "up": float(rup[i]),
                "excess": float(mag[i])})
    else:
        rep["viol_by_type"] = {}

    # ② 变量边界
    vb = ((x < lo - tol) | (x > up + tol))
    rep["n_bound_viol"] = int(vb.sum())

    # ③ 整数性
    iv = np.where(integ)[0]
    if len(iv):
        frac = np.abs(x[iv] - np.round(x[iv]))
        rep["n_int"] = int(len(iv))
        rep["max_frac"] = float(frac.max())
        rep["n_nonint"] = int((frac > 1e-6).sum())
    else:
        rep["n_int"] = 0; rep["max_frac"] = 0.0; rep["n_nonint"] = 0

    # ④ 物理守恒（若给了 keys/used_sites/params）
    if keys and used_sites and params:
        G = {g['id']: g for g in params['gun_types']}
        E = params.get('_E', 18.0); HB = params.get('_HB', 4.0)
        NBIN = params.get('_NBIN', 6)
        fa = sum(x[keys[('n', j, 'fast')]] for j in used_sites)
        sl = sum(x[keys[('n', j, 'slow')]] for j in used_sites)
        cap = fa * (HB/(E/G['fast']['p_eff'])) * NBIN + sl * (HB/(E/G['slow']['p_eff'])) * NBIN
        rep["guns"] = {"fast": float(fa), "slow": float(sl), "total": float(fa+sl)}
        rep["capacity_sessions"] = float(cap)

    rep["matrix_feasible"] = (rep["n_viol"] == 0 and rep["n_bound_viol"] == 0
                       and rep["n_nonint"] == 0)
    # Passing a possibly incorrect matrix is not a physical model validation.
    # Legacy capacity_sessions above is only a uniform-energy quantity estimate.
    rep["physical_checked"] = physical_check is not None
    rep["physical_check"] = physical_check
    rep["feasible"] = bool(rep["matrix_feasible"] and physical_check
                           and physical_check.get("passed", False))
    rep["scope"] = "matrix_only_unless_external_independent_physical_check_supplied"
    return rep


def print_audit(rep, title="解校验"):
    if rep.get("reason"):
        print("解校验失败：", rep["reason"])
        return False
    print("=" * 74)
    print("★ %s" % title)
    print("=" * 74)
    print("  规模: %s 变量 / %s 约束" % (format(rep['n_var'], ','), format(rep['n_row'], ',')))
    print("  ① 约束违例: %d %s" % (rep['n_viol'], "✅" if rep['n_viol']==0 else "❌"))
    if rep['n_viol']:
        print("     按类型:", rep['viol_by_type'])
        for d in rep['viol_detail'][:8]:
            print("       [%s] Ax=%.3f bounds=[%.3f,%.3f] 超 %.3f"
                  % (d['name'], d['Ax'], d['lo'], d['up'], d['excess']))
    print("  ② 边界违例: %d %s" % (rep['n_bound_viol'], "✅" if rep['n_bound_viol']==0 else "❌"))
    print("  ③ 整数性  : %d 个整数变量, 非整 %d (最大偏离 %.2e) %s"
          % (rep['n_int'], rep['n_nonint'], rep['max_frac'],
             "✅" if rep['n_nonint']==0 else "❌"))
    if 'guns' in rep:
        print("  ④ 建设    : 快充 %.0f | 慢充 %.0f | 共 %.0f 把"
              % (rep['guns']['fast'], rep['guns']['slow'], rep['guns']['total']))
        print("     能力    : %.0f 次/日" % rep['capacity_sessions'])
    print("  ★ 矩阵校验: %s" % ("通过" if rep.get("matrix_feasible") else "未通过"))
    print("  ★ 独立物理检查: %s" % ("通过" if rep['feasible'] else "未提供或未通过，不能判定物理可行"))
    return rep['feasible']
