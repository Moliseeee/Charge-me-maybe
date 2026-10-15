# -*- coding: utf-8 -*-
"""★ P0-4：上网查莫斯科现状公共充电站（端口/功率/运营商）"""
import urllib.request, urllib.parse, json, ssl, sys, io, re
from collections import Counter
sys.stdout = io.TextIOWrapper(sys.stdout.buffer, encoding="utf-8", errors="replace")
PROXY = "http://127.0.0.1:7897"

OVERPASS_Q = (
    '[out:json][timeout:200];'
    '('
    'node["amenity"="charging_station"](55.50,37.20,56.00,37.95);'
    'way["amenity"="charging_station"](55.50,37.20,56.00,37.95);'
    'relation["amenity"="charging_station"](55.50,37.20,56.00,37.95);'
    ');out body;>;out skel qt;'
)


def get(url, t=90):
    h = {"User-Agent": "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 Chrome/120",
         "Accept-Language": "ru-RU,ru;q=0.9,en;q=0.8"}
    ctx = ssl.create_default_context()
    ctx.check_hostname = False
    ctx.verify_mode = ssl.CERT_NONE
    req = urllib.request.Request(url, headers=h)
    px = urllib.request.ProxyHandler({"http": PROXY, "https": PROXY})
    op = urllib.request.build_opener(px, urllib.request.HTTPSHandler(context=ctx))
    try:
        with op.open(req, timeout=t) as r:
            return r.read().decode("utf-8", "replace")
    except Exception as e:
        return "__ERR__" + type(e).__name__ + ":" + str(e)[:80]


print("=" * 80)
print("  P0-4 莫斯科现状公共充电站（上网查）")
print("=" * 80)

SOURCES = [
    ("OpenChargeMap (莫斯科 bbox)",
     "https://api.openchargemap.io/v3/poi/?output=json&countrycode=RU"
     "&boundingbox=(55.50,37.20),(56.00,37.95)&maxresults=2000&compact=true"),
    ("OSM Overpass (充电站全量 nwr)",
     "https://maps.mail.ru/osm/tools/overpass/api/interpreter?data="
     + urllib.parse.quote(OVERPASS_Q)),
    ("PlugShare (Moscow region)",
     "https://api.plugshare.com/v3/locations/region/191?count=500"),
]

for name, u in SOURCES:
    r = get(u)
    ok = not r.startswith("__ERR__")
    print("\n  [" + name + "] " + ("OK " + str(len(r)) + "B" if ok else "FAIL " + r[:100]))
    if not ok:
        continue
    try:
        j = json.loads(r)
    except Exception:
        for kw in ["зарядн", "ЭЗС", "кВт", "порт", "станц"]:
            n = len(re.findall(kw, r, re.I))
            if n:
                print("     [" + kw + "] x" + str(n))
        continue
    els = j.get("elements", j)
    if not isinstance(els, list):
        continue
    print("     元素 " + str(len(els)))
    ops, pw, kv, sock = Counter(), Counter(), Counter(), Counter()
    for e in els:
        t = e.get("tags", e.get("AddressInfo", {}) if isinstance(e, dict) else {})
        if not isinstance(t, dict):
            continue
        if t.get("operator"):
            ops[t["operator"]] += 1
        for k, v in t.items():
            kl = k.lower()
            if "output" in kl or "power" in kl or "kw" in kl:
                pw[str(k) + "=" + str(v)[:30]] += 1
            if "voltage" in kl or "kv" == kl:
                kv[str(v)[:20]] += 1
            if "socket" in kl or "connector" in kl:
                sock[str(k) + "=" + str(v)[:20]] += 1
    if ops:
        print("     运营商: " + str(dict(ops.most_common(8))))
    if pw:
        print("     功率标签: " + str(dict(pw.most_common(10))))
    if sock:
        print("     接口标签: " + str(dict(sock.most_common(10))))
    if kv:
        print("     电压标签: " + str(dict(kv.most_common(6))))
