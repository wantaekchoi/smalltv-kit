"""relay/model.py and the contract: the golden bundles fit contract/bundle.schema.json, the made-up examples fit
contract/area.schema.json, the device's limits header is the schemas' own, and the model's names match the device's.
  cd relay && python3 -m unittest test_model.py"""
import glob, importlib.util, json, os, re, sys, unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import model  # noqa: E402


def tool(name):
    """A tools/ script as a module (tools/contract.py would shadow relay/contract.py on sys.path)."""
    spec = importlib.util.spec_from_file_location("tools_" + name, os.path.join(ROOT, "tools", name + ".py"))
    m = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(m)
    return m


schema_tool = tool("contract")   # the schema reader and the limits header


def schema(name):
    return json.load(open(os.path.join(ROOT, "contract", name), encoding="utf-8"))


class Contract(unittest.TestCase):
    def test_golden_bundles_fit_the_schema(self):
        s = schema("bundle.schema.json")
        files = glob.glob(os.path.join(ROOT, "contract/fixtures/bundle/*.json"))
        self.assertTrue(files)
        for f in files:
            raw = open(f, "rb").read()
            self.assertEqual(schema_tool.errors(json.loads(raw), s), [], f)
            self.assertLessEqual(len(raw.strip()), s["x-device"]["bodyMax"], f)

    def test_schema_reader_catches_breaks(self):
        s = schema("bundle.schema.json")
        for bad in ({"v": 0, "age": 0, "next": 60}, {"v": 1, "age": 0}, {"v": 1, "age": 0, "next": 60, "x": 1},
                    {"v": 1, "age": 0, "next": 60, "dep": [[0, "lower", 0, 0, 0, 0]]},
                    {"v": 1, "age": 0, "next": 60, "veh": [[0, 1, 2, 3, 4, 5]]}):
            self.assertNotEqual(schema_tool.errors(bad, s), [], bad)

    def test_examples_fit_the_area_schema(self):
        s = schema("area.schema.json")
        for f in glob.glob(os.path.join(HERE, "areas/*.json")):
            self.assertEqual(schema_tool.errors(json.load(open(f, encoding="utf-8")), s), [], f)

    def test_limits_header_is_current(self):
        have = open(os.path.join(ROOT, "lib/model/contract_limits.h"), encoding="utf-8").read()
        self.assertEqual(have, schema_tool.header())

    def test_modes_match_the_device(self):
        h = open(os.path.join(ROOT, "lib/model/transit.h"), encoding="utf-8").read()
        enum = re.search(r"enum Mode : uint8_t \{([^}]*)\}", h).group(1)
        names = [n.strip()[5:].lower() for n in enum.split(",") if n.strip() and n.strip() != "kModeCount"]
        self.assertEqual(tuple(names), model.MODES)
        flags = dict(re.findall(r"kFlag(\w+) = (\d+)", h))
        self.assertEqual((int(flags["Live"]), int(flags["Est"]), int(flags["Cancel"])),
                         (model.FLAG_LIVE, model.FLAG_EST, model.FLAG_CANCEL))

    def test_route_types(self):
        self.assertEqual([model.mode_of_route_type(t) for t in (0, 1, 2, 3, 4, 109, 400, 715, 1000, 7)],
                         ["tram", "subway", "rail", "bus", "ferry", "rail", "subway", "bus", "ferry", None])


if __name__ == "__main__":
    unittest.main()
