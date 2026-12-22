"""The kit's layers and their include rule (docs/adr/0010-one-model-clean-architecture.md 2.1), the one source of both.
LAYERS maps a path to a layer; an inner layer never includes or imports an outer one, and each layer takes only the
system headers and Python modules listed for it. Region and provider names stay out of the device model and the relay
core (they live in relay/providers/ and the settings files). The diagrams in docs/reference/architecture.md between the
<!-- generated:layers --> and <!-- generated:deps --> marks are made from the same table and the same reading, a part
(PARTS) a node; the three trees (treekit, treefirmware, treerelay) are made from the directories git lists
(SUBSYSTEMS), a directory a node, no node under two parents; every diagram there asks its question just above it and has at most 12 nodes.
  python3 scripts/arch.py            check the rules (make boundary)
  python3 scripts/arch.py --check    the rules, and the committed diagrams match the code
  python3 scripts/arch.py --write    rewrite the generated diagrams (make archdoc)
  python3 scripts/arch.py --selftest a made-up tree breaks each rule once; a diagram past 12 nodes or without its
                                     question fails
stdlib only."""
import ast, fnmatch, os, re, shutil, subprocess, sys, tempfile

# First match wins. Paths not listed (test/, scripts/, docs/) have no layer and are not checked.
LAYERS = [
    ("*/test_*.py", None),
    ("lib/model/*", 1),
    ("relay/model.py", 1),
    ("lib/core/*", 2),
    ("lib/transit/*", 2),
    ("relay/plan.py", 2),
    ("features/*/feature.cpp", 3),
    ("features/*/feature.py", 4),
    ("features/transit/pack.*", 3),
    ("features/transit/bundle.*", 3),
    ("features/*", 2),
    ("relay/contract.py", 3),
    ("relay/providers/*", 3),
    ("src/*", 4),
    ("boards/*", 4),
    ("relay/*", 4),
    ("studio/*", 4),
    ("tools/*", 4),
    ("vscode/*", 4),
]
NAMES = {1: "L1 entities", 2: "L2 use cases", 3: "L3 interface adapters", 4: "L4 frameworks and drivers"}
# What the core opens to features and boards (docs/adr/0010-one-model-clean-architecture.md 2.1): L3 may include these.
CONTRACT = {"src/feature_api.h", "src/board_api.h", "src/net/write_guard.h"}
L1_C = {"stdint.h", "stddef.h", "string.h", "math.h"}
# L2 adds <pgmspace.h> (a placement in flash; native and wasm have stubs) and the rest of the C library lib/core uses.
L2_C = L1_C | {"pgmspace.h", "stdio.h", "stdlib.h", "stdbool.h", "limits.h", "time.h", "errno.h", "stdarg.h"}
# L3 adds the framework headers the contract's own calls need: the web server feature_api.h hands out (it pulls in
# Arduino.h) and the file system the core mounts for features. L4: no limit.
L3_C = L2_C | {"Arduino.h", "ESP8266WebServer.h", "LittleFS.h", "FS.h"}
# Headers the build writes (not in the tree): the layer they act as.
GENERATED = {"contract_limits.h": 1, "companion_sprite.h": 1, "feeds_secret.h": 3,
             "transit_secret.h": 3, "build_info.h": 4, "features_gen.h": 4, "wifi_qr.h": 4}
# Python imports, an allowlist per layer: the standard modules the code needs; nothing that reaches the network or
# files (io is there for StringIO and BytesIO: io.open is refused below).
PY_L1 = {"__future__", "math", "dataclasses", "typing"}
PY_L2 = PY_L1 | {"json", "zlib", "csv", "io"}
PY_L3 = PY_L2 | {"zipfile", "struct", "re", "datetime", "ast", "operator"}
PY_DENY_CALLS = {"open", "__import__", "exec", "eval", "compile", "getattr", "setattr", "globals", "vars", "breakpoint",
                 "input"}
# Module attributes that open files: io.open(...), os.open(...) and their kind.
PY_FILE_MODULES = {"io", "os", "builtins", "codecs", "gzip", "bz2", "lzma", "shutil", "pathlib", "tempfile"}
# Region and provider names: only relay/providers/ and settings files may hold them.
REGION_FILES = ["lib/*", "features/transit/*", "relay/model.py", "relay/plan.py", "relay/contract.py"]
REGION = re.compile(r"seoul|korail|\bktx\b|\bitx\b|line ?1\b|경부|서울|코레일|adsb|mbta|topis|kr[-_]bus|readsb|hexdb|dump1090",
                    re.I)
