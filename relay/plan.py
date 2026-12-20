"""What goes to a device and when (docs/adr/0010-one-model-clean-architecture.md 2.3, 2.4). L2: the range each mode
keeps, nearest first, the timetable with its real-time correction, the next poll and the upstream call budget. No I/O:
the caller passes the clock and the observations."""
import math

import model

ALT_MAX_FT = 6000


def nm_of(km):
    """A query radius in nautical miles, rounded up (the ADS-B APIs take whole nm)."""
    return math.ceil(km / 1.852)


# --- transit (GET /t): one bundle a poll, the device counts and moves on by itself ---

NEXT_MIN, NEXT_MAX, NEXT_DEFAULT = 10, 300, 120
IDLE_S = 600   # no real-time upstream call when no device asked for this long
TEXT_OK = set("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ./-")


def text_label(s, cap=8):
    """A name the pack lacks, in the device font: upper case, A-Z 0-9 space . / -, at most cap bytes."""
    s = "".join(c for c in str(s).upper() if c in TEXT_OK)
    return " ".join(s.split())[:cap]


def label(built, name):
    """The pack's label id for a name, else the name as short device text."""
    key = str(name).casefold()
    for i, lb in enumerate(built["labels"]):
        if lb.casefold() == key:
            return i
    return text_label(name)


def next_poll(now, events, default=NEXT_DEFAULT):
    """Seconds to the earliest future event (a source's next answer, the board or the window changing), clamped to
    what the device takes; default without one."""
    ahead = [e - now for e in events if e is not None and e > now]
    return int(max(NEXT_MIN, min(NEXT_MAX, round(min(ahead))))) if ahead else default


def every_for(routes, active_hours, per_day, base=60):
    """Seconds between calls for one call per route each turn, so the day's calls stay under the key's cap:
    max(base, ceil(routes * active_hours * 3600 / per_day))."""
    return max(base, math.ceil(routes * active_hours * 3600 / per_day)) if per_day else base


def quiet(hour, span):
    """hour (local) falls in [from, to) of span, wrapping past midnight."""
    if not span:
        return False
    a, b = span
    return a <= hour < b if a <= b else hour >= a or hour < b


def air_rows(fixes, olat, olon, radius_km, alt_max):
    """Aircraft in the air within radius_km of the origin and at or under alt_max ft, nearest first."""
    out = []
    for f in fixes:
        if f.alt is None or f.alt > alt_max or f.alt < 0:
            continue
        e, n = model.east_north(f.lat, f.lon, olat, olon)
        d2 = e * e + n * n
        if d2 > (radius_km * 1000) ** 2:
            continue
        call = "".join(c for c in f.call.upper() if c.isalnum() and c.isascii())[:8]
        out.append((d2, model.Aircraft(e, n, int(f.alt), int(round(f.gs or 0)),
                                       int(round(f.trk)) % 360 if f.trk is not None else -1, call)))
    out.sort(key=lambda x: x[0])
    return [a for _, a in out]


def delays_of(updates):
    """{trip_id: {"cancel": bool, "trip": delay or None, "stops": [(seq, stop_id, delay, time, skipped)]}}."""
    out = {}
    for u in updates:
        d = out.setdefault(u.trip_id, {"cancel": False, "trip": None, "stops": []})
        if u.cancelled and not u.stop_id and u.stop_seq is None:
            d["cancel"] = True
        elif not u.stop_id and u.stop_seq is None:
            d["trip"] = u.delay
        else:
            d["stops"].append((u.stop_seq, u.stop_id, u.delay, u.time, u.cancelled))
    return out


def call_delays(calls, rt, base):
    """Per call of a trip: (delay s, skipped). A stop's own update, else the last earlier one's delay carried on, else the
    trip's delay, else 0 (GTFS-realtime's propagation)."""
    out, carry = [], (rt or {}).get("trip") or 0
    ups = (rt or {}).get("stops", [])
    for seq, sid, arr, dep in calls:
        hit = next((u for u in ups if (u[0] is not None and u[0] == seq) or (u[1] and u[1] == sid)), None)
        skipped = False
        if hit:
            seq_u, _, delay, t, skipped = hit
            if t:
                carry = t - (base + (dep if dep is not None else arr))
            elif delay is not None:
                carry = delay
        out.append((carry, skipped))
    return out


