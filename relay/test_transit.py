"""GET /t on made-up data (docs/adr/0010-one-model-clean-architecture.md 3, step 5): a GTFS feed the test writes as CSV
and zips, GTFS-realtime the test encodes with its own small protobuf writer, a receiver file, the area
contract/fixtures/area/line.json. The bundles are compared with the golden ones in contract/fixtures/bundle/, every
bundle keeps the contract's invariants, and an hour of polls on a fake clock makes the calls the ADR's table allows.
  cd relay && python3 -m unittest test_transit.py      UPDATE_GOLDEN=1 rewrites the goldens"""
import calendar, importlib.util, io, json, os, shutil, struct, sys, tempfile, unittest, zipfile
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
GOLD = os.path.join(ROOT, "contract", "fixtures", "bundle")
sys.path.insert(0, HERE)
import relay  # noqa: E402
from providers import gtfs, gtfs_rt  # noqa: E402

spec = importlib.util.spec_from_file_location("tools_contract", os.path.join(ROOT, "tools", "contract.py"))
schema_tool = importlib.util.module_from_spec(spec)
spec.loader.exec_module(schema_tool)
SCHEMA = json.load(open(os.path.join(ROOT, "contract", "bundle.schema.json"), encoding="utf-8"))
TOKEN = "test-token-1"
# Monday 2026-12-07 08:03:20 UTC: inside the made-up timetable.
NOW = calendar.timegm((2026, 12, 7, 8, 3, 20))


