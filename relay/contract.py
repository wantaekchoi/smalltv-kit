"""The device's formats (docs/adr/0010-one-model-clean-architecture.md 2.5): the chart data format the feeds feature
reads (features/feeds/feeds.h) and the transit bundle (contract/bundle.schema.json). L3: formats only, no network,
no files, no threads; the studio's preview runs the same code through relay.py "transform".

Chart data format: text, "key=value" lines, at most MAX_BODY bytes; one format for every chart: how to draw (k=), the
bytes (d=, 0..255, one line a row) and a few labels. All arithmetic happens here.
  k=<mark: line area step bar dot candle heat gauge ring donut pie big ticker table>
  d=<hex bytes, up to 240>  (up to 4 lines, as long as the first)   g=<grid columns>   b=<base line byte>
  l=<label> t=<big text> c=<change, a leading - means down> u=<unit> r=<low label>|<high label>
  m=<ticker text, or table rows "left;right|...">   a=<seconds since the upstream answer>
Text keeps only what the device font has (DEVICE_GLYPHS), ASCII letters upper-cased."""
import ast, json, operator, re

MAX_BODY = 1024
LIMITS = {"l": 11, "t": 11, "c": 7, "u": 5, "r": 23, "m": 95}   # bytes per text field (feeds.cpp kStrCap minus the 0)
POINTS_MAX, ROWS_MAX = 240, 4
MARKS = "line area step bar dot candle heat gauge ring donut pie big ticker table".split()
# lib/core/src/font_ui.h: the text font's glyphs (tools/gen_font.py TEXTS), space too.
DEVICE_GLYPHS = set("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789./-°,%+:$ abcdeflmostv"
                    "간금김끊눈는맞목보부비수시어없예와요월음이일전중추터토파화")
NAME = re.compile(r"^[a-z0-9_-]{1,11}$")


def path_get(doc, path):
    """A JSONPath subset: $.a.b[0][-1]; [*] maps over a list or an object's values ($.prices[*][1])."""
    toks = re.findall(r"\.?([A-Za-z_][\w-]*)|\[(-?\d+|\*)\]|\[\"([^\"]+)\"\]", path.lstrip("$"))
    def walk(v, rest):
        for i, (key, idx, qkey) in enumerate(rest):
            if idx == "*":
                return [walk(x, rest[i + 1:]) for x in (v if isinstance(v, list) else v.values() if isinstance(v, dict) else [])]
            try:
                v = v[int(idx)] if idx else v[key or qkey]
            except (KeyError, IndexError, TypeError, ValueError):
                return None
        return v
    return walk(doc, toks)


_OPS = {ast.Add: operator.add, ast.Sub: operator.sub, ast.Mult: operator.mul, ast.Div: operator.truediv,
        ast.Pow: operator.pow, ast.USub: operator.neg, ast.Mod: operator.mod}


def expr(src, env):
    """Arithmetic on env's names only ("x*1.8+32", "(last-first)/first*100"): no other names, no calls."""
    def ev(n):
        if isinstance(n, ast.Expression): return ev(n.body)
        if isinstance(n, ast.Constant) and isinstance(n.value, (int, float)): return n.value
        if isinstance(n, ast.Name) and n.id in env: return env[n.id]
        if isinstance(n, ast.BinOp) and type(n.op) in _OPS: return _OPS[type(n.op)](ev(n.left), ev(n.right))
        if isinstance(n, ast.UnaryOp) and type(n.op) in _OPS: return _OPS[type(n.op)](ev(n.operand))
        raise ValueError("expr: only numbers, %s and + - * / %% **" % ", ".join(env))
    return ev(ast.parse(src, mode="eval"))


def num(v):
    if isinstance(v, bool): return None
    if isinstance(v, (int, float)): return float(v)
    try: return float(str(v).replace(",", ""))
    except ValueError: return None


def clean(s, cap):
    s = "".join(ch.upper() if "a" <= ch <= "z" else ch for ch in str(s))   # one case on the screen
    s = "".join(ch for ch in s if ch in DEVICE_GLYPHS)
    s = " ".join(s.split())
    while len(s.encode()) > cap: s = s[:-1]
    return s


