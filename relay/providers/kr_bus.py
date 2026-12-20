"""Korean city bus positions (Seoul TOPIS getBusPosByRtid, the Gyeonggi bus location API and their kind): one call per
route gives every bus on it and the stop order it last passed. The route's stop sequence comes from the same
provider's route stop list. Field names differ by provider, so they are the source's settings ("items", "seq",
"plate", and "stop_items", "stop_seq", "stop_id", "stop_name", "stop_lat", "stop_lon"); the defaults are TOPIS's JSON.
The chosen stops are never sent: only route ids go upstream.
The source "kr-bus-stop" asks one stop instead (TOPIS getStationByUid: every route's next two buses there, in seconds);
that call names the stop, so it tells the provider where the board is.
  positions(raw, cfg, route) -> [model.Position]   stops(raw, cfg) -> [(seq, stop id, name, lat, lon)]
  arrivals(raw, cfg) -> [(route name, headsign, seconds)]"""
import json

import model

DEFAULTS = {"items": "msgBody.itemList", "seq": "sectOrd", "plate": "plainNo",
            "stop_items": "msgBody.itemList", "stop_seq": "seq", "stop_id": "arsId", "stop_name": "stationNm",
            "stop_lat": "gpsY", "stop_lon": "gpsX"}


def dig(doc, path):
    for k in path.split("."):
        doc = doc.get(k) if isinstance(doc, dict) else None
    return doc


def listed(raw, path):
    try:
        doc = json.loads(raw) if isinstance(raw, (bytes, str)) else raw
    except ValueError:
        return None
    v = dig(doc, path)
    return v if isinstance(v, list) else [v] if isinstance(v, dict) else [] if v in (None, "") else None


def num(v, cast=int):
    try:
        return cast(v)
    except (TypeError, ValueError):
        return None


def positions(raw, cfg, route):
    c = {**DEFAULTS, **cfg}
    rows = listed(raw, c["items"])
    if rows is None:
        return None
    out = []
    for r in rows:
        seq = num(r.get(c["seq"]))
        if seq is not None:
            out.append(model.Position(route_id=route, stop_seq=seq, status="at", label=str(r.get(c["plate"]) or "")))
    return out


def stops(raw, cfg):
    c = {**DEFAULTS, **cfg}
    rows = listed(raw, c["stop_items"])
    if rows is None:
        return None
    out = []
    for r in rows:
        seq = num(r.get(c["stop_seq"]))
        if seq is not None:
            out.append((seq, str(r.get(c["stop_id"]) or ""), str(r.get(c["stop_name"]) or ""),
                        num(r.get(c["stop_lat"]), float), num(r.get(c["stop_lon"]), float)))
    out.sort()
    return out


def arrivals(raw, cfg=None):
    """The next two buses of each route at the stop. Only a slot whose message counts down ("3분후[2번째 전]", "곧 도착")
    is kept: 운행종료, 출발대기 and 회차대기 carry a vehicle and a time too, but no arrival."""
    rows = listed(raw, {**DEFAULTS, **(cfg or {})}["items"])
    if rows is None:
        return None
    out = []
    for r in rows:
        for n in "12":
            s = num(r.get("traTime" + n))
            msg = str(r.get("arrmsg" + n) or "")
            if s is not None and s >= 0 and ("후" in msg or "곧 도착" in msg):
                out.append((str(r.get("rtNm") or ""), str(r.get("adirection") or ""), s))
    return out
