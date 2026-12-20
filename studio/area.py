#!/usr/bin/env python3
"""The area tool (docs/adr/0010-one-model-clean-architecture.md 2.5, 2.6): from an area file (contract/area.schema.json)
it picks the routes, stops and labels, draws the two base maps, and writes
  OUTDIR/area.json   the area file with its "built" part, for the relay (RELAY_AREA)
  OUTDIR/area.pack   the device's file (features/transit/pack.h), uploaded to POST /api/area-pack
  OUTDIR/near.png, OUTDIR/wide.png   previews in the device palette
Map routes come from an OpenStreetMap route relation (the record that lists one line's stops and track in order; "osm":
id, cut between "from" and "to") or a GTFS route (the format agencies publish timetables in; "gtfs": route_id, its
longest trip and shape). Board stops are GTFS stop_ids; --near picks the nearest within the mode's walk_m when none are
set (GTFS stops, or without a feed the stations of the mode's own routes). Labels are drawn here as 16 px bitmaps in Noto Sans KR (OFL 1.1, fetched once, version and sha256 pinned, into
~/.cache/smalltv-kit/fonts; --font for another file); a glyph the font lacks stops the tool rather than drawing a box.
  uv run --with osmium==4.0.2 --with pillow==13.0.0 studio/area.py AREA.json OUTDIR [--pbf REGION.osm.pbf]
      [--gtfs FEED.zip] [--near] [--font FILE] [--upload HOST]
REGION.osm.pbf: a Geofabrik extract (or an .osm file), read locally so no query carries the place. OUTDIR holds the
place (the pack's head, the maps): a directory git would track is refused."""
import argparse, hashlib, json, math, os, struct, subprocess, sys, urllib.request, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "relay"))
import model  # noqa: E402
from providers import gtfs  # noqa: E402

# The pack (features/transit/pack.h): format, head, the two maps' size and scale, the label bitmaps.
FORMAT, HEAD_B = 1, 36
W, H = 320, 320
NEAR_M, WIDE_M = 25, 150
LABEL_H, LABEL_W = 16, 112
STOP_MAX, PT_MAX, ROUTE_MAX, LABEL_MAX, BOARD_MAX = 40, 250, 16, 64, 4   # lib/model/contract_limits.h
LABEL_NONE, SAME_STATION_M = 0xFF, 150                                    # lib/model/transit.h kLabelNone
MODES = {"tram": 0, "subway": 1, "rail": 2, "bus": 3, "ferry": 4}       # lib/model/transit.h Mode
FONT = {"name": "NotoSansKR-Regular.otf",
        "url": "https://github.com/notofonts/noto-cjk/raw/Sans2.004/Sans/SubsetOTF/KR/NotoSansKR-Regular.otf",
        "sha256": "69975a0ac8472717870aefeab0a4d52739308d90856b9955313b2ad5e0148d68"}
PAL = [(0x00, 0x00, 0x00), (0x10, 0x30, 0x4A), (0x39, 0x3D, 0x45), (0x6E, 0x76, 0x80)]   # land, water, lines, the routes
ROADS = {"motorway": 2, "trunk": 2}
COLORS = {"tram": "#E5A00D", "subway": "#0052A4", "rail": "#7A7A7A", "bus": "#33A02C", "ferry": "#1F78B4"}


def fail(msg):
    raise SystemExit("area: " + msg)


# --- geometry ---

def en(lat, lon, o):
    return model.east_north(lat, lon, o[0], o[1])


def along(track):
    """[(e, n)] -> [(e, n, m)] with m the metres along it."""
    out, m = [], 0.0
    for i, (e, n) in enumerate(track):
        if i:
            m += math.dist(track[i - 1], (e, n))
        out.append((e, n, m))
    return out


