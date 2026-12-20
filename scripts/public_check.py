#!/usr/bin/env python3
"""scripts/public_check.sh: the logic. See the header there."""
import fnmatch, math, os, re, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ALLOW = "scripts/public_check.allow"

# Tracked paths that must not exist (fnmatch on the whole path; the first matching reason wins).
BAD_PATHS = [
    ("personal/*", "personal/ belongs to the private repo"),
    ("*.env", "an env file holds keys or the home"), (".env*", "an env file holds keys or the home"),
    ("*.pem", "a key file"), ("*.key", "a key file"), ("*.p12", "a key file"),
    ("*wrangler*", "Cloudflare Worker config"), ("*cloudflared*", "tunnel config"),
    ("*.tunnel.*", "tunnel config"), ("*/.cloudflared/*", "tunnel config"),
    ("*.pack", "an area pack is generated (only contract/ holds made-up ones)"),
]
PACK_OK = "contract/*"
SKIP_CONTENT = ("vscode/package-lock.json",)   # integrity hashes; this script and its allowlist hold the patterns and the self-test data
TLDS = "com|net|org|io|kr|dev|app|me|co|xyz|info|cloud|ai|tv|eu|jp|local"

IP = re.compile(r"(?<![\d.])(192\.168|10\.\d{1,3}|172\.(?:1[6-9]|2\d|3[01]))\.\d{1,3}\.\d{1,3}(?![\d.]*\d)")
MAC = re.compile(r"(?<![0-9A-Fa-f:-])(?:[0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}(?![0-9A-Fa-f:-])")
HOST = re.compile(r"(?<![\w.@/-])((?:[A-Za-z0-9](?:[A-Za-z0-9-]*[A-Za-z0-9])?\.)+(?:%s))\b(?![\w(-])" % TLDS, re.I)
MAIL = re.compile(r"[\w.+-]+@((?:[\w-]+\.)+[A-Za-z]{2,})")
LATLON = re.compile(r"""\b(lat|lon|lng|latitude|longitude|home_?lat|home_?lon)\w*["']?\s*[:=]\s*["']?(-?\d+(?:\.\d+)?)""", re.I)
PAIR = re.compile(r"(?<![\d.])(-?\d{1,2}\.\d{3,})\s*,\s*(-?\d{1,3}\.\d{3,})(?![\d.])")
PREFIX = re.compile(r"\b(sk-[A-Za-z0-9]{16,}|gh[pousr]_[A-Za-z0-9]{20,}|AKIA[0-9A-Z]{16}|xox[bap]-[\w-]{10,}|eyJ[\w-]{10,}\.[\w-]{10,})|(-----BEGIN [A-Z ]*PRIVATE KEY-----)")
ASSIGN = re.compile(r"""\b([A-Z][A-Z0-9_]*(?:TOKEN|KEY|SECRET|PASSWORD)|(?:token|api_?key|secret|password))["']?\s*[:=]\s*["']?([A-Za-z0-9_+/.-]{8,})""")
FAKE_VALUE = re.compile(r"change-?me|ci-dummy|example|dummy|test|fake|xxx|your|<|\$|placeholder|\.\.\.", re.I)
LONG = re.compile(r"[A-Za-z0-9+]{32,}")
RESERVED = re.compile(r"(^|\.)example\.(com|org|net)$|\.(invalid|test|example)$", re.I)
TUNNEL = re.compile(r"cloudflared|trycloudflare|ngrok|ts\.net|tailscale funnel|localtunnel|zrok", re.I)


def entropy(s):
    return -sum(s.count(c) / len(s) * math.log2(s.count(c) / len(s)) for c in set(s))


def fixture_coord(kind, v):
    """The made-up places: lat 10 / lon 20 (a degree around them), and 0."""
    v = float(v)
    if kind.lower().startswith("lat"):
        return abs(v) < 1 or 9 <= v < 11
    return abs(v) < 1 or 19 <= v < 21


def mask(line, spans):
    out, at = [], 0
    for a, b in sorted(spans):
        if a < at:
            continue
        out += [line[at:a], line[a:a + 3] + "***"]
        at = b
    out.append(line[at:])
    s = "".join(out).strip()
    return s if len(s) <= 160 else s[:157] + "..."