SRC_EXT = (".h", ".hpp", ".cpp", ".c", ".py")


def layer(rel):
    return next((n for pat, n in LAYERS if fnmatch.fnmatch(rel, pat)), None)


def tracked(root):
    try:
        out = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"], cwd=root,
                             capture_output=True, text=True, check=True).stdout
        files = [f for f in out.split("\0") if f]
    except (OSError, subprocess.CalledProcessError):
        files = [os.path.relpath(os.path.join(d, f), root).replace(os.sep, "/")
                 for d, _, fs in os.walk(root) for f in fs]
    return sorted(f for f in files if f.endswith(SRC_EXT) and os.path.isfile(os.path.join(root, f)))


def resolver(files):
    by_name = {}
    for f in files:
        by_name.setdefault(os.path.basename(f), []).append(f)
    fs = set(files)

    def resolve(src, name):
        for cand in (os.path.normpath(os.path.join(os.path.dirname(src), name)), "src/" + name, "lib/core/src/" + name):
            if cand.replace(os.sep, "/") in fs:
                return cand.replace(os.sep, "/")
        hits = [h for h in by_name.get(os.path.basename(name), []) if h.endswith(name) and layer(h)]
        return hits[0] if hits else None
    return resolve


INC = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]')


def cpp_edges(root, rel):
    out = []
    for n, line in enumerate(open(os.path.join(root, rel), encoding="utf-8", errors="replace"), 1):
        m = INC.match(line)
        if m:
            out.append((n, m.group(1) == "<", m.group(2)))
    return out


def py_calls(root, rel):
    """(line, what) of the ways round the import rule: a call to a bare builtin name, a file module's attribute
    (io.open), and any use of __builtins__ or builtins."""
    try:
        tree = ast.parse(open(os.path.join(root, rel), encoding="utf-8").read())
    except SyntaxError:
        return []
    out = []
    for n in ast.walk(tree):
        if isinstance(n, ast.Call) and isinstance(n.func, ast.Name):
            out.append((n.lineno, n.func.id))
        elif isinstance(n, ast.Attribute) and isinstance(n.value, ast.Name) and n.value.id in PY_FILE_MODULES:
            out.append((n.lineno, "%s.%s" % (n.value.id, n.attr)))
        elif isinstance(n, ast.Name) and n.id in ("__builtins__", "builtins"):
            out.append((n.lineno, n.id))
    return out


def py_edges(root, rel):
    try:
        tree = ast.parse(open(os.path.join(root, rel), encoding="utf-8").read())
    except SyntaxError as e:
        return [(e.lineno or 0, "?syntax")]
    out = []
    for node in ast.walk(tree):
        if isinstance(node, ast.Import):
            out += [(node.lineno, a.name) for a in node.names]
        elif isinstance(node, ast.ImportFrom):
            mod = "." * node.level + (node.module or "")
            if node.level and not node.module:
                out += [(node.lineno, "." + a.name) for a in node.names]
            else:
                out.append((node.lineno, mod))
    return out


def py_local(rel, mod, have):
    """The relay module (path) a relay or studio file imports, or None for the standard library. Relay files and
    studio/area.py put relay/ on sys.path, so a bare name is relay/<name>."""
    if not rel.startswith(("relay/", "studio/")):
        return None
    parts = mod.lstrip(".").split(".")
    bases = [os.path.dirname(rel)] if mod.startswith(".") else ["relay"]
    for b in bases:
        for k in range(len(parts), 0, -1):
            c = b + "/" + "/".join(parts[:k])
            for f in (c + ".py", c + "/__init__.py"):
                if f in have:
                    return f
    return None


