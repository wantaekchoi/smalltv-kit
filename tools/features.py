# Features (docs/adr/0005-feature-modules.md). Reads custom_features (a name = the kit's features/<name>/, an entry with
# "/" = that directory, relative to the project: the kit, or a personal project with the kit in a subdirectory,
# docs/make/personal.md) and writes the tables the core walks:
#   features_pure.cpp  kComponents[] (the core's rect and clock, each feature's components in list order, the core's
#                      picture): every build has it, the device, pio test -e native, the studio's wasm, the goldens
#                      and kFaces[] (the built-in faces: the first feature face is the default screen, then the core's
#                      clock, then the other feature faces)
#   features_gen.cpp   kFeatures[]: every feature with a feature.cpp (device code), and kFeatureComps[] (first, count of
#                      its components in kComponents[]), the device only
#   features_gen.h     the faces as macros for the settings page (src/net/web_page.cpp)
#   screen.schema.json tools/screen.schema.in with each feature's schema.json $defs
# A feature directory: schema.json (an object: one $defs entry per component it adds, the key is the "t"),
# any .cpp (portable: no Arduino, built everywhere), feature.cpp (the device part, defines feature_<name>), feature.py
# (a PlatformIO pre script of its own, run before the device build: e.g. a generated header in $BUILD_DIR) and
# feature.json (what the generator needs that is not code), every part optional:
#   "asset": {"name": n, "max": px}   claims the picture file slot kAssetFeature (asset.h): /<n>.stv, POST /api/asset
#                                     part n, at most px wide and high. One feature in a build may claim it.
#   "face": label                     face.json in the directory is a built-in face (rotation, settings page button)
#   "faces": {name: label}            more built-in faces, right after "face": face_<name>.json in the directory each
#   "frame": bytes                    its part of each Frame (Frame.data at kFrameOff_<name>, render.h kFrameDataB)
#   "note": html                      put after the face buttons on the settings page
#   "needs": [names]                  features that must be in the same list (the build fails without them)
#   "desc": text                      one line for the studio's feature picker (vscode/src/features.ts)
#
# As a PlatformIO pre script it builds the sources and writes the tables into .pio/features/<build dir id>/ (the schema
# into $BUILD_DIR). From the shell (scripts/):
#   python3 tools/features.py sh DIR      writes DIR/features_pure.cpp; prints FEAT_INC and FEAT_SRC for sh eval
#   python3 tools/features.py schema FILE writes the schema for [kit] custom_features (docs/reference/screen.schema.json)
#   python3 tools/features.py page        prints features_gen.h's macros as JSON (test/page/)
#   python3 tools/features.py list        prints [kit] custom_features' names (scripts/boundary.sh --builds)
# SMALLTV_FEATURES (environment), when set, replaces an env's custom_features for one build (boundary.sh --builds), and
# [kit]'s for sh/schema/page/list; SMALLTV_PROJECT is then the directory its "/" entries are relative to (default: the kit).
import configparser, hashlib, json, os, re, sys

NAME = re.compile(r"^[a-z][a-z0-9_]{0,14}$")   # fits Feature::name
COMP = re.compile(r"^[a-z][a-z0-9_]{0,15}$")   # fits Component::name, a C identifier
CORE_HEAD = ["rect", "clock"]
CORE_TAIL = ["picture"]
CORE_DEFAULT = []   # the core brings no default screen: the first feature face is it (else the clock)
CORE_CLOCK = ("clock", "시계", "docs/screens/clock.json")
# The built-in layouts (screen_file.h Layout): named slots a screen file's "layout" picks and an item's "slot" names.
# One source: the parser's table (features_pure.cpp kLayouts[]) and the schema ($defs layout, slot) are made from it.
LAYOUTS = [
    ("full", [("main", (0, 0, 240, 230))]),   # slots hold what is read: rows 0..229 (render.h kSafeH)
    ("halves", [("top", (0, 0, 240, 115)), ("bottom", (0, 115, 240, 115))]),
    ("bands", [("top", (0, 0, 240, 32)), ("main", (0, 32, 240, 166)), ("bottom", (0, 198, 240, 32))]),
]
try:
    HERE = os.path.dirname(os.path.abspath(__file__))
except NameError:   # run by SCons (PlatformIO): set from PROJECT_DIR below
    HERE = None


def fail(msg):
    raise SystemExit("features.py: " + msg)


def entries(raw):
    return [e.strip() for e in raw.replace("\n", ",").split(",") if e.strip()]