def service_days(tt, days):
    """The (base, trips) pairs active on the given service days: days = [(yyyymmdd, weekday, base posix)]."""
    return [(base, [tid for tid, t in tt.trips.items() if tt.active(t["service"], ymd, wd)]) for ymd, wd, base in days]


def board(area, tt, rt, now, days, horizon_s):
    """Departures from the board's stops within horizon_s, soonest first: [model.Departure], and the time the board
    next changes (the first one leaving, the next one coming into the horizon)."""
    built = area["built"]
    stop_ix = {s["id"]: i for i, s in enumerate(built["board"])}
    route_ix = {r.get("gtfs"): i for i, r in enumerate(built["routes"]) if r.get("gtfs")}
    found, enter = [], None
    for base, trips in service_days(tt, days):
        for tid in trips:
            t = tt.trips[tid]
            if t["route"] not in route_ix:
                continue
            ds = None
            for k, (seq, sid, arr, dep) in enumerate(t["calls"]):
                if sid not in stop_ix or k == len(t["calls"]) - 1:   # the last call is an arrival, not a departure
                    continue
                if ds is None:
                    ds = call_delays(t["calls"], rt.get(tid), base)
                delay, skipped = ds[k]
                sched = base + dep
                at = sched + delay
                if at > now + horizon_s:
                    enter = at - horizon_s if enter is None else min(enter, at - horizon_s)
                    continue
                if at < now or skipped:
                    continue
                cancelled = (rt.get(tid) or {}).get("cancel", False)
                flags = (model.FLAG_LIVE if tid in rt else model.FLAG_EST) | (model.FLAG_CANCEL if cancelled else 0)
                found.append((at, model.Departure(route_ix[t["route"]], label(built, tt.headsign(tid)), stop_ix[sid],
                                                  int(sched - now), int(delay), flags)))
    found.sort(key=lambda x: (x[0], x[1].stop))
    leave = found[0][0] if found else None
    return [d for _, d in found], [leave, enter]


def track_point(route, m):
    """(e, n) at m metres along a built route's track."""
    tr = route.get("track") or []
    if not tr:
        return 0, 0
    for (e0, n0, m0), (e1, n1, m1) in zip(tr, tr[1:]):
        if m0 <= m <= m1:
            f = (m - m0) / (m1 - m0) if m1 > m0 else 0
            return e0 + (e1 - e0) * f, n0 + (n1 - n0) * f
    return tuple(tr[-1][:2]) if m > tr[-1][2] else tuple(tr[0][:2])


def project(route, e, n):
    """Metres along a built route's track of the point nearest (e, n), and its distance from the track."""
    best = (float("inf"), 0)
    tr = route.get("track") or []
    for (e0, n0, m0), (e1, n1, m1) in zip(tr, tr[1:]):
        de, dn = e1 - e0, n1 - n0
        L2 = de * de + dn * dn
        f = max(0.0, min(1.0, ((e - e0) * de + (n - n0) * dn) / L2)) if L2 else 0.0
        pe, pn = e0 + de * f, n0 + dn * f
        d2 = (e - pe) ** 2 + (n - pn) ** 2
        if d2 < best[0]:
            best = (d2, m0 + (m1 - m0) * f)
    return best[1], math.sqrt(best[0])


def vehicle(route, ri, head, a, b, frac, s, flags):
    """A model.Vehicle between stops a and b of a built route, frac of the way; dist from the origin for the order."""
    st = route["stops"]
    m = st[a]["m"] + (st[b]["m"] - st[a]["m"]) * frac
    e, n = track_point(route, m)
    return model.Vehicle(ri, head, a, b, max(0, min(255, round(frac * 255))), max(0, min(65535, int(s))), flags,
                         round(math.hypot(e, n)))


