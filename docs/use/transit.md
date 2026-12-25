# Show what moves nearby

English · [한국어](transit.ko.md)

The `transit` feature shows the subway, trains, trams, buses, ferries and aircraft around one place: a map with the vehicles moving on it (`transit_map`), a departure board counted down on the device (`board`), and the aircraft takeover that replaces any face while one passes overhead. The device holds the place's map in an **area pack**; the relay answers with what moves there ([bundle format](../reference/relay-api.ko.md)).

The takeover comes up only while an aircraft is worth looking up for: from 6 degrees above the horizon as seen from the place, until it is under 5 degrees, for at least 30 seconds and never in the night hours ([settings](settings.md)). It counts aircraft at or below 5,000 ft that fly along the approach line (without a line: on their way past the place), with the altitude of the last answer. From 16 km before the closest pass, a strip with the callsign lies over the face until the takeover starts, but only for an aircraft that will be at least 6 degrees up at its closest pass, going by its last position, direction and altitude. One that will pass lower gets no strip; the board still lists it.

The board lists up to 2 of the same aircraft among the departures, in order of time: the flight number, the route when the relay knows it, and the time left to the closest pass. Without an aircraft there is no row. While the board is shown, the device asks the relay for aircraft right after each answer for the board, except at night.

You need a relay on the home network ([run the relay](relay.ko.md)), a build with `RELAY_HOST` and `RELAY_TOKEN` ([build](../start/build.md)) and an area. The steps below make the area. The area tool runs with [uv](https://docs.astral.sh/uv/) (it fetches `osmium` and `pillow` for the run) and needs the network once, for the font.

## 1. Write the area file

An area file says where the place is (`origin`), what the sources are, and which modes to show. The format is [contract/area.schema.json](../../contract/area.schema.json); made-up examples are [relay/areas/example.json](../../relay/areas/example.json) (a GTFS feed, a GTFS real-time feed and adsb.lol) and [relay/areas/example-seoul.json](../../relay/areas/example-seoul.json) (Seoul subway and Korail).

| Want | Write |
|---|---|
| A line on the map | a mode `subway`, `rail` or `tram` with up to 4 `routes`: an OpenStreetMap route relation (`"osm": <id>`, cut between `"from"` and `"to"`) or a GTFS route (`"gtfs": "<route_id>"`). Find the relation id on the OpenStreetMap website: open the line's route relation, the number in `/relation/<id>` is it. `from` and `to` are station names spelled exactly as the relation's stops are; a name that does not match is ignored without a message and the route runs to that end of the relation, so check `near.png` and `wide.png` |
| A departure board | `"stops"`: up to 6 GTFS stop ids in the whole area; or leave it empty and use `--near` below. With no `stops` and no `--near` the pack has 0 board stops and the board says `NO STOP` |
| Buses or ferries | a mode `bus` or `ferry` with `walk_m` (stops within walking distance) and the source that knows the arrivals |
| Korean bus arrivals at your stops | a source that asks about each stop, and a bus mode that uses it: see below the table |
| Aircraft | the mode `air` with `radius_km` (up to 34) and `alt_max_ft`; sources `readsb` (adsb.lol or adsb.fi) or `readsb-file` (your own receiver's `aircraft.json`: `{"type": "readsb-file", "path": "<file on the relay host>", "every": 15}`, an absolute path; a relative one starts from the relay process's working directory, not from relay.py's). Optional `path` in the mode: `{"e": metres east, "n": metres north, "hdg": degrees}`, an approach line (a point on it, measured from `origin`, and the heading aircraft fly along it) |

For Korean bus arrivals at your stops, write a source `{"type": "kr-bus-stop", "url": "http://ws.bus.go.kr/api/rest/stationinfo/getStationByUid?serviceKey=${DATA_GO_KR_KEY}&arsId={stop}&resultType=json", "per_day": 1000, "every": 240, "quiet": [1, 5]}` and a mode `bus` with that source, the 5-digit stop numbers (ARS) in `stops` and the routes to show in `routes` (`{"name": "N12", "provider": {"kr-bus-stop": "N12"}}`, the route number as the stop's answer spells it; up to 16 routes in the whole area). One call gives every route at one stop. A route the area does not name is left out, unless the area has a route `{"name": "BUS", "provider": {"kr-bus-stop": "*"}}`: such a bus shows under that route with its number (A-Z and 0-9 only) beside it.

Name the stops for the board in the mode's `names` (`{"90004": "Harbour"}`): a label at most 112 px wide, about 8 Hangul syllables (the area tool cuts the rest); without one the board shows the number. With two or more board stops the board shows one stop a page, its name on top, and turns to the next every 5 seconds; the relay sends each stop an even share of the 24 rows. With one stop and at most two departures, the route and the time are drawn at twice the size.

Keep the key in `secrets.env` as issued: the relay encodes it. A source asks its board stops each `every` seconds while the board is shown, slower if `per_day` would run out; for another interval at some stops, add a second source with those stops in its own `stops`. This source sends the chosen stops upstream: the area tool says so.

Keys of a source are `${NAME}` placeholders for the relay's `secrets.env`, never values. The area file names your place: keep it out of tracked paths (`personal/areas/` in a [personal copy](../make/personal.md)); the area tool refuses to write into a tracked directory.

## 2. Build the pack

```sh
uv run --with osmium==4.0.2 --with pillow==13.0.0 studio/area.py AREA.json OUTDIR \
  [--pbf REGION.osm.pbf] [--gtfs FEED.zip] [--near] [--font FILE] [--upload <device address>]
```

- `REGION.osm.pbf` is a Geofabrik extract read locally, so no query carries the place. An `"osm"` route needs it; without it the maps have no roads, coast or water. Download your country's file once (for example `https://download.geofabrik.de/asia/south-korea-latest.osm.pbf`, about 300 MB); reading a country takes about 2 minutes.
- `--near` picks the nearest stops within the mode's walking distance when none are set (at most 1,500 m, 6 stops): GTFS stops with `--gtfs`, else the stations of the mode's own `routes`. A mode with neither gets none; the tool prints how many `board stops` the pack has.
- Labels are drawn as 16 px bitmaps in Noto Sans KR (fetched once, version and checksum pinned; `--font` takes another font file); a character the font lacks stops the tool.
- `OUTDIR` gets `area.json` (the area file with its built part, for the relay), `area.pack` (for the device) and the previews `near.png` and `wide.png`. The pack gives the place away: do not commit `OUTDIR`. The tool refuses a directory git tracks, so use a new one and ignore it, for example `personal/areas/out/` with `areas/out/` in `personal/.gitignore`.

`--upload` sends `area.pack` to the device. Without it, upload from the settings page's 교통 정보 파일 form ([settings](settings.md)). Firmware from before the board took 6 stops refuses a pack with 5 or 6 (`range`) and keeps the one it has: update the firmware first.

## 3. Give the relay its area

Copy `area.json` into relay.py's directory on the relay host, set `RELAY_AREA=<its name, relative to that directory>` in the relay's `secrets.env`, and add the keys the area's sources name. Restart the relay ([run the relay](relay.ko.md)). Make it mode 600. The isolated service (`/opt/smalltv-relay/`) is a throwaway user with no capabilities, so it cannot open a root-owned 600 file there; give it the file as a credential, the way `secrets.env` arrives: keep `area.json` root-owned 600 in `/etc/smalltv-relay/` and add `LoadCredential=area.json:/etc/smalltv-relay/area.json` to a drop-in ([run the relay](relay.ko.md)); `RELAY_AREA=area.json`. A `readsb-file` `path` must be readable by that user (a world-readable file such as the receiver's `aircraft.json`). Check with `GET /t?v=<built.v from area.json>&view=map&k=<token>`: a bundle, not 404 (no `RELAY_AREA`) or 409 (another version).

## 4. Check the device

Pick the face 지하철·기차 지도 (the map) or 버스·지하철 도착 (the departure board) on the settings page, or upload a screen with `{"t":"transit_map"}` or `{"t":"board"}` ([make a face](../make/face.md)). The band at the bottom says what is missing:

| Text | Meaning |
|---|---|
| `NO MAP` | no area pack: upload one |
| `BAD MAP` | the pack failed its check: make it again |
| `NO STOP` | on the board only: the pack has no board stop. Add `stops`, or uncheck 버스·지하철 도착 in the face rotation |
| `MAP VER` | the relay's area is another version than the pack: build the pack again from the area file the relay reads, and upload it |
| `와이파이 끊김` | the device is offline |

`/api/diag` has `tr_v` (the pack's version), `tr_err` (0 ok, 1 no pack, 2 bad pack, 3 other version, -1 no view shown), `tr_oks`, `tr_fails`, `tr_code`, `tr_age_s`, `tr_veh` and `tr_dep` ([api.yaml](../reference/api.yaml)).
