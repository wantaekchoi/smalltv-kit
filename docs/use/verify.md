# Check the device from a computer

English · [한국어](verify.ko.md)

Run from the same Wi-Fi network with `HOST` set to the device address. Each step names what must come back; anything else is a failure. `jq` is optional (`| jq .` only pretty-prints).

## Clock, screen file, time zone

1. Diagnostics: `curl -s http://$HOST/api/diag`. Expect `"fw":"t5"`, `"ntp":1` (within 1 minute of joining Wi-Fi), `"screen":"default"` on the first boot (no `/screen.json` yet), `fs` `mounted` or `none` (boot never formats; on an SDC2 `stock`, `shared` or `shared_full`, and with `stock` step 4 is refused), `spi_hz` 40000000, and both `spi20_full_ms` and `spi40_full_ms` not 0.
2. Keep the current file to compare against: `curl -s http://$HOST/api/screen > before.json`.
3. Three broken files, each refused, each leaving the screen and the stored file as they were:
   - too big (2049 bytes): `head -c 2049 /dev/zero | tr '\0' ' ' | curl -s -w ' %{http_code}\n' -X PUT -H 'X-SmallTV: 1' -H 'Content-Type: application/json' --data-binary @- http://$HOST/api/screen` returns `{"error":"too_big"} 413`.
   - syntax: `printf '{"v":1,' | curl ...` (same command) returns `{"error":"syntax"} 400`.
   - off screen: `printf '{"v":1,"bg":"#000000","items":[{"t":"clock","x":200,"y":86,"c":"#FFFFFF","h12":false}]}' | curl ...` returns `{"error":"bounds"} 400`.
   - after each: `curl -s http://$HOST/api/screen | cmp - before.json` prints nothing.
4. A good file: `printf '{"v":1,"bg":"#000040","items":[{"t":"clock","x":0,"y":20,"c":"#FFD000","h12":false}]}' | curl ...` returns `{"saved":true,"fs":"mounted"} 200` (`"formatted"` when the file system did not mount at boot). The clock moves to the top in yellow on dark blue at once, and `curl -s http://$HOST/api/screen` returns the file just sent.
5. Survives a restart: wait at least 30 s after the last boot (so the power cycle does not count toward recovery). On an SDC2 wait until `GET /api/stock` says `"guard":"kept"` (3 minutes or more): an earlier power cut boots the other app slot, which can be a dead end ([ADR-0011](../adr/0011-sdc2-stock-slot-and-fs.md)). Then cut and restore power once, then `/api/diag` shows `"screen":"file"` and the screen keeps the step 4 layout.
6. Time zone without a reboot: `curl -s -H 'X-SmallTV: 1' -d tz=UTC0 http://$HOST/api/settings` returns `"saved":true`; within 1 second the clock shows UTC (9 hours behind KST). Put it back with `-d tz=KST-9`.
7. To go back to the big clock screen, `PUT` `docs/screens/clock.json` (same command with `--data-binary @docs/screens/clock.json`).

`PUT /api/screen` writes `/screen.tmp` and renames it to `/screen.json`, so a power cut during the write leaves the old file or none, never half of one; a stored file that fails to parse at boot is ignored and the built-in screen is drawn.

## Weather, Chuva 12h

Same setup (`HOST` set, same network). The commands read the device's place from `/api/state` into shell variables, rounded to 0.01° as the device asks; they are not printed.

1. Diagnostics: `curl -s http://$HOST/api/diag`. Expect `"wx_ok":1`, `"wx_err":"ok"`, `"wx_fails":0`, `wx_bytes` between 600 and 2048, and `wx_age_s` under 900 (a fetch every 15 minutes; within a few seconds of joining Wi-Fi after boot). `heap` stays at 12000 or more.
2. The rain screen: `curl -s -w ' %{http_code}\n' -X PUT -H 'X-SmallTV: 1' -H 'Content-Type: application/json' --data-binary @docs/screens/chuva12.json http://$HOST/api/screen` returns `{"saved":true,...} 200`. The screen shows the time, the date line with today's temperature and high/low, the sentence, and the 12 bars.
3. Compare with the same question asked from the computer at about the same time:
   ```sh
   LAT=$(curl -s http://$HOST/api/state | jq -r '(.lat/1e4|round)/100'); LON=$(curl -s http://$HOST/api/state | jq -r '(.lon/1e4|round)/100')
   curl -s "http://api.open-meteo.com/v1/forecast?latitude=$LAT&longitude=$LON&current=temperature_2m&hourly=precipitation_probability&daily=temperature_2m_max,temperature_2m_min&forecast_hours=12&forecast_days=1&timezone=auto&timeformat=unixtime" \
     | jq -c '{t: .current.temperature_2m, hi: .daily.temperature_2m_max[0], lo: .daily.temperature_2m_min[0], hp: .hourly.precipitation_probability, h0: (.hourly.time[0] | localtime | .[3])}'
   ```
   The temperature, `hi` and `lo` (rounded) match the date line (`9° 12°/4°`). Bars, left to right, are `hp` from hour `h0` with the hours already over by the clock dropped; bars at 50 or more are blue. The sentence: "<H>시부터 비" with H the hour of the first bar at 50 or more; if there is none, "<N>시간 비 없어요" with N the bars with a value from the left, up to the first null, the hour under way counted whole; "예보 없음" if N is 0. Labels under every third bar are local hours.
4. Time zone moves the labels at once: `curl -s -H 'X-SmallTV: 1' -d tz=UTC0 http://$HOST/api/settings`; within 1 second the clock and the bar labels show UTC and a new fetch follows (`wx_age_s` back near 0). Put it back with `-d tz=KST-9`.
5. Wi-Fi loss: switch the access point off for more than 2 minutes. After 120 s the status corner shows "와이파이 끊김" and the sentence and bars dim; the forecast stays. Switch it back on: colours return when the device is online again. `wx_age_s` keeps counting until the next scheduled fetch (within 15 minutes, or sooner on the retry backoff), then resets.