def resolve(root, names, project=None):
    """[{name, dir, comps, defs}] in list order. root: the kit; project: where "/" entries start (default root)."""
    out = []
    for e in names:
        d = os.path.normpath(os.path.join(project or root, e) if "/" in e else os.path.join(root, "features", e))
        name = os.path.basename(d)
        if not NAME.match(name):
            fail("feature name %r must match %s" % (name, NAME.pattern))
        if not os.path.isdir(d):
            fail("no directory %s for feature %s" % (d, e))
        if any(f["name"] == name for f in out):
            fail("feature %s listed twice" % name)
        comps, defs = [], ""
        sp = os.path.join(d, "schema.json")
        if os.path.isfile(sp):
            text = open(sp, encoding="utf-8").read()
            try:
                comps = list(json.loads(text))
            except ValueError as err:
                fail("%s: %s" % (sp, err))
            body = text.strip().split("\n")[1:-1]   # the members, as written (the schema keeps its layout)
            defs = "\n".join(body) + ",\n" if body else ""
        meta = {}
        mp = os.path.join(d, "feature.json")
        if os.path.isfile(mp):
            try:
                meta = json.load(open(mp, encoding="utf-8"))
            except ValueError as err:
                fail("%s: %s" % (mp, err))
        out.append({"name": name, "dir": d, "comps": comps, "defs": defs, "meta": meta})
    for f in out:
        miss = [n for n in f["meta"].get("needs", []) if not any(g["name"] == n for g in out)]
        if miss:
            fail("feature %s needs %s in custom_features" % (f["name"], ", ".join(miss)))
    return out


def components(feats):
    names = list(CORE_HEAD)
    for f in feats:
        for c in f["comps"]:
            if not COMP.match(c):
                fail("component name %r (feature %s) must match %s" % (c, f["name"], COMP.pattern))
            if c in names or c in CORE_TAIL:
                fail("component %s (feature %s) is already in the table" % (c, f["name"]))
            names.append(c)
    return names + CORE_TAIL


def asset(feats):
    """(name, max px) of the feature asset slot, ("", 0) when no feature claims it."""
    claims = [(f["name"], f["meta"]["asset"]) for f in feats if "asset" in f["meta"]]
    if len(claims) > 1:
        fail("features %s all claim the one asset slot" % ", ".join(n for n, _ in claims))
    if not claims:
        return "", 0
    a = claims[0][1]
    if not COMP.match(a.get("name", "")) or not 0 < a.get("max", 0) <= 240:
        fail("feature %s: asset needs a name like %s and max 1..240" % (claims[0][0], COMP.pattern))
    return a["name"], a["max"]


def faces(root, feats):
    """[(name, label, json text)]: the default face, the clock, the rest."""
    mine = []
    for f in feats:
        if "face" in f["meta"]:
            mine.append((f["name"], f["meta"]["face"], os.path.join(f["dir"], "face.json")))
        mine += [(n, l, os.path.join(f["dir"], "face_%s.json" % n)) for n, l in f["meta"].get("faces", {}).items()]
    core = [(n, l, os.path.join(root, p)) for n, l, p in CORE_DEFAULT]
    first = (core + mine)[:1]
    out = []
    for n, label, path in first + [(CORE_CLOCK[0], CORE_CLOCK[1], os.path.join(root, CORE_CLOCK[2]))] + (core + mine)[1:]:
        if not NAME.match(n) or any(n == o[0] for o in out):
            fail("face name %r must match %s and be the only one" % (n, NAME.pattern))
        if not os.path.isfile(path):
            fail("face %s: no %s" % (n, path))
        js = open(path, encoding="utf-8").read().rstrip("\r\n")
        if len(js) >= 2048 or "'" in js or "\\" in js or "\n" in js:
            fail("face %s: %s must be one line under 2048 bytes without ' or \\ (the page quotes it)" % (n, path))
        if len(label.encode()) > 31 or "'" in label or "<" in label:
            fail("face %s: label %r must be under 32 bytes, no ' or <" % (n, label))
        out.append((n, label, js))
    return out


def c_str(t):
    return '"%s"' % t.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n")


def page_macros(root, feats):
    fs = faces(root, feats)
    return {
        "FACES_BUTTONS": "".join("<button onclick=\"face('%s')\">%s</button>" % (n, l) for n, l, _ in fs),
        "FACES_CHECKS": "".join("<label><input type=checkbox id=rf_%s checked disabled>%s</label>" % (n, l) for n, l, _ in fs),
        "FACES_JS": ",".join("%s:'%s'" % (n, js) for n, _, js in fs),
        "FACES_NAMES": ",".join("%s:'%s'" % (n, l) for n, l, _ in fs),
        "FACES_NOTES": "".join(f["meta"].get("note", "") for f in feats),
    }