def hms(s):
    return "%02d:%02d:%02d" % (s // 3600, s // 60 % 60, s % 60)


def feed_zip():
    """A made-up GTFS feed: subway R1 S1..S5 (north to south) every 10 min both ways 07:00-09:00, 120 s a stop and
    30 s standing; bus B7 at S9 every 15 min; a holiday the weekday service skips."""
    f = {
        "agency.txt": "agency_id,agency_name,agency_url,agency_timezone\nA,Made Up Transit,http://example.invalid,UTC\n",
        "routes.txt": "route_id,route_short_name,route_long_name,route_type,route_color\nR1,R1,Line R1,1,0052A4\nB7,B7,Bus 7,3,33A02C\n",
        "stops.txt": "stop_id,stop_name,stop_lat,stop_lon\n" + "".join(
            "S%d,%s,%.3f,20.000\n" % (i + 1, n, 10.02 - 0.01 * i) for i, n in enumerate(["Alpha", "Bravo", "Charlie", "Delta", "Echo"]))
            + "S9,Harbour,10.001,20.001\nS10,Quay,10.050,20.050\n",
        "calendar.txt": "service_id,monday,tuesday,wednesday,thursday,friday,saturday,sunday,start_date,end_date\n"
                        "WK,1,1,1,1,1,0,0,20260101,20271231\n",
        "calendar_dates.txt": "service_id,date,exception_type\nWK,20261225,2\n",
    }
    trips, times = ["route_id,service_id,trip_id,trip_headsign,direction_id"], ["trip_id,arrival_time,departure_time,stop_id,stop_sequence"]
    for k in range(13):
        t0 = 7 * 3600 + k * 600
        for d, (name, order) in enumerate((("South End", [1, 2, 3, 4, 5]), ("North End", [5, 4, 3, 2, 1]))):
            tid = "R1-%d-%02d" % (d, k)
            trips.append("R1,WK,%s,%s,%d" % (tid, name, d))
            for seq, st in enumerate(order):
                a = t0 + seq * 150
                times.append("%s,%s,%s,S%d,%d" % (tid, hms(a), hms(a + 30), st, seq + 1))
    for k in range(9):
        tid = "B7-%02d" % k
        t0 = 7 * 3600 + k * 900
        trips.append("B7,WK,%s,,0" % tid)
        times += ["%s,%s,%s,S9,1" % (tid, hms(t0), hms(t0)), "%s,%s,%s,S10,2" % (tid, hms(t0 + 600), hms(t0 + 600))]
    f["trips.txt"] = "\n".join(trips) + "\n"
    f["stop_times.txt"] = "\n".join(times) + "\n"
    b = io.BytesIO()
    with zipfile.ZipFile(b, "w") as z:
        for n, text in f.items():
            z.writestr(n, ("﻿" if n == "stops.txt" else "") + text)   # a BOM, as some agencies write
    return b.getvalue()


# --- a protobuf writer, just enough for a GTFS-realtime FeedMessage ---

def vint(v):
    v &= (1 << 64) - 1
    out = b""
    while True:
        out += bytes([(v & 0x7F) | (0x80 if v > 0x7F else 0)])
        v >>= 7
        if not v:
            return out


def fld(n, v):
    if isinstance(v, float):
        return vint(n << 3 | 5) + struct.pack("<f", v)
    if isinstance(v, int):
        return vint(n << 3) + vint(v)
    v = v.encode() if isinstance(v, str) else v
    return vint(n << 3 | 2) + vint(len(v)) + v


def feed(entities, ts=NOW):
    return fld(1, fld(1, "2.0") + fld(3, ts)) + b"".join(fld(2, fld(1, "e%d" % i) + e) for i, e in enumerate(entities))


def trip(tid, route="R1", cancel=False):
    return fld(1, fld(1, tid) + fld(5, route) + (fld(4, 3) if cancel else b""))


def update(tid, stops=(), delay=None, cancel=False, route="R1"):
    """stops: (sequence, stop_id, delay)."""
    body = trip(tid, route, cancel) + b"".join(fld(2, fld(1, q) + fld(4, s) + fld(2, fld(1, d))) for q, s, d in stops)
    return fld(3, body + (fld(5, delay) if delay is not None else b""))


def position(tid, lat, lon, label="T1"):
    return fld(4, trip(tid) + fld(2, fld(1, lat) + fld(2, lon)) + fld(5, NOW - 5) + fld(8, fld(1, "v1") + fld(2, label)))


# 08:10 southbound 90 s late from S2 on, 08:10 northbound cancelled, the 08:15 bus a minute early, 08:20 southbound 45 s
# late as a whole; the 08:00 southbound reported between Bravo and Charlie.
TRIPS = feed([update("R1-0-07", [(2, "S2", 90)]), update("R1-1-07", cancel=True), update("B7-05", [(1, "S9", -60)], route="B7"),
              update("R1-0-08", delay=45)])
VEHICLES = feed([position("R1-0-06", 10.004, 20.0003)])


class Transit(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.dir)
        open(os.path.join(self.dir, "feed.zip"), "wb").write(feed_zip())
        shutil.copy(os.path.join(ROOT, "contract/fixtures/providers/readsb-file/aircraft.json"), self.dir)
        area = json.load(open(os.path.join(ROOT, "contract/fixtures/area/line.json"), encoding="utf-8"))
        area["sources"]["rx"]["path"] = os.path.join(self.dir, "aircraft.json")
        json.dump(area, open(os.path.join(self.dir, "area.json"), "w"))
        self.now = [float(NOW)]
        self.calls = []
        self.answers = {"http://rt.example.invalid/trips": TRIPS, "http://rt.example.invalid/vehicles": VEHICLES}
        self.r = relay.Relay(self.dir, env={"RELAY_TOKEN": TOKEN, "RELAY_AREA": "area.json"}, clock=lambda: self.now[0])
        def fetch(url, headers=None, timeout=10, cap=0):
            self.calls.append((self.now[0], url))
            return (200, self.answers[url], {}) if url in self.answers else (404, b"", {})
        self.r.fetch_bytes = fetch

    def get(self, view, v=None):
        v = self.r.transit.built["v"] if v is None else v
        return self.r.handle("/t", "k=%s&v=%d&view=%s" % (TOKEN, v, view))

    def golden(self, name, body):
        path = os.path.join(GOLD, name)
        if os.environ.get("UPDATE_GOLDEN"):
            open(path, "w").write(body + "\n")
        self.assertEqual(body, open(path).read().strip(), name)

    def invariants(self, body):
        doc = json.loads(body)
        self.assertEqual(schema_tool.errors(doc, SCHEMA), [])
        self.assertLessEqual(len(body.encode()), SCHEMA["x-device"]["bodyMax"])
        built = self.r.transit.built
        for r in doc.get("veh", []) + doc.get("dep", []):
            self.assertLess(r[0], len(built["routes"]))
            self.assertTrue(isinstance(r[1], int) and r[1] < len(built["labels"]) or isinstance(r[1], str))
        for r in doc.get("veh", []):
            n = len(built["routes"][r[0]]["stops"])
            self.assertTrue(r[2] < n and r[3] < n)
        dist = [abs(built["routes"][r[0]]["stops"][r[2]]["n"]) for r in doc.get("veh", []) if r[2] == r[3]]
        air = [x[0] ** 2 + x[1] ** 2 for x in doc.get("air", [])]
        self.assertEqual(air, sorted(air))   # nearest first
        due = [x[3] + x[4] for x in doc.get("dep", [])]
        self.assertEqual(due, sorted(due))   # soonest first
        self.assertTrue(all(x[3] + x[4] >= 0 and x[3] + x[4] <= 30 * 60 for x in doc.get("dep", [])))   # the horizon
        del dist
        return doc

    def ask(self, view, r=None):
        """A device's poll, the scheduler's turn, the next poll: what a device sees once its sources answered."""
        r = r or self.r
        q = "k=%s&v=%d&view=%s" % (TOKEN, r.transit.built["v"], view)
        r.handle("/t", q)
        r.transit.tick(self.now[0])
        return r.handle("/t", q)

    def test_board_golden(self):
        code, _, body = self.ask("board")
        self.assertEqual(code, 200)
        doc = self.invariants(body)
        self.golden("gtfs-board.json", body)
        heads = {(r[0], r[2]) for r in doc["dep"]}
        self.assertIn((1, 1), heads)   # the bus at Harbour
        self.assertTrue(any(r[5] & 4 for r in doc["dep"]))   # the cancelled northbound trip still shows, marked

    def test_rows_are_true_at_now_minus_age(self):
        # The trip updates came 50 s ago; the 08:00 southbound leaves Charlie at 08:05:30, really 80 s from now. The
        # device counts due + delay - age (- the time since it came): 80.
        self.get("board")
        self.r.transit.tick(self.now[0])
        self.now[0] += 50
        doc = json.loads(self.get("board")[2])
        self.assertEqual(doc["age"], 50)
        row = next(r for r in doc["dep"] if r[0] == 0 and r[2] == 0)
        self.assertEqual(row[3] + row[4] - doc["age"], 80)
        # a vehicle: the device moves it on from now - age, and it reaches its stop when the timetable says
        self.get("map")
        self.r.transit.tick(self.now[0])
        self.now[0] += 20
        doc = json.loads(self.get("map")[2])
        v = next(x for x in doc["veh"] if x[6] == 2)   # the 08:00 northbound by the timetable: Delta -> Charlie at 08:05:00
        self.assertEqual(v[5] - doc["age"], 300 - (self.now[0] - NOW) - 200)

    def test_after_a_quiet_spell_no_departed_rows(self):
        # Nobody asked for 33 min, so the scheduler called nothing: the trip updates are older than a bundle's age can
        # say. The first answer leaves them out and counts from now: no row has left already.
        self.get("board")
        self.r.transit.tick(self.now[0])
        self.now[0] += 2000
        doc = json.loads(self.get("board")[2])
        self.assertLessEqual(doc["age"], 900)
        self.assertTrue(doc["dep"])
        self.assertTrue(all(r[3] + r[4] - doc["age"] >= 0 for r in doc["dep"]), doc["dep"])
        self.assertTrue(all(not r[5] & 1 for r in doc["dep"]))   # no stale real-time flag either

    def test_map_golden(self):
        code, _, body = self.ask("map")
        self.assertEqual(code, 200)
        doc = self.invariants(body)
        self.golden("gtfs-map.json", body)
        self.assertEqual([a[5] for a in doc["air"]], ["TST101"])   # the receiver's, in the air and under the cap
        self.assertTrue(any(r[6] == 1 for r in doc["veh"]))   # the reported one is real time

    def test_version_and_view(self):
        self.assertEqual(self.get("map", v=1)[0], 409)
        self.assertEqual(json.loads(self.get("map", v=1)[2]), {"err": "ver", "v": self.r.transit.built["v"]})
        self.assertEqual(self.get("nope")[0], 400)
        self.assertEqual(self.r.handle("/t", "k=wrong&v=1&view=map")[0], 403)

    def test_air_view_has_only_aircraft(self):
        doc = self.invariants(self.ask("air")[2])
        self.assertEqual(set(doc) - {"v", "age", "next", "src"}, {"air"})

    def test_calls_an_hour(self):
        # One device on the map, polling when next says; then one on the board only; then nobody. Per hour: GTFS-rt
        # trips <= 60, vehicles <= 120; nothing real-time while nobody asks.
        t_end = NOW + 3600
        while self.now[0] < t_end:
            self.r.transit.tick(self.now[0])
            doc = json.loads(self.get("map")[2])
            self.assertTrue(10 <= doc["next"] <= 300)
            nxt = self.now[0] + doc["next"]
            while self.now[0] < nxt:
                self.now[0] += 1
                self.r.transit.tick(self.now[0])
        count = lambda part: sum(1 for t, u in self.calls if u.endswith(part) and NOW <= t < t_end)
        self.assertLessEqual(count("/trips"), 60)
        self.assertLessEqual(count("/vehicles"), 120)
        self.assertGreater(count("/vehicles"), 30)
        last_map = self.now[0]
        for _ in range(900):   # the board asks every minute: trips go on, vehicles stop 10 min after the map's last poll
            self.now[0] += 1
            if self.now[0] % 60 == 0:
                self.get("board")
            self.r.transit.tick(self.now[0])
        self.assertFalse([u for t, u in self.calls if u.endswith("/vehicles") and t > last_map + 600])
        self.assertTrue([u for t, u in self.calls if u.endswith("/trips") and t > last_map + 600])
        last = max(self.r.transit.polls.values())
        for _ in range(3600):
            self.now[0] += 1
            self.r.transit.tick(self.now[0])
        self.assertFalse([u for t, u in self.calls if t > last + 600])   # nobody asks: no call after 10 min

    def test_gtfs_static_conditional_once_a_day(self):
        area = json.load(open(os.path.join(self.dir, "area.json")))
        area["sources"]["feed"] = {"type": "gtfs", "url": "http://static.example.invalid/feed.zip"}
        json.dump(area, open(os.path.join(self.dir, "area.json"), "w"))
        r = relay.Relay(self.dir, env={"RELAY_TOKEN": TOKEN, "RELAY_AREA": "area.json"}, clock=lambda: self.now[0])
        seen = []
        def fetch(url, headers, timeout, path, cap):
            seen.append(dict(headers or {}))
            if headers and headers.get("if-none-match") == '"a1"':
                return 304, {}
            open(path, "wb").write(feed_zip())
            return 200, {"etag": '"a1"'}
        r.fetch_file = fetch
        for _ in range(3):
            r.transit.tick(self.now[0])
            self.now[0] += 3600
        self.assertEqual(len(seen), 1)
        self.now[0] += 86400
        r.transit.tick(self.now[0])
        self.assertEqual(seen[-1].get("if-none-match"), '"a1"')
        self.assertIsNotNone(r.transit.tt)
        # a restart keeps the validators: the first call is conditional
        r2 = relay.Relay(self.dir, env={"RELAY_TOKEN": TOKEN, "RELAY_AREA": "area.json"}, clock=lambda: self.now[0])
        r2.fetch_file = fetch
        r2.transit.tick(self.now[0])
        self.assertEqual(seen[-1].get("if-none-match"), '"a1"')
        self.assertIsNotNone(r2.transit.tt)

    def test_validators_without_their_zip_are_dropped(self):
        area = json.load(open(os.path.join(self.dir, "area.json")))
        area["sources"]["feed"] = {"type": "gtfs", "url": "http://static.example.invalid/feed.zip"}
        json.dump(area, open(os.path.join(self.dir, "area.json"), "w"))
        meta = os.path.join(self.dir, "gtfs-feed.zip.meta")
        json.dump(['"a1"', None], open(meta, "w"))   # the zip itself is gone
        r = relay.Relay(self.dir, env={"RELAY_TOKEN": TOKEN, "RELAY_AREA": "area.json"}, clock=lambda: self.now[0])
        seen = []
        def fetch(url, headers, timeout, path, cap):
            seen.append(dict(headers or {}))
            if headers and headers.get("if-none-match"):
                return 304, {}
            open(path, "wb").write(feed_zip())
            return 200, {"etag": '"a2"'}
        r.fetch_file = fetch
        r.transit.tick(self.now[0])
        self.assertNotIn("if-none-match", seen[0])   # asked in full
        self.assertIsNotNone(r.transit.tt)
        self.assertEqual(json.load(open(meta)), ['"a2"', None])

    def test_a_bad_kept_zip_does_not_stop_the_relay(self):
        open(os.path.join(self.dir, "feed.zip"), "wb").write(b"not a zip")
        with mock.patch("sys.stderr", io.StringIO()) as err:
            r = relay.Relay(self.dir, env={"RELAY_TOKEN": TOKEN, "RELAY_AREA": "area.json"}, clock=lambda: self.now[0])
        self.assertIsNone(r.transit.tt)
        self.assertIn("feed gtfs BadZipFile", err.getvalue())
        self.assertEqual(r.handle("/t", "k=%s&v=%d&view=board" % (TOKEN, r.transit.built["v"]))[0], 200)

    def test_the_longest_rows_fit(self):
        import contract, model
        veh = [model.Vehicle(0, "ABCDEFGH", i % 5, (i + 1) % 5, 128, 60000, 1) for i in range(24)]
        air = [model.Aircraft(i * 1000, -i * 1000, 5000, 200, 90, "ABCDEFGH", "RKPC-RKSS") for i in range(8)]
        dep = [model.Departure(1, "ABCDEFGH", 3, 3000 + i, -100, 5) for i in range(24)]
        body = contract.bundle(65535, 900, 300, "GTFS-RT ADS-B", veh, air, dep)
        doc = json.loads(body)
        self.assertLessEqual(len(body), 2048)
        self.assertEqual(schema_tool.errors(doc, SCHEMA), [])
        self.assertEqual(len(doc["dep"]) + len(doc["veh"]) + len(doc["air"]), 56)   # every row at its widest: no cut
        # Over the limit the farthest aircraft go first (the map is for the lines), then the longest list's last rows.
        full = len(contract.bundle(65535, 900, 300, "", veh, air, []))
        try:
            contract.BUNDLE_MAX = full - 100
            doc = json.loads(contract.bundle(65535, 900, 300, "", veh, air, []))
            self.assertEqual(len(doc["veh"]), 24)
            self.assertEqual([a[0] for a in doc["air"]], [i * 1000 for i in range(len(doc["air"]))])   # the nearest
            self.assertLess(len(doc["air"]), 8)
            contract.BUNDLE_MAX = 1000
            doc = json.loads(contract.bundle(65535, 900, 300, "", veh, air, dep))
        finally:
            contract.BUNDLE_MAX = 2048
        self.assertNotIn("air", doc)
        self.assertEqual(doc["dep"][0], [1, "ABCDEFGH", 3, 3000, -100, 5])   # the soonest and nearest stay
        self.assertEqual(doc["veh"][0][2:4], [0, 1])

    def air_relay(self, sources, answer, env=None, plugins=None):
        area = json.load(open(os.path.join(self.dir, "area.json")))
        area["origin"] = {"lat": 10.004, "lon": 20.0049}
        area["sources"].update(sources)
        area["modes"]["air"]["sources"] = list(sources)
        json.dump(area, open(os.path.join(self.dir, "area.json"), "w"))
        r = relay.Relay(self.dir, env={"RELAY_TOKEN": TOKEN, "RELAY_AREA": "area.json", **(env or {})}, clock=lambda: self.now[0])
        if plugins:
            r.plugins = plugins
        def fetch(url, headers=None, timeout=10, cap=0):
            self.calls.append((url, dict(headers or {})))
            return answer(url, headers or {})
        r.fetch_bytes = fetch
        return r

    def test_aggregators_in_order_key_then_keyless_then_the_next(self):
        ac = json.dumps({"ac": [{"flight": "NET1", "lat": 10.02, "lon": 20.0, "alt_baro": 3000, "gs": 150, "track": 90}]}).encode()
        def answer(url, h):
            if "hexdb" in url:
                return 200, b"RKPC-RKSS", {}
            if "adsb.lol" in url:
                return (401, b"", {}) if h.get("x-api-key") else (429, b"", {})
            return 200, ac, {}
        r = self.air_relay({"lol": {"type": "readsb", "upstream": "adsb.lol", "headers": {"x-api-key": "${ADSBLOL_KEY}"}},
                            "fi": {"type": "readsb", "upstream": "adsb.fi"}}, answer, {"ADSBLOL_KEY": "bad"})
        self.calls.clear()
        doc = json.loads(self.ask("air", r)[2])
        self.assertEqual(doc["air"][0][5:], ["NET1", "RKPC-RKSS"])
        urls = [u for u, _ in self.calls]
        self.assertEqual(urls[:3], ["https://api.adsb.lol/v2/point/10.0/20.0/11", "https://api.adsb.lol/v2/point/10.0/20.0/11",
                                    "https://opendata.adsb.fi/api/v3/lat/10.0/lon/20.0/dist/11"])   # 0.01 deg, never the origin
        self.assertEqual([h.get("x-api-key") for _, h in self.calls[:2]], ["bad", None])
        self.assertTrue(all("callsign=NET1" in u for u in urls[3:]))   # hexdb: the callsign only
        n = len(self.calls)
        self.now[0] += 30
        self.ask("air", r)
        self.assertEqual(len(self.calls), n)   # cached for the source's every (60 s), the route too
        r2 = self.air_relay({"lol": {"type": "readsb", "upstream": "adsb.lol"}}, answer, {"UPSTREAM_PER_HOUR": "1"})
        for _ in range(3):
            self.now[0] += 61
            self.ask("air", r2)
        self.assertEqual(len([u for u, _ in self.calls[n:] if "adsb" in u]), 1)   # the hourly cap

    def test_receiver_covering_the_radius_keeps_the_aggregators_quiet(self):
        def answer(url, h):
            return 500, b"", {}
        r = self.air_relay({"rx": {"type": "readsb-file", "path": os.path.join(self.dir, "aircraft.json"), "radius_km": 30},
                            "lol": {"type": "readsb", "upstream": "adsb.lol"}}, answer)
        self.calls.clear()
        doc = json.loads(self.ask("air", r)[2])
        self.assertEqual([a[5] for a in doc["air"]], ["TST101"])
        self.assertFalse([u for u, _ in self.calls if "adsb" in u])

    def test_plugin_air_source(self):
        import model
        class Mine:
            @staticmethod
            def source(cfg, env, place):
                return [model.Fix(place[0] + 0.01, place[1], 2000, 150, 180, "PLG1"),
                        {"flight": "PLG2", "lat": place[0], "lon": place[1] + 0.01, "alt_baro": 2500}]
        r = self.air_relay({"mine": {"type": "plugin", "plugin": "mine"}}, lambda u, h: (404, b"", {}), plugins={"mine": Mine})
        doc = json.loads(self.ask("air", r)[2])
        self.assertEqual(sorted(a[5] for a in doc["air"]), ["PLG1", "PLG2"])

    def test_index_memory_stays_with_the_area(self):
        # A made-up feed of 4,000 trips of other routes, 30 calls each (120,000 stop_times rows, about 5 MB of CSV):
        # reading it as a stream keeps only the area's trips, so the peak stays far under the feed's size.
        import tracemalloc
        path = os.path.join(self.dir, "big.zip")
        with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
            base = zipfile.ZipFile(io.BytesIO(feed_zip()))
            for n in base.namelist():
                if n not in ("trips.txt", "stop_times.txt"):
                    z.writestr(n, base.read(n))
            with z.open("trips.txt", "w") as f:
                f.write(base.read("trips.txt"))
                for k in range(4000):
                    f.write(("X%d,WK,X-%d,Far,0\n" % (k % 50, k)).encode())
            with z.open("stop_times.txt", "w") as f:
                f.write(base.read("stop_times.txt"))
                for k in range(4000):
                    for q in range(30):
                        f.write(("X-%d,07:%02d:00,07:%02d:30,F%d,%d\n" % (k, q, q, q, q + 1)).encode())
        tracemalloc.start()
        tt = gtfs.index(open(path, "rb"), {"R1"}, {"S9"})
        peak = tracemalloc.get_traced_memory()[1]
        tracemalloc.stop()
        self.assertEqual({t["route"] for t in tt.trips.values()}, {"R1", "B7"})
        self.assertLess(peak, 1_500_000, peak)

    def test_answers_while_the_scheduler_calls_out(self):
        # The device's answers and the scheduler run at once: an answer never waits on an upstream call, and nothing
        # it reads changes under it (the lock; calls upstream let it go).
        import threading, time
        slow = threading.Event()
        def fetch(url, headers=None, timeout=10, cap=0):
            slow.set()
            time.sleep(0.02)
            return (200, self.answers[url], {}) if url in self.answers else (404, b"", {})
        self.r.fetch_bytes = fetch
        self.r.transit.area["limit"] = 600
        errors, codes, stop = [], [], threading.Event()
        def ticker():
            try:
                while not stop.is_set():
                    self.r.transit.due.clear()   # every source due again: calls all the time
                    self.r.transit.tick(self.now[0])
            except Exception as e:   # noqa: BLE001
                errors.append(e)
        self.get("map")
        t = threading.Thread(target=ticker)
        t.start()
        slow.wait(2)
        t0 = time.monotonic()
        for i in range(200):
            codes.append(self.get(("map", "board", "air")[i % 3])[0])
        took = time.monotonic() - t0
        stop.set()
        t.join()
        self.assertEqual(errors, [])
        self.assertEqual(set(codes), {200})
        self.assertLess(took, 3)

    def test_protobuf_reader(self):
        ts, delays, pos = gtfs_rt.parse(TRIPS + b"")[0], gtfs_rt.parse(TRIPS)[1], gtfs_rt.parse(VEHICLES)[2]
        self.assertEqual(ts, NOW)
        self.assertEqual([(d.trip_id, d.stop_id, d.delay, d.cancelled) for d in delays],
                         [("R1-0-07", "S2", 90, False), ("R1-1-07", "", None, True), ("B7-05", "S9", -60, False),
                          ("R1-0-08", "", 45, False)])
        self.assertAlmostEqual(pos[0].lat, 10.004, places=4)
        self.assertEqual(pos[0].label, "T1")
        for bad in (b"\x0a\xff", b"\x0b", b"\x12\x05ab"):
            self.assertIsNone(gtfs_rt.parse(bad), bad)

    def test_gtfs_index_keeps_only_the_area(self):
        tt = gtfs.index(feed_zip(), {"R1"}, {"S9"})
        self.assertEqual({t["route"] for t in tt.trips.values()}, {"R1", "B7"})
        self.assertEqual(set(tt.stops), {"S1", "S2", "S3", "S4", "S5", "S9", "S10"})
        self.assertTrue(tt.active("WK", "20261207", 0))
        self.assertFalse(tt.active("WK", "20261225", 4))   # the holiday
        self.assertFalse(tt.active("WK", "20261212", 5))   # Saturday
        self.assertEqual(tt.headsign("B7-00"), "Quay")   # no headsign: the last stop's name


if __name__ == "__main__":
    unittest.main()
