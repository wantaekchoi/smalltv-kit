# Features and faces

English · [한국어](features.ko.md)

Each feature has its own directory, `features/<name>/`, and the `custom_features` list in `platformio.ini` decides whether a build includes it. The device's own text (settings page, screen labels) is in Korean.

| Feature | Screen | What |
|---|---|---|
| `weather` | <img src="../images/face-weather.png" width="72" alt="weather"> | Weather face (default): time, date, temperature, 12-hour rain bars, 5-day forecast (Open-Meteo, no key) |
| (core) | <img src="../images/face-clock.png" width="72" alt="clock"> | Clock face, and a picture of your own on any face (`picture`, the file [`/picture.stv`](asset-format.md)) |
| `fish` `birds` `sand` `ridges` | <img src="../images/face-fish.png" width="72" alt="fish"> <img src="../images/face-birds.png" width="72" alt="birds"> <img src="../images/face-sand.png" width="72" alt="sand"> <img src="../images/face-ridges.png" width="72" alt="ridges"> | Animated background faces: fish, a murmuration of birds, falling sand, ink-wash mountains |
| `aurora` `jelly` `fire` `lenia` | <img src="../images/face-aurora.png" width="72" alt="aurora"> <img src="../images/face-jelly.png" width="72" alt="jelly"> <img src="../images/face-fire.png" width="72" alt="fire"> <img src="../images/face-lenia.png" width="72" alt="lenia"> | Animated background faces: aurora, jellyfish, fire, Lenia |
| `transit` | <img src="../images/face-transit.png" width="72" alt="transit map"> <img src="../images/face-board.png" width="72" alt="board"> <img src="../images/face-flight.png" width="72" alt="aircraft"> | Everything moving near a place: a map with subway, trains, trams, buses, ferries and aircraft on it (`transit_map`), a departure board counted down on the device (`board`), and the aircraft takeover that replaces any face while one passes overhead. Needs a relay and an area pack: [show what moves nearby](../use/transit.md) |
| `companion` | | A character walking round the face's edge (default picture: the TV buddy, a small walking television, bottom right in the weather picture) |
| `feeds` | | Data charts (line, candles, heat map, gauge …) from the relay's adapters: [make a chart](../make/adapters.ko.md) |

The components a screen file can use (`{"t":"<name>"}`): `rect`, `clock` and `picture` from the core; `datetemp`, `rainmsg`, `rainbars`, `status` and `forecast` from `weather`; `transit_map` and `board` from `transit`; `series`, `grid`, `radial` and `text` from `feeds`; and `companion` and each animated background under the feature's own name.

Pick a face with the face buttons on the settings page or with the face rotation ([settings](../use/settings.md)). Example screen files: [docs/screens/](../screens/); the format: [screen.schema.json](screen.schema.json).

Every picture in the docs is drawn by this repository's renderer (`tools/readme_shots.py`: the simulator, a recorded forecast, a made-up aircraft and a made-up area).