def fmt_number(x, spec):
    dec = int(spec.get("dec", 0))
    s = f"{x:,.{dec}f}" if spec.get("sep", True) else f"{x:.{dec}f}"
    if spec.get("sign") and x > 0: s = "+" + s
    return spec.get("pre", "") + s + spec.get("suf", "")


def value_of(doc, spec):
    """One number from spec: path (a list gives its last element; "pick": "first"), scale, then expr on x (and for a
    list first, last, min, max)."""
    v = path_get(doc, spec["path"])
    k = float(spec.get("scale", 1))
    env = {}
    if isinstance(v, list):
        xs = [x * k for x in (num(y) for y in v) if x is not None]
        if not xs: return None
        env = {"first": xs[0], "last": xs[-1], "min": min(xs), "max": max(xs)}
        x = xs[0] if spec.get("pick") == "first" else xs[-1]
    else:
        x = num(v)
        if x is None: return None
        x *= k
    if "expr" in spec: x = expr(spec["expr"], {"x": x, **env})
    return x


def values_of(doc, spec):
    """The numbers at spec's path (one value -> a list of one), scaled, expr'd per value."""
    v = path_get(doc, spec["path"])
    xs = [num(y) for y in (v if isinstance(v, list) else [v])]
    k = float(spec.get("scale", 1))
    xs = [x * k for x in xs if x is not None]
    if "expr" in spec: xs = [expr(spec["expr"], {"x": x}) for x in xs]
    return xs


