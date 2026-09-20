"""
步骤1: 验证 osmium 能读 pbf，并探测莫斯科/叶卡的行政区边界
不依赖网络，全部从本地 pbf 读取
"""
import osmium
import time

PBF = {
    "叶卡(乌拉尔)": r"D:\OSM_Russia\ural-fed-district.osm.pbf",
    "莫斯科(中央)": r"D:\OSM_Russia\central-fed-district.osm.pbf",
}


class BoundaryFinder(osmium.SimpleHandler):
    """找出 admin_level 4/6/8 的行政区边界关系"""

    def __init__(self, max_level=8):
        super().__init__()
        self.max_level = max_level
        self.boundaries = []

    def relation(self, r):
        try:
            tags = {t.k: t.v for t in r.tags}
            if tags.get("type") != "boundary":
                return
            al = tags.get("admin_level")
            if al is None:
                return
            al = int(al)
            if al > self.max_level:
                return
            name = tags.get("name") or tags.get("name:en") or ""
            name_en = tags.get("name:en", "")
            self.boundaries.append({
                "id": r.id,
                "admin_level": al,
                "name": name,
                "name_en": name_en,
                "place": tags.get("place", ""),
            })
        except Exception:
            pass


def probe(name, path, keywords):
    print("=" * 78)
    print(f"[{name}] {path}")
    print("=" * 78)
    t0 = time.time()
    finder = BoundaryFinder(max_level=8)
    finder.apply_file(path, locations=False)  # 不解析几何，快
    dt = time.time() - t0
    print(f"扫描耗时: {dt:.1f}s  找到边界关系: {len(finder.boundaries)}")

    # 按 admin_level 统计
    from collections import Counter
    lv = Counter(b["admin_level"] for b in finder.boundaries)
    print(f"按 admin_level 分布: {dict(sorted(lv.items()))}")

    # 搜关键词
    print(f"\n--- 匹配 {keywords} 的边界 ---")
    found = []
    for b in finder.boundaries:
        text = (b["name"] + " " + b["name_en"]).lower()
        for kw in keywords:
            if kw.lower() in text:
                found.append(b)
                break

    if not found:
        print("  (未找到)")
    else:
        seen = set()
        for b in sorted(found, key=lambda x: x["admin_level"]):
            key = (b["id"], b["name"])
            if key in seen:
                continue
            seen.add(key)
            if len(seen) > 25:
                break
            print(f"  al={b['admin_level']}  id={b['id']:<12} name={b['name']}  |  en={b['name_en']}")
    print()


if __name__ == "__main__":
    # 先测小的：叶卡
    probe("叶卡捷琳堡(乌拉尔联邦区)", PBF["叶卡(乌拉尔)"],
          ["yekaterinburg", "екатеринбург", "sverdlovsk", "свердловск"])

    # 莫斯科：中央联邦区很大，但也要扫
    probe("莫斯科(中央联邦区)", PBF["莫斯科(中央)"],
          ["moscow", "москва", "moskva"])
