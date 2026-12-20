"""Korean city bus positions (Seoul TOPIS getBusPosByRtid, the Gyeonggi bus location API and their kind): one call per
route gives every bus on it and the stop order it last passed. The route's stop sequence comes from the same
provider's route stop list. Field names differ by provider, so they are the source's settings ("items", "seq",
"plate", and "stop_items", "stop_seq", "stop_id", "stop_name", "stop_lat", "stop_lon"); the defaults are TOPIS's JSON.
The chosen stops are never sent: only route ids go upstream.
  positions(raw, cfg, route) -> [model.Position]   stops(raw, cfg) -> [(seq, stop id, name, lat, lon)]"""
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