def line_hits(line):
    """[(kind, value, (start, end))] for one line."""
    r = []
    for m in IP.finditer(line):
        r.append(("lan-ip", m.group(0), m.span()))
    for m in MAC.finditer(line):
        r.append(("mac", m.group(0), m.span()))
    for m in HOST.finditer(line):
        if not RESERVED.search(m.group(1)):   # RFC 2606 names are made up by definition
            r.append(("host", m.group(1).lower(), m.span(1)))
    for m in MAIL.finditer(line):
        if not RESERVED.search(m.group(1)):
            r.append(("host", m.group(1).lower(), m.span(1)))
    spans = set()
    for m in LATLON.finditer(line):
        v = m.group(2)
        dec = len(v.split(".")[1]) if "." in v else 0
        e6 = "." not in v and len(v.lstrip("-")) >= 6
        if (dec > 2 or e6) and not fixture_coord(m.group(1), float(v) / (1e6 if e6 else 1)):
            r.append(("coord", v, m.span(2))); spans.add(m.span(2))
    for m in PAIR.finditer(line):
        a, b = m.group(1), m.group(2)
        if abs(float(a)) <= 90 and abs(float(b)) <= 180 and not (fixture_coord("lat", a) and fixture_coord("lon", b)) \
                and m.span(1) not in spans and m.span(2) not in spans:
            r.append(("coord", a + "," + b, m.span()))
    for m in PREFIX.finditer(line):
        r.append(("token", m.group(0), m.span()))
    for m in ASSIGN.finditer(line):
        if not FAKE_VALUE.search(m.group(2)) and not re.fullmatch(r"[a-z_.]+", m.group(2)):
            r.append(("token", m.group(2), m.span(2)))
    for m in LONG.finditer(line):
        s = m.group(0)
        if re.search(r"\d", s) and re.search(r"[A-Za-z]", s) and entropy(s) >= 3.8:
            r.append(("token", s, m.span()))
    for m in TUNNEL.finditer(line):
        r.append(("tunnel", m.group(0), m.span()))
    return r


def load_allow(root):
    ent, errs = [], []
    p = os.path.join(root, ALLOW)
    if not os.path.exists(p):
        return ent, errs
    for n, raw in enumerate(open(p, encoding="utf-8"), 1):
        if not raw.strip() or raw.lstrip().startswith("#"):
            continue
        f = [x.strip() for x in raw.rstrip("\n").split("|")]
        if len(f) != 4 or not all(f):
            errs.append((ALLOW, n, "bad-allow", "want: kind | path-glob | needle | reason (all four)"))
        else:
            ent.append([f[0], f[1], f[2], f[3], n, 0])
    return ent, errs


def allowed(ent, kind, path, value):
    for e in ent:
        if e[0] != kind or not fnmatch.fnmatch(path, e[1]):
            continue
        ok = (fnmatch.fnmatch(value, e[2]) or value.endswith("." + e[2])) if kind == "host" else (e[2] == "*" or e[2] in value)
        if ok:
            e[5] += 1
            return True
    return False


def scan(root):
    files = subprocess.run(["git", "-C", root, "ls-files", "-z"], capture_output=True, check=True).stdout.decode().split("\0")
    ent, hits = load_allow(root)
    for path in filter(None, files):
        for pat, why in BAD_PATHS:
            if fnmatch.fnmatch(path, pat) and not (path.endswith(".example") and "env" in pat) and not (pat == "*.pack" and fnmatch.fnmatch(path, PACK_OK)):
                if not allowed(ent, "tracked", path, path):
                    hits.append((path, 1, "tracked", why))
                break
        full = os.path.join(root, path)
        if path in SKIP_CONTENT or path in (ALLOW, "scripts/public_check.py") or not os.path.isfile(full):
            continue
        data = open(full, "rb").read()
        if b"\0" in data:
            continue
        for n, line in enumerate(data.decode("utf-8", "replace").split("\n"), 1):
            bad = [(k, v, sp) for k, v, sp in line_hits(line) if not allowed(ent, k, path, v)]
            if bad:
                for k in dict.fromkeys(k for k, _, _ in bad):
                    hits.append((path, n, k, mask(line, [sp for kk, _, sp in bad if kk == k])))
    hits += [(ALLOW, e[4], "stale-allow", "unused: %s | %s | %s" % (e[0], e[1], e[2])) for e in ent if not e[5]]
    return hits


