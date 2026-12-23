#!/usr/bin/env python3
"""SmallTV self-hosted relay (docs/use/relay.ko.md). Python 3.9+ standard library only.

The device speaks plain HTTP and asks for one small answer; this relay does the HTTPS, the keys and the reshaping:
  GET /d/<adapter>?k=TOKEN            one adapter's latest answer in the device data format (below), from the cache
  GET /t?v=&view=map|board|air&k=TOKEN  everything moving near the area (RELAY_AREA) as one bundle
                                      (contract/bundle.schema.json); 409 when v is not the area pack's version

Adapters are JSON files in adapters/ (one per name). A plain adapter is fetched on its own every "every" seconds and
reshaped by "out"; the device only ever reads the cache.
Plugins (RELAY_PLUGINS in secrets.env: a directory, relative to --dir, of NAME.py files): an adapter with "plugin": NAME
asks NAME.py's source(adapter, env, place=None) instead of its "url" and gets the document "out" reshapes; an area
source {"type": "plugin", "plugin": NAME} in the air mode gets source(source, env, (lat, lon, km)) and returns aircraft
(model.Fix, or dicts in the readsb "ac" shape). A plugin is your own code, run in the relay (docs/make/adapters.ko.md).

Device data format (features/feeds/feeds.h): text, "key=value" lines, at most MAX_BODY bytes; one format for every
chart: how to draw (k=), the bytes (d=, 0..255, one line a row) and a few labels. All arithmetic happens here.
  k=<mark: line area step bar dot candle heat gauge ring donut pie big ticker table>
  d=<hex bytes, up to 240>  (up to 4 lines, as long as the first)   g=<grid columns>   b=<base line byte>
  l=<label> t=<big text> c=<change, a leading - means down> u=<unit> r=<low label>|<high label>
  m=<ticker text, or table rows "left;right|...">   a=<seconds since the upstream answer>
Text keeps only what the device font has (DEVICE_GLYPHS), ASCII letters upper-cased.

  python3 relay.py serve [--host 127.0.0.1] [--port 8090] [--dir DIR]   the service (secrets: DIR/secrets.env, or
                                                    $CREDENTIALS_DIRECTORY/secrets.env under systemd LoadCredential)
  python3 relay.py try ADAPTER.json|-                 fetch once and print {"status","raw","fields","body"}
  python3 relay.py transform -                        {"adapter", "raw"} on stdin -> {"fields","body"} (no network)
"""
import hmac, http.client, importlib.util, ipaddress, json, math, os, re, sys, threading, time, urllib.error, urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, quote, urlencode, urlparse

# python3 -I (the hardened service) leaves this directory off sys.path: the relay's own modules are found from here.
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import contract  # noqa: E402
import model  # noqa: E402
import plan  # noqa: E402
from contract import (MAX_BODY, NAME, clean, data_of, device_body, expr, fmt_number, ohlc, path_get,  # noqa: E402,F401
                      resample, transform)
import providers  # noqa: E402
from providers import gtfs, korail, kr_bus, readsb, seoul  # noqa: E402

UA = "smalltv-relay/1 (personal display)"


# --- upstream ---

def load_env(path):
    vals = {}
    if os.path.isfile(path):
        for line in open(path, encoding="utf-8"):
            k, sep, v = line.strip().partition("=")
            if sep and not k.startswith("#"): vals[k.strip()] = v.strip()
    return vals


def subst(s, env):
    """${NAME} from secrets.env; ${DAYS_AGO:N} the UTC date N days back (YYYY-MM-DD)."""
    def one(m):
        if m.group(1) == "DAYS_AGO": return time.strftime("%Y-%m-%d", time.gmtime(time.time() - 86400 * int(m.group(2))))
        return env.get(m.group(1), "")
    return re.sub(r"\$\{([A-Z0-9_]+)(?::(\d+))?\}", one, s)


def fetch_json(url, headers=None, timeout=8.0):
    """(doc, None) or (None, why): "http 401 <start of the upstream's body>", "timeout", "net", "json"."""
    req = urllib.request.Request(url, headers={"user-agent": UA, "accept": "application/json", **(headers or {})})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            raw = r.read(2_000_000)
    except urllib.error.HTTPError as e:   # the body says why ("invalid api key", "rate limited"): kept, short
        try: why = " ".join(e.read(200).decode("utf-8", "replace").split())[:80]
        except OSError: why = ""
        return None, f"http {e.code} {why}".strip()
    except (TimeoutError, OSError, http.client.HTTPException) as e:   # IncompleteRead: a cut-off chunked body
        return None, "timeout" if "timed out" in str(e) else "net"
    try:
        return json.loads(raw), None
    except ValueError:
        return None, "json"


def load_plugins(root, env):
    """{name: module} from RELAY_PLUGINS (empty: none)."""
    d = env.get("RELAY_PLUGINS", "")
    if not d: return {}
    d = os.path.join(root, d)
    if not os.path.isdir(d): raise SystemExit(f"relay: RELAY_PLUGINS {d} is not a directory")
    out = {}
    for fn in sorted(os.listdir(d)):
        if fn.endswith(".py") and NAME.match(fn[:-3]):
            spec = importlib.util.spec_from_file_location("relay_plugin_" + fn[:-3], os.path.join(d, fn))
            m = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(m)
            if not callable(getattr(m, "source", None)): raise SystemExit(f"relay: plugin {fn} has no source()")
            out[fn[:-3]] = m
    return out


def plugin_call(plugins, a, env, place=None):
    """(result, None) or (None, why) from the adapter's plugin; a crash is a reason, not a dead relay."""
    try: r = plugins[a["plugin"]].source(a, env, place)
    except Exception as e: return None, f"plugin {a['plugin']}: {type(e).__name__}"   # noqa: BLE001 (someone else's code)
    return (r, None) if r is not None else (None, f"plugin {a['plugin']}: none")


