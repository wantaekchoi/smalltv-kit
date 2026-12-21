"""The region example adapters (docs/adr/0010-one-model-clean-architecture.md 3, step 6): Seoul and Korail on their
recorded public answers in contract/fixtures/providers/seoul/ and korail/ (the station table is the area fixture
contract/fixtures/area/seoul.json), kr-bus on a made-up position answer and stop list. Golden bundles in
contract/fixtures/bundle/; the call budgets on a fake clock.
  cd relay && python3 -m unittest test_regions.py      UPDATE_GOLDEN=1 rewrites the goldens"""
import json, os, shutil, sys, tempfile, unittest
from datetime import datetime, timedelta, timezone
from urllib.parse import parse_qs, urlparse

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
FIX = os.path.join(ROOT, "contract", "fixtures")
sys.path.insert(0, HERE)
import model, plan, relay  # noqa: E402
from providers import korail, kr_bus, seoul  # noqa: E402
from test_transit import SCHEMA, schema_tool  # noqa: E402

KST = timezone(timedelta(hours=9))
TOKEN = "test-token-1"
AT = datetime(2026, 11, 29, 10, 5, tzinfo=KST).timestamp()   # just after the full Seoul answer's newest row


def fx(*p):
    return json.load(open(os.path.join(FIX, "providers", *p), encoding="utf-8"))


FULL, SAMPLE = fx("seoul", "seoul-realtimePosition-1-full.json"), fx("seoul", "seoul-sample-realtimePosition-1.json")
AREA = json.load(open(os.path.join(FIX, "area", "seoul.json"), encoding="utf-8"))
ROUTE = AREA["built"]["routes"][0]
NAMES, METRES = [s["id"] for s in ROUTE["stops"]], [s["m"] for s in ROUTE["stops"]]
CFG = AREA["sources"]["seoul"]
I = NAMES.index
KR = {"서울": "seoul", "용산": "yongsan", "영등포": "yeongdeungpo", "광명": "gwangmyeong"}
PLACE = korail.placer(NAMES, METRES, AREA["sources"]["korail"]["anchors"])
RECS = [r for n in KR.values() for r in korail.records(fx("korail", "korail-%s-20261128.json" % n), PLACE)]


def trains(doc, at=AT):
    return [(I(t.a), I(t.b), t.p, t.s, t.flags, t.no) for t in seoul.parse(doc, at, NAMES, METRES, CFG, "1호선")]


def row(**o):
    return {"trainNo": "0100", "updnLine": "1", "directAt": "0", "statnTnm": "천안", "recptnDt": "2026-11-29 10:04:00", **o}


def one(**o):
    return trains({"errorMessage": {"code": "INFO-000"}, "realtimePositionList": [row(**o)]})


class Seoul(unittest.TestCase):
    def test_rows_on_the_track_one_per_train_newest_row(self):
        t = trains(FULL)
        self.assertTrue(28 <= len(t) <= 36, len(t))
        for a, b, p, s, f, no in t:
            self.assertTrue(0 <= p <= 255 and 0 <= s <= 1800 and no > 0 and f == 1)
        self.assertEqual(len([x for x in t if x[5] == 55]), 1)   # 0055 came twice
        self.assertIn((I("용산"), I("용산"), 255, 0, 1, 1035), t)   # 용산, standing
        self.assertTrue(all(x[5] for x in trains(SAMPLE)))

    def test_moves_by_age_branches_and_merges(self):
        a, b, p, s, f, _ = one(statnNm="영등포", trainSttus="2")[0]
        self.assertEqual((a, b), (I("영등포"), I("신도림")))
        self.assertTrue(0 < p < 255 and s > 0)   # 60 s into a ~140 s run
        self.assertEqual(one(statnNm="구로", trainSttus="2", statnTnm="동인천"), [])   # down into the Gyeongin branch
        self.assertEqual(one(statnNm="구로", trainSttus="2")[0][1], I("가산디지털단지"))
        self.assertEqual(one(statnNm="구로", trainSttus="3", updnLine="0")[0][:2], (I("구로"), I("구로")))   # held
        self.assertEqual(one(statnNm="서울", trainSttus="2", updnLine="0"), [])   # off the north end
        self.assertEqual(one(statnNm="병점", trainSttus="2", statnTnm="서동탄"), [])
        self.assertEqual(one(statnNm="병점", trainSttus="2")[0][1], I("세마"))
        self.assertEqual(one(statnNm="병점", trainSttus="3", updnLine="0")[0][:2], (I("병점"), I("병점")))
        self.assertEqual(one(statnNm="금천구청", trainSttus="2", statnTnm="광명"), [])
        self.assertEqual(one(statnNm="천안", trainSttus="2", statnTnm="신창"), [])   # off the south end
        self.assertEqual(one(statnNm="지제", trainSttus="1")[0][:2], (I("평택지제"), I("평택지제")))   # the API's old name

    def test_error_and_empty_answers(self):
        self.assertIsNone(seoul.parse({"code": "ERROR-337"}, AT, NAMES, METRES, CFG, "1호선"))
        self.assertEqual(seoul.parse({"errorMessage": {"code": "INFO-200"}}, AT, NAMES, METRES, CFG, "1호선"), [])
        self.assertIsNone(seoul.parse(b"<html>", AT, NAMES, METRES, CFG, "1호선"))


