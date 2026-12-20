"""Providers (relay/providers/) on made-up upstream answers in contract/fixtures/providers/, no network: bytes in,
model observations out. cd relay && python3 -m unittest test_providers.py"""
import json, os, subprocess, sys, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
FIX = os.path.join(os.path.dirname(HERE), "contract", "fixtures", "providers")
sys.path.insert(0, HERE)
import plan  # noqa: E402
import providers  # noqa: E402


def raw(*p):
    return open(os.path.join(FIX, *p), "rb").read()


class Readsb(unittest.TestCase):
    def test_file_keeps_current_positions(self):
        fixes = providers.PARSE["readsb-file"](raw("readsb-file", "aircraft.json"))
        self.assertEqual([f.hex for f in fixes], ["abc123", "abc124", "abc125"])   # 75 s old and no position: out
        self.assertEqual((fixes[0].call, fixes[0].alt, fixes[0].type), ("TST101", 2500, "A320"))
        self.assertIsNone(fixes[1].alt)   # "ground"
        rows = plan.air_rows(fixes, 10.0, 20.0, 10, 6000)
        self.assertEqual([r.call for r in rows], ["TST101"])   # on the ground and above 6,000 ft: out

    def test_dump1090_names_and_a_shorter_max_age(self):
        doc = b'{"now": 1, "aircraft": [{"hex": "a1", "flight": "TST1 ", "lat": 10.0, "lon": 20.0, "altitude": 3000, "speed": 140, "track": 90, "seen_pos": 4}, {"hex": "a2", "lat": 10.0, "lon": 20.0, "altitude": 2000, "seen_pos": 30}]}'
        got = providers.PARSE["readsb-file"](doc)
        self.assertEqual([(f.hex, f.alt, f.gs, f.trk) for f in got], [("a1", 3000, 140, 90), ("a2", 2000, None, None)])
        self.assertEqual([f.hex for f in providers.PARSE["readsb-file"](doc, 15)], ["a1"])   # a source's max_seen_s

    def test_not_a_readsb_document(self):
        for bad in (b"{not json", b"[]", b'{"error":"x"}', b'{"ac": 3}'):
            self.assertIsNone(providers.PARSE["readsb"](bad), bad)
            self.assertIsNone(providers.PARSE["readsb-file"](bad), bad)

    def test_isolated_entry_finds_its_modules(self):
        # The hardened unit runs python3 -I relay.py: the relay's own modules come from its directory, not the cwd.
        out = subprocess.run([sys.executable, "-I", os.path.join(HERE, "relay.py"), "transform", "-"],
                             input=json.dumps({"adapter": {"out": {"l": "x"}}, "raw": {}}), capture_output=True,
                             text=True, cwd="/", check=True).stdout
        self.assertEqual(json.loads(out)["body"], "l=X\n")


if __name__ == "__main__":
    unittest.main()