def gen_header(root, feats):
    lines = ["// Generated by tools/features.py from custom_features. Do not edit.", "#pragma once"]
    lines += ["#define %s %s" % (k, c_str(v)) for k, v in page_macros(root, feats).items()]
    return "\n".join(lines + [""])


def gen_pure(root, feats):
    names = components(feats)
    an, amax = asset(feats)
    lines = ["// Generated by tools/features.py from custom_features. Do not edit.", '#include "render.h"', '#include "asset.h"',
             'extern const char kAssetName[kAssetIds][16] PROGMEM = {"%s", "picture"};' % an,
             "extern const uint16_t kAssetMaxPx[kAssetIds] PROGMEM = {%d, kAssetMaxW};" % amax]
    for c in names:
        lines.append("extern const Component component_%s PROGMEM;" % c)
    lines.append("const Component* const kComponents[] PROGMEM = {")
    for c in names:
        lines.append("    &component_%s," % c)
    lines += ["};", "extern const uint8_t kComponentsN PROGMEM = sizeof kComponents / sizeof *kComponents;",
              'static_assert(sizeof kComponents / sizeof *kComponents < 32, "the parser keeps a bit per component");']
    lines += ['#include "face_rotate.h"', '#include "screen_file.h"']
    fs = faces(root, feats)
    for i, (n, label, js) in enumerate(fs):
        lines.append("%s[] PROGMEM = %s;" % ("extern const char kScreenDefault" if i == 0 else "static const char kFace_" + n, c_str(js)))
    lines.append("extern const Face kFaces[] PROGMEM = {")
    for i, (n, label, js) in enumerate(fs):
        lines.append('    {"%s", %s, %s},' % (n, c_str(label), "kScreenDefault" if i == 0 else "kFace_" + n))
    lines += ["};", "extern const uint8_t kFacesN PROGMEM = %d;" % len(fs),
              'static_assert(%d <= 32, "Settings::rotateFaces keeps a bit per face");' % len(fs)]
    lines.append("extern const Layout kLayouts[] PROGMEM = {")
    for n, slots in LAYOUTS:
        lines.append('    {"%s", %d, {%s}},' % (n, len(slots), ", ".join('{"%s", {%d, %d, %d, %d}}' % ((sn,) + r) for sn, r in slots)))
    lines += ["};", "extern const uint8_t kLayoutsN PROGMEM = %d;" % len(LAYOUTS)]
    off = 0
    for f in feats:
        if "frame" in f["meta"]:
            lines.append("extern const uint8_t kFrameOff_%s PROGMEM = %d;" % (f["name"], off))
            off += (int(f["meta"]["frame"]) + 3) // 4 * 4
    if off:
        lines.append('static_assert(%d <= kFrameDataB, "the features\' frame parts fit Frame.data");' % off)
    lines.append("")
    return "\n".join(lines)


def gen_device(root, feats):
    has = [f["name"] for f in feats if os.path.isfile(os.path.join(f["dir"], "feature.cpp"))]
    lines = ["// Generated by tools/features.py from custom_features. Do not edit.",
             '#include "%s"' % os.path.join(root, "src", "feature_api.h")]
    lines += ["extern const Feature feature_%s PROGMEM;" % n for n in has]
    refs = ", ".join("&feature_%s" % n for n in has) or "nullptr"
    first, comps = len(CORE_HEAD), {}
    for f in feats:   # each feature's components in kComponents[] (features_pure.cpp's order)
        comps[f["name"]] = (first, len(f["comps"]))
        first += len(f["comps"])
    rng = ", ".join("{%d, %d}" % comps[n] for n in has) or "{0, 0}"
    lines += ["const Feature* const kFeatures[] PROGMEM = {%s};" % refs, "extern const uint8_t kFeaturesN PROGMEM = %d;" % len(has),
              "extern const uint8_t kFeatureComps[][2] PROGMEM = {%s};" % rng, ""]
    return "\n".join(lines)


def gen_schema(feats):
    t = open(os.path.join(HERE, "screen.schema.in"), encoding="utf-8").read()
    one = ", ".join('{ "$ref": "#/$defs/%s" }' % c for c in components(feats))
    lay = json.dumps({n: {sn: list(r) for sn, r in slots} for n, slots in LAYOUTS})
    names = json.dumps([n for n, _ in LAYOUTS])
    slots = json.dumps(sorted({sn for _, sl in LAYOUTS for sn, _ in sl}))
    return (t.replace("@ONEOF@", one).replace("@DEFS@", "".join(f["defs"] for f in feats))
            .replace("@LAYOUTS@", names).replace("@SLOTS@", slots).replace("@SLOTRECTS@", lay))