def scan(root):
    """(problems, edges): problems as 'file:line: message', edges as (from file, to file)."""
    files = tracked(root)
    have = set(files)
    resolve = resolver(files)
    probs, edges = [], []
    for rel in files:
        L = layer(rel)
        if L is None:
            continue
        if rel.endswith(".py"):
            for n, mod in py_edges(root, rel):
                if mod == "?syntax":
                    probs.append("%s:%d: does not parse" % (rel, n))
                    continue
                top = mod.lstrip(".").split(".")[0]
                local = py_local(rel, mod, have)
                if local:
                    edges.append((rel, local))
                    tl = layer(local)
                    if tl and tl > L:
                        probs.append("%s:%d: L%d imports %s (L%d)" % (rel, n, L, mod, tl))
                    continue
                if L <= 3 and top not in {1: PY_L1, 2: PY_L2, 3: PY_L3}[L]:
                    probs.append("%s:%d: L%d imports %s" % (rel, n, L, mod))
            if L <= 3:
                for n, name in py_calls(root, rel):
                    if name in PY_DENY_CALLS:
                        probs.append("%s:%d: L%d calls %s()" % (rel, n, L, name))
                    elif "." in name and name not in ("io.StringIO", "io.BytesIO", "io.TextIOWrapper"):
                        probs.append("%s:%d: L%d uses %s" % (rel, n, L, name))
                    elif name in ("__builtins__", "builtins"):
                        probs.append("%s:%d: L%d uses %s" % (rel, n, L, name))
        else:
            for n, angle, name in cpp_edges(root, rel):
                if angle:
                    if L == 1 and name not in L1_C or L == 2 and name not in L2_C or L == 3 and name not in L3_C:
                        probs.append("%s:%d: L%d includes <%s>" % (rel, n, L, name))
                    continue
                to = resolve(rel, name)
                if to is None:
                    tl = GENERATED.get(os.path.basename(name))
                    if tl is None:
                        if L <= 3:
                            probs.append('%s:%d: L%d includes "%s", found nowhere' % (rel, n, L, name))
                        continue
                else:
                    edges.append((rel, to))
                    tl = layer(to)
                    if tl is None:
                        continue
                    if L == 3 and to in CONTRACT:
                        continue
                if tl > L:
                    probs.append('%s:%d: L%d includes "%s" (L%d)' % (rel, n, L, name, tl))
        if any(fnmatch.fnmatch(rel, p) for p in REGION_FILES):
            for n, line in enumerate(open(os.path.join(root, rel), encoding="utf-8", errors="replace"), 1):
                m = REGION.search(line)
                if m:
                    probs.append("%s:%d: region or provider name %r (relay/providers/ and settings only)" % (rel, n, m.group(0)))
    return probs, edges


def module(rel):
    p = rel.split("/")
    if p[0] in ("lib", "features") and len(p) > 2:
        if p[0] == "features" and p[-1] in ("feature.cpp", "feature.py"):
            return "features/%s/%s" % (p[1], p[-1])
        return "%s/%s" % (p[0], p[1])
    if rel in CONTRACT:
        return rel
    if p[0] == "relay":
        return "relay/providers" if p[1] == "providers" else rel
    return p[0]


# The diagrams' parts (docs/reference/architecture.md): each layered file falls in one, first match wins; a part is drawn as one
# node, its plain name first and its paths in small text. {n} and {names}: how many and which features or providers
# it holds. A new path outside every part fails --check, so the table follows the code.
PARTS = [
    ("model", "Transit model", "lib/model, relay/model.py", ["lib/model/*", "relay/model.py"]),
    ("core", "Screen core", "lib/core", ["lib/core/*"]),
    ("adapt", "Device adapters", "feature.cpp, transit pack and bundle",
     ["features/*/feature.cpp", "features/transit/pack.*", "features/transit/bundle.*"]),
    ("logic", "Transit logic", "lib/transit, features/transit, relay/plan.py",
     ["lib/transit/*", "relay/plan.py", "features/transit/*.cpp", "features/transit/*.h"]),
    ("pc", "PC tools", "studio, tools, vscode, feature.py",
     ["features/*/feature.py", "studio/*", "tools/*", "vscode/*"]),
    ("scenes", "{n} screen features ({names})", "features/*", ["features/*"]),
    ("providers", "Providers ({names}), bundle format", "relay/ providers, contract.py",
     ["relay/providers/*", "relay/contract.py"]),
    ("contract", "Core's contract", "L3 may use it: src/ feature_api.h, board_api.h, write_guard.h", sorted(CONTRACT)),
    ("shell", "Firmware shell", "src, boards", ["src/*", "boards/*"]),
    ("server", "Relay server", "relay/relay.py", ["relay/*"]),
]
DIAGRAM_NODES_MAX = 12
# The module tree: kit -> subsystem -> directory, top-down, from the directories git lists. A subsystem is the directories
# it owns; SUPPORT are the top-level directories that are not code (a new top-level directory in neither fails --check).
SUBSYSTEMS = [("firmware", ["src", "boards", "lib", "features"]), ("relay", ["relay"]), ("studio", ["studio"]),
              ("tools", ["tools", "scripts", "vscode"])]