def fetch_doc(a, env, plugins):
    """A plain adapter's document: its plugin's, else its url's."""
    if a.get("plugin"): return plugin_call(plugins, a, env)
    return fetch_json(subst(a["url"], env), {k: subst(v, env) for k, v in a.get("headers", {}).items()}, float(a.get("timeout", 8)))


class Relay:
    def __init__(self, root, env=None, clock=time.time):
        self.root, self.clock = root, clock
        self.env = load_env(os.path.join(os.environ.get("CREDENTIALS_DIRECTORY", root), "secrets.env")) if env is None else env
        self.adapters = {}
        adir = os.path.join(root, "adapters")
        for fn in sorted(os.listdir(adir)) if os.path.isdir(adir) else []:
            if fn.endswith(".json"):
                a = json.load(open(os.path.join(adir, fn), encoding="utf-8"))
                if not NAME.match(a.get("name", "")): raise SystemExit(f"relay: {fn}: name must match {NAME.pattern}")
                self.adapters[a["name"]] = a
        self.plugins = load_plugins(root, self.env)
        for a in self.adapters.values():
            if a.get("plugin") and a["plugin"] not in self.plugins:
                raise SystemExit(f"relay: adapter {a['name']}: no plugin {a['plugin']} in RELAY_PLUGINS")
        self.cache, self.hits, self.lock = {}, {}, threading.Lock()
        self.transit = None
        if self.env.get("RELAY_AREA"):
            path = os.path.join(root, self.env["RELAY_AREA"])
            cred = os.path.join(os.environ.get("CREDENTIALS_DIRECTORY", ""), os.path.basename(path))   # the isolated unit's LoadCredential=
            area = json.load(open(cred if os.environ.get("CREDENTIALS_DIRECTORY") and os.path.isfile(cred) else path, encoding="utf-8"))
            self.transit = Transit(self, area, os.environ.get("STATE_DIRECTORY", root))

    def fetch_file(self, url, headers, timeout, path, cap):
        """(status, headers) of one upstream GET streamed into path in 64 KB pieces (a GTFS zip: never whole in memory);
        status 0 on a network failure or past cap bytes."""
        req = urllib.request.Request(url, headers={"user-agent": UA, **(headers or {})})
        try:
            with urllib.request.urlopen(req, timeout=timeout) as r, open(path, "wb") as f:
                n = 0
                while True:
                    piece = r.read(65536)
                    if not piece:
                        break
                    n += len(piece)
                    if n > cap:
                        return 0, {}
                    f.write(piece)
                return r.status, {k.lower(): v for k, v in r.headers.items()}
        except urllib.error.HTTPError as e:
            return e.code, {}
        except (TimeoutError, OSError, http.client.HTTPException, ValueError):
            return 0, {}

    def fetch_bytes(self, url, headers=None, timeout=10.0, cap=20_000_000):
        """(status, body, headers) of one upstream GET; status 0 on a network failure, the body capped at cap bytes."""
        req = urllib.request.Request(url, headers={"user-agent": UA, **(headers or {})})
        try:
            with urllib.request.urlopen(req, timeout=timeout) as r:
                return r.status, r.read(cap), {k.lower(): v for k, v in r.headers.items()}
        except urllib.error.HTTPError as e:
            return e.code, b"", {}
        except (TimeoutError, OSError, http.client.HTTPException, ValueError):
            return 0, b"", {}

    # Per-adapter request limit: at most "limit" device requests a minute (default 60), else 429.
    def allow(self, name, cap=None):
        a = self.adapters.get(name, {})   # /t: the area's "limit"
        now, cap = self.clock(), int(cap or a.get("limit", 60))
        with self.lock:
            t = [x for x in self.hits.get(name, []) if now - x < 60]
            if len(t) >= cap:
                self.hits[name] = t
                return False
            t.append(now)
            self.hits[name] = t
            return True

    # Calls to one public upstream an hour, all places together (UPSTREAM_PER_HOUR, default 60): the cache already
    # sends one call per place and 90 s; this caps many places or a misbehaving device.
    def spend(self, upstream):
        now, cap = self.clock(), int(self.env.get("UPSTREAM_PER_HOUR", "60") or 60)
        with self.lock:
            t = [x for x in self.hits.get("@" + upstream, []) if now - x < 3600]
            ok = len(t) < cap
            if ok: t.append(now)
            self.hits["@" + upstream] = t
            return ok

    def refresh(self, name):
        """Fetch a plain adapter once into the cache. A failure keeps the last answer (its age grows) and the reason."""
        a = self.adapters[name]
        doc, err = fetch_doc(a, self.env, self.plugins)
        fields = None
        if doc is not None:
            try: fields = transform(doc, a["out"])
            except (ValueError, KeyError, TypeError, ZeroDivisionError, OverflowError) as e: err = f"out: {e}"
        with self.lock:
            old = self.cache.get(name, {})
            self.cache[name] = {"fields": fields, "at": self.clock()} if fields else {**old, "err": err}
            if fields: self.cache[name]["err"] = None
        return err

    def answer(self, name):
        """(status, content type, body) for /d/<name> (plain adapters)."""
        c = self.cache.get(name)
        if not c or not c.get("fields"):
            return 503, "text/plain", f"e={(c or {}).get('err') or 'cold'}\n"
        return 200, "text/plain", device_body(c["fields"], self.clock() - c["at"])

    def handle(self, path, query):
        """(status, type, body) for one device request (the HTTP handler and the tests call this)."""
        q = parse_qs(query)
        tok = self.env.get("RELAY_TOKEN", "")
        # A threshold, not a secret (plain HTTP): it keeps strangers from burning the upstream limits.
        if len(tok) < 8 or not hmac.compare_digest(q.get("k", [""])[0].encode(), tok.encode()): return 403, "text/plain", ""
        if path == "/t":
            if not self.transit: return 404, "text/plain", "smalltv-relay: no RELAY_AREA\n"
            return self.transit.answer(q) if self.allow("t", self.transit.area.get("limit")) else (429, "text/plain", "e=limit\n")
        m = re.match(r"^/d/([a-z0-9_-]{1,11})$", path)
        if not m or m.group(1) not in self.adapters: return 404, "text/plain", "smalltv-relay: GET /d/<adapter>?k=\n"
        name = m.group(1)
        if not self.allow(name): return 429, "text/plain", "e=limit\n"
        return self.answer(name)

    def run_schedules(self, stop):
        """One thread: each plain adapter refreshed every "every" seconds (at least 30), the first right away."""
        due = {n: 0.0 for n in self.adapters}
        while not stop.is_set():
            now = self.clock()
            if self.transit:
                try: self.transit.tick(now)
                except Exception as e:   # a bad source never stops the schedule   # noqa: BLE001
                    sys.stderr.write(f"relay: transit crash: {type(e).__name__}\n")
            for n in due:
                if now >= due[n]:
                    try: err = self.refresh(n)
                    except Exception as e:   # one bad adapter never stops the others' schedule
                        err = f"crash: {type(e).__name__}"
                    sys.stderr.write(f"relay: {n} {'ok' if not err else err}\n")   # the upstream's reason, logged
                    due[n] = now + max(30, int(self.adapters[n].get("every", 300)))
            stop.wait(1)