def line_vehicles(area, tt, rt, positions, now, days, olat=None, olon=None):
    """Vehicles on the map's routes, nearest first: from the timetable (corrected by real-time delays), a reported
    position put on the track when there is one; and the time a timetabled vehicle next enters the window."""
    built = area["built"]
    out, enter = [], None
    by_trip = {p.trip_id: p for p in positions if p.trip_id}
    for ri, route in enumerate(built["routes"]):
        if route["mode"] not in model.LINE_MODES or not route.get("gtfs") or tt is None:
            continue
        ix = {s["id"]: i for i, s in enumerate(route["stops"])}
        for base, trips in service_days(tt, days):
            for tid in trips:
                t = tt.trips[tid]
                if t["route"] != route["gtfs"]:
                    continue
                calls = t["calls"]
                ds = call_delays(calls, rt.get(tid), base)
                times = [(base + arr + ds[k][0], base + dep + ds[k][0]) for k, (_, _, arr, dep) in enumerate(calls)]
                if not times or times[0][1] > now or times[-1][0] < now:
                    # not yet running or done; one that will run: when it reaches the first window stop
                    for k, c in enumerate(calls):
                        if c[1] in ix and times[k][0] > now:
                            enter = times[k][0] if enter is None else min(enter, times[k][0])
                            break
                    continue
                if (rt.get(tid) or {}).get("cancel"):
                    continue
                live = tid in rt or tid in by_trip
                flags = model.FLAG_LIVE if live else model.FLAG_EST
                head = label(built, tt.headsign(tid))
                p = by_trip.get(tid)
                if p is not None and p.lat is not None and olat is not None:
                    v = placed(route, ri, head, p, olat, olon, calls, ix, times, now, flags)
                    if v:
                        out.append(v)
                        continue
                for k in range(len(calls)):
                    arr, dep = times[k]
                    if arr <= now < dep and calls[k][1] in ix:
                        a = ix[calls[k][1]]
                        out.append(vehicle(route, ri, head, a, a, 0, dep - now, flags))
                        break
                    if k + 1 < len(calls) and dep <= now < times[k + 1][0]:
                        a, b = ix.get(calls[k][1]), ix.get(calls[k + 1][1])
                        if a is not None and b is not None:
                            span = times[k + 1][0] - dep
                            out.append(vehicle(route, ri, head, a, b, (now - dep) / span if span else 1,
                                               times[k + 1][0] - now, flags))
                        elif b is not None:   # coming in from outside the window
                            enter = times[k + 1][0] if enter is None else min(enter, times[k + 1][0])
                        break
    out.sort(key=lambda v: v.dist)
    return out, enter


def placed(route, ri, head, p, olat, olon, calls, ix, times, now, flags):
    """A vehicle at its reported point, put on the track between the stops around it in the trip's direction."""
    e, n = model.east_north(p.lat, p.lon, olat, olon)
    m, off = project(route, e, n)
    if off > 500:
        return None
    st = route["stops"]
    order = [ix[c[1]] for c in calls if c[1] in ix]
    if len(order) < 2:
        return None
    for a, b in zip(order, order[1:]):
        lo, hi = sorted((st[a]["m"], st[b]["m"]))
        if lo <= m <= hi:
            frac = (m - st[a]["m"]) / (st[b]["m"] - st[a]["m"]) if st[b]["m"] != st[a]["m"] else 0
            k = next(k for k, c in enumerate(calls) if c[1] in ix and ix[c[1]] == b)
            return vehicle(route, ri, head, a, b, frac, times[k][0] - now, flags)
    return None


# --- region sources: vehicles a source places itself, budgets by the key's daily cap, buses from positions ---

def route_of(built, source_type, key):
    """The built route index a source's route key names (its "provider" entry, or the GTFS id), or None."""
    for i, r in enumerate(built["routes"]):
        if (r.get("provider") or {}).get(source_type) == key or (r.get("gtfs") and r.get("gtfs") == key):
            return i
    return None


def online_vehicles(built, source_type, onlines):
    """model.OnLine (stop names) as model.Vehicle on the built routes; rows off the drawn stops are dropped."""
    out = []
    for o in onlines:
        ri = route_of(built, source_type, o.route)
        if ri is None:
            continue
        route = built["routes"][ri]
        ix = {s["id"]: i for i, s in enumerate(route["stops"])}
        if o.a not in ix or o.b not in ix:
            continue
        a, b = ix[o.a], ix[o.b]
        out.append(vehicle(route, ri, label(built, o.head), a, b, o.p / 255, o.s, o.flags))
    return out


def nearest(vehicles, cap=24):
    return sorted(vehicles, key=lambda v: v.dist)[:cap]