# personal/ is a private copy's own directory (docs/make/personal.md): never in the kit, allowed where it is
SUPPORT = {"docs", "test", "contract", "assets", "licenses", ".github", ".githooks", "personal"}
NAMES_MAX = 7
# Narrow boxes and tight gaps: the diagrams fit a phone's width.
INIT = '%%{init: {"flowchart": {"wrappingWidth": 110, "nodeSpacing": 16, "rankSpacing": 40, "padding": 6, "subGraphTitleMargin": {"top": 4, "bottom": 14}}}}%%'
# The order the reference diagram lists its parts in: Mermaid lays this one out with no arrow crossing a box.
REF_ORDER = ["shell", "contract", "scenes", "core", "adapt", "logic", "model", "providers", "server", "pc"]


def part(rel):
    return next((k for k, _, _, pats in PARTS if any(fnmatch.fnmatch(rel, p) for p in pats)), None)


def part_labels(files):
    names = {}
    for f in files:
        k, p = part(f), f.split("/")
        if k == "scenes" and len(p) > 2:
            names.setdefault(k, set()).add(p[1])
        elif k == "providers" and f.startswith("relay/providers/") and not p[-1].startswith("_"):
            names.setdefault(k, set()).add(p[-1].rsplit(".", 1)[0].replace("_", "-"))
    out = {}
    for k, plain, path, _ in PARTS:
        ns = sorted(names.get(k, ()))
        shown = ", ".join(ns[:2]) + (", …" if len(ns) > 2 else "")
        out[k] = '%s<br/><small>%s</small>' % (plain.format(n=len(ns), names=shown), path)
    return out


def lines(t, width):
    """t broken at spaces into lines of about width characters, joined by <br/> (block-beta does not wrap)."""
    out = [""]
    for w in t.split(" "):
        out[-1:] = [out[-1] + " " + w] if out[-1] and len(out[-1]) + 1 + len(w) <= width else ([out[-1], w] if out[-1] else [w])
    return "<br/>".join(out)


def wrap(lab, width=18):
    """A part's label, its plain name and its small paths each broken to about width characters: a block stays narrow."""
    plain, small = lab.split("<br/><small>")
    return "%s<br/><small>%s</small>" % (lines(plain, width), lines(small[:-len("</small>")], width))


def reduced(pairs):
    """The pairs without those another path already gives (a -> b when a -> c -> ... -> b): fewer arrows, same reach."""
    nxt = {}
    for a, b in pairs:
        nxt.setdefault(a, set()).add(b)
    def reach(a, b, skip):
        seen, todo = set(), [x for x in nxt.get(a, ()) if (a, x) != skip]
        while todo:
            x = todo.pop()
            if x == b:
                return True
            if x not in seen:
                seen.add(x)
                todo += nxt.get(x, ())
        return False
    return [(a, b) for a, b in pairs if not reach(a, b, (a, b))]