def resample(xs, n, agg="mean"):
    """At most n values: n even buckets, each its mean (or last, max, min, sum)."""
    n = max(1, min(int(n), POINTS_MAX))
    if len(xs) <= n: return xs
    f = {"mean": lambda b: sum(b) / len(b), "last": lambda b: b[-1], "max": max, "min": min, "sum": sum}[agg]
    return [f(xs[i * len(xs) // n:(i + 1) * len(xs) // n]) for i in range(n)]


def ohlc(xs, n):
    """Four rows (open, high, low, close) of n buckets of xs."""
    n = max(1, min(int(n), POINTS_MAX, len(xs)))
    bs = [xs[i * len(xs) // n:(i + 1) * len(xs) // n] for i in range(n)]
    return [[b[0] for b in bs], [max(b) for b in bs], [min(b) for b in bs], [b[-1] for b in bs]]


def data_of(doc, spec, fields):
    """d: rows of bytes (shared scale) into fields d (list of hex rows), g, b, r. spec: one row spec or a list of
    them; {"ohlc": path, "n"} gives four rows; "grid": [cols, rows] (+ "order": "col" fills down first); "min", "max"
    fix the scale (else the rows' own); "base": a value or "first" (the base line); "axis": true (r= labels, the
    first spec's dec, pre, suf)."""
    specs = [{"path": x} if isinstance(x, str) else x for x in (spec if isinstance(spec, list) else [spec])]
    first = specs[0]
    rows = []
    for sp in specs[:ROWS_MAX]:
        if "ohlc" in sp:
            rows += ohlc(values_of(doc, {**sp, "path": sp["ohlc"]}), sp.get("n", 48))
        else:
            xs = values_of(doc, sp)
            if "grid" in sp:
                cols, nrows = sp["grid"]
                xs = resample(xs, cols * nrows, sp.get("agg", "mean"))
                if sp.get("order") == "col":   # given down the columns (a week per column): stored row after row
                    xs = [xs[c * nrows + r] for r in range(nrows) for c in range(cols) if c * nrows + r < len(xs)]
                fields["g"] = str(cols)
            elif "n" in sp: xs = resample(xs, sp["n"], sp.get("agg", "mean"))
            rows.append(xs)
    rows = [r for r in rows[:ROWS_MAX] if r]
    if not rows: return
    flat = [x for r in rows for x in r]
    lo = float(first["min"]) if "min" in first else min(flat)
    hi = float(first["max"]) if "max" in first else max(flat)
    span = (hi - lo) or 1.0
    byte = lambda x: max(0, min(255, round((x - lo) / span * 255)))
    width = len(rows[0])
    fields["d"] = ["".join("%02x" % byte(x) for x in (r + [lo] * width)[:width]) for r in rows]
    if "base" in first:
        fields["b"] = str(byte(rows[0][0] if first["base"] == "first" else float(first["base"])))
    if first.get("axis"):
        fields["r"] = clean(fmt_number(lo, first), 11) + "|" + clean(fmt_number(hi, first), 11)   # | is the device's


def transform(doc, out):
    """adapter "out" -> {key: device text} (d: a list of hex rows). A string is a literal, a string starting with $
    a path, an object a spec."""
    fields = {}
    for key, spec in out.items():
        if key == "d":
            data_of(doc, spec, fields)
            continue
        if isinstance(spec, str):
            spec = {"path": spec} if spec.startswith("$") else {"text": spec}
        if key == "k":
            if spec.get("text") not in MARKS: raise ValueError(f"k: one of {' '.join(MARKS)}")
            fields["k"] = spec["text"]
        elif key == "m" and "table" in spec:   # rows [left, right spec or path or text]
            rows = []
            for left, right in spec["table"][:6]:
                r = right if isinstance(right, dict) else {"path": right} if str(right).startswith("$") else {"text": right}
                x = value_of(doc, r) if "path" in r else None
                rows.append(clean(left, 20) + ";" + clean(fmt_number(x, r) if x is not None else r.get("text", "-"), 20))
            m = "|".join(rows)   # cells already cleaned; ; and | are the device's separators
            while len(m.encode()) > LIMITS["m"]: m = m[:-1]
            fields["m"] = m
        elif key == "m":
            v = spec.get("text") if "text" in spec else path_get(doc, spec["path"])
            v = spec.get("join", " / ").join(str(x) for x in v if x is not None) if isinstance(v, list) else v
            if v is not None: fields["m"] = clean(v, LIMITS["m"])
        elif key in LIMITS:
            if "text" in spec: fields[key] = clean(spec["text"], LIMITS[key]); continue
            v = path_get(doc, spec["path"])
            x = value_of(doc, spec) if not isinstance(v, str) or num(v) is not None else None
            text = fmt_number(x, spec) if x is not None else v
            if text is not None: fields[key] = clean(text, LIMITS[key])
        else:
            raise ValueError(f"unknown key {key} (k d l t c u m)")
    return fields


def device_body(fields, age=None):
    lines = [f"{k}={fields[k]}" for k in ("k", "l", "t", "c", "u", "g", "b", "r", "m") if fields.get(k) not in (None, "")]
    lines += [f"d={row}" for row in fields.get("d", [])]
    if age is not None: lines.append(f"a={int(age)}")
    body = ""
    for ln in lines:   # whole lines only, at most MAX_BODY
        if len((body + ln + "\n").encode()) > MAX_BODY: break
        body += ln + "\n"
    return body


# --- the transit bundle (contract/bundle.schema.json) ---

BUNDLE_MAX = 2048   # x-device.bodyMax


def bundle(v, age, nxt, src="", veh=(), air=(), dep=()):
    """One bundle as compact JSON, at most BUNDLE_MAX bytes: rows come nearest (or soonest) first. When it is too big
    the farthest aircraft go first (on the map they are the extra: the lines are what it is for), then the last row of
    the longest list. veh: model.Vehicle, air: model.Aircraft, dep: model.Departure."""
    doc = {"v": int(v), "age": max(0, min(900, int(age))), "next": int(nxt)}
    if src:
        doc["src"] = src
    lists = {
        "veh": [[x.route, x.head, x.a, x.b, x.p, x.s, x.flags] for x in veh][:24],
        "air": [[x.e, x.n, x.alt, x.gs, x.trk, x.call, x.route] for x in air][:8],
        "dep": [[x.route, x.head, x.stop, max(-3600, min(14400, x.due)), max(-3600, min(3600, x.delay)), x.flags]
                for x in dep][:24],
    }
    while True:
        out = dict(doc, **{k: r for k, r in lists.items() if r})
        body = json.dumps(out, separators=(",", ":"), ensure_ascii=True)
        if len(body) <= BUNDLE_MAX:
            return body
        lists["air" if lists["air"] else max(lists, key=lambda k: len(lists[k]))].pop()