def project(track, p):
    """(m along, distance) of the point of the track nearest p; track [(e, n, m)]."""
    best = (float("inf"), 0.0)
    for (e0, n0, m0), (e1, n1, m1) in zip(track, track[1:]):
        de, dn = e1 - e0, n1 - n0
        L2 = de * de + dn * dn
        f = max(0.0, min(1.0, ((p[0] - e0) * de + (p[1] - n0) * dn) / L2)) if L2 else 0.0
        d = math.dist(p, (e0 + de * f, n0 + dn * f))
        if d < best[0]:
            best = (d, m0 + (m1 - m0) * f)
    return best[1], best[0]


def simplify(pts, keep, tol):
    """Douglas-Peucker, never dropping the indices in keep."""
    out = {0, len(pts) - 1} | set(keep)
    def rec(i, j):
        if j <= i + 1:
            return
        (x0, y0), (x1, y1) = pts[i][:2], pts[j][:2]
        L = math.hypot(x1 - x0, y1 - y0) or 1e-9
        k, dm = i, -1.0
        for m in range(i + 1, j):
            d = abs((x1 - x0) * (y0 - pts[m][1]) - (x0 - pts[m][0]) * (y1 - y0)) / L
            if d > dm:
                k, dm = m, d
        if dm > tol:
            out.add(k)
            rec(i, k)
            rec(k, j)
    ks = sorted(out)
    for i, j in zip(ks, ks[1:]):
        rec(i, j)
    return sorted(out)


# --- route sources: an OSM route relation, a GTFS route ---

def osm_route(path, rel_id, origin, keep_m=60000):
    """The relation's stops [(name, (e, n))] in member order and its track [(e, n)], its ways chained end to end."""
    import osmium
    want_rel, ways, nodes, stop_refs, way_refs = {}, {}, {}, [], []
    for o in osmium.FileProcessor(path).with_filter(osmium.filter.EntityFilter(osmium.osm.RELATION)):
        if o.id == rel_id:
            for m in o.members:
                if m.type == "n" and m.role.startswith("stop"):
                    stop_refs.append(m.ref)
                elif m.type == "w" and m.role in ("", "route"):
                    way_refs.append(m.ref)
            want_rel = {"name": o.tags.get("name", "")}
    if not want_rel:
        fail("no route relation %d in %s" % (rel_id, path))
    wanted = set(way_refs)
    for o in osmium.FileProcessor(path).with_locations():
        if o.is_way() and o.id in wanted:
            try:
                ways[o.id] = [(n.lat, n.lon) for n in o.nodes]
            except osmium.InvalidLocationError:
                continue
        elif o.is_node() and o.id in stop_refs:
            nodes[o.id] = (o.tags.get("name", ""), o.lat, o.lon)
    track, single = [], False
    for w in way_refs:   # chained end to end, each way turned to meet the last (the first one too, by the second)
        pts = ways.get(w)
        if not pts:
            continue
        if not track:
            track, single = list(pts), True
            continue
        opts = [(math.dist(t[-1], q[0]), t, q) for t in ([track, track[::-1]] if single else [track]) for q in (pts, pts[::-1])]
        _, track, pts = min(opts, key=lambda x: x[0])
        track = track + (pts[1:] if track[-1] == pts[0] else pts)
        single = False
    stops = [(nodes[r][0], en(nodes[r][1], nodes[r][2], origin)) for r in stop_refs if r in nodes]
    return stops, [en(a, b, origin) for a, b in track]


def gtfs_route(tt, route_id, origin):
    """The route's longest trip: its stops [(stop_id, name, (e, n))] in order, the track between them (straight)."""
    trips = [t for t in tt.trips.values() if t["route"] == route_id]
    if not trips:
        fail("no trips of GTFS route %s" % route_id)
    t = max(trips, key=lambda x: (len(x["calls"]), x["dir"] == "0"))
    stops = []
    for _, sid, _, _ in t["calls"]:
        s = tt.stops.get(sid) or {}
        if s.get("lat") is None:
            continue
        stops.append((sid, s.get("name", sid), en(s["lat"], s["lon"], origin)))
    return stops, [p for _, _, p in stops]


