"""Seoul's real-time subway positions (Seoul Open Data Plaza swopenAPI realtimePosition: a whole line in one call, the
trains by station). An example region adapter: the station names, the aliases the API still uses, the branches a
train leaves the drawn track by and the stations where an up train may come from either side are the source's
settings in the area file, not code. Rows are true at their recptnDt (KST); a train moves on along its segment to the
time asked.
  parse(raw, at, stations, cfg) -> [model.OnLine], [] for "no data", None for an error answer (key, cap)."""
import json
from datetime import datetime, timedelta, timezone

import model

KST = timezone(timedelta(hours=9))
V_LOCAL, V_EXPRESS = 11, 15   # m/s between stations, acceleration included (sets s only)


def rows_ms(s):
    """recptnDt "2026-11-29 10:04:50" (KST) as POSIX seconds, or None."""
    try:
        return datetime.strptime(str(s), "%Y-%m-%d %H:%M:%S").replace(tzinfo=KST).timestamp()
    except ValueError:
        return None


def train(r, at, names, metres, cfg, route):
    """One row as a model.OnLine true at `at`, or None when it is not on the drawn track. trainSttus: 0 coming into
    statnNm, 1 standing at it, 2 left it, 3 left the station before it."""
    idx = {n: i for i, n in enumerate(names)}
    for alias, real in (cfg.get("aliases") or {}).items():
        if real in idx:
            idx[alias] = idx[real]
    i = idx.get(r.get("statnNm"))
    if i is None:
        return None
    down = r.get("updnLine") == "1"
    step = 1 if down else -1
    express = r.get("directAt") in ("1", "7")
    v = V_EXPRESS if express else V_LOCAL
    try:
        no = int(r.get("trainNo") or 0)
    except ValueError:
        no = 0
    nx, pv = i + step, i - step
    ok = lambda j: 0 <= j < len(names)
    leave = cfg.get("leave_down") or {}
    merge = set(cfg.get("merge_up") or [])
    run = lambda a, b: abs(metres[b] - metres[a]) / v
    st = r.get("trainSttus")
    if st == "1":
        a = b = i; p, s = 255, 0
    elif st == "2":
        if not ok(nx) or (down and r.get("statnTnm") in leave.get(names[i], ())):
            return None   # leaves the drawn track at its end or by a branch
        a, b, p, s = i, nx, 0, run(i, nx)
    elif st in ("0", "3"):
        if not ok(pv) or (not down and names[i] in merge):
            a = b = i; p, s = 255, 0   # it could come from either side: held at the station
        else:
            a, b = pv, i
            p, s = (220, 15) if st == "0" else (0, run(pv, i))
    else:
        return None
    t0 = rows_ms(r.get("recptnDt"))
    dt = at - t0 if t0 is not None else 0
    if a != b and 0 < dt < 600 and s > 0:
        f = min(1, dt / s)
        p += (255 - p) * f
        s -= min(s, dt)
    head = ("X" if express else "") + str(no)
    return model.OnLine(route, names[a], names[b], max(0, min(255, round(p))), max(0, min(1800, round(s))),
                        model.FLAG_LIVE, head, no)


def parse(raw, at, names, metres, cfg, route):
    """names, metres: the drawn route's stops in track order and their metres along it."""
    try:
        doc = json.loads(raw) if isinstance(raw, (bytes, str)) else raw
    except ValueError:
        return None
    if not isinstance(doc, dict):
        return None
    code = (doc.get("errorMessage") or {}).get("code") or doc.get("code") or ""
    if code == "INFO-200":
        return []
    if code != "INFO-000":
        return None
    last = {}
    for r in doc.get("realtimePositionList") or []:   # a train twice: its newest row
        k = (r.get("trainNo"), r.get("updnLine"))
        o = last.get(k)
        if o is None or (rows_ms(r.get("recptnDt")) or 0) >= (rows_ms(o.get("recptnDt")) or 0):
            last[k] = r
    return [t for t in (train(r, at, names, metres, cfg, route) for r in last.values()) if t]
