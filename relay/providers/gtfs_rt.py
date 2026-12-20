"""GTFS-realtime (a feed of vehicle positions and arrival predictions, protocol buffers) read with the standard
library: varints, length-delimited fields and fixed32 floats are all the FeedMessage needs. Only the fields the relay
uses are read; unknown fields are skipped by their wire type, so newer feeds parse too.
  parse(raw) -> (feed timestamp, [model.TripDelay], [model.Position]), or None when the bytes are not a feed."""
import struct

import model

# FeedMessage 1 header(3 timestamp) 2 entity; FeedEntity 1 id 2 is_deleted 3 trip_update 4 vehicle
# TripUpdate 1 trip 2 stop_time_update 4 timestamp 5 delay; StopTimeUpdate 1 stop_sequence 2 arrival 3 departure
# 4 stop_id 5 schedule_relationship (1 SKIPPED); StopTimeEvent 1 delay 2 time
# TripDescriptor 1 trip_id 3 start_date 4 schedule_relationship (3 CANCELED) 5 route_id
# VehiclePosition 1 trip 2 position 3 current_stop_sequence 4 current_status 5 timestamp 7 stop_id 8 vehicle
# Position 1 latitude 2 longitude (float); VehicleDescriptor 1 id 2 label
STATUS = {0: "incoming", 1: "at", 2: "to"}


class Bad(ValueError):
    pass


def varint(b, i):
    v = shift = 0
    while True:
        if i >= len(b) or shift > 63:
            raise Bad("varint")
        c = b[i]
        i += 1
        v |= (c & 0x7F) << shift
        if c < 0x80:
            return v, i
        shift += 7


def fields(b):
    """{field number: [values]}: ints for varints and fixed, bytes for length-delimited."""
    out, i = {}, 0
    while i < len(b):
        key, i = varint(b, i)
        num, wt = key >> 3, key & 7
        if wt == 0:
            v, i = varint(b, i)
        elif wt == 1:
            if i + 8 > len(b):
                raise Bad("fixed64")
            v, i = b[i:i + 8], i + 8
        elif wt == 2:
            n, i = varint(b, i)
            if i + n > len(b):
                raise Bad("length")
            v, i = b[i:i + n], i + n
        elif wt == 5:
            if i + 4 > len(b):
                raise Bad("fixed32")
            v, i = b[i:i + 4], i + 4
        else:
            raise Bad("wire type %d" % wt)
        out.setdefault(num, []).append(v)
    return out


def one(f, n, default=None):
    return f[n][0] if n in f else default


def text(f, n):
    v = one(f, n)
    return v.decode("utf-8", "replace") if isinstance(v, (bytes, bytearray)) else ""


def sint(v):
    """An int32 field as a varint (negative values come as 64-bit two's complement)."""
    return v - (1 << 64) if v is not None and v >= 1 << 63 else v


def f32(v):
    return struct.unpack("<f", v)[0] if isinstance(v, (bytes, bytearray)) and len(v) == 4 else None


def trip(f):
    t = fields(one(f, 1, b""))
    return text(t, 1), text(t, 5), one(t, 4, 0) == 3


def parse(raw):
    try:
        feed = fields(bytes(raw))
        ts = one(fields(one(feed, 1, b"")), 3, 0)
        delays, positions = [], []
        for ent in feed.get(2, []):
            e = fields(ent)
            if one(e, 2, 0):
                continue
            if 3 in e:
                tu = fields(one(e, 3))
                tid, rid, cancelled = trip(tu)
                if cancelled:
                    delays.append(model.TripDelay(tid, rid, cancelled=True))
                    continue
                if 5 in tu:
                    delays.append(model.TripDelay(tid, rid, delay=sint(one(tu, 5))))
                for su in tu.get(2, []):
                    s = fields(su)
                    ev = fields(one(s, 2) or one(s, 3) or b"")
                    delays.append(model.TripDelay(tid, rid, stop_id=text(s, 4), stop_seq=one(s, 1),
                                                  delay=sint(one(ev, 1)), time=one(ev, 2), cancelled=one(s, 5, 0) == 1))
            if 4 in e:
                vp = fields(one(e, 4))
                tid, rid, _ = trip(vp)
                pos = fields(one(vp, 2, b""))
                veh = fields(one(vp, 8, b""))
                positions.append(model.Position(trip_id=tid, route_id=rid, lat=f32(one(pos, 1)), lon=f32(one(pos, 2)),
                                                stop_id=text(vp, 7), stop_seq=one(vp, 3),
                                                status=STATUS.get(one(vp, 4, 2), "to"), ts=one(vp, 5, 0) or ts,
                                                label=text(veh, 2)))
        return ts, delays, positions
    except (Bad, TypeError):
        return None