def cut(stops, frm, to):
    names = [s[0] if len(s) == 2 else s[1] for s in stops]
    a = names.index(frm) if frm in names else 0
    b = names.index(to) if to in names else len(names) - 1
    return stops[min(a, b):max(a, b) + 1]


def line_route(stops, track, near=None):
    """Stops [(id, name, (e, n))] and a track [(e, n)] as one built route: stops in track order, metres along, the track
    kept between the end stops; checks: 1..40 stops, metres strictly increasing, each stop within 50 m of the track."""
    tr = along(track)
    placed = []
    for sid, name, p in stops:
        m, d = project(tr, p)
        if d > 50:
            fail("stop %s is %d m off its track" % (name, d))
        placed.append((sid, name, p, m))
    if len(placed) >= 2 and placed[0][3] > placed[-1][3]:
        tr = along(track[::-1])
        placed = [(sid, name, p, project(tr, p)[0]) for sid, name, p, _ in placed]
    if not 1 <= len(placed) <= STOP_MAX:
        fail("a route needs 1..%d stops, has %d" % (STOP_MAX, len(placed)))
    for x, y in zip(placed, placed[1:]):
        if y[3] <= x[3]:
            fail("stops %s, %s out of track order" % (x[1], y[1]))
    m0, m1 = placed[0][3], placed[-1][3]
    pts = [(e, n, m - m0) for e, n, m in tr if m0 <= m <= m1]
    stop_pts = [(p[0], p[1], m - m0) for _, _, p, m in placed]
    merged = sorted(pts + stop_pts, key=lambda x: x[2])
    keep = [merged.index(sp) for sp in stop_pts]
    # simplified in the near map's pixels (1 px); far off the map only the stops stay
    ks = simplify([(e / NEAR_M, n / NEAR_M) for e, n, _ in merged], keep, 1.0)
    far = lambda q: abs(q[0]) > (W / 2 + 200) * NEAR_M or abs(q[1]) > (H / 2 + 200) * NEAR_M
    ks = [k for k in ks if k in keep or not far(merged[k])]
    tol = 1.0
    while len(ks) > PT_MAX:
        tol *= 1.5
        ks = [k for k in simplify([(e / NEAR_M, n / NEAR_M) for e, n, _ in merged], keep, tol) if k in keep or not far(merged[k])]
    track_out = [[round(merged[k][0]), round(merged[k][1]), round(merged[k][2])] for k in ks]
    out_stops = []
    for (sid, name, p, m), k in zip(placed, keep):
        out_stops.append({"id": sid, "name": name, "m": round(m - m0), "pt": ks.index(k), "e": round(p[0]), "n": round(p[1])})
    return out_stops, track_out


def merge_stations(routes, parent=lambda sid: ""):
    """A station two lines share is named once on the map: a stop that is the same stop as one already named (the same
    GTFS parent_station, or the same name within SAME_STATION_M) keeps its ring and track point but drops its label
    (LABEL_NONE, which the device draws as nothing). The pack's Stop row is per line, so the row stays."""
    named = []   # (parent, label, e, n)
    for r in routes:
        for s in r["stops"]:
            p = parent(s["id"])
            if any(p and p == q or lb == s["label"] and math.hypot(s["e"] - e, s["n"] - n) <= SAME_STATION_M
                   for q, lb, e, n in named):
                s["label"] = LABEL_NONE
            else:
                named.append((p, s["label"], s["e"], s["n"]))


# --- maps ---

