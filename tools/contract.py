"""The device's contract constants, made from the contract's schemas (docs/adr/0010-one-model-clean-architecture.md 2.11):
contract/bundle.schema.json and contract/area.schema.json are the one source; lib/model/contract_limits.h is this
script's output, committed, and never edited by hand. Also the small JSON Schema reader the relay's and the area tool's
tests check documents with (the subset the two schemas use). stdlib only.
  python3 tools/contract.py write    rewrite lib/model/contract_limits.h
  python3 tools/contract.py check    fail when it differs from the schemas (make boundary)
  python3 tools/contract.py validate SCHEMA FILE...   check documents against a schema"""
import json, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "lib/model/contract_limits.h")


def load(name):
    return json.load(open(os.path.join(ROOT, "contract", name), encoding="utf-8"))


def limits():
    b, a = load("bundle.schema.json"), load("area.schema.json")
    dev, p = b["x-device"], b["properties"]
    built = a["$defs"]["built"]["properties"]
    route = built["routes"]["items"]["properties"]
    return [
        ("kBodyMax", dev["bodyMax"], "bytes of one bundle"),
        ("kTextSlots", dev["textSlots"], "distinct short texts in one bundle"),
        ("kTextLen", b["$defs"]["label"]["oneOf"][1]["maxLength"], "bytes of one text, without its NUL"),
        ("kNextMinS", dev["nextMinS"], "the shortest wait the device takes from next"),
        ("kNextMaxS", dev["nextMaxS"], "the longest"),
        ("kNextDefaultS", dev["nextDefaultS"], "the wait without one"),
        ("kRouteMax", dev["routeMax"], "routes the device keeps (map routes and board routes)"),
        ("kVehMax", p["veh"]["maxItems"], "vehicles on tracks in one bundle"),
        ("kAirMax", p["air"]["maxItems"], "aircraft in one bundle"),
        ("kDepMax", p["dep"]["maxItems"], "departures in one bundle"),
        ("kBoardMax", p["dep"]["items"]["prefixItems"][2]["maximum"] + 1, "stops on the board"),
        ("kMapRouteMax", a["$defs"]["line_mode"]["properties"]["routes"]["maxItems"], "routes drawn on the map, per mode"),
        ("kStopMax", route["stops"]["maxItems"], "stops of the map's routes, all together"),
        ("kPtMax", route["track"]["maxItems"], "track points of the map's routes, all together"),
        ("kLabelMax", built["labels"]["maxItems"], "labels in the area pack"),
    ]


def header():
    lines = ["#pragma once", "#include <stdint.h>", "",
             "// Made by tools/contract.py from contract/bundle.schema.json and contract/area.schema.json: edit those.", ""]
    for name, val, why in limits():
        lines.append("static constexpr uint16_t %s = %d;   // %s" % (name, val, why))
    return "\n".join(lines) + "\n"


# --- a JSON Schema subset: type, enum, const, properties, required, additionalProperties, propertyNames, items,
# prefixItems, minItems, maxItems, minimum, maximum, minLength, maxLength, pattern, oneOf, minProperties, $ref ---

TYPES = {"object": dict, "array": list, "string": str, "boolean": bool, "null": type(None)}


def _is(v, t):
    if t == "integer":
        return isinstance(v, int) and not isinstance(v, bool)
    if t == "number":
        return isinstance(v, (int, float)) and not isinstance(v, bool)
    return isinstance(v, TYPES[t])


def _ref(root, ref):
    node = root
    for part in ref.lstrip("#/").split("/"):
        node = node[part]
    return node


def errors(doc, schema, root=None, at="$"):
    root = root or schema
    if "$ref" in schema:
        return errors(doc, _ref(root, schema["$ref"]), root, at)
    out = []
    t = schema.get("type")
    if t and not _is(doc, t):
        return ["%s: not %s" % (at, t)]
    if "enum" in schema and doc not in schema["enum"]:
        out.append("%s: %r not in %s" % (at, doc, schema["enum"]))
    if "const" in schema and doc != schema["const"]:
        out.append("%s: not %r" % (at, schema["const"]))
    if "oneOf" in schema:
        ok = [s for s in schema["oneOf"] if not errors(doc, s, root, at)]
        if len(ok) != 1:
            out.append("%s: matches %d of oneOf" % (at, len(ok)))
    if isinstance(doc, (int, float)) and not isinstance(doc, bool):
        if "minimum" in schema and doc < schema["minimum"]:
            out.append("%s: %s < %s" % (at, doc, schema["minimum"]))
        if "maximum" in schema and doc > schema["maximum"]:
            out.append("%s: %s > %s" % (at, doc, schema["maximum"]))
    if isinstance(doc, str):
        if len(doc) > schema.get("maxLength", len(doc)) or len(doc) < schema.get("minLength", 0):
            out.append("%s: length %d" % (at, len(doc)))
        if "pattern" in schema and not re.search(schema["pattern"], doc):
            out.append("%s: %r does not match %s" % (at, doc, schema["pattern"]))
    if isinstance(doc, list):
        if len(doc) > schema.get("maxItems", len(doc)) or len(doc) < schema.get("minItems", 0):
            out.append("%s: %d items" % (at, len(doc)))
        pre = schema.get("prefixItems", [])
        for i, v in enumerate(doc):
            s = pre[i] if i < len(pre) else schema.get("items")
            if s:
                out += errors(v, s, root, "%s[%d]" % (at, i))
    if isinstance(doc, dict):
        props = schema.get("properties", {})
        for k in schema.get("required", []):
            if k not in doc:
                out.append("%s: no %s" % (at, k))
        if len(doc) < schema.get("minProperties", 0):
            out.append("%s: too few properties" % at)
        for k, v in doc.items():
            if "propertyNames" in schema:
                out += errors(k, schema["propertyNames"], root, "%s.%s(name)" % (at, k))
            if k in props:
                out += errors(v, props[k], root, "%s.%s" % (at, k))
            elif schema.get("additionalProperties") is False:
                out.append("%s: unknown %s" % (at, k))
            elif isinstance(schema.get("additionalProperties"), dict):
                out += errors(v, schema["additionalProperties"], root, "%s.%s" % (at, k))
    return out


def main(argv):
    if argv[:1] == ["write"]:
        open(OUT, "w", encoding="utf-8").write(header())
        print("contract: wrote lib/model/contract_limits.h")
    elif argv[:1] == ["check"]:
        have = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
        if have != header():
            print("contract: lib/model/contract_limits.h differs from contract/*.schema.json (python3 tools/contract.py write)")
            return 1
        print("contract: ok")
    elif argv[:1] == ["validate"] and len(argv) >= 3:
        schema = json.load(open(argv[1], encoding="utf-8"))
        bad = 0
        for f in argv[2:]:
            for e in errors(json.load(open(f, encoding="utf-8")), schema):
                bad += 1
                print("%s: %s" % (f, e))
        return 1 if bad else 0
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
