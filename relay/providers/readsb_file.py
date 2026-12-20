"""A receiver's own aircraft.json (dump1090, readsb: {"now": t, "aircraft": [...]}), read from a local file by
relay.py: no upstream call. A position older than MAX_SEEN_S is dropped (the relay keeps only current positions)."""
import json

from providers import readsb

MAX_SEEN_S = 60


def parse(raw, max_seen=MAX_SEEN_S):
    try:
        doc = json.loads(raw) if isinstance(raw, (bytes, str)) else raw
    except ValueError:
        return None
    ac = readsb.rows_of(doc)
    if ac is None:
        return None
    return [f for f in (readsb.fix(a, max_seen) for a in ac) if f is not None]