def pure_sources(feats):
    return [os.path.join(f["dir"], n) for f in feats for n in sorted(os.listdir(f["dir"]))
            if n.endswith(".cpp") and n != "feature.cpp"]


def write(path, text):
    if not os.path.isfile(path) or open(path, encoding="utf-8").read() != text:
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)


def kit_list(root):
    cp = configparser.ConfigParser(interpolation=None, inline_comment_prefixes=(";",))
    cp.read(os.path.join(root, "platformio.ini"), encoding="utf-8")
    return entries(cp.get("kit", "custom_features", fallback=""))


def cli(argv):
    root = os.path.dirname(HERE)
    raw = os.environ.get("SMALLTV_FEATURES")
    feats = resolve(root, kit_list(root) if raw is None else entries(raw), os.environ.get("SMALLTV_PROJECT"))
    if argv[1:] == ["list"]:
        print(" ".join(f["name"] for f in feats))
        return
    if argv[1:] == ["page"]:
        print(json.dumps(page_macros(root, feats), ensure_ascii=False))
        return
    if len(argv) != 3 or argv[1] not in ("sh", "schema"):
        fail("usage: features.py sh DIR | schema FILE | page")
    if argv[1] == "schema":
        write(argv[2], gen_schema(feats))
        return
    os.makedirs(argv[2], exist_ok=True)
    write(os.path.join(argv[2], "features_pure.cpp"), gen_pure(root, feats))
    # the libraries the features build on (lib/model, lib/transit: platformio.ini [kit] lib_deps), with the features
    libs = [os.path.join(root, "lib", n) for n in ("model", "transit")]
    inc = " ".join("-iquote %s" % os.path.relpath(d, root) for d in libs + [f["dir"] for f in feats])
    lsrc = sorted(os.path.join(d, n) for d in libs for n in os.listdir(d) if n.endswith(".cpp"))
    src = " ".join([os.path.relpath(p, root) for p in lsrc + pure_sources(feats)] + [os.path.join(argv[2], "features_pure.cpp")])
    print("FEAT_INC='%s'\nFEAT_SRC='%s'" % (inc, src))


try:
    Import("env")  # noqa: F821
except NameError:
    env = None

if env is None:
    if __name__ == "__main__":
        cli(sys.argv)
else:
    root = os.path.normpath(os.path.join(env.subst("$PROJECT_SRC_DIR"), ".."))   # the kit ([kit] custom_kit_dir)
    HERE = os.path.join(root, "tools")
    raw = os.environ.get("SMALLTV_FEATURES")
    feats = resolve(root, entries(env.GetProjectOption("custom_features", "") if raw is None else raw), env["PROJECT_DIR"])
    # Generated sources live under the project's .pio, one directory per build dir: src/'s filter takes them from
    # there (a source under the build dir would be its own variant dir when build_dir is moved, e.g. --builds).
    bd = env.subst("$BUILD_DIR")
    gen = os.path.join(env.subst("$PROJECT_WORKSPACE_DIR"), "features", hashlib.sha1(bd.encode()).hexdigest()[:10])
    os.makedirs(gen, exist_ok=True)
    for f in feats:
        env.Append(CCFLAGS=["-iquote", f["dir"]])
    write(os.path.join(gen, "features_pure.cpp"), gen_pure(root, feats))
    if "arduino" in env.get("PIOFRAMEWORK", []):
        write(os.path.join(gen, "features_gen.cpp"), gen_device(root, feats))
        write(os.path.join(gen, "features_gen.h"), gen_header(root, feats))
        env.Append(CPPPATH=[gen])
        for f in feats:
            if os.path.isfile(os.path.join(f["dir"], "feature.py")):
                env.SConscript(os.path.join(f["dir"], "feature.py"), exports="env")
        write(os.path.join(bd, "screen.schema.json"), gen_schema(feats))
        # Built with src/ (build_src_filter), so the sources get the framework libraries src/ gets (the boards do the same).
        src = env.subst("$PROJECT_SRC_DIR")
        flt = env.get("SRC_FILTER") or ["+<*>"]
        flt = [flt] if isinstance(flt, str) else list(flt)
        env.Replace(SRC_FILTER=flt + ["+<%s/>" % os.path.relpath(d, src) for d in [f["dir"] for f in feats] + [gen]])
    else:   # pio test -e native: the portable sources and the component table, next to lib/core
        env.Append(CPPPATH=[os.path.join(root, "lib", "core", "src")])
        for f in feats:
            env.BuildSources(os.path.join("$BUILD_DIR", "feature_" + f["name"]), f["dir"], "+<*> -<feature.cpp>")
        env.BuildSources(os.path.join("$BUILD_DIR", "features_gen"), gen, "-<*> +<features_pure.cpp>")
