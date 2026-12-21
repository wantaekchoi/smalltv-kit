"""make maptest: the area tool (studio/area.py) on made-up data only. The base maps' rows byte for byte, a route
relation from a made-up .osm file and a GTFS route from the made-up feed relay/test_transit.py writes keep the route
rules (1-40 stops, metres strictly increasing, each stop within 50 m of its track, v not 0, labels at most 112 px),
and the made-up area contract/fixtures/area/line.json builds to its committed built part and to the golden pack
contract/fixtures/pack/line.pack, byte for byte (the device's test/test_transit reads the same pack). Labels use
Pillow's own font here (no download). UPDATE_GOLDEN=1 rewrites line.json's built part and line.pack.
SMALLTV_PBF=<south-korea .osm.pbf> also checks the Seoul example (relation 8692707 cut 서울..천안) against the 37 stations
of contract/fixtures/area/seoul.json."""
import hashlib, json, os, shutil, struct, subprocess, sys, tempfile, unittest, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, "relay"))
import area  # noqa: E402
from test_transit import feed_zip, schema_tool  # noqa: E402

FEAT = {"lines": [{"k": "road", "w": 2, "p": [[-20000, -3000], [0, 500], [21000, 4000]]},
                  {"k": "runway", "w": 3, "p": [[-1500, 6000], [1800, 7200]]},
                  {"k": "coast", "w": 3, "p": [[-24000, 15000], [-5000, 9000], [24000, 18000]]}],
        "areas": [{"o": [[-22000, -22000], [-6000, -21000], [-7000, -9000], [-21000, -8000]],
                   "i": [[[-15000, -15000], [-12000, -15000], [-12000, -12000]]]},
                  {"o": [[3000, 3000], [3300, 3000], [3300, 3300]], "i": []}]}
RFEAT = {"lines": [{"k": "rail", "p": [[-4000, -1000], [3900, 800]]}],
         "areas": [{"o": [[-3800, -3800], [-1500, -3700], [-1600, -1900], [-3700, -2000]], "i": []},
                   {"o": [[100, 100], [150, 100], [150, 150]], "i": []}]}
TRACK = [[-4000, 3500], [0, 0], [4100, -3600]]
sha = lambda b: hashlib.sha256(b).hexdigest()
LINE = os.path.join(ROOT, "contract", "fixtures", "area", "line.json")
PACK = os.path.join(ROOT, "contract", "fixtures", "pack", "line.pack")

# A made-up line: five stops north to south on two ways (the second drawn backwards), a sixth off the track.
OSM = """<?xml version="1.0" encoding="UTF-8"?>
<osm version="0.6" generator="test">
%s
 <way id="10" version="1">%s</way>
 <way id="11" version="1">%s</way>
 <relation id="900" version="1">
  %s
  <member type="way" ref="10" role=""/>
  <member type="way" ref="11" role=""/>
  <tag k="type" v="route"/><tag k="route" v="subway"/><tag k="name" v="Test line"/>
 </relation>
</osm>"""


def osm_file(d, off=0.0):
    lat = [10.02, 10.015, 10.01, 10.005, 10.0, 9.995, 9.99, 9.985, 9.98]
    nodes = "\n".join(' <node id="%d" version="1" lat="%.4f" lon="20.0"/>' % (i + 1, la) for i, la in enumerate(lat))
    names = {1: "Alpha", 3: "Bravo", 5: "Charlie", 7: "Delta", 9: "Echo"}
    stops = "\n".join(' <node id="%d" version="1" lat="%.4f" lon="%.4f"><tag k="name" v="%s"/><tag k="railway" v="stop"/></node>'
                      % (100 + i, lat[i - 1], 20.0 + (off if i == 7 else 0), n) for i, n in names.items())
    w10 = "".join('<nd ref="%d"/>' % i for i in range(1, 6))
    w11 = "".join('<nd ref="%d"/>' % i for i in range(9, 4, -1))
    members = "\n  ".join('<member type="node" ref="%d" role="stop"/>' % (100 + i) for i in names)
    p = os.path.join(d, "line.osm")
    open(p, "w").write(OSM % (nodes + "\n" + stops, w10, w11, members))
    return p


class Maps(unittest.TestCase):
    def test_wide_map_rows(self):
        a = area.pack_rows(area.wide_map(FEAT, (1000, -2000, 35)))
        # Pillow 13.0.0 draws one wide-line pixel differently on arm64 and x86_64 (1 byte of 25,600, measured 2026-12-13
        # in python:3.12-slim on both): either is right
        self.assertEqual(len(a), 25600)
        self.assertIn(sha(a), {"94644a5637433698002b3b6cc23aa86f2a19ca9f66cbafb0826b5dc0406bf8cb",    # arm64
                               "8be51014ee57c8a58c05c078857a0ab286a0022ead606d604d09e0286b3f98b8"})   # x86_64
        b = area.pack_rows(area.wide_map(FEAT, None))
        self.assertIn(sha(b), {"6a0ebc3b3636e705aacb63ba0a85cb8b67945073d97b334cb061aa3c4da2b40f",    # arm64
                               "4e7fc060714bc96a04eb889f5f28c0d55f1389cd6de6fc176dbd60fa38c5c43c"})   # x86_64

    def test_near_map_rows(self):
        c = area.pack_rows(area.near_map(RFEAT, [TRACK]))
        self.assertEqual((len(c), sha(c)), (25600, "bc63d965e83771e7a6a7db2e7af34e193d107216c403f9b3294c15080e1f037f"))

    def test_base_map_takes_its_size_and_scale(self):
        im = area.base_map(10, 8, 4, [{"p": [[-40, 0], [40, 0]], "v": 3, "w": 1}], [])
        self.assertEqual(area.pack_rows(im), bytes([0, 0] * 2 + [0xFF, 0xFF] + [0, 0]))   # row 2 is the centre row


