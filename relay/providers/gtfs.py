"""GTFS static (the format transit agencies publish routes, stops and timetables in: CSV files in one zip). The relay
downloads the zip and hands it over as a file object; index() reads it as a stream and keeps only the trips of the
area's routes and the trips that call at the area's board stops, so a country-wide feed costs the memory of a few
routes. Times are seconds after the service day's noon minus 12 h (GTFS's day), past 24:00 for trips after midnight."""
import csv, io, zipfile


def rows(z, name):
    """A GTFS file's rows as dicts (header names stripped, a BOM dropped), or nothing when the file is missing."""
    try:
        f = z.open(name)
    except KeyError:
        return
    r = csv.reader(io.TextIOWrapper(f, encoding="utf-8-sig", newline=""))
    head = [h.strip() for h in next(r, [])]
    for row in r:
        if row:
            yield dict(zip(head, (c.strip() for c in row)))


def secs(t):
    """HH:MM:SS (H may pass 24) as seconds, or None."""
    try:
        h, m, s = t.split(":")
        return int(h) * 3600 + int(m) * 60 + int(s)
    except (ValueError, AttributeError):
        return None


class Timetable:
    """routes {route_id: {short, long, type, color}}, stops {stop_id: {name, lat, lon}}, trips {trip_id: {route, service,
    head, dir, calls: [(seq, stop_id, arr, dep)]}}, services {service_id: (weekday mask, start, end)}, dates
    {service_id: {yyyymmdd: added (True) or removed (False)}}."""

    def __init__(self):
        self.routes, self.stops, self.trips, self.services, self.dates = {}, {}, {}, {}, {}

    def active(self, service, ymd, weekday):
        """service runs on that day (yyyymmdd as text, weekday 0 = Monday)."""
        ex = self.dates.get(service, {}).get(ymd)
        if ex is not None:
            return ex
        s = self.services.get(service)
        return bool(s and s[1] <= ymd <= s[2] and s[0] >> weekday & 1)

    def headsign(self, trip):
        t = self.trips[trip]
        if t["head"]:
            return t["head"]
        last = t["calls"][-1][1] if t["calls"] else ""
        return self.stops.get(last, {}).get("name", "")


def index(f, route_ids=(), stop_ids=()):
    """The timetable of the trips on route_ids or calling at stop_ids, from a GTFS zip (a file object or bytes). Every
    member is read as a stream and only the kept trips' rows stay: a country-wide feed costs the memory of the area's
    trips (trips.txt twice and stop_times.txt twice when board stops are asked for)."""
    route_ids, stop_ids = set(route_ids), set(stop_ids)
    z = zipfile.ZipFile(io.BytesIO(f) if isinstance(f, (bytes, bytearray)) else f)
    tt = Timetable()
    info = lambda r: {"route": r.get("route_id", ""), "service": r.get("service_id", ""), "head": r.get("trip_headsign", ""),
                      "dir": r.get("direction_id", ""), "calls": []}
    for r in rows(z, "trips.txt"):
        if r.get("route_id") in route_ids:
            tt.trips[r.get("trip_id", "")] = info(r)
    if stop_ids:   # trips of other routes that call at a board stop
        extra = {r.get("trip_id", "") for r in rows(z, "stop_times.txt") if r.get("stop_id") in stop_ids} - set(tt.trips)
        if extra:
            for r in rows(z, "trips.txt"):
                if r.get("trip_id") in extra:
                    tt.trips[r["trip_id"]] = info(r)
    for r in rows(z, "stop_times.txt"):
        t = tt.trips.get(r.get("trip_id", ""))
        if t is None:
            continue
        arr, dep = secs(r.get("arrival_time")), secs(r.get("departure_time"))
        if arr is None and dep is None:
            continue
        t["calls"].append((int(r.get("stop_sequence") or 0), r.get("stop_id", ""), arr if arr is not None else dep,
                           dep if dep is not None else arr))
    used_routes, used_stops = set(), set(stop_ids)
    for t in tt.trips.values():
        t["calls"].sort()
        used_routes.add(t["route"])
        used_stops.update(c[1] for c in t["calls"])
    for r in rows(z, "routes.txt"):
        if r.get("route_id") in used_routes:
            tt.routes[r["route_id"]] = {"short": r.get("route_short_name", ""), "long": r.get("route_long_name", ""),
                                        "type": r.get("route_type", "3"), "color": r.get("route_color", "")}
    for r in rows(z, "stops.txt"):
        if r.get("stop_id") in used_stops:
            try:
                lat, lon = float(r.get("stop_lat")), float(r.get("stop_lon"))
            except (TypeError, ValueError):
                lat = lon = None
            tt.stops[r["stop_id"]] = {"name": r.get("stop_name", ""), "lat": lat, "lon": lon,
                                      "parent": r.get("parent_station", "")}
    days = ("monday", "tuesday", "wednesday", "thursday", "friday", "saturday", "sunday")
    for r in rows(z, "calendar.txt"):
        mask = sum(1 << i for i, d in enumerate(days) if r.get(d) == "1")
        tt.services[r.get("service_id", "")] = (mask, r.get("start_date", ""), r.get("end_date", ""))
    for r in rows(z, "calendar_dates.txt"):
        tt.dates.setdefault(r.get("service_id", ""), {})[r.get("date", "")] = r.get("exception_type") == "1"
    return tt


def routes_and_stops(f):
    """Every route and stop of a GTFS zip (the area tool's picker): ({route_id: row}, {stop_id: row})."""
    z = zipfile.ZipFile(io.BytesIO(f) if isinstance(f, (bytes, bytearray)) else f)
    return ({r["route_id"]: r for r in rows(z, "routes.txt") if "route_id" in r},
            {r["stop_id"]: r for r in rows(z, "stops.txt") if "stop_id" in r})
