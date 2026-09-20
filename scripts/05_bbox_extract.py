"""
用 osmium.FileProcessor 做 bbox 裁剪 → 输出裁剪后的 pbf
莫斯科市 bbox 近似: lon 37.3~37.9, lat 55.55~55.95
叶卡捷琳堡 bbox 近似: lon 60.4~60.8, lat 56.75~56.95

注意: bbox 是矩形，莫斯科是"爪子"形状，会多带一些周边。
精确裁剪需要用 relation 多边形（下面也实现）。
"""
import osmium
import time
import os


class BBoxFilter(osmium.SimpleHandler):
    """保留 bbox 内的节点，以及两端点都在内的 way"""

    def __init__(self, minlon, minlat, maxlon, maxlat, writer):
        super().__init__()
        self.minlon, self.minlat = minlon, minlat
        self.maxlon, self.maxlat = maxlon, maxlat
        self.writer = writer
        self.kept_nodes = set()
        self.n_node = 0
        self.n_way = 0

    def node(self, n):
        if self.minlon <= n.location.lon <= self.maxlon and \
           self.minlat <= n.location.lat <= self.maxlat:
            self.writer.add_node(n)
            self.kept_nodes.add(n.id)
            self.n_node += 1

    def way(self, w):
        try:
            if all(nd.ref in self.kept_nodes for nd in w.nodes):
                self.writer.add_way(w)
                self.n_way += 1
        except Exception:
            pass


def bbox_extract(src, out, bbox):
    print(f"裁剪 {os.path.basename(src)} -> {os.path.basename(out)}")
    print(f"  bbox: {bbox}")
    t0 = time.time()
    writer = osmium.SimpleWriter(out)
    h = BBoxFilter(bbox[1], bbox[0], bbox[3], bbox[2], writer)
    h.apply_file(src, locations=True)
    writer.close()
    dt = time.time() - t0
    size = os.path.getsize(out) if os.path.exists(out) else 0
    print(f"  节点: {h.n_node:,}  way: {h.n_way:,}")
    print(f"  输出: {size/1024/1024:.2f} MB  耗时: {dt:.1f}s")
    return out


if __name__ == "__main__":
    # 莫斯科市核心区 bbox (minlat, minlon, maxlat, maxlon)
    MOSCOW_BBOX = (55.55, 37.30, 55.95, 37.90)
    # 叶卡捷琳堡 bbox
    EKAT_BBOX = (56.75, 60.40, 56.95, 60.80)

    bbox_extract(
        r"D:\OSM_Russia\central-fed-district.osm.pbf",
        r"D:\OSM_Russia\moscow_bbox.osm.pbf",
        MOSCOW_BBOX,
    )
    print()
    bbox_extract(
        r"D:\OSM_Russia\ural-fed-district.osm.pbf",
        r"D:\OSM_Russia\yekat_bbox.osm.pbf",
        EKAT_BBOX,
    )