def diagrams(root):
    files = [f for f in tracked(root) if layer(f)]
    label = part_labels(files)
    lay_of = {}
    for f in files:
        lay_of.setdefault(part(f), set()).add(layer(f))
    # A layer stack (block-beta): one grid three cells wide, a layer's rows together, L4 on top: its name in the left
    # cell (class "band": a caption, not counted as a node), its parts two to a row, every cell of a layer in that
    # layer's colour so the rows read as one band. One grid rather than a block a band: block-beta gives sibling blocks
    # one size, which would stretch every band to the tallest.
    lay = ["**Which way may code depend?** Each layer may use only the layers below it; the one exception: L3 may use "
           "the core's contract.", "", "```mermaid", "block-beta", "  columns 3"]
    band = {L: [k for k, _, _, _ in PARTS if min(lay_of.get(k, {0})) == L] for L in (4, 3, 2, 1)}
    for L in (4, 3, 2, 1):
        ks = band[L]
        for r in range(0, max(1, len(ks)), 2):
            row = ks[r:r + 2]
            head = 'L%dname["%s"]' % (L, lines(NAMES[L], 11)) if r == 0 else "L%dmore[\" \"]" % L
            lay.append("  " + head + " " + " ".join('%s["%s"]%s' % (k, wrap(label[k], 13), ":2" if len(row) < 2 else "")
                                                    for k in row))
    for L, c in ((4, "#E8EEF7"), (3, "#E6F2EA"), (2, "#FBF1DC"), (1, "#F6E3E3")):
        lay.append("  classDef l%d fill:%s,stroke:#8A96A3" % (L, c))
        lay.append("  class %s l%d" % (",".join(band[L]), L))
    names = ["L%dname" % L for L in (4, 3, 2, 1)] + ["L%dmore" % L for L in (4, 3, 2, 1) if len(band[L]) > 2]
    lay += ["  classDef band fill:none,stroke:none,font-weight:bold", "  class %s band" % ",".join(names),
            "```", "", "<details><summary>Which layer each path is</summary>", "", "| Path | Layer |", "|---|---|"]
    lay += ["| `%s` | %s |" % (pat, NAMES[n]) for pat, n in LAYERS if n]
    lay += ["", "</details>"]
    _, edges = scan(root)
    mods = sorted({(module(a), module(b)) for a, b in edges if module(a) != module(b) and layer(b)})
    pairs = sorted({(part(a), part(b)) for a, b in edges if layer(b) and part(a) and part(b) and part(a) != part(b)})
    keep = reduced(pairs)
    tag = lambda k: "L%d" % min(lay_of[k])
    dep = ["**Which part uses which?** An arrow means \"includes or imports\". One arrow per pair of parts, and none "
           "that two others already give; every module pair is in the table below.", "", "```mermaid", INIT, "flowchart TB"]
    for k in sorted(lay_of, key=lambda k: (REF_ORDER + [k]).index(k)):
        if k:
            dep.append('  %s["%s"]' % (k, label[k].replace("<small>", "<small>%s · " % tag(k))))
    dep += ["  %s --> %s" % p for p in keep]
    dep += ["```", "", "<details><summary>All %d module dependencies</summary>" % len(mods), "",
            "| From | Uses |", "|---|---|"]
    dep += ["| `%s` | `%s` |" % p for p in mods]
    dep += ["", "</details>"]
    return {"layers": "\n".join(lay), "deps": "\n".join(dep), **tree_diagrams(root)}


def all_files(root):
    try:
        out = subprocess.run(["git", "ls-files", "-z", "--cached", "--others", "--exclude-standard"], cwd=root,
                             capture_output=True, text=True, check=True).stdout
        fs = [f for f in out.split("\0") if f]
    except (OSError, subprocess.CalledProcessError):
        fs = [os.path.relpath(os.path.join(d, f), root).replace(os.sep, "/") for d, _, x in os.walk(root) for f in x]
    return sorted(f for f in fs if os.path.isfile(os.path.join(root, f)))