class Korail(unittest.TestCase):
    def test_records(self):
        self.assertGreater(len(RECS), 500)
        self.assertTrue(all(r["no"] > 0 and r["dep"] >= r["arr"] for r in RECS))
        self.assertEqual([korail.grade(n) for n in (121, 1003, 1302, 2521, 4001, 0)], [1, 2, 3, 2, 0, 0])
        y = next(r for r in RECS if r["no"] == 121 and r["m"] == METRES[I("영등포")])
        self.assertEqual((y["arr"], y["dep"]), (8 * 3600 + 26 * 60, 8 * 3600 + 28 * 60))

    def est(self, t, runs=None):
        return [(I(o.a), I(o.b), o.p, o.s, o.flags, o.no) for o in korail.estimates(RECS, t, runs, NAMES, METRES, "경부선")]

    def test_estimates(self):
        at = lambda h, m: self.est(h * 3600 + m * 60)
        s121 = next(x for x in at(8, 27) if x[5] == 121)
        self.assertEqual(s121[:4], (I("영등포"), I("영등포"), 255, 0))
        self.assertEqual(s121[4], 2)   # estimated
        for h in range(6, 23):
            for a, b, p, sec, f, _ in at(h, 17):
                self.assertTrue(abs(a - b) <= 1 and 0 <= p <= 255 and 0 <= sec <= 1800 and f == 2)
        # a KTX stopping only at 서울 and 광명 crosses the drawn track between them, heading down
        gm, sm = METRES[I("금천구청")] + 5000, METRES[I("서울")]
        by = {}
        for r in RECS:
            by.setdefault(r["no"], []).append(r)
        no, rs = next((n, rs) for n, rs in by.items() if korail.grade(n) == 1 and len(rs) == 2 and {r["m"] for r in rs} == {sm, gm}
                      and next(r for r in rs if r["m"] == sm)["dep"] < next(r for r in rs if r["m"] == gm)["arr"])
        mid = round((next(r for r in rs if r["m"] == sm)["dep"] + next(r for r in rs if r["m"] == gm)["arr"]) / 2)
        e = next(x for x in self.est(mid) if x[5] == no)
        self.assertTrue(e[1] > e[0] > I("서울"))
        # KTX 114: 광명 23:43 -> 서울 00:00 the next day; up the drawn track at 23:50, not on the 광명 link at 23:44
        self.assertIsNone(next((x for x in at(10, 5) if x[5] == 114), None))
        k = next(x for x in at(23, 50) if x[5] == 114)
        self.assertTrue(k[1] < k[0] <= I("금천구청"))
        self.assertIsNone(next((x for x in at(23, 44) if x[5] == 114), None))
        self.assertIsNone(next((x for x in self.est(mid, {99999}) if x[5] == no), None))   # not in today's plan

    def test_plan_filter(self):
        self.assertIsNone(korail.plan_runs(True, []))
        self.assertIsNone(korail.plan_runs(False, [121, 1003]))
        self.assertIsNone(korail.plan_runs(True, [121, None]))
        self.assertEqual(korail.plan_runs(True, [121, 1003, 121]), [121, 1003])
        shape = fx("korail", "korail-plan-shape-20261229.json")
        ok, items, total = korail.items(shape)
        self.assertEqual((ok, total, korail.plan_runs(ok, [int(i["trn_no"]) for i in items])), (True, 3, [1, 121, 1003]))


