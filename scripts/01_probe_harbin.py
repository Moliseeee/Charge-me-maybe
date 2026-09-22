"""扫描黑龙江省 pbf，找哈尔滨市的行政区边界"""
import osmium
import time
from collections import Counter

PBF = r"D:\OSM_China\heilongjiang.osm.pbf"


class BoundaryFinder(osmium.SimpleHandler):
    def __init__(self):
        super().__init__()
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
            if al > 10:
                return
            self.boundaries.append({
                "id": r.id, "admin_level": al,
                "name": tags.get("name", ""),
                "name_en": tags.get("name:en", ""),
            })
        except Exception:
            pass


print("=" * 78)
print("扫描黑龙江省边界")
print("=" * 78)
t0 = time.time()
f = BoundaryFinder()
f.apply_file(PBF, locations=False)
print(f"耗时 {time.time()-t0:.1f}s  边界数: {len(f.boundaries)}")
print("按 admin_level 分布:", dict(sorted(Counter(b["admin_level"] for b in f.boundaries).items())))

print()
print("--- 匹配 哈尔滨 / Harbin 的边界 ---")
seen = set()
for b in sorted(f.boundaries, key=lambda x: x["admin_level"]):
    text = (b["name"] + " " + b["name_en"]).lower()
    if "哈尔滨" in b["name"] or "harbin" in text:
        if b["id"] in seen:
            continue
        seen.add(b["id"])
        print(f"  al={b['admin_level']}  id={b['id']:<11} {b['name']}  |  {b['name_en']}")

print()
print("--- 匹配 黑龙江省 / Heilongjiang 的边界 ---")
seen2 = set()
for b in sorted(f.boundaries, key=lambda x: x["admin_level"]):
    text = (b["name"] + " " + b["name_en"]).lower()
    if "黑龙江" in b["name"] or "heilongjiang" in text:
        if b["id"] in seen2:
            continue
        seen2.add(b["id"])
        print(f"  al={b['admin_level']}  id={b['id']:<11} {b['name']}  |  {b['name_en']}")

print()
print("--- 哈尔滨下辖区（如有） ---")
seen3 = set()
for b in sorted(f.boundaries, key=lambda x: x["admin_level"]):
    n = b["name"]
    if any(d in n for d in ["道里", "南岗", "道外", "平房", "松北", "香坊",
                             "呼兰", "阿城", "双城"]):
        if b["id"] in seen3:
            continue
        seen3.add(b["id"])
        print(f"  al={b['admin_level']}  id={b['id']:<11} {b['name']}")