def tree_diagrams(root):
    """Three top-down trees (no arrow joins two branches): the kit's subsystems, the firmware's directories, the relay's.
    A box is a directory: its name, its file count, and in small text the directories directly in it."""
    files = all_files(root)

    def info(d):
        under = [f for f in files if f.startswith(d + "/")]
        kids = sorted({f[len(d) + 1:].split("/")[0] + ("/" if "/" in f[len(d) + 1:] else "") for f in under})
        return len(under), kids

    def box(i, d, name=None, count=None):
        n, kids = info(d)
        kids = [k for k in kids if k.endswith("/")]
        names = ", ".join(kids[:NAMES_MAX]) + (" +%d" % (len(kids) - NAMES_MAX) if len(kids) > NAMES_MAX else "")
        return '  %s["%s/<br/><small>%d files%s</small>"]' % (i, name or d.split("/")[-1], n, " · " + names if names else "")

    def tree(question, head, subs):
        """head: (label, small); subs: [(group name or None, [dirs], [dirs opened one level])]."""
        out = ["**%s**" % question, "", "```mermaid", INIT, "flowchart TD", '  k["%s<br/><small>%s</small>"]' % head]
        n = 0
        for grp, dirs, opened in subs:
            parent = "k"
            if grp:
                n += 1
                parent = "g%d" % n
                out += ['  %s["%s<br/><small>%d files</small>"]' % (parent, grp, sum(info(d)[0] for d in dirs)), "  k --> " + parent]
            for d in dirs:
                n += 1
                me = "n%d" % n
                out += [box(me, d), "  %s --> %s" % (parent, me)]
                for c in (info(d)[1] if d in opened else []):
                    if c.endswith("/"):
                        n += 1
                        out += [box("n%d" % n, d + "/" + c[:-1]), "  %s --> n%d" % (me, n)]
        return "\n".join(out + ["```"])

    top = [(g if len(d) > 1 else None, d, []) for g, d in SUBSYSTEMS]
    fw = dict(SUBSYSTEMS)["firmware"]
    return {
        "treekit": tree("What are the kit's parts?", ("kit", "four subsystems, by the directories git lists"), top),
        "treefirmware": tree("What is in the firmware?", ("firmware", "src, boards, lib, features"), [(None, fw, ["lib"])]),
        "treerelay": tree("What is in the relay?", ("relay/", "%d files · %s" % (info("relay")[0], ", ".join(
            c for c in info("relay")[1] if c.endswith(".py") and not c.startswith("test_")))), [(None, ["relay/" + c[:-1] for c in info("relay")[1]
                                                                          if c.endswith("/")], [])]),
    }


def tree_problems(root):
    """Every top-level directory is a subsystem's or support; a directory a subsystem names exists."""
    tops = {f.split("/")[0] for f in all_files(root) if "/" in f}
    owned = {d for _, ds in SUBSYSTEMS for d in ds}
    return (["%s/: in no subsystem (scripts/arch.py SUBSYSTEMS or SUPPORT)" % t for t in sorted(tops - owned - SUPPORT)]
            + ["%s/: named by SUBSYSTEMS and not there" % t for t in sorted(owned - tops)])


MERMAID = re.compile(r"```mermaid\n(.*?)```", re.S)
MM_WORDS = {"space", "flowchart", "graph", "TB", "TD", "BT", "LR", "RL", "subgraph", "end", "direction", "classDef", "class",
            "style", "linkStyle", "click"}


def mermaid_nodes(src):
    """The node ids of a Mermaid flowchart or block-beta: every identifier outside labels that is not a keyword, a
    subgraph or composite block, or a caption (class band)."""
    subs, ids = set(), set()
    for line in src.splitlines():
        if line.startswith("%%") or re.match(r"\s*(flowchart|graph|block-beta|columns|classDef)\b", line):
            continue
        m = re.match(r"\s*class\s+(\S+)\s+(\S+)\s*$", line)
        if m:
            if m.group(2) == "band":
                subs.update(m.group(1).split(","))
            continue
        if re.match(r"\s*block:", line):
            subs.add(line.strip()[6:].split("[")[0].split(":")[0])
            continue
        t = re.sub(r'"[^"]*"|\|[^|]*\||\[[^\]]*\]|\([^)]*\)|\{[^}]*\}', " ", line).strip()
        if t.startswith("subgraph"):
            subs.update(t.split()[1:2])
            continue
        ids.update(w for w in re.findall(r"[A-Za-z_][\w]*", t) if w not in MM_WORDS)
    return ids - subs


# Each diagram's kind, by its block's mark: the layers are a stack, the rest are graphs.
DIAGRAM_TYPES = {"layers": "block-beta", "deps": "flowchart", "dataflow": "flowchart", "repos": "flowchart",
                 "treekit": "flowchart", "treefirmware": "flowchart", "treerelay": "flowchart"}
MARK = re.compile(r"<!-- (?:generated|hand):(\w+) -->")