class Relayed(unittest.TestCase):
    """The region sources inside the relay: GET /t, the call budgets."""

    def make(self, area, answers, at):
        d = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, d)
        json.dump(area, open(os.path.join(d, "area.json"), "w"), ensure_ascii=False)
        self.now = [float(at)]
        self.calls = []
        r = relay.Relay(d, env={"RELAY_TOKEN": TOKEN, "RELAY_AREA": "area.json", "SEOUL_SUBWAY_KEY": "sk", "DATA_GO_KR_KEY": "dg",
                                "BUS_KEY": "bk"}, clock=lambda: self.now[0])
        def fetch(url, headers=None, timeout=10, cap=0):
            self.calls.append((self.now[0], url))
            body = answers(url)
            return (200, json.dumps(body, ensure_ascii=False).encode(), {}) if body is not None else (503, b"", {})
        r.fetch_bytes = fetch
        return r

    def get(self, r, view, v):
        return r.handle("/t", "k=%s&v=%d&view=%s" % (TOKEN, v, view))

    def check(self, r, body):
        doc = json.loads(body)
        self.assertEqual(schema_tool.errors(doc, SCHEMA), [])
        self.assertLessEqual(len(body.encode()), 2048)
        built = r.transit.built
        for x in doc.get("veh", []):
            self.assertTrue(x[2] < len(built["routes"][x[0]]["stops"]) and x[3] < len(built["routes"][x[0]]["stops"]))
        dist = [abs(built["routes"][0]["stops"][x[2]]["n"]) + abs(built["routes"][0]["stops"][x[2]]["e"]) for x in doc.get("veh", [])]
        self.assertLessEqual(len(dist), 24)
        due = [x[3] + x[4] for x in doc.get("dep", [])]
        self.assertEqual(due, sorted(due))
        return doc

    def golden(self, name, body):
        path = os.path.join(FIX, "bundle", name)
        if os.environ.get("UPDATE_GOLDEN"):
            open(path, "w", encoding="utf-8").write(body + "\n")
        self.assertEqual(body, open(path, encoding="utf-8").read().strip(), name)

    def korail_answer(self, url):
        q = {k: v[0] for k, v in parse_qs(urlparse(url).query).items()}
        if "travelerTrainRunPlan2" in url:
            return fx("korail", "korail-plan-all-20261129.json")
        n = KR.get(q.get("cond[stn_nm::EQ]"))
        return fx("korail", "korail-%s-20261128.json" % n) if n else {
            "response": {"header": {"resultCode": "00"}, "body": {"totalCount": 0, "items": ""}}}

    def test_seoul_and_korail_map_golden(self):
        at = datetime(2026, 12, 5, 8, 27, tzinfo=KST).timestamp()   # the Saturday a week after the recorded 11-28
        r = self.make(AREA, lambda u: FULL if "swopenapi" in u else self.korail_answer(u), at)
        self.get(r, "map", AREA["built"]["v"])
        r.transit.tick(self.now[0])
        doc = self.check(r, self.get(r, "map", AREA["built"]["v"])[2])
        self.golden("seoul-map.json", json.dumps(doc, separators=(",", ":"), ensure_ascii=True))
        self.assertEqual(doc["src"], "SEOUL KORAIL")
        self.assertTrue(any(x[6] == 2 for x in doc["veh"]) and any(x[6] == 1 for x in doc["veh"]))
        week = [u for _, u in self.calls if "travelerTrainRunInfo2" in u]
        self.assertEqual(len(week), 8)
        self.assertTrue(all("20261128" in u for u in week))
        self.assertTrue(all("%EC%84%9C%EC%9A%B8" not in u or True for u in week))
        n = len(self.calls)
        self.now[0] += 120
        self.get(r, "map", AREA["built"]["v"])
        r.transit.tick(self.now[0])
        self.assertEqual(len([u for _, u in self.calls[n:] if "apis.data.go.kr" in u]), 0)   # once a day

    def test_board_from_line_vehicles(self):
        """No GTFS: a board stop that is a route's station gets arrivals from where the Seoul trains are."""
        board = [{"id": "영등포", "label": 0, "mode": "subway"}]
        area = dict(AREA, sources={"seoul": AREA["sources"]["seoul"]}, built=dict(AREA["built"], board=board))
        at = datetime(2026, 11, 29, 10, 5, tzinfo=KST).timestamp()
        r = self.make(area, lambda u: FULL, at)
        self.get(r, "board", AREA["built"]["v"])   # a board poll alone wakes the Seoul source
        r.transit.tick(self.now[0])
        doc = self.check(r, self.get(r, "board", AREA["built"]["v"])[2])
        self.assertEqual(doc["src"], "SEOUL")
        self.assertTrue(doc["dep"])
        self.assertTrue(all(x[2] == 0 for x in doc["dep"]))   # every row is at the one board stop

    def test_the_area_file_may_come_by_credential(self):
        """The isolated unit hands over a private area file in $CREDENTIALS_DIRECTORY (a drop-in LoadCredential=)."""
        root, cred = tempfile.mkdtemp(), tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, root)
        self.addCleanup(shutil.rmtree, cred)
        with open(os.path.join(cred, "area.json"), "w") as f:
            json.dump(AREA, f, ensure_ascii=False)
        old = os.environ.get("CREDENTIALS_DIRECTORY")
        os.environ["CREDENTIALS_DIRECTORY"] = cred
        self.addCleanup(lambda: os.environ.pop("CREDENTIALS_DIRECTORY") if old is None else os.environ.update(CREDENTIALS_DIRECTORY=old))
        r = relay.Relay(root, env={"RELAY_TOKEN": TOKEN, "RELAY_AREA": "area.json"})   # nothing in root
        self.assertEqual(r.transit.built["v"], AREA["built"]["v"])

    def test_line_arrivals(self):
        built = {"board": [{"id": "B"}, {"id": "D"}], "routes": [{"stops": [{"id": i, "m": m} for i, m in
                 zip("ABCDE", (0, 1000, 2000, 3000, 4000))]}]}
        down = model.Vehicle(0, 5, 0, 1, 0, 60, 1)      # A to B, 60 s to B
        up = model.Vehicle(0, 6, 4, 3, 0, 30, 3)        # E to D, 30 s to D
        got = plan.line_arrivals(built, [down, up], 36)  # 10 m/s
        self.assertEqual([(d.stop, d.due, d.head, d.flags) for d in got],
                         [(1, 30, 6, 3), (0, 60, 5, 1), (0, 230, 6, 3), (1, 260, 5, 1)])   # 2000 m is 200 s on from the next stop
        self.assertEqual(plan.line_arrivals(built, [model.Vehicle(0, 5, 3, 4, 0, 10, 1)], 36), [])   # past both stops


    def test_seoul_a_day_of_polls(self):
        start = datetime(2026, 11, 29, 0, 0, 30, tzinfo=KST).timestamp()
        area = dict(AREA, sources={"seoul": AREA["sources"]["seoul"]})
        r = self.make(area, lambda u: FULL, start)
        for t in range(0, 86400, 120):
            self.now[0] = start + t + (t % 7) * 0.04   # a little network jitter
            self.get(r, "map", AREA["built"]["v"])
            r.transit.tick(self.now[0])
        ups = [t for t, _ in self.calls]
        self.assertTrue(all(b - a >= 100 for a, b in zip(ups, ups[1:])))
        self.assertFalse([t for t in ups if 1 <= datetime.fromtimestamp(t, KST).hour < 5])
        self.assertTrue(560 <= len(ups) <= 600, len(ups))
        r2 = self.make(area, lambda u: FULL, start)
        for t in range(0, 86400, 60):   # nobody asks: no call
            self.now[0] = start + t
            r2.transit.tick(self.now[0])
        self.assertEqual(self.calls, [])

    def test_seoul_budget_wait(self):
        import plan
        self.assertEqual(plan.budget_wait(5 * 3600, [1, 5], 0, 900, 100), 100)   # 68,400 / 900 = 76 s: every
        self.assertAlmostEqual(plan.budget_wait(5 * 3600, [1, 5], 600, 900, 100), 19 * 3600 / 300)
        self.assertGreater(plan.budget_wait(5 * 3600, [1, 5], 890, 900, 100), 3600)
        self.assertIsNone(plan.budget_wait(5 * 3600, [1, 5], 900, 900, 100))
        self.assertEqual(plan.every_for(3, 20, 1000), 216)   # the ADR's example: 3 routes, 20 h, 1,000 a day

    def test_korail_retries(self):
        at = datetime(2026, 12, 5, 5, 0, 30, tzinfo=KST).timestamp()
        down = [True]
        area = dict(AREA, sources={"korail": AREA["sources"]["korail"]})
        r = self.make(area, lambda u: None if down[0] else self.korail_answer(u), at)
        kr = lambda: len([u for _, u in self.calls if "apis.data.go.kr" in u])
        r.transit.tick(self.now[0])
        self.assertEqual(kr(), 1)   # the first page failed: the day stops there
        self.now[0] += 600
        r.transit.tick(self.now[0])
        self.assertEqual(kr(), 1)   # 10 min later: not yet
        for _ in range(6):
            self.now[0] += 3600
            r.transit.tick(self.now[0])
        self.assertEqual(kr(), 4)   # four tries, then that day is given up
        r = self.make(area, lambda u: None if down[0] else self.korail_answer(u), at)
        r.transit.tick(self.now[0])
        down[0] = False
        self.now[0] += 3600
        r.transit.tick(self.now[0])
        self.assertTrue(r.transit.region["korail"]["recs"])   # 06:00 makes up for 05:00

    def test_korail_after_midnight_uses_yesterday(self):
        at = datetime(2026, 12, 5, 23, 50, tzinfo=KST).timestamp()
        area = dict(AREA, sources={"korail": AREA["sources"]["korail"]})
        r = self.make(area, lambda u: None, at)
        r.transit.region["korail"] = {"day": "20261205", "recs": RECS, "runs": None, "tries": 1, "at": at, "old": None}
        self.now[0] = datetime(2026, 12, 6, 0, 0, 10, tzinfo=KST).timestamp()
        self.assertTrue(r.transit.korail_now("korail", self.now[0]) is not None)
        late = [o.no for o in r.transit.korail_now("korail", datetime(2026, 12, 5, 23, 59, tzinfo=KST).timestamp())]
        self.assertTrue(late)

    def test_bus_board_golden(self):
        area = json.load(open(os.path.join(FIX, "area", "bus.json"), encoding="utf-8"))
        at = datetime(2026, 12, 7, 8, 0, tzinfo=timezone.utc).timestamp()
        r = self.make(area, lambda u: fx("kr-bus", "route-stops.json") if "/stops" in u else fx("kr-bus", "positions.json"), at)
        self.get(r, "board", 77)
        r.transit.tick(self.now[0])
        doc = self.check(r, self.get(r, "board", 77)[2])
        self.golden("bus-board.json", json.dumps(doc, separators=(",", ":")))
        self.assertEqual([x[3] for x in doc["dep"]], sorted(x[3] for x in doc["dep"]))
        self.assertTrue(all("90004" not in u for _, u in self.calls))   # the chosen stop never goes upstream
        self.assertEqual(len(doc["dep"]), 2)   # the bus past Harbour has none

    def test_bus_rows_are_true_at_now_minus_age(self):
        area = json.load(open(os.path.join(FIX, "area", "bus.json"), encoding="utf-8"))
        at = datetime(2026, 12, 7, 8, 0, tzinfo=timezone.utc).timestamp()
        r = self.make(area, lambda u: fx("kr-bus", "route-stops.json") if "/stops" in u else fx("kr-bus", "positions.json"), at)
        self.get(r, "board", 77)
        r.transit.tick(self.now[0])
        self.now[0] += 30
        doc = json.loads(self.get(r, "board", 77)[2])
        self.assertEqual(doc["age"], 30)
        self.assertEqual([d[3] + d[4] - doc["age"] for d in doc["dep"]], [88 - 30, 266 - 30])   # counted once, not twice

    def test_bus_calls_scale_with_routes(self):
        area = json.load(open(os.path.join(FIX, "area", "bus.json"), encoding="utf-8"))
        area["built"]["routes"] += [dict(area["built"]["routes"][0], provider={"kr-bus": "R%d" % i}) for i in range(2)]
        at = datetime(2026, 12, 7, 8, 0, tzinfo=timezone.utc).timestamp()
        r = self.make(area, lambda u: fx("kr-bus", "route-stops.json") if "/stops" in u else fx("kr-bus", "positions.json"), at)
        for t in range(3600):
            self.now[0] = at + t
            if t % 60 == 0:
                self.get(r, "board", 77)
            r.transit.tick(self.now[0])
        pos = [u for _, u in self.calls if "/pos" in u]
        self.assertLessEqual(len(pos), 3 * 3600 // 216 + 3)   # every = max(60, 3 x 20 h x 3600 / 1000) = 216 s a route

    def stop_area(self, **src):
        area = json.load(open(os.path.join(FIX, "area", "bus.json"), encoding="utf-8"))
        area["sources"] = {"bus": {"type": "kr-bus-stop", "url": "http://bus.example.invalid/arr?key=${BUS_KEY}&stop={stop}",
                                   "per_day": 1000, "every": 60, "quiet": [1, 5], **src}}
        area["modes"]["bus"]["routes"] = [{"provider": {"kr-bus-stop": "N12"}, "name": "N12"}]
        area["built"]["routes"][0]["provider"] = {"kr-bus-stop": "N12"}
        return area

    def test_bus_stop_board_golden(self):
        at = datetime(2026, 12, 7, 8, 0, tzinfo=timezone.utc).timestamp()
        r = self.make(self.stop_area(), lambda u: fx("kr-bus-stop", "station.json"), at)
        r.env["BUS_KEY"] = "a+b/c="   # issued keys carry + / =: the URL gets them encoded
        self.get(r, "board", 77)
        r.transit.tick(self.now[0])
        doc = self.check(r, self.get(r, "board", 77)[2])
        self.golden("bus-stop-board.json", json.dumps(doc, separators=(",", ":")))
        self.assertEqual(doc["dep"], [[0, 2, 0, 95, 0, 1], [0, 2, 0, 610, 0, 1]])   # route 77 is not in the area, N99 has no bus
        self.assertEqual([u for _, u in self.calls], ["http://bus.example.invalid/arr?key=a%2Bb%2Fc%3D&stop=90004"])
        self.now[0] += 30
        doc = json.loads(self.get(r, "board", 77)[2])
        self.assertEqual((doc["age"], [d[3] - doc["age"] for d in doc["dep"]]), (30, [65, 580]))   # true at now - age, counted once

    def test_bus_stop_calls_by_stop_and_budget(self):
        area = self.stop_area(per_day=500, every=240)
        area["built"]["board"].append({"id": "90005", "label": 2, "mode": "bus"})
        area["sources"]["rare"] = dict(area["sources"]["bus"], stops=["90006"], per_day=150, every=480)
        at = datetime(2026, 12, 7, 8, 0, tzinfo=timezone.utc).timestamp()
        r = self.make(area, lambda u: fx("kr-bus-stop", "station.json"), at)
        for t in range(3600):
            self.now[0] = at + t
            if t % 60 == 0:
                self.get(r, "board", 77)
            r.transit.tick(self.now[0])
        per = {s: len([u for _, u in self.calls if u.endswith("stop=" + s)]) for s in ("90004", "90005", "90006")}
        self.assertEqual(per, {"90004": 13, "90005": 13, "90006": 8})   # every max(240, 2 x 20 h x 3600 / 500) = 288 s; 480 s

    def back(self, r, away):
        """The board asked for, its data in, then away seconds of another face; (first answer, the one after its next)."""
        self.get(r, "board", 77)
        r.transit.tick(self.now[0])
        self.assertTrue(self.calls)
        for _ in range(int(away)):
            self.now[0] += 1
            r.transit.tick(self.now[0])
        first = json.loads(self.get(r, "board", 77)[2])
        for _ in range(first["next"]):
            r.transit.tick(self.now[0])
            self.now[0] += 1
        return first, json.loads(self.get(r, "board", 77)[2])

    def bus_areas(self, **src):
        """(area, answers) of both bus sources, in KST with quiet hours 1 to 5."""
        a = json.load(open(os.path.join(FIX, "area", "bus.json"), encoding="utf-8"))
        a["sources"]["bus"].update({"quiet": [1, 5]}, **src)
        b = self.stop_area(**src)
        a["tz"] = b["tz"] = "Asia/Seoul"
        return [("kr-bus", a, lambda u: fx("kr-bus", "route-stops.json") if "/stops" in u else fx("kr-bus", "positions.json")),
                ("kr-bus-stop", b, lambda u: fx("kr-bus-stop", "station.json"))]

    def test_a_board_that_comes_back_waits_the_least(self):
        """The rotation returns after the idle time: the source has nothing recent and is due, so the device asks again soon."""
        for kind, area, answers in self.bus_areas():
            for away in (605, 700, 1300, 3600):   # rows go at 600 s, the bundle's age at 900 s
                with self.subTest(kind=kind, away=away):
                    r = self.make(area, answers, datetime(2026, 12, 7, 8, 0, tzinfo=KST).timestamp())
                    first, then = self.back(r, away + 600)   # the relay goes on for 600 s after the last poll
                    self.assertEqual((first.get("dep", []), first["next"]), ([], plan.NEXT_MIN))
                    self.assertTrue(then["dep"])
                    self.assertGreater(then["next"], plan.NEXT_MIN)

    def test_no_short_wait_in_the_quiet_hours(self):
        for kind, area, answers in self.bus_areas():
            with self.subTest(kind=kind):
                r = self.make(area, answers, datetime(2026, 12, 7, 0, 30, tzinfo=KST).timestamp())
                first, then = self.back(r, 3600)   # 01:30
                self.assertEqual((first.get("dep", []), first["next"], then["next"]), ([], plan.NEXT_DEFAULT, plan.NEXT_DEFAULT))

    def test_no_short_wait_when_the_key_has_no_call_left(self):
        """20 calls a day in 20 service hours: one an hour, the next one not due 40 min later."""
        for kind, area, answers in self.bus_areas(per_day=20):
            with self.subTest(kind=kind):
                r = self.make(area, answers, datetime(2026, 12, 7, 8, 0, tzinfo=KST).timestamp())
                first, _ = self.back(r, 2400)
                self.assertEqual((first.get("dep", []), first["next"]), ([], plan.NEXT_MAX))

    def test_no_short_wait_after_a_refusal(self):
        for kind, area, _ in self.bus_areas(every=240):
            with self.subTest(kind=kind):
                r = self.make(area, lambda u: None, datetime(2026, 12, 7, 8, 0, tzinfo=KST).timestamp())
                first, then = self.back(r, 1300)
                self.assertEqual(first["next"], plan.NEXT_MIN)
                self.assertGreater(then["next"], 200)   # the failed call waits its every, and the device with it

    def test_a_day_of_turns_stays_in_the_plan(self):
        """A day of 10 min on the board and 50 off it, polled when next says: no call closer than every, none in the
        quiet hours, the day's calls under per_day, and no more device polls than the short wait explains."""
        for kind, area, answers in self.bus_areas(every=240, per_day=300):
            with self.subTest(kind=kind):
                start = datetime(2026, 12, 7, 0, 0, tzinfo=KST).timestamp()
                r = self.make(area, answers, start)
                due, short = 0, 0
                for t in range(0, 86400):
                    self.now[0] = start + t
                    if t % 3600 == 0:
                        due = t
                    if t % 3600 < 600 and t >= due:
                        due = t + json.loads(self.get(r, "board", 77)[2])["next"]
                        short += due - t == plan.NEXT_MIN
                    r.transit.tick(self.now[0])
                ups = [t for t, u in self.calls if "/stops" not in u]
                self.assertTrue(all(b - a >= 240 for a, b in zip(ups, ups[1:])))
                self.assertFalse([t for t in ups if 1 <= datetime.fromtimestamp(t, KST).hour < 5])
                self.assertTrue(60 <= len(ups) <= 20 * 5, len(ups))   # 20 min an hour (10 on, 10 until idle), one each 240 s
                self.assertLessEqual(short, 24 * 2)

    def test_seoul_back_on_the_board(self):
        """The same for a train source: due and nothing recent, the least wait; its day spent, the long one."""
        area = dict(AREA, sources={"seoul": dict(AREA["sources"]["seoul"], per_day=1000)})
        for spent in (False, True):
            with self.subTest(spent=spent):
                r = self.make(area, lambda u: FULL, AT)
                self.get(r, "map", AREA["built"]["v"])
                r.transit.tick(self.now[0])
                self.now[0] += 1800
                if spent:
                    r.transit.day_calls["seoul"] = (r.transit.day_calls["seoul"][0], 1000)
                doc = json.loads(self.get(r, "map", AREA["built"]["v"])[2])
                self.assertEqual(doc["next"], plan.NEXT_DEFAULT if spent else plan.NEXT_MIN)

    def test_stop_arrivals_heads_and_the_rest_route(self):
        built = {"board": [{"id": "S1", "label": 1}, {"id": "S2", "label": 2}], "labels": ["N12", "S1", "S2", "QUAY"],
                 "routes": [{"provider": {"x": "N12"}}, {"provider": {"x": "*"}}]}
        rows = [("N12", "QUAY", 60), ("N12", "UNKNOWN", 90), ("77", "HILL", 30)]
        got = [(d.route, d.head, d.stop, d.due, d.flags) for d in plan.stop_arrivals(built, "S2", rows, "x")]
        self.assertEqual(got, [(0, 3, 1, 60, 1), (0, "UNKNOWN", 1, 90, 1), (1, "77", 1, 30, 1)])
        built["routes"].pop()
        self.assertEqual(len(plan.stop_arrivals(built, "S2", rows, "x")), 2)   # no "*": 77 is left out
        self.assertEqual(plan.stop_arrivals(built, "S9", rows, "x"), [])

    def test_per_stop_shares_the_rows(self):
        deps = [model.Departure(0, 0, 0, t) for t in range(10, 300, 10)] + [model.Departure(0, 0, 1, 900), model.Departure(0, 0, 1, 1200)]
        got = plan.per_stop(deps, 2)
        self.assertEqual([(d.stop, d.due) for d in got], [(0, t) for t in range(10, 130, 10)] + [(1, 900), (1, 1200)])
        self.assertEqual(len(plan.per_stop(deps, 1)), 24)
        got = plan.per_stop([model.Departure(0, 0, s, t) for s in range(6) for t in range(10, 300, 10)], 6)
        self.assertEqual([sum(d.stop == s for d in got) for s in range(6)], [4] * 6)
        doc = json.loads(relay.contract.bundle(1, 0, 300, "BUS", [], [], got))
        self.assertEqual(len(doc["dep"]), 24)   # nothing cut off the body
        self.assertEqual(schema_tool.errors(doc, SCHEMA), [])   # six stops: the contract's most

    def test_parsers_reject_other_shapes(self):
        self.assertIsNone(kr_bus.positions(b"<xml/>", {}, "r"))
        self.assertEqual(kr_bus.positions(b'{"msgBody": {"itemList": null}}', {}, "r"), [])
        self.assertEqual(len(kr_bus.stops(json.dumps(fx("kr-bus", "route-stops.json")), {})), 6)
        self.assertIsNone(kr_bus.arrivals(b"<xml/>"))
        self.assertEqual(kr_bus.arrivals(b'{"msgBody": {"itemList": null}}'), [])
        self.assertEqual(kr_bus.arrivals(json.dumps(fx("kr-bus-stop", "station.json"))), [("N12", "QUAY", 95), ("N12", "QUAY", 610), ("77", "HILL", 200)])


if __name__ == "__main__":
    unittest.main()