class Routes(unittest.TestCase):
    def setUp(self):
        self.d = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.d)

    def rules(self, built):
        self.assertNotEqual(built["v"], 0)
        for r in built["routes"]:
            if r["stops"]:
                self.assertTrue(1 <= len(r["stops"]) <= 40)
                ms = [s["m"] for s in r["stops"]]
                self.assertEqual(ms, sorted(set(ms)))
                for s in r["stops"]:
                    e, n, m = r["track"][s["pt"]]
                    self.assertLessEqual(abs(e - s["e"]) + abs(n - s["n"]), 2 * 50)
                    self.assertLessEqual(abs(m - s["m"]), 50)

    def test_osm_relation(self):
        a = {"origin": {"lat": 10.0, "lon": 20.0}, "modes": {"subway": {"routes": [{"osm": 900, "from": "Bravo", "to": "Delta"}]}}}
        built, blob, _ = area.build(a, pbf=osm_file(self.d), font="default")
        built = built["built"]
        self.rules(built)
        self.assertEqual([built["labels"][s["label"]] for s in built["routes"][0]["stops"]], ["Bravo", "Charlie", "Delta"])
        self.assertEqual([s["m"] for s in built["routes"][0]["stops"]], [0, 1112, 2224])
        self.assertEqual(blob[:4], b"STVA")

    def test_a_shared_station_is_named_once(self):
        # Line 900 runs north-south through Charlie; line 901 runs east-west through its own Charlie node 60 m away.
        p = osm_file(self.d)
        xml = open(p).read().replace("</osm>", """ <node id="200" version="1" lat="10.0000" lon="19.99"/>
 <node id="201" version="1" lat="10.0000" lon="20.01"/>
 <node id="210" version="1" lat="10.0000" lon="19.99"><tag k="name" v="Foxtrot"/></node>
 <node id="211" version="1" lat="10.0000" lon="20.00055"><tag k="name" v="charlie"/></node>
 <way id="12" version="1"><nd ref="200"/><nd ref="201"/></way>
 <relation id="901" version="1">
  <member type="node" ref="210" role="stop"/><member type="node" ref="211" role="stop"/>
  <member type="way" ref="12" role=""/><tag k="type" v="route"/><tag k="route" v="subway"/>
 </relation>
</osm>""")
        open(p, "w").write(xml)
        a = {"origin": {"lat": 10.0, "lon": 20.0}, "modes": {"subway": {"routes": [
            {"osm": 900, "from": "Bravo", "to": "Delta"}, {"osm": 901, "name": "Cross line", "color": "#AA3311"}]}}}
        built = area.build(a, pbf=p, font="default")[0]["built"]
        names = [built["labels"][s["label"]] if s["label"] != area.LABEL_NONE else None
                 for r in built["routes"] for s in r["stops"]]
        self.assertEqual(names, ["Bravo", "Charlie", "Delta", "Foxtrot", None])
        self.assertEqual([len(r["stops"]) for r in built["routes"]], [3, 2])   # both lines keep the stop's ring
        # GTFS: the same parent_station merges whatever the names and distance
        rs = [{"stops": [{"id": "A1", "label": 0, "e": 0, "n": 0}]}, {"stops": [{"id": "B1", "label": 1, "e": 900, "n": 0}]}]
        area.merge_stations(rs, {"A1": "P", "B1": "P"}.get)
        self.assertEqual(rs[1]["stops"][0]["label"], area.LABEL_NONE)

    def test_stop_off_its_track_stops_the_tool(self):
        a = {"origin": {"lat": 10.0, "lon": 20.0}, "modes": {"subway": {"routes": [{"osm": 900}]}}}
        with self.assertRaises(SystemExit) as e:
            area.build(a, pbf=osm_file(self.d, off=0.001), font="default")
        self.assertIn("off its track", str(e.exception))

    def test_labels(self):
        f = area.label_font(None)
        w, rows = area.label_bitmap(f, "A VERY LONG HEADSIGN THAT DOES NOT FIT")
        self.assertLessEqual(w, 112)
        self.assertEqual(len(rows), 16 * ((w + 7) // 8))
        with self.assertRaises(SystemExit) as e:
            area.label_bitmap(f, "서울")   # Pillow's own font has no Hangul: a stop, not a box
        self.assertIn("no", str(e.exception))

    def test_near_picks_stops_within_walking_distance(self):
        p = os.path.join(self.d, "feed.zip")
        open(p, "wb").write(feed_zip())
        self.assertEqual(area.near_stops(p, (10.0, 20.0), 800, "bus"), ["S3", "S9"])
        self.assertEqual(area.near_stops(p, (10.0, 20.0), 5000, "bus")[:2], ["S3", "S9"])

    def test_near_without_a_feed_takes_the_routes_stations(self):
        a = {"origin": {"lat": 10.0, "lon": 20.0}, "modes": {"subway": {"routes": [{"osm": 900, "from": "Bravo", "to": "Delta"}]}}}
        board = lambda m: [x["id"] for x in area.build(dict(a, modes={"subway": dict(a["modes"]["subway"], **m)}), pbf=osm_file(self.d), near=True, font="default")[0]["built"]["board"]]
        self.assertEqual(board({}), ["Charlie"])                              # Bravo and Delta are 1,112 m off, past the 800 m default
        self.assertEqual(board({"walk_m": 1200}), ["Charlie", "Bravo", "Delta"])
        self.assertEqual(board({"stops": ["Delta"]}), ["Delta"])              # stops given: --near leaves them

    def test_board_stop_names_from_the_area(self):
        a = {"origin": {"lat": 10.0, "lon": 20.0}, "modes": {"bus": {"stops": ["90004", "90005"], "names": {"90004": "HARBOUR"}}}}
        b = area.build(a, font="default")[0]["built"]
        self.assertEqual([b["labels"][x["label"]] for x in b["board"]], ["HARBOUR", "90005"])   # no name: the id

    def test_board_takes_six_stops(self):
        ids = ["9000%d" % i for i in range(7)]
        a = {"origin": {"lat": 10.0, "lon": 20.0}, "modes": {"bus": {"stops": ids[:6]}}}
        got = area.build(a, font="default")[0]
        self.assertEqual([x["id"] for x in got["built"]["board"]], ids[:6])
        self.assertEqual(schema_tool.errors(got, schema_tool.load("area.schema.json")), [])
        self.assertEqual(area.BOARD_MAX, dict(x[:2] for x in schema_tool.limits())["kBoardMax"])
        a["modes"]["bus"]["stops"] = ids
        with self.assertRaises(SystemExit) as e:
            area.build(a, font="default")
        self.assertIn("6 stops", str(e.exception))

    def test_refuses_a_tracked_directory(self):
        with self.assertRaises(SystemExit):
            area.refuse_tracked(os.path.join(ROOT, "contract"))

    def test_golden_area_and_pack(self):
        p = os.path.join(self.d, "feed.zip")
        open(p, "wb").write(feed_zip())
        settings = json.load(open(LINE, encoding="utf-8"))
        want = settings.pop("built")
        got, blob, _ = area.build(settings, feed=p, font="default")
        self.rules(got["built"])
        if os.environ.get("UPDATE_GOLDEN"):
            os.makedirs(os.path.dirname(PACK), exist_ok=True)
            open(PACK, "wb").write(blob)
            json.dump(got, open(LINE, "w", encoding="utf-8"), ensure_ascii=False, indent=1)
            want = got["built"]
        self.assertEqual(got["built"], want)
        self.assertEqual(blob, open(PACK, "rb").read())
        # the pack's own checks: magic, version, sizes, crc
        self.assertEqual(blob[:5], b"STVA\x01")
        self.assertEqual(struct.unpack("<H", blob[6:8])[0], got["built"]["v"])
        self.assertEqual(struct.unpack("<I", blob[-4:])[0], zlib.crc32(blob[:-4]))
        self.assertLessEqual(len(blob), 68 * 1024)

    def test_cli_writes_private_files(self):
        p = os.path.join(self.d, "feed.zip")
        open(p, "wb").write(feed_zip())
        settings = json.load(open(LINE, encoding="utf-8"))
        settings.pop("built")
        a = os.path.join(self.d, "area.json")
        json.dump(settings, open(a, "w"))
        out = os.path.join(self.d, "out")
        r = subprocess.run([sys.executable, os.path.join(HERE, "area.py"), a, out, "--gtfs", p, "--font", "default"],
                           capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(os.stat(os.path.join(out, "area.json")).st_mode & 0o777, 0o600)
        self.assertTrue(os.path.exists(os.path.join(out, "area.pack")))

    @unittest.skipUnless(os.environ.get("SMALLTV_PBF"), "SMALLTV_PBF: a south-korea .osm.pbf")
    def test_seoul_example_is_the_37_stations(self):
        ex = json.load(open(os.path.join(ROOT, "relay", "areas", "example-seoul.json"), encoding="utf-8"))
        got, _, _ = area.build(ex, pbf=os.environ["SMALLTV_PBF"])
        fx = json.load(open(os.path.join(ROOT, "contract", "fixtures", "area", "seoul.json"), encoding="utf-8"))
        names = lambda b: [b["labels"][s["label"]] for s in b["routes"][0]["stops"]]
        self.assertEqual(names(got["built"]), names(fx["built"]))


if __name__ == "__main__":
    unittest.main()