def diagram_problems(text, where="docs/reference/architecture.md", types=None):
    """Each diagram answers one question, asked in the line just above it (it ends with ?) or in the bold lead of the
    paragraph above, has at most DIAGRAM_NODES_MAX nodes, and is the kind DIAGRAM_TYPES gives its mark."""
    probs = []
    for m in MERMAID.finditer(text):
        line = text.count("\n", 0, m.start()) + 1
        if types is not None:
            marks = MARK.findall(text[:m.start()])
            want = types.get(marks[-1]) if marks else None
            kind = next((x.split()[0] for x in m.group(1).splitlines() if x.strip() and not x.startswith("%%")), "")
            if kind != want:
                probs.append("%s:%d: a %s diagram where %s is wanted (scripts/arch.py DIAGRAM_TYPES)" % (where, line, kind, want))
        if types is not None and (marks[-1:] or [""])[0].startswith("tree"):
            kids = [b for _, b in re.findall(r"^\s*(\w+)\s*-->\s*(\w+)\s*$", m.group(1), re.M)]
            if len(kids) != len(set(kids)):
                probs.append("%s:%d: a tree has a node under two parents" % (where, line))
        above = [x for x in text[:m.start()].splitlines() if x.strip() and not x.startswith("<!--")]
        lead = above[-1] if above else ""
        if not (lead.rstrip().endswith("?") or re.match(r"\*\*[^*]+\?\*\*", lead)):
            probs.append("%s:%d: a diagram needs its question just above it (a sentence ending in ?)" % (where, line))
        n = len(mermaid_nodes(m.group(1)))
        if n > DIAGRAM_NODES_MAX:
            probs.append("%s:%d: a diagram has %d nodes (at most %d)" % (where, line, n, DIAGRAM_NODES_MAX))
    return probs


DOCS = ("docs/reference/architecture.md", "docs/reference/architecture.ko.md")   # the generated blocks are the same in both
BLOCK = re.compile(r"(<!-- generated:(\w+) -->)(.*?)(<!-- /generated:\2 -->)", re.S)


def render_doc(text, gen):
    return BLOCK.sub(lambda m: m.group(1) + "\n" + gen.get(m.group(2), m.group(3).strip("\n")) + "\n" + m.group(4), text)


def main(argv, root):
    docs = [d for d in DOCS if os.path.exists(os.path.join(root, d))]
    probs, _ = scan(root)
    if "--write" in argv:
        for d in docs:
            text = open(os.path.join(root, d), encoding="utf-8").read()
            open(os.path.join(root, d), "w", encoding="utf-8").write(render_doc(text, diagrams(root)))
            print("arch: wrote " + d)
    elif "--check" in argv and docs:
        probs += tree_problems(root)
        for d in docs:
            text = open(os.path.join(root, d), encoding="utf-8").read()
            if {m.group(2) for m in BLOCK.finditer(text)} != set(diagrams(root)):
                probs.append("%s: needs the generated blocks %s" % (d, ", ".join(sorted(diagrams(root)))))
            elif render_doc(text, diagrams(root)) != text:
                probs.append("%s: generated diagrams differ from the code (make archdoc)" % d)
            probs += diagram_problems(text, d, DIAGRAM_TYPES)
        probs += ["%s: in no diagram part (scripts/arch.py PARTS)" % f for f in tracked(root) if layer(f) and not part(f)]
    for p in probs:
        print("arch: " + p)
    print("arch: %s" % ("ok" if not probs else "%d problems" % len(probs)))
    return 1 if probs else 0