def osm_lines(path, origin, keep_m):
    """Roads, runways, coast, rail lines and water areas near the origin, in metres from it (the base maps' stuff)."""
    import osmium
    lines, areas = [], []
    near = lambda pts: any(abs(x) < keep_m and abs(y) < keep_m for x, y in pts)
    fp = osmium.FileProcessor(path).with_locations().with_areas() \
        .with_filter(osmium.filter.KeyFilter("highway", "aeroway", "natural", "waterway", "landuse", "railway"))
    for o in fp:
        t = o.tags
        if o.is_way():
            kind = "road" if t.get("highway") in ROADS else "runway" if t.get("aeroway") == "runway" else \
                   "coast" if t.get("natural") == "coastline" else \
                   "rail" if t.get("railway") in ("rail", "subway", "light_rail") and t.get("tunnel") in (None, "no") else None
            if not kind:
                continue
            try:
                pts = [en(n.lat, n.lon, origin) for n in o.nodes]
            except osmium.InvalidLocationError:
                continue
            if near(pts):
                lines.append({"k": kind, "w": ROADS.get(t.get("highway"), 3), "p": pts})
        elif o.is_area():
            if not (t.get("natural") == "water" or t.get("waterway") == "riverbank" or t.get("landuse") == "reservoir"):
                continue
            for outer in o.outer_rings():
                try:
                    ring = [en(n.lat, n.lon, origin) for n in outer]
                    holes = [[en(n.lat, n.lon, origin) for n in inner] for inner in o.inner_rings(outer)]
                except osmium.InvalidLocationError:
                    continue
                if near(ring):
                    areas.append({"o": ring, "i": holes})
    return {"lines": lines, "areas": areas}