AGE_MAX_S = 900   # contract/bundle.schema.json "age" maximum
BUS_MAX_S = 600   # bus positions and arrivals older than this give no rows


class Transit:
    """GET /t (docs/adr/0010-one-model-clean-architecture.md 2.4): one area (RELAY_AREA in secrets.env, an area file made by
    studio/area.py), its sources called on their own schedule, one bundle a device poll. GTFS static once a day with a
    conditional GET, kept on disk; GTFS-realtime trips every 60 s and vehicles every 30 s, only while a device asked
    within plan.IDLE_S (vehicles: the map); aircraft on demand, cached for their source's "every". tick() is the one
    place a call is made, so the tests count calls with a fake clock."""
    EVERY = {"gtfs": 86400, "gtfs-rt": 60, "gtfs-rt-vehicles": 30, "readsb": 60, "readsb-file": 15}

    def __init__(self, relay, area, data_dir):
        self.r, self.area, self.dir = relay, area, data_dir
        self.built = area.get("built") or {}
        self.tt, self.rt, self.positions = None, {}, []
        self.due, self.meta, self.got = {}, {}, {}   # source key -> next call, (etag, last-modified), time of last data
        self.polls = {"map": 0.0, "board": 0.0, "air": 0.0}
        self.air_cache, self.routes, self.air_now = {}, {}, []
        self.calls = []   # (time, source key): the hour's upstream calls (tests, /api numbers)
        self.day_calls = {}   # source id -> (local date, calls that day): the key's daily cap
        self.region = {}      # source id -> what it last gave (raw rows, records, positions)
        self.lock = threading.Lock()
        for sid, src in self.sources("gtfs"):
            path = self.zip_path(sid, src)
            if not os.path.isfile(path):   # validators without their zip would make "not modified" leave nothing
                if os.path.exists(path + ".meta"):
                    os.remove(path + ".meta")
                continue
            try:
                with open(path + ".meta", encoding="utf-8") as f:
                    self.meta[sid] = tuple(json.load(f))[:2]
            except (OSError, ValueError, TypeError):
                pass
            self.load_gtfs(sid, path)

    def sources(self, kind=None):
        return [(k, v) for k, v in sorted((self.area.get("sources") or {}).items()) if kind is None or v.get("type") == kind]

    def zip_path(self, sid, src):
        return os.path.join(self.r.root, src["path"]) if src.get("path") else os.path.join(self.dir, "gtfs-%s.zip" % sid)

    def wanted(self):
        """The GTFS route_ids and stop_ids the area uses."""
        b = self.built
        return ({r["gtfs"] for r in b.get("routes", []) if r.get("gtfs")},
                {s["id"] for s in b.get("board", [])})

    def load_gtfs(self, sid, path):
        """The kept zip at start; a bad one leaves no timetable and a reason in the log, the relay serving the rest."""
        routes, stops = self.wanted()
        try:
            with open(path, "rb") as f:
                self.tt = gtfs.index(f, routes, stops)
        except Exception as e:   # noqa: BLE001
            self.meta.pop(sid, None)   # asked again in full, not "not modified"
            sys.stderr.write(f"relay: {sid} gtfs {type(e).__name__}\n")

    def local(self, now):
        """(hour, [(yyyymmdd, weekday, base)] for yesterday and today) in the area's time zone; base: noon minus 12 h."""
        from datetime import datetime, timedelta, timezone
        try:
            from zoneinfo import ZoneInfo
            tz = ZoneInfo(self.area.get("tz") or "UTC")
        except Exception:   # no tz database on this host: UTC   # noqa: BLE001
            tz = timezone.utc
        t = datetime.fromtimestamp(now, tz)
        days = []
        for back in (1, 0):
            d = (t - timedelta(days=back)).date()
            noon = datetime(d.year, d.month, d.day, 12, tzinfo=tz)
            days.append((d.strftime("%Y%m%d"), d.weekday(), noon.timestamp() - 43200))
        return t.hour, days

    def spend(self, key, now):
        self.calls = [c for c in self.calls if now - c[0] < 3600] + [(now, key)]

    def call(self, fn, *a):
        """fn(*a) with the lock let go: a call upstream (or a long read) never holds up the device's answers. Only tick,
        on the scheduler thread, calls out; answers read what it left, under the lock."""
        self.lock.release()
        try:
            return fn(*a)
        finally:
            self.lock.acquire()

    def tick(self, now=None):
        with self.lock:
            self._tick(self.r.clock() if now is None else now)

    def _tick(self, now):
        """Every call that is due now. Real-time sources wait while no device asks (plan.IDLE_S)."""
        now = self.r.clock() if now is None else now
        hour = self.local(now)[0]
        for sid, src in self.sources():
            kind = src["type"]
            if kind == "gtfs" and not src.get("path"):
                if now >= self.due.get(sid, 0):
                    self.due[sid] = now + int(src.get("every", self.EVERY["gtfs"]))
                    self.fetch_gtfs(sid, src, now)
            elif kind == "gtfs-rt":
                if plan.quiet(hour, src.get("quiet")):
                    continue
                for part, url, view in (("trips", src.get("trips"), ("map", "board")), ("vehicles", src.get("vehicles"), ("map",))):
                    key = sid + ":" + part
                    if not url or now - max(self.polls[v] for v in view) > plan.IDLE_S or now < self.due.get(key, 0):
                        continue
                    every = int(src.get("every", self.EVERY["gtfs-rt"])) if part == "trips" else self.EVERY["gtfs-rt-vehicles"]
                    self.due[key] = now + every
                    self.fetch_rt(key, src, url, part, now)
            elif kind == "seoul":
                self.tick_seoul(sid, src, now)
            elif kind == "korail":
                self.tick_korail(sid, src, now)
            elif kind == "kr-bus":
                self.tick_bus(sid, src, now)
            elif kind == "kr-bus-stop":
                self.tick_stops(sid, src, now)
        air = (self.area.get("modes") or {}).get("air")
        if air and self.asked(("map", "air"), now) and now >= self.due.get("air", 0):
            srcs = [(self.area.get("sources") or {}).get(k, {}) for k in air.get("sources", [])]
            self.due["air"] = now + min([int(s.get("every", self.EVERY.get(s.get("type"), 60))) for s in srcs] or [60])
            self.air_now = self.fixes(now)
            if air.get("routes", True):   # the nearest three's routes, ready for the answers
                o = self.area["origin"]
                for a in plan.air_rows(self.air_now, o["lat"], o["lon"], float(air.get("radius_km", 20)),
                                       int(air.get("alt_max_ft", plan.ALT_MAX_FT)))[:3]:
                    self.route_of(a.call, now)

    def routes_of(self, kind):
        """(route index, the source's key for it) of the built routes a source type serves."""
        return [(i, (r.get("provider") or {})[kind]) for i, r in enumerate(self.built.get("routes", []))
                if kind in (r.get("provider") or {})]

    def count(self, sid, now):
        """Calls today (local date) for a source with a daily cap, after counting this one."""
        d = self.local(now)[1][-1][0]
        n = self.day_calls.get(sid, (d, 0))
        self.day_calls[sid] = (d, (n[1] if n[0] == d else 0) + 1)

    def calls_today(self, sid, now):
        d = self.local(now)[1][-1][0]
        n = self.day_calls.get(sid, (d, 0))
        return n[1] if n[0] == d else 0

    def sec_of_day(self, now):
        from datetime import datetime
        t = datetime.fromtimestamp(now, self.local_tz())
        return t.hour * 3600 + t.minute * 60 + t.second

    def local_tz(self):
        from datetime import timezone
        try:
            from zoneinfo import ZoneInfo
            return ZoneInfo(self.area.get("tz") or "UTC")
        except Exception:   # noqa: BLE001
            return timezone.utc

    def asked(self, views, now):
        return now - max(self.polls[v] for v in views) <= plan.IDLE_S

    def tick_seoul(self, sid, src, now):
        """Every route of the source in one call each, while the map is asked for, outside the quiet hours, spaced so
        the day's calls stay under per_day. A failed call waits like a good one: an outage costs no more calls."""
        if not self.asked(("map", "board"), now) or plan.quiet(self.sec_of_day(now) // 3600, src.get("quiet")):
            return
        wait = plan.budget_wait(self.sec_of_day(now), src.get("quiet"), self.calls_today(sid, now),
                                int(src.get("per_day", 900)), int(src.get("every", 100)))
        st = self.region.setdefault(sid, {"try": None, "rows": {}})
        if wait is None or (st["try"] is not None and now - st["try"] < wait):
            return
        st["try"] = now
        for _, key in self.routes_of("seoul"):
            self.count(sid, now)
            self.spend(sid, now)
            code, body, _ = self.call(self.r.fetch_bytes, subst(src["url"], self.r.env).replace("{route}", key), {}, 9, 2_000_000)
            if code == 200:
                try:
                    doc = json.loads(body)
                except ValueError:
                    doc = None
                if doc is not None and seoul.parse(doc, now, [], [], src, key) is not None:
                    st["rows"][key] = (now, doc)
                    self.got[sid] = now

    def tick_korail(self, sid, src, now):
        """Once a local day after the quiet hours: last week's stops at the source's stations and today's plan. A failed
        day is tried again an hour later, four times at most."""
        hour, days = self.local(now)
        quiet_span = src.get("quiet") or [1, 5]
        if plan.quiet(hour, quiet_span) or hour < quiet_span[1]:
            return
        today = days[-1][0]
        st = self.region.setdefault(sid, {"day": None, "tries": 0, "at": None, "recs": None, "runs": None, "old": None})
        if st["day"] != today:
            if st["recs"]:
                st["old"] = (st["day"], st["recs"], st["runs"])
            st.update(day=today, tries=0, at=None, recs=None, runs=None)
        if st["recs"] is not None or st["tries"] >= 4 or (st["at"] is not None and now - st["at"] < 3600):
            return
        st["tries"] += 1
        st["at"] = now
        from datetime import datetime, timedelta
        week = (datetime.strptime(today, "%Y%m%d") - timedelta(days=7)).strftime("%Y%m%d")
        for ri, _ in self.routes_of("korail")[:1]:
            route = self.built["routes"][ri]
            place = korail.placer([s["id"] for s in route["stops"]], [s["m"] for s in route["stops"]], src.get("anchors"),
                                  src.get("aliases"))
            recs = []
            for stn in src.get("stations", []):
                rows = self.korail_pages(sid, src, "travelerTrainRunInfo2", {"cond[run_ymd::GTE]": week,
                                         "cond[run_ymd::LTE]": week, "cond[stn_nm::EQ]": stn}, now)
                if rows is None or rows is False:
                    return
                recs += korail.records({"response": {"header": {"resultCode": "0"}, "body": {"items": {"item": rows}}}}, place)
            plan_rows = self.korail_pages(sid, src, "travelerTrainRunPlan2", {"cond[run_ymd::GTE]": today,
                                          "cond[run_ymd::LTE]": today}, now)
            nos = []
            for it in plan_rows or []:
                try:
                    nos.append(int(it.get("trn_no")))
                except (TypeError, ValueError):
                    nos.append(None)
            st["recs"], st["runs"] = recs, korail.plan_runs(bool(plan_rows) or plan_rows == [], nos) if plan_rows is not False else None
            self.got[sid] = now

    def korail_pages(self, sid, src, op, cond, now, rows=1000, pages=3):
        """Every row of one operation, at most pages x rows; None on a failure, False when cut short."""
        got = []
        for page in range(1, pages + 1):
            q = {"serviceKey": subst(src.get("key", ""), self.r.env), "returnType": "json", "numOfRows": rows, "pageNo": page, **cond}
            self.spend(sid, now)
            code, body, _ = self.call(self.r.fetch_bytes, src["url"].rstrip("/") + "/" + op + "?" + urlencode(q), {}, 15, 5_000_000)
            ok, items, total = korail.items(body) if code == 200 else (False, [], 0)
            if not ok:
                return None
            got += items
            if len(got) >= total:
                return got
            if page * rows >= total:
                return False
        return False

    def korail_now(self, sid, now):
        """Estimates at now: today's run day, or before the quiet hours end yesterday's with the clock past 24 h."""
        st = self.region.get(sid)
        if not st:
            return []
        hour, days = self.local(now)
        sec = self.sec_of_day(now)
        pick = None
        if st.get("day") == days[-1][0] and st.get("recs"):
            pick = (st["recs"], st["runs"], sec)
        elif st.get("old") and st["old"][0] == days[0][0] and st["old"][1]:
            pick = (st["old"][1], st["old"][2], sec + 86400)
        elif st.get("day") == days[0][0] and st.get("recs"):
            pick = (st["recs"], st["runs"], sec + 86400)
        if not pick:
            return []
        out = []
        for ri, key in self.routes_of("korail")[:1]:
            route = self.built["routes"][ri]
            out += korail.estimates(pick[0], pick[2], set(pick[1]) if pick[1] else None, [s["id"] for s in route["stops"]],
                                    [s["m"] for s in route["stops"]], key)
        return out

    def tick_bus(self, sid, src, now):
        """Each route of the source every plan.every_for(routes, active hours, per_day) seconds while the board is asked
        for; its stop sequence once a day."""
        routes = self.routes_of("kr-bus")
        if not routes or not self.asked(("board",), now) or plan.quiet(self.sec_of_day(now) // 3600, src.get("quiet")):
            return
        span = src.get("quiet")
        active = 24 - ((span[1] - span[0]) % 24 if span else 0)
        every = plan.every_for(len(routes), active, int(src.get("per_day", 0)), int(src.get("every", 60)))
        st = self.region.setdefault(sid, {"stops": {}, "pos": {}, "next": {}})
        for _, key in routes:
            if now < st["next"].get(key, 0):
                continue
            st["next"][key] = now + every
            if key not in st["stops"] or now - st["stops"][key][0] > 86400:
                self.spend(sid, now)
                code, body, _ = self.call(self.r.fetch_bytes, subst(src["stops_url"], self.r.env).replace("{route}", key), {}, 9, 2_000_000)
                got = kr_bus.stops(body, src) if code == 200 else None
                if got:
                    st["stops"][key] = (now, got)
            self.spend(sid, now)
            code, body, _ = self.call(self.r.fetch_bytes, subst(src["url"], self.r.env).replace("{route}", key), {}, 9, 2_000_000)
            got = kr_bus.positions(body, src, key) if code == 200 else None
            if got is not None:
                st["pos"][key] = (now, got)
                self.got[sid] = now

    def stops_of(self, sid, src):
        modes = self.area.get("modes") or {}
        return src.get("stops") or [b["id"] for b in self.built.get("board", [])
                                    if sid in (modes.get(b.get("mode")) or {}).get("sources", [])]

    def tick_stops(self, sid, src, now):
        """Each of the source's stops (its "stops", else the board stops of the modes that name it) every
        plan.every_for(stops, active hours, per_day) seconds while the board is asked for. Keys go into the URL
        encoded, as the provider issued them."""
        stops = self.stops_of(sid, src)
        if not stops or not self.asked(("board",), now) or plan.quiet(self.sec_of_day(now) // 3600, src.get("quiet")):
            return
        span = src.get("quiet")
        active = 24 - ((span[1] - span[0]) % 24 if span else 0)
        every = plan.every_for(len(stops), active, int(src.get("per_day", 0)), int(src.get("every", 60)))
        st = self.region.setdefault(sid, {"arr": {}, "next": {}})
        env = {k: quote(v, safe="") for k, v in self.r.env.items()}
        for stop in stops:
            if now < st["next"].get(stop, 0):
                continue
            st["next"][stop] = now + every
            self.spend(sid, now)
            code, body, _ = self.call(self.r.fetch_bytes, subst(src["url"], env).replace("{stop}", quote(stop, safe="")), {}, 9, 2_000_000)
            got = kr_bus.arrivals(body, src) if code == 200 else None
            if got is not None:
                st["arr"][stop] = (now, got)
                self.got[sid] = now

    def fetch_gtfs(self, sid, src, now):
        etag, lm = self.meta.get(sid, (None, None))
        hdr = {k: subst(v, self.r.env) for k, v in (src.get("headers") or {}).items()}
        if etag: hdr["if-none-match"] = etag
        if lm: hdr["if-modified-since"] = lm
        self.spend(sid, now)
        path = self.zip_path(sid, src)
        tmp = path + ".part"
        code, h = self.call(self.r.fetch_file, subst(src["url"], self.r.env), hdr, 60, tmp, 500_000_000)
        if code != 200:
            if code != 304:
                sys.stderr.write(f"relay: {sid} {code}\n")
            if os.path.exists(tmp):
                os.remove(tmp)
            return
        try:
            routes, stops = self.wanted()
            def index():
                with open(tmp, "rb") as f:
                    return gtfs.index(f, routes, stops)
            tt = self.call(index)
        except Exception as e:   # a bad zip keeps the last good one   # noqa: BLE001
            sys.stderr.write(f"relay: {sid} gtfs {type(e).__name__}\n")
            os.remove(tmp)
            return
        os.replace(tmp, path)
        self.meta[sid] = (h.get("etag"), h.get("last-modified"))
        with open(path + ".meta", "w", encoding="utf-8") as f:   # the next start asks "not modified" too
            json.dump(list(self.meta[sid]), f)
        self.tt = tt
        self.got[sid] = now

    def fetch_rt(self, key, src, url, part, now):
        hdr = {k: subst(v, self.r.env) for k, v in (src.get("headers") or {}).items()}
        self.spend(key, now)
        code, body, _ = self.call(self.r.fetch_bytes, subst(url, self.r.env), hdr, 10, 20_000_000)
        got = providers.PARSE["gtfs-rt"](body) if code == 200 else None
        if got is None:
            sys.stderr.write(f"relay: {key} {code if code != 200 else 'parse'}\n")
            return
        _, delays, positions = got
        if part == "trips":
            self.rt = plan.delays_of(delays)
        else:
            self.positions = positions
        self.got[key] = now

    def fixes(self, now):
        """Aircraft from the air mode's sources: a receiver's file each time; an aggregator at most once per its every.
        Inside a receiver's radius the aggregators are not asked: the home's place stays home."""
        air = (self.area.get("modes") or {}).get("air") or {}
        srcs = [(k, (self.area.get("sources") or {}).get(k, {})) for k in air.get("sources", [])]
        radius = float(air.get("radius_km", 20))
        out, covered = [], any(s.get("type") == "readsb-file" and float(s.get("radius_km", 0)) >= radius for _, s in srcs)
        for sid, s in srcs:
            if s.get("type") == "plugin":   # your own code first; nothing from it is not an error
                o = self.area["origin"]
                got, _ = self.call(plugin_call, self.r.plugins, s, self.r.env, (o["lat"], o["lon"], radius))
                if isinstance(got, list):
                    out += [f for f in got if isinstance(f, model.Fix)] + (readsb.parse({"ac": [f for f in got if isinstance(f, dict)]}) or [])
                    self.got[sid] = now
            elif s.get("type") == "readsb-file":
                try:
                    with open(s["path"], "rb") as f:
                        got = providers.PARSE["readsb-file"](f.read(4_000_000), int(s.get("max_seen_s", 60)))
                except OSError:
                    got = None
                if got is not None:
                    out += got
                    self.got[sid] = now
        agg = [(sid, s) for sid, s in srcs if s.get("type") == "readsb"]
        if agg and not covered:   # the aggregators in their order: the first that answers; a key's 401: once without it
            c = self.air_cache.get("readsb")
            if not c or now - c[0] >= min(int(s.get("every", self.EVERY["readsb"])) for _, s in agg):
                o = self.area["origin"]
                lat, lon, nm = round(o["lat"], 2), round(o["lon"], 2), plan.nm_of(radius)
                got = None
                for sid, s in agg:
                    url = subst(s["url"], self.r.env).format(lat=lat, lon=lon, nm=nm) if s.get("url") \
                        else readsb.url(s.get("upstream", "adsb.lol"), lat, lon, nm)
                    hdr = {k: v for k, v in ((k, subst(v, self.r.env)) for k, v in (s.get("headers") or {}).items()) if v}
                    for h in ([hdr, {}] if hdr else [{}]):
                        if not self.r.spend(s.get("upstream", sid)):
                            break
                        self.spend(sid, now)
                        code, body, _ = self.call(self.r.fetch_bytes, url, h, 6, 2_000_000)
                        got = readsb.parse(body) if code == 200 else None
                        if got is not None or code != 401:
                            break
                    if got is not None:
                        self.got[sid] = now
                        break
                c = self.air_cache["readsb"] = (now, got if got is not None else (c[1] if c else []))
            out += c[1]
        return out

    def route_of(self, call, now):
        """hexdb.io's route for a callsign ("RKPC-RKSS"), asked once per callsign (only the callsign leaves)."""
        if not call:
            return ""
        if call not in self.routes:
            self.spend("hexdb", now)
            code, body, _ = self.call(self.r.fetch_bytes, "https://hexdb.io/callsign-route?callsign=" + call, {}, 1.5, 64)
            t = body.decode("utf-8", "replace").strip() if code == 200 else ""
            self.routes[call] = t if re.match(r"^[A-Z0-9]{3,4}-[A-Z0-9]{3,4}$", t) else ""
        return self.routes[call]

    def answer(self, q):
        """One bundle from what tick has left: no upstream call here, the lock held while it reads."""
        with self.lock:
            return self._answer(q)

    def online_lines(self, now, t0, src, events):
        """The line vehicles the region sources (Seoul real time, the Korail estimates) put on the built routes."""
        veh = []
        for sid, s in self.sources("seoul"):
            for key, (at, doc) in (self.region.get(sid) or {}).get("rows", {}).items():
                if now - at <= AGE_MAX_S:
                    route = self.built["routes"][plan.route_of(self.built, "seoul", key)]
                    veh += plan.online_vehicles(self.built, "seoul", seoul.parse(
                        doc, t0, [x["id"] for x in route["stops"]], [x["m"] for x in route["stops"]], s, key) or [])
                    src.append("SEOUL")
                    events.append(self.region[sid]["try"] + plan.budget_wait(
                        self.sec_of_day(now), s.get("quiet"), self.calls_today(sid, now), int(s.get("per_day", 900)),
                        int(s.get("every", 100))) if self.calls_today(sid, now) < int(s.get("per_day", 900)) else None)
        for sid, s in self.sources("korail"):
            est = plan.online_vehicles(self.built, "korail", self.korail_now(sid, t0))
            if est:
                veh += est
                src.append("KORAIL")
                events.append(now + 60)   # the timetable moves the estimates on; a minute is close enough
        return veh

    def awaited(self, view, now):
        """True when a source of the view that waits for a device to ask (plan.IDLE_S) has nothing recent and its call is
        due: tick makes it within a second, so the device should ask again soon. Not in the source's quiet hours, nor
        while its budget holds the next call back. A failed call is not due, so an outage has no short wait."""
        old = lambda at, limit: at is None or now - at > limit
        sec = self.sec_of_day(now)
        for sid, src in self.sources():
            kind, st = src["type"], self.region.get(sid) or {}
            if plan.quiet(sec // 3600, src.get("quiet")):
                continue
            if kind == "gtfs-rt" and view != "air":
                for part in ("trips", "vehicles") if view == "map" else ("trips",):
                    key = sid + ":" + part
                    if src.get(part) and now >= self.due.get(key, 0) and old(self.got.get(key), AGE_MAX_S):
                        return True
            elif kind == "seoul" and view != "air" and self.routes_of("seoul"):
                wait = plan.budget_wait(sec, src.get("quiet"), self.calls_today(sid, now), int(src.get("per_day", 900)),
                                        int(src.get("every", 100)))
                if wait is not None and old(st.get("try"), wait) and old(self.got.get(sid), AGE_MAX_S):
                    return True
            elif kind in ("kr-bus", "kr-bus-stop") and view == "board":
                keys, have = ([k for _, k in self.routes_of(kind)], "pos") if kind == "kr-bus" else (self.stops_of(sid, src), "arr")
                if any(now >= st.get("next", {}).get(k, 0) and old(st.get(have, {}).get(k, (None,))[0], BUS_MAX_S) for k in keys):
                    return True
        air = (self.area.get("modes") or {}).get("air")
        return bool(air) and view != "board" and now >= self.due.get("air", 0) and all(
            old(self.got.get(k), AGE_MAX_S) for k in air.get("sources", []))

    def _answer(self, q):
        b = self.built
        if not b:
            return 404, "text/plain", "smalltv-relay: the area has no built part (studio/area.py)\n"
        try:
            v = int(q.get("v", ["0"])[0])
        except ValueError:
            v = 0
        if v != b["v"]:
            return 409, "application/json", json.dumps({"err": "ver", "v": b["v"]})
        view = q.get("view", [""])[0]
        if view not in self.polls:
            return 400, "application/json", '{"err":"view"}'
        now = self.r.clock()
        self.polls[view] = now   # the scheduler asks the real-time sources while devices ask
        modes = self.area.get("modes") or {}
        tt, rt, positions = self.tt, self.rt, self.positions
        # Every row is true at t0 = now - age (contract/bundle.schema.json): age is how old the newest data the view uses
        # is, and the timetable, the estimates and the bus arrivals are all worked out for that moment. Data older than
        # the age a bundle can carry (after a quiet spell, an outage) is left out, so no row is from before then.
        fresh = lambda k: k in self.got and now - self.got[k] <= AGE_MAX_S
        if any(k.endswith(":trips") for k in self.got) and not any(fresh(k) for k in self.got if k.endswith(":trips")):
            rt = {}
        if any(k.endswith(":vehicles") for k in self.got) and not any(fresh(k) for k in self.got if k.endswith(":vehicles")):
            positions = []
        used = [k for k in self.got if fresh(k) and ((k.endswith(":trips") and view != "air") or (k.endswith(":vehicles") and view == "map"))]
        if view in ("map", "board"):
            used += [sid for sid, _ in self.sources("seoul") if fresh(sid)]
        if view == "board":
            used += [sid for sid, _ in self.sources("kr-bus") + self.sources("kr-bus-stop") if fresh(sid)]
        if view in ("map", "air") and "air" in modes:
            used += [k for k in modes["air"].get("sources", []) if fresh(k)]
        age = max(0, min([now - self.got[k] for k in used] or [0]))
        t0 = now - age
        hour, days = self.local(t0)
        veh, air, dep, events, src = [], [], [], [], []
        for key, when in self.due.items():
            if ":" in key and (view == "map" or key.endswith(":trips")):
                events.append(when + 1)   # a source's next answer
        if view in ("map", "air") and "air" in modes:
            o = self.area["origin"]
            stale = not any(fresh(k) for k in modes["air"].get("sources", []))
            air = plan.air_rows([] if stale else self.air_now, o["lat"], o["lon"], float(modes["air"].get("radius_km", 20)),
                                int(modes["air"].get("alt_max_ft", plan.ALT_MAX_FT)))
            if modes["air"].get("routes", True):
                for a in air[:3]:
                    a.route = self.routes.get(a.call, "")
            src.append("ADS-B")
            events.append(self.due.get("air", now) + 1)
        if view == "map" and tt is not None:
            o = self.area["origin"]
            veh, enter = plan.line_vehicles(self.area, tt, rt, positions, t0, days, o["lat"], o["lon"])
            events.append(enter)
        if view == "map":
            veh += self.online_lines(now, t0, src, events)
            veh = plan.nearest(veh)
        if view == "board" and tt is not None:
            horizon = max([int((modes.get(m) or {}).get("horizon_min", 30)) for m in modes if m != "air"] or [30]) * 60
            dep, ev = plan.board(self.area, tt, rt, t0, days, horizon)
            events += ev
        if view == "board":
            lines = self.sources("seoul") + self.sources("korail")   # no stop list: arrivals from where the trains are
            if lines:
                dep = sorted(dep + plan.line_arrivals(self.built, self.online_lines(now, t0, src, events),
                                                      float(lines[0][1].get("kmh", plan.LINE_KMH))),
                             key=lambda d: (d.due + d.delay, d.stop))[:24]
            for sid, s in self.sources("kr-bus"):
                st = self.region.get(sid) or {}
                stops = {k: v[1] for k, v in st.get("stops", {}).items()}
                buses = []
                for key, (pt, pos) in st.get("pos", {}).items():   # each route from its own positions' time
                    if now - pt > BUS_MAX_S:
                        continue
                    for d in plan.bus_arrivals(self.built, {key: stops.get(key, [])}, {key: pos}, "kr-bus", float(s.get("kmh", 15))):
                        d.due -= int(t0 - pt)
                        buses.append(d)
                if buses:
                    src.append("BUS")
                    dep = sorted(dep + [d for d in buses if d.due + d.delay >= 0], key=lambda d: (d.due + d.delay, d.stop))[:24]
                events += list(st.get("next", {}).values())
            for sid, s in self.sources("kr-bus-stop"):
                st = self.region.get(sid) or {}
                buses = []
                for stop, (pt, rows) in st.get("arr", {}).items():   # each stop from its own answer's time
                    if now - pt > BUS_MAX_S:
                        continue
                    for d in plan.stop_arrivals(self.built, stop, rows, "kr-bus-stop"):
                        d.due -= int(t0 - pt)
                        buses.append(d)
                if buses:
                    src.append("BUS")
                    dep = sorted(dep + [d for d in buses if d.due + d.delay >= 0], key=lambda d: (d.due + d.delay, d.stop))
                events += list(st.get("next", {}).values())
            dep = plan.per_stop(dep, len(b.get("board", [])))
        if view != "air" and tt is not None:
            src.insert(0, "GTFS-RT" if rt or positions else "GTFS")
        src = " ".join(dict.fromkeys(src))
        nxt = plan.NEXT_MIN if self.awaited(view, now) else plan.next_poll(now, events)
        return 200, "application/json", contract.bundle(b["v"], age, nxt, src[:15],
                                                        veh, air, dep)


REQUEST_LINE_MAX = 1024   # the device's request line is under 200 B; headers keep http.server's own caps (100 lines)


def lan_client(ip):
    """Loopback (this machine) or a private network (the device on the home LAN). Anyone else is dropped,
    so a relay that ends up on a public address by mistake (a forwarded port, a VPS) answers nobody out there."""
    try: return ipaddress.ip_address(ip).is_private
    except ValueError: return False


def make_server(relay, port, host="127.0.0.1"):
    class H(BaseHTTPRequestHandler):
        timeout = 10   # a client that sends nothing (or one byte a minute) loses its thread after 10 s
        server_version, sys_version = "smalltv-relay", ""

        def handle(self):   # before reading a byte: only this machine and the private network get an answer
            if lan_client(self.client_address[0]): super().handle()

        def parse_request(self):
            if len(self.raw_requestline) > REQUEST_LINE_MAX:
                self.requestline, self.request_version, self.command = "", "", None
                self.send_error(414); return False
            return super().parse_request()

        def do_GET(self):
            u = urlparse(self.path)
            code, ctype, body = relay.handle(u.path, u.query)
            data = body.encode()
            self.send_response(code)
            self.send_header("content-type", ctype + "; charset=utf-8")
            self.send_header("content-length", str(len(data)))
            self.send_header("cache-control", "no-store")
            self.end_headers()
            self.wfile.write(data)

        def log_message(self, fmt, *args):   # method, path, status: no query (token, place), and no text of a bad request line
            # command and path are unset when no request line came (a client that timed out saying nothing)
            code = args[0] if args and isinstance(args[0], int) else args[1] if len(args) > 1 else ""   # log_error: (code, message)
            sys.stderr.write(f"relay: {getattr(self, 'command', None)} {urlparse(getattr(self, 'path', '')).path} {code}\n")

    return ThreadingHTTPServer((host, port), H)


def serve(relay, port, host="127.0.0.1"):
    srv = make_server(relay, port, host)
    stop = threading.Event()
    threading.Thread(target=relay.run_schedules, args=(stop,), daemon=True).start()
    try: srv.serve_forever()
    finally: stop.set()


def main(argv):
    here = os.path.dirname(os.path.abspath(__file__))
    def opt(name, default):
        return argv[argv.index(name) + 1] if name in argv else default
    root = opt("--dir", here)
    if argv[1:2] == ["serve"]:
        serve(Relay(root), int(opt("--port", "8090")), opt("--host", "127.0.0.1"))
    elif argv[1:2] == ["try"] and len(argv) >= 3:
        a = json.load(sys.stdin if argv[2] == "-" else open(argv[2], encoding="utf-8"))
        env = load_env(os.path.join(root, "secrets.env"))
        doc, err = fetch_doc(a, env, load_plugins(root, env))
        out = {"status": err or "ok", "raw": doc}
        if doc is not None:
            try:
                out["fields"] = transform(doc, a.get("out", {}))
                out["body"] = device_body(out["fields"])
            except (ValueError, KeyError, TypeError, ZeroDivisionError) as e:
                out["status"] = f"out: {e}"
        print(json.dumps(out, ensure_ascii=False))
    elif argv[1:2] == ["transform"]:
        req = json.load(sys.stdin)
        try:
            f = transform(req["raw"], req["adapter"].get("out", {}))
            print(json.dumps({"fields": f, "body": device_body(f)}, ensure_ascii=False))
        except (ValueError, KeyError, TypeError, ZeroDivisionError) as e:
            print(json.dumps({"error": str(e)}, ensure_ascii=False))
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main(sys.argv)