def service_left(sec_of_day, span):
    """Seconds left before local midnight outside the quiet hours [from, to)."""
    left, t = 0, sec_of_day
    while t < 86400:
        n = min(86400, (t // 3600 + 1) * 3600)
        if not quiet(t // 3600, span):
            left += n - t
        t = n
    return left


def budget_wait(sec_of_day, span, calls_today, per_day, every):
    """Seconds until the next call: every, or the day's service seconds left over the calls left once those run short;
    None when the day's calls are spent."""
    left = per_day - calls_today
    if left <= 0:
        return None
    return max(every, service_left(sec_of_day, span) / left)


LINE_KMH = 35   # a line vehicle's speed past its next stop (a source's "kmh" changes it): stops and dwell included


def line_arrivals(built, vehicles, kmh=LINE_KMH):
    """Departures at the board's stops from line vehicles (model.Vehicle on the built routes, from a region's real
    time or timetable estimates): the seconds to the vehicle's next stop, then the distance along the route at kmh, in the way
    it goes. A board stop is a route stop with the same id. Flags are the vehicle's (real time, estimated)."""
    board = {s["id"]: i for i, s in enumerate(built["board"])}
    out = []
    for v in vehicles:
        stops = built["routes"][v.route]["stops"]
        step = 1 if v.b >= v.a else -1
        for k in range(v.b, len(stops) if step > 0 else -1, step):
            i = board.get(stops[k]["id"])
            if i is not None:
                out.append(model.Departure(v.route, v.head, i, v.s + int(abs(stops[k]["m"] - stops[v.b]["m"]) / (kmh / 3.6)), 0, v.flags))
    out.sort(key=lambda d: (d.due, d.stop))
    return out[:24]


def bus_arrivals(built, stops_by_route, positions_by_route, source_type, kmh=15):
    """Departures at the board's stops from buses' last passed stop: the distance along the route's stops at kmh,
    flagged real time and estimated. stops_by_route: {route key: [(seq, id, name, lat, lon)]}; positions_by_route:
    {route key: [model.Position]}. Due seconds are from the positions' time."""
    board = {s["id"]: i for i, s in enumerate(built["board"])}
    out = []
    for key, seqs in stops_by_route.items():
        ri = route_of(built, source_type, key)
        if ri is None or not seqs:
            continue
        head = label(built, seqs[-1][2])
        order = [s[0] for s in seqs]
        for p in positions_by_route.get(key, []):
            if p.stop_seq not in order:
                continue
            k = order.index(p.stop_seq)
            m = 0.0
            for j in range(k + 1, len(seqs)):
                a, b = seqs[j - 1], seqs[j]
                if None not in (a[3], a[4], b[3], b[4]):
                    m += model.km(a[3], a[4], b[3], b[4]) * 1000
                if b[1] in board:
                    out.append(model.Departure(ri, head, board[b[1]], int(m / (kmh / 3.6)), 0,
                                               model.FLAG_LIVE | model.FLAG_EST))
    out.sort(key=lambda d: (d.due, d.stop))
    return out[:24]


def stop_arrivals(built, stop, rows, source_type):
    """Departures at one board stop from a source that is asked about the stop itself: rows [(route key, headsign,
    seconds)], real time. A route the area does not name goes under its route "*" with the route key as headsign
    text, else it is left out (an area holds 16 routes; one stop may serve more)."""
    board = {s["id"]: i for i, s in enumerate(built["board"])}
    rest = route_of(built, source_type, "*")
    out = []
    for key, head, s in rows if stop in board else []:
        ri, h = route_of(built, source_type, key), label(built, head)
        if ri is None and rest is not None:
            ri, h = rest, text_label(key)
        if ri is not None:
            out.append(model.Departure(ri, h, board[stop], int(s), 0, model.FLAG_LIVE))
    return out


def per_stop(deps, stops, cap=24):
    """Soonest first, each board stop's soonest cap // stops: the device shows the board one stop a page, so a busy
    stop does not leave a quiet one without rows."""
    k, seen, out = cap // max(1, stops), {}, []
    for d in sorted(deps, key=lambda d: (d.due + d.delay, d.stop)):
        if seen.get(d.stop, 0) < k:
            seen[d.stop] = seen.get(d.stop, 0) + 1
            out.append(d)
    return out[:cap]