def selftest():
    cases = [
        ("lib/core/src/bad.h", '#include <Arduino.h>\n', "L2 includes <Arduino.h>"),
        ("relay/model.py", "import urllib.request\n", "L1 imports urllib.request"),
        ("relay/plan.py", "import contract\n", "L2 imports contract (L3)"),
        ("relay/providers/x.py", "import socket\n", "L3 imports socket"),
        ("lib/model/m.h", '#include "render.h"\n// SEOUL\n', "region or provider name"),
        ("features/demo/demo.cpp", '#include "feature_api.h"\n', 'L2 includes "feature_api.h" (L4)'),
        ("relay/plan.py", 'x = "kr-bus"\n', "region or provider name"),
        ("relay/providers/y.py", 'import importlib\n', "L3 imports importlib"),
        ("relay/model.py", 'data = open("x").read()\n', "L1 calls open()"),
        ("relay/providers/z.py", 'm = __import__("os")\n', "L3 calls __import__()"),
        ("relay/providers/u3.py", 'import urllib3\n', "L3 imports urllib3"),
        ("relay/providers/ftp.py", 'from ftplib import FTP\n', "L3 imports ftplib"),
        ("relay/providers/rq.py", 'import requests\n', "L3 imports requests"),
        ("relay/providers/io_open.py", 'import io\nf = io.open("x")\n', "L3 uses io.open"),
        ("relay/providers/ga.py", 'f = getattr(__builtins__, "open")\n', "L3 calls getattr()"),
        ("relay/providers/bi.py", 'f = __builtins__.open\n', "L3 uses __builtins__"),
        ("relay/plan.py", 'import zipfile\n', "L2 imports zipfile"),
        ("features/other/feature.cpp", '#include <WiFiUdp.h>\n', "L3 includes <WiFiUdp.h>"),
        ("features/third/feature.cpp", '#include "nowhere.h"\n', 'L3 includes "nowhere.h", found nowhere'),
        ("features/fourth/feature.cpp", '#include "flight_secret.h"\n', 'L3 includes "flight_secret.h", found nowhere'),
    ]
    ok = True
    with tempfile.TemporaryDirectory() as t:
        os.makedirs(os.path.join(t, "src"))
        open(os.path.join(t, "src/feature_api.h"), "w").write("#include <Arduino.h>\n")
        os.makedirs(os.path.join(t, "lib/core/src"))
        open(os.path.join(t, "lib/core/src/render.h"), "w").write("#include <pgmspace.h>\n")
        os.makedirs(os.path.join(t, "features/demo"))
        open(os.path.join(t, "features/demo/feature.cpp"), "w").write('#include "feature_api.h"\n#include <Arduino.h>\n')
        os.makedirs(os.path.join(t, "relay/providers"))
        open(os.path.join(t, "relay/contract.py"), "w").write("import plan\nimport json\n")
        open(os.path.join(t, "relay/plan.py"), "w").write("import json\n")
        open(os.path.join(t, "relay/relay.py"), "w").write("import os, urllib.request\nopen('x')\n")   # L4: anything
        clean, _ = scan(t)
        if clean:
            ok = False
            print("selftest: a clean tree reports %s" % clean)
        for rel, body, want in cases:
            p = os.path.join(t, rel)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, "w").write(body)
            probs, _ = scan(t)
            if not any(rel in q and want in q for q in probs):
                ok = False
                print("selftest: %s should fail with %r, got %s" % (rel, want, probs))
            os.remove(p)
    big = "Which?\n\n```mermaid\nflowchart TB\n" + "".join('  n%d["x"]\n' % i for i in range(13)) + "```\n"
    for text, want in ((big, "13 nodes (at most 12)"), ("Some words.\n\n```mermaid\nflowchart TB\n  a --> b\n```\n", "its question"),
                       ("**Who calls whom?** More.\n\n```mermaid\nflowchart TB\n  a -- \"x y\" --> b[\"c d\"]\n```\n", None)):
        got = diagram_problems(text, "t.md")
        if (want is None and got) or (want and not any(want in g for g in got)):
            ok = False
            print("selftest: diagram check on %r: want %r, got %s" % (text[:30], want, got))
    got = diagram_problems("<!-- generated:treekit -->\n**Which?**\n\n```mermaid\nflowchart TD\n  a --> c\n  b --> c\n```\n", "t.md", DIAGRAM_TYPES)
    if not any("two parents" in g for g in got):
        ok = False
        print("selftest: a tree with a node under two parents passes: %s" % got)
    with tempfile.TemporaryDirectory() as t:
        os.makedirs(os.path.join(t, "src"))
        os.makedirs(os.path.join(t, "newdir"))
        open(os.path.join(t, "src/a.h"), "w").write("")
        open(os.path.join(t, "newdir/b.h"), "w").write("")
        got = tree_problems(t)
        if not any("newdir/: in no subsystem" in g for g in got):
            ok = False
            print("selftest: a new top-level directory passes the tree check: %s" % got)
    got = diagram_problems("<!-- generated:layers -->\nWhich?\n\n```mermaid\nflowchart TB\n  a --> b\n```\n", "t.md", DIAGRAM_TYPES)
    if not any("block-beta is wanted" in g for g in got):
        ok = False
        print("selftest: a flowchart where block-beta is wanted passes: %s" % got)
    print("arch selftest: %s" % ("ok" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    sys.exit(selftest() if "--selftest" in sys.argv else main(sys.argv[1:], here))
