"""ADS-B aggregators that speak the readsb JSON ({"ac": [...]} or {"aircraft": [...]}): adsb.lol and adsb.fi differ
only in their address. UPSTREAMS is their default setting; an area's source may set "url" (a template with {lat}, {lon},
{nm}) and "headers" instead."""
import json

import model

UPSTREAMS = {
    "adsb.lol": {"base": "https://api.adsb.lol", "path": "/v2/point/{lat}/{lon}/{nm}", "key_header": "x-api-key"},
    "adsb.fi": {"base": "https://opendata.adsb.fi", "path": "/api/v3/lat/{lat}/lon/{lon}/dist/{nm}"},
}


def url(name, lat, lon, nm, base=None):
    u = UPSTREAMS[name]
    return (base or u["base"]) + u["path"].format(lat=lat, lon=lon, nm=nm)


def rows_of(doc):
    """The aircraft list of a readsb document, or None when it has none (an error page, another shape)."""
    if not isinstance(doc, dict):
        return None
    ac = doc.get("ac", doc.get("aircraft"))
    return ac if isinstance(ac, list) else None


def fix(a, max_seen=None):
    """One readsb aircraft as a model.Fix, or None without a position (or older than max_seen s)."""
    if not isinstance(a, dict) or not isinstance(a.get("lat"), (int, float)) or not isinstance(a.get("lon"), (int, float)):
        return None
    seen = a.get("seen_pos", a.get("seen", 0))
    seen = seen if isinstance(seen, (int, float)) else 0
    if max_seen is not None and seen > max_seen:
        return None
    alt = a.get("alt_baro", a.get("altitude"))   # dump1090 (mutability) names: altitude, speed
    num = lambda v: v if isinstance(v, (int, float)) and not isinstance(v, bool) else None
    return model.Fix(lat=a["lat"], lon=a["lon"], alt=num(alt), gs=num(a.get("gs", a.get("speed"))), trk=num(a.get("track")),
                     call=(a.get("flight") or "").strip(), hex=(a.get("hex") or "").strip(), type=a.get("t") or "", seen=seen)


def parse(raw):
    """Bytes (or the decoded document) -> [model.Fix], or None when it is not a readsb document."""
    try:
        doc = json.loads(raw) if isinstance(raw, (bytes, str)) else raw
    except ValueError:
        return None
    ac = rows_of(doc)
    if ac is None:
        return None
    return [f for f in (fix(a) for a in ac) if f is not None]
