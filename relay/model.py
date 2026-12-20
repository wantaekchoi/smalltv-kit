"""What moves near a device, in one model for every mode (docs/adr/0010-one-model-clean-architecture.md 2.2). L1: no
I/O. The device's twin is lib/model/transit.h; the wire form is contract/bundle.schema.json (contract.py encodes it).
Providers turn upstream bytes into observations (Fix, TripDelay, Position, OnLine); plan.py turns observations, the
timetable and the area into Departure, Vehicle and Aircraft rows."""
import math
from dataclasses import dataclass, field
from typing import List, Optional

MODES = ("tram", "subway", "rail", "bus", "ferry", "air")   # transit.h Mode: GTFS route_type 0-4, then aircraft
LINE_MODES = ("tram", "subway", "rail")   # drawn on the map along a track
STOP_MODES = ("bus", "ferry")             # shown on the board
FLAG_LIVE, FLAG_EST, FLAG_CANCEL = 1, 2, 4


def km(lat1, lon1, lat2, lon2):
    """Great-circle distance."""
    r = math.radians
    a = math.sin(r(lat2 - lat1) / 2) ** 2 + math.cos(r(lat1)) * math.cos(r(lat2)) * math.sin(r(lon2 - lon1) / 2) ** 2
    return 2 * 6371 * math.asin(math.sqrt(a))


def bearing(lat, lon, lat2, lon2):
    """Initial bearing from the first point to the second, degrees 0..360."""
    y = math.sin(math.radians(lon2 - lon)) * math.cos(math.radians(lat2))
    x = (math.cos(math.radians(lat)) * math.sin(math.radians(lat2)) -
         math.sin(math.radians(lat)) * math.cos(math.radians(lat2)) * math.cos(math.radians(lon2 - lon)))
    return (math.degrees(math.atan2(y, x)) + 360) % 360


def east_north(lat, lon, olat, olon):
    """Metres east and north of the origin (flat earth, as the device's lib/model/geo.h)."""
    return (round((lon - olon) * 111195 * math.cos(math.radians(olat))), round((lat - olat) * 111195))


def mode_of_route_type(t):
    """A GTFS route_type (the basic 0-12 and the extended 100-1700 ranges) as a mode, or None."""
    t = int(t)
    basic = {0: "tram", 1: "subway", 2: "rail", 3: "bus", 4: "ferry", 5: "tram", 11: "bus", 12: "rail"}
    if t in basic:
        return basic[t]
    for lo, m in ((100, "rail"), (200, "bus"), (400, "subway"), (700, "bus"), (900, "tram"), (1000, "ferry"), (1200, "ferry")):
        if lo <= t < lo + 100:
            return m
    return None


@dataclass
class Stop:
    id: str            # GTFS stop_id, or a source's own id
    label: int         # label id in the area pack
    m: int = 0         # metres along its route's track


@dataclass
class Route:
    mode: str
    label: int
    color: str
    stops: List[Stop] = field(default_factory=list)
    track: List[list] = field(default_factory=list)   # [e, n, m]
    gtfs: Optional[str] = None
    provider: dict = field(default_factory=dict)


@dataclass
class Departure:
    route: int         # route index in the area
    head: object       # label id, or a short text
    stop: int          # board stop index
    due: int           # timetable seconds after the bundle is true
    delay: int = 0
    flags: int = 0


@dataclass
class Vehicle:
    route: int
    head: object
    a: int             # stop indexes in the route
    b: int
    p: int             # 0..255 of the way from a to b
    s: int             # seconds to b
    flags: int = 0
    dist: int = 0      # metres from the origin, for nearest first


@dataclass
class Aircraft:
    e: int
    n: int
    alt: int
    gs: int
    trk: int
    call: str = ""
    route: str = ""


# --- observations: what a provider makes of upstream bytes ---

@dataclass
class Fix:
    """An aircraft as an ADS-B source reports it."""
    lat: float
    lon: float
    alt: Optional[float]   # ft; None on the ground or unknown
    gs: Optional[float] = None
    trk: Optional[float] = None
    call: str = ""
    hex: str = ""
    type: str = ""         # aircraft type designator
    seen: float = 0        # seconds old


@dataclass
class TripDelay:
    """A GTFS-realtime stop time update (or a whole trip's delay, stop_id empty)."""
    trip_id: str
    route_id: str = ""
    stop_id: str = ""
    stop_seq: Optional[int] = None
    delay: Optional[int] = None    # seconds
    time: Optional[int] = None     # POSIX seconds
    cancelled: bool = False


@dataclass
class Position:
    """A vehicle's reported place: a point, or a stop it is at or going to."""
    trip_id: str = ""
    route_id: str = ""
    lat: Optional[float] = None
    lon: Optional[float] = None
    stop_id: str = ""
    stop_seq: Optional[int] = None
    status: str = ""               # "at", "to", "incoming" (GTFS-realtime VehicleStopStatus)
    ts: int = 0
    label: str = ""


@dataclass
class OnLine:
    """A vehicle a region source places between two stops itself (stop ids as the area names them)."""
    route: str          # the area's route key (gtfs id or provider name)
    a: str
    b: str
    p: int
    s: int
    flags: int = 0
    head: str = ""
    no: int = 0