def base_map(m_per_px, w, h, lines, areas, min_area_m2=0, min_width_m=0):
    """The 2bpp base map, centre at pixel (w/2, h/2): water (1) from areas (left out under min_area_m2 or thinner than
    min_width_m on average), then lines in order: [{"p": [[E, N]], "v": 2 (other lines) or 3 (the area's own), "w": px}]."""
    from PIL import Image, ImageDraw
    px = lambda p: (w // 2 + p[0] / m_per_px, h // 2 - p[1] / m_per_px)
    im = Image.new("L", (w, h), 0)
    d = ImageDraw.Draw(im)
    for a in areas:
        o = a["o"]
        if len(o) < 3:
            continue
        area = abs(sum(o[i][0] * o[i - 1][1] - o[i - 1][0] * o[i][1] for i in range(len(o)))) / 2
        if area < min_area_m2:
            continue
        if min_width_m and 2 * area / sum(math.dist(o[i], o[i - 1]) for i in range(len(o))) < min_width_m:
            continue
        d.polygon([px(p) for p in o], fill=1)
        for hole in a["i"]:
            if len(hole) > 2:
                d.polygon([px(p) for p in hole], fill=0)
    for ln in lines:
        d.line([px(p) for p in ln["p"]], fill=ln["v"], width=ln["w"])
    return im


def wide_lines(feat, path):
    """Roads and runways (2), the coast thin, then the approach line dashed (3)."""
    out = [{"p": l["p"], "v": 2, "w": l["w"] if l["k"] != "coast" else 1} for l in feat["lines"] if l["k"] != "rail"]
    if path is not None:
        e, n, hdg = path
        ux, uy = math.sin(math.radians(hdg)), math.cos(math.radians(hdg))
        for s in range(-60000, 60000, 1350):   # dashes: 900 m on, 450 m off (6 px, 3 px)
            out.append({"p": [(e + ux * s, n + uy * s), (e + ux * (s + 900), n + uy * (s + 900))], "v": 3, "w": 2})
    return out


def wide_map(feat, path):
    # ponds and streams are noise at 150 m/px: keep >= 0.45 km2 and >= 90 m mean width
    return base_map(WIDE_M, W, H, wide_lines(feat, path), feat["areas"], min_area_m2=450000, min_width_m=90)


def near_map(feat, tracks):
    # ponds are noise at 25 m/px; other rail lines thin (2), the area's routes bold (3) over them
    lines = [{"p": l["p"], "v": 2, "w": 1} for l in feat["lines"] if l["k"] == "rail"] + \
            [{"p": [p[:2] for p in t], "v": 3, "w": 3} for t in tracks]
    return base_map(NEAR_M, W, H, lines, feat["areas"], min_area_m2=20000)


def pack_rows(im):
    """2bpp rows, 4 px a byte, MSB first."""
    w, h = im.size
    out = bytearray()
    for y in range(h):
        for x in range(0, w, 4):
            v = 0
            for i in range(4):
                v = (v << 2) | im.getpixel((x + i, y))
            out.append(v)
    return bytes(out)


# --- labels ---

def font_path(given=None):
    if given:
        return given
    d = os.path.join(os.path.expanduser("~"), ".cache", "smalltv-kit", "fonts")
    p = os.path.join(d, FONT["name"])
    if not os.path.exists(p):
        os.makedirs(d, exist_ok=True)
        with urllib.request.urlopen(urllib.request.Request(FONT["url"], headers={"user-agent": "smalltv-kit area"}), timeout=60) as r:
            data = r.read()
        if hashlib.sha256(data).hexdigest() != FONT["sha256"]:
            fail("the font download is not the pinned file (sha256)")
        open(p, "wb").write(data)
    if hashlib.sha256(open(p, "rb").read()).hexdigest() != FONT["sha256"]:
        fail("%s is not the pinned font (sha256)" % p)
    return p


def label_font(path):
    from PIL import ImageFont
    return ImageFont.truetype(path, 14) if path else ImageFont.load_default(14)


def label_bitmap(font, text):
    """(width, rows): text drawn 1 bpp in LABEL_H px rows of ceil(w/8) bytes, MSB first, at most LABEL_W wide (cut at
    the last whole character that fits). A character the font lacks (drawn as its empty-glyph box) stops the tool."""
    from PIL import Image, ImageDraw
    def glyph(ch):
        im = Image.new("1", (40, 40), 0)
        ImageDraw.Draw(im).text((4, 20), ch, fill=1, font=font, anchor="lm")
        return im.tobytes()
    tofu = glyph("\U0010FFFD")
    for ch in sorted(set(text) - {" "}):
        if glyph(ch) == tofu:
            fail("the label font has no %r (in %r)" % (ch, text))
    while text and font.getlength(text) > LABEL_W:
        text = text[:-1]
    w = max(1, min(LABEL_W, math.ceil(font.getlength(text))))
    im = Image.new("1", (w, LABEL_H), 0)
    ImageDraw.Draw(im).text((0, LABEL_H // 2), text, fill=1, font=font, anchor="lm")
    stride = (w + 7) // 8
    rows = bytearray()
    for y in range(LABEL_H):
        for bx in range(stride):
            v = 0
            for i in range(8):
                x = bx * 8 + i
                v = v << 1 | (1 if x < w and im.getpixel((x, y)) else 0)
            rows.append(v)
    return w, bytes(rows)


# --- the pack ---

def rgb565(hexcolor):
    r, g, b = int(hexcolor[1:3], 16), int(hexcolor[3:5], 16), int(hexcolor[5:7], 16)
    return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3


def light_of(hexcolor):
    """The light theme's colour of a route: darker by a third, so it reads on the paper map."""
    r, g, b = (int(hexcolor[i:i + 2], 16) * 2 // 3 for i in (1, 3, 5))
    return "#%02X%02X%02X" % (r, g, b)


def pack(area, near, wide, bitmaps):
    """area.pack (features/transit/pack.h). The version v is the crc of the format and everything after the head's v."""
    b, o = area["built"], area["origin"]
    path = (area.get("modes", {}).get("air") or {}).get("path")
    routes = b["routes"]
    stops = [s for r in routes for s in r["stops"]]
    pts = [p for r in routes for p in r.get("track", [])]
    if len(stops) > STOP_MAX or len(pts) > PT_MAX or len(routes) > ROUTE_MAX or len(b["labels"]) > LABEL_MAX:
        fail("too much for the device: %d stops (%d), %d track points (%d), %d routes, %d labels" %
             (len(stops), STOP_MAX, len(pts), PT_MAX, len(routes), len(b["labels"])))
    body = bytearray()
    body += near + wide
    for r in routes:
        body += struct.pack("<BBHH", MODES[r["mode"]], r["label"], rgb565(r["color"]), rgb565(light_of(r["color"])))
    s0 = p0 = 0
    for r in routes:
        body += struct.pack("<BBBB", s0, len(r["stops"]), p0, len(r.get("track", [])))
        s0 += len(r["stops"])
        p0 += len(r.get("track", []))
    p0 = 0
    for ri, r in enumerate(routes):
        for s in r["stops"]:
            body += struct.pack("<HBB", p0 + s["pt"], s["label"], ri)
        p0 += len(r.get("track", []))
    for e, n, m in pts:
        body += struct.pack("<hhH", round(W / 2 + e / NEAR_M), round(H / 2 - n / NEAR_M), min(65535, m))
    body += bytes(x["label"] for x in b["board"])
    body += bytes(w for w, _ in bitmaps)
    for _, rows in bitmaps:
        body += rows
    def head(v):
        flags = (1 if path else 0) | (2 if "air" in area.get("modes", {}) else 0)   # pack.h: a line; aircraft
        return b"STVA" + struct.pack("<BBH", FORMAT, flags, v) + \
            struct.pack("<ii", round(o["lat"] * 1e6), round(o["lon"] * 1e6)) + \
            struct.pack("<iih", *((path["e"], path["n"], path["hdg"]) if path else (0, 0, 0))) + \
            struct.pack("<BBHHB3x", len(routes), len(b["labels"]), len(stops), len(pts), len(b["board"]))
    v = zlib.crc32(bytes([FORMAT]) + head(0)[8:] + body) & 0xFFFF or 1
    out = head(v) + body
    assert len(head(v)) == HEAD_B
    return v, out + struct.pack("<I", zlib.crc32(out))


# --- building an area ---

def build(area, pbf=None, feed=None, near=False, font=None):
    """The area with its built part, the two maps, the label bitmaps. feed: a GTFS zip (bytes or a path)."""
    o = (area["origin"]["lat"], area["origin"]["lon"])
    modes = area.get("modes", {})
    tt = None
    if feed is not None:
        want_routes = {r["gtfs"] for m in modes.values() for r in m.get("routes", []) if r.get("gtfs")}
        want_stops = {s for m in modes.values() for s in m.get("stops", [])}
        if near:
            for name, m in modes.items():
                if name in MODES and not m.get("stops"):
                    want_stops |= set(near_stops(feed, o, m.get("walk_m", 800), name))
        tt = gtfs.index(open(feed, "rb") if isinstance(feed, str) else feed, want_routes, want_stops)
    labels = []
    def lab(text):
        text = str(text).strip()
        for i, x in enumerate(labels):
            if x.casefold() == text.casefold():
                return i
        labels.append(text)
        return len(labels) - 1
    routes, board = [], []
    for mname in ("subway", "rail", "tram"):
        for r in (modes.get(mname) or {}).get("routes", []):
            if r.get("osm"):
                if not pbf:
                    fail("route relation %d needs --pbf" % r["osm"])
                stops, track = osm_route(pbf, r["osm"], o)
                stops = cut(stops, r.get("from"), r.get("to"))
                stops = [(n, n, p) for n, p in stops]
            elif r.get("gtfs"):
                if tt is None:
                    fail("GTFS route %s needs --gtfs" % r["gtfs"])
                stops, track = gtfs_route(tt, r["gtfs"], o)
            else:
                fail("a %s route needs osm or gtfs" % mname)
            st, tr = line_route(stops, track)
            name = r.get("name") or (tt.routes.get(r.get("gtfs"), {}).get("short") if tt else "") or mname
            color = r.get("color") or ("#" + tt.routes[r["gtfs"]]["color"] if tt and tt.routes.get(r.get("gtfs"), {}).get("color") else COLORS[mname])
            out = {"mode": mname, "label": lab(name), "color": color.upper(),
                   "stops": [{"id": s["id"], "label": lab(s["name"]), "m": s["m"], "pt": s["pt"], "e": s["e"], "n": s["n"]} for s in st],
                   "track": tr}
            if r.get("gtfs"):
                out["gtfs"] = r["gtfs"]
            if r.get("provider"):
                out["provider"] = r["provider"]
            routes.append(out)
    for mname, m in modes.items():
        if mname == "air":
            continue
        ids = list(m.get("stops", []))
        if not ids and near and feed is not None:
            ids = near_stops(feed, o, m.get("walk_m", 800), mname)
        elif not ids and near:   # no GTFS feed: the stations of the mode's own routes (the source names them, as the relay's rows do)
            ids = near_stations([r for r in routes if r["mode"] == mname], m.get("walk_m", 800))
        for sid in ids:
            if len(board) >= BOARD_MAX:
                fail("the board takes %d stops" % BOARD_MAX)
            name = (m.get("names") or {}).get(sid) or ((tt.stops.get(sid) or {}).get("name", sid) if tt else sid)
            board.append({"id": sid, "label": lab(name), "mode": mname})
        for r in m.get("routes", []):   # region sources' routes on the board (kr-bus)
            if r.get("provider") and not r.get("osm") and not r.get("gtfs"):
                routes.append({"mode": mname, "label": lab(r.get("name", "")), "color": (r.get("color") or COLORS.get(mname, "#888888")).upper(),
                               "provider": r["provider"], "stops": []})
    if tt is not None:   # routes calling at the board's stops, their headsigns
        have = {r.get("gtfs") for r in routes}
        ids = {x["id"] for x in board}
        for tid, t in sorted(tt.trips.items()):
            if any(c[1] in ids for c in t["calls"]):
                if t["route"] not in have and len(routes) < ROUTE_MAX:
                    info = tt.routes.get(t["route"], {})
                    mode = model.mode_of_route_type(info.get("type", 3)) or "bus"
                    routes.append({"mode": mode, "gtfs": t["route"], "label": lab(info.get("short") or info.get("long") or t["route"]),
                                   "color": ("#" + info["color"] if info.get("color") else COLORS[mode]).upper(), "stops": []})
                    have.add(t["route"])
        for tid, t in sorted(tt.trips.items()):
            if len(labels) < LABEL_MAX and (t["route"] in have):
                lab(tt.headsign(tid))
    merge_stations(routes, lambda sid: (tt.stops.get(sid) or {}).get("parent", "") if tt else "")
    labels = labels[:LABEL_MAX]   # names past the cap travel as short text (the relay falls back)
    built = {"v": 0, "routes": routes, "board": board, "labels": labels}
    area = dict(area, built=built)
    feat = osm_lines(pbf, o, 35000) if pbf else {"lines": [], "areas": []}
    path = (modes.get("air") or {}).get("path")
    nm = pack_rows(near_map(feat, [r["track"] for r in routes if r.get("track")]))
    wm = pack_rows(wide_map(feat, (path["e"], path["n"], path["hdg"]) if path else None))
    f = label_font(font_path(font) if font != "default" else None)
    bitmaps = [label_bitmap(f, t) for t in labels]
    v, blob = pack(area, nm, wm, bitmaps)
    built["v"] = v
    return area, blob, (nm, wm)


def near_stations(routes, walk_m):
    """Ids of the stations on built routes within walk_m (at most 1,500 m) of the origin, nearest first, at most BOARD_MAX."""
    best = {}
    for r in routes:
        for x in r["stops"]:
            d = math.hypot(x["e"], x["n"])
            if d <= min(walk_m, 1500) and d < best.get(x["id"], 1e9):
                best[x["id"]] = d
    return [sid for sid, _ in sorted(best.items(), key=lambda kv: (kv[1], kv[0]))[:BOARD_MAX]]


def near_stops(feed, origin, walk_m, mode):
    """GTFS stop_ids within walk_m (at most 1,500 m) of the origin, nearest first, at most BOARD_MAX."""
    walk_m = min(walk_m, 1500)
    _, stops = gtfs.routes_and_stops(open(feed, "rb").read() if isinstance(feed, str) else feed)
    got = []
    for sid, s in stops.items():
        try:
            e, n = en(float(s["stop_lat"]), float(s["stop_lon"]), origin)
        except (KeyError, ValueError):
            continue
        d = math.hypot(e, n)
        if d <= walk_m and s.get("location_type", "0") in ("", "0"):
            got.append((d, sid))
    return [sid for _, sid in sorted(got)[:BOARD_MAX]]


def refuse_tracked(outdir):
    """git check-ignore exits 1 for a path it would track (0 ignored, 128 not in a work tree)."""
    d = os.path.abspath(outdir)
    probe = os.path.join(d, "area.pack")
    r = subprocess.run(["git", "-C", d if os.path.isdir(d) else os.path.dirname(d), "check-ignore", "-q", probe],
                       capture_output=True)
    if r.returncode == 1:
        fail("OUTDIR is inside a git work tree and not ignored; use a gitignored or scratch directory")


def preview(rows, path):
    from PIL import Image
    im = Image.new("P", (W, H))
    im.putpalette([c for p in PAL for c in p])
    im.putdata([(rows[(y * W + x) // 4] >> (6 - 2 * (x % 4))) & 3 for y in range(H) for x in range(W)])
    im.convert("RGB").save(path)


def upload(host, blob):
    b = "----smalltvareapack"
    body = ("--%s\r\nContent-Disposition: form-data; name=\"pack\"; filename=\"area.pack\"\r\n"
            "Content-Type: application/octet-stream\r\n\r\n" % b).encode() + blob + ("\r\n--%s--\r\n" % b).encode()
    req = urllib.request.Request("http://%s/api/area-pack" % host, data=body, method="POST",
                                 headers={"X-SmallTV": "1", "Content-Type": "multipart/form-data; boundary=" + b})
    with urllib.request.urlopen(req, timeout=30) as r:
        print("upload: %d %s" % (r.status, r.read().decode(errors="replace")))


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("area")
    ap.add_argument("outdir")
    ap.add_argument("--pbf")
    ap.add_argument("--gtfs")
    ap.add_argument("--near", action="store_true")
    ap.add_argument("--font")
    ap.add_argument("--upload")
    a = ap.parse_args(argv)
    area = json.load(open(a.area, encoding="utf-8"))
    area.pop("built", None)
    for sid, s in (area.get("sources") or {}).items():
        if s.get("reveals") == "stop" or s.get("type") == "kr-bus-stop":
            print("area: source %s is asked about the chosen stops: they leave the home network" % sid)
    refuse_tracked(a.outdir)
    os.makedirs(a.outdir, exist_ok=True)
    area, blob, (nm, wm) = build(area, a.pbf, a.gtfs, a.near, a.font)
    out = os.path.join(a.outdir, "area.json")
    with open(out, "w", encoding="utf-8") as f:
        json.dump(area, f, ensure_ascii=False, indent=1)
    os.chmod(out, 0o600)
    open(os.path.join(a.outdir, "area.pack"), "wb").write(blob)
    preview(nm, os.path.join(a.outdir, "near.png"))
    preview(wm, os.path.join(a.outdir, "wide.png"))
    b = area["built"]
    print("area: v %d, %d routes, %d stops, %d board stops, %d labels, area.pack %d B" % (
        b["v"], len(b["routes"]), sum(len(r["stops"]) for r in b["routes"]), len(b["board"]), len(b["labels"]), len(blob)))
    if a.upload:
        upload(a.upload, blob)


if __name__ == "__main__":
    main(sys.argv[1:])