def selftest():
    def sh(*a, cwd):
        subprocess.run(a, cwd=cwd, check=True, capture_output=True)
    with tempfile.TemporaryDirectory() as t:
        sh("git", "init", "-q", cwd=t)
        files = {
            "ok.txt": "lat 10.123456 lon 20.654321\nzero 0.000000,0.000000\nsee 192.0.2.1 and relay.example.com a@t.invalid\nPORT=8090\n",
            "docs/a.md": "home 37.512345, 126.912345\n",
            "b.c": "lat = 37.512345;\nconst long lat_e6 = 37512345;\n",
            "c.txt": "host 192.168.4.7 and 10.1.2.3 and 172.20.0.9 but 172.32.0.1 and 1.192.168.1.1.5\n",
            "d.txt": "mac 24:6F:28:AA:BB:CC ok\n",
            "e.txt": "see my.personalhost.com and a@b.net; hexdb.io fine\n",
            "f.txt": "TOKEN=abcdEFGH12345678\nsk-abcdefghijklmnopqrstuvwx\nkey Zk3j9XqL0pQw8RtYh2VnB7cMd5Fa1GsE\nAPI_KEY=change-me-now\n",
            "g.txt": "run cloudflared tunnel\n",
            "secrets.env": "A=1\n", "relay/cloudflared.yml": "x\n", "personal/x.ini": "x\n", "relay/cloudflared.yml.example": "x\n", "secrets.env.example": "A=\n",
            "contract/p.pack": "x\n", "q/area.pack": "x\n",
            "h.txt": "37.51,126.91 and lat: 37.5\n",
        }
        for p, c in files.items():
            os.makedirs(os.path.dirname(os.path.join(t, p)) or t, exist_ok=True)
            open(os.path.join(t, p), "w").write(c)
        sh("git", "add", "-A", cwd=t)
        # the allow entries below: one used, one stale
        os.makedirs(os.path.join(t, "scripts"))
        open(os.path.join(t, ALLOW), "w").write("# c\nhost | * | hexdb.io | public API\nlan-ip | c.txt | 10.1.2.3 | doc\nhost | * | nothing.io | unused\n")
        sh("git", "add", "-A", cwd=t)
        got = {(p, k) for p, n, k, _ in scan(t)}
        want = {("docs/a.md", "coord"), ("b.c", "coord"), ("c.txt", "lan-ip"), ("d.txt", "mac"), ("e.txt", "host"),
                ("f.txt", "token"), ("g.txt", "tunnel"), ("secrets.env", "tracked"), ("relay/cloudflared.yml", "tracked"),
                ("personal/x.ini", "tracked"), ("relay/cloudflared.yml.example", "tracked"), ("q/area.pack", "tracked"),
                (ALLOW, "stale-allow")}
        hits = scan(t)
        assert got == want, (sorted(got ^ want))
        lines = {(p, n, k): s for p, n, k, s in hits}
        assert not any("37.512345" in s or "24:6F" in s or "abcdEFGH" in s for s in lines.values()), "a value was not masked"
        assert [n for p, n, k, s in hits if p == "b.c"] == [1, 2], "e6 and decimal lat must both hit"
        c = [s for p, n, k, s in hits if p == "c.txt"]
        assert len(c) == 1 and "172.32.0.1" in c[0] and "192.168.4.7" not in c[0], c
        assert not [h for h in hits if h[0] in ("ok.txt", "h.txt", "contract/p.pack", "secrets.env.example")], hits
    print("public_check selftest ok")


def main():
    if sys.argv[1:] == ["--selftest"]:
        return selftest()
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(HERE)
    hits = scan(root)
    for p, n, k, s in hits:
        print("%s:%d: %s: %s" % (p, n, k, s))
    sys.exit(1 if hits else 0)


if __name__ == "__main__":
    main()
