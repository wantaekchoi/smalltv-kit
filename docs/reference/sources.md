# Licence and data sources

English · [한국어](sources.ko.md)

MIT ([LICENSE](../../LICENSE)). Third-party notices are in [licenses/](../../licenses/). The screen font is a 1-bit subset of the 16 px bitmap of DOSGothic (Damheo Lee, MIT), scaled by whole numbers only (`tools/gen_font.py`; the TTF is not included). QR codes use QR-Code-generator (MIT). The ink-wash mountains (`ridges`) follow the structure of shan-shui-inf (LingDong-, MIT); the fish (`fish`) take fishdraw's (LingDong-, MIT) species parameters, body outlines and tail shapes. Lenia's Orbium (`lenia`) is the creature array from Lenia (Bert Chan, MIT). The JSON parser is jsmn (Serge Zaitsev, MIT; licence at the top of `lib/core/src/jsmn.h`). The aircraft altitude colours follow tar1090's altitude colour ramp (orange at 2,000 ft, green at 10,000 ft, magenta at 40,000 ft), recomputed here; no code is taken from it.

## Data sources

The device and the relay show data from these services. When you publish photos or videos of the screen, credit the source with them.

| Data | Source and terms |
|---|---|
| Weather, fine dust | [Open-Meteo](https://open-meteo.com/), CC BY 4.0: "Weather data by Open-Meteo.com" |
| Area maps | The maps `studio/area.py` makes on your computer from OpenStreetMap are © OpenStreetMap contributors, ODbL ([licenses/OpenStreetMap-ODbL.txt](../../licenses/OpenStreetMap-ODbL.txt)). Keep this notice when you give an area pack or a picture of it to others |
| Label font | Noto Sans KR, SIL OFL 1.1, fetched by the area tool (not shipped here) and drawn into the pack's label bitmaps |
| Aircraft routes | [hexdb.io](https://hexdb.io/), asked once per callsign; only the callsign leaves the relay |
| Aircraft positions | [adsb.lol](https://adsb.lol/) (ODbL), [adsb.fi](https://adsb.fi/) (personal, non-commercial use, with attribution), or your own receiver |
| Line 1 real-time positions | Seoul Metropolitan Government real-time subway positions (Seoul Open Data Plaza). No restriction on use; credit "Seoul Metropolitan Government" (서울특별시) |
| KTX, ITX, Mugunghwa timetables | Korail passenger train operation data (data.go.kr). No restriction on use; credit "Korea Railroad Corporation" (한국철도공사) |
| Transit timetables and real-time feeds | The GTFS and GTFS-realtime feeds you name in your area file, under each agency's terms |
| Example chart adapters | CoinGecko (`btc*.json`), Frankfurter (`usdkrw.json`), Open-Meteo air quality (`pm25.json`), under each service's terms |

The transit views show their sources in the band as `src` of the bundle.
