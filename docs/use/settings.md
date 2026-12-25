# Pick a face and set the device

English · [한국어](settings.ko.md)

Open `http://<device address>/` on the home network. This is the settings page (the words are in the [glossary](../reference/glossary.ko.md); the page source is `src/net/web_page.cpp`). It needs no internet, fills itself from `/api/state` and sends only the fields you changed.

<p align="center"><img src="../images/settings.png" width="360" alt="Settings page"></p>

## Pick a face

Under 보여 줄 화면 there is one button per built-in face: 날씨, 시계 and every feature face in the build. Each button is a `PUT /api/screen` of that face's file, and "지금 화면:" names the face now showing ("직접 만든 화면" for any other file). A plane, a train or a bus that the transit feature takes over the screen for is shown whichever face is set.

Without the page, the same thing is a `PUT` of the screen file:

```sh
curl -s -w ' %{http_code}\n' -X PUT -H 'X-SmallTV: 1' -H 'Content-Type: application/json' \
  --data-binary @docs/screens/jelly.json http://<device address>/api/screen
```

The example screen files are in [docs/screens/](../screens/); `clock.json` is the big clock, `chuva12.json` the rain bars, `feeds.json` the charts. To make your own: [make a face](../make/face.md).

## Rotate the faces

"화면 자동으로 넘기기" turns the built-in faces in turn (twelve with the default features): 날씨, 시계, 지하철·기차 지도, 버스·지하철 도착, 해파리, 물고기, 새 떼, 산수화, 레니아, 모래, 불꽃, 오로라, then 날씨 again, one every 30 seconds or 1, 5, 10 or 30 minutes ("끔" is the default). Turning it on shows the first checked face at once. It saves on change; the API field is `rotate_min` (0 = off, 255 = 30 seconds, else minutes).

- The checkboxes under it pick which faces are in the turn. The order stays the one above, a single checked face just stays up, and the last checked box cannot be unchecked. The API field is `rotate_faces` (comma-separated face names, empty = every face). After an update that adds, removes or reorders faces, every box is checked again.
- The faces are swapped in memory only. The screen picked with the face buttons (or any uploaded file) stays saved, is not part of the turn, and comes back when rotation is "끔".
- A face never changes inside the night hours or while a takeover screen (or its strip over the clock) is up; the next change then comes a whole interval after that ends.
- Firmware that does not know `rotate_min` or `rotate_faces` reads them as off and as every face. Going back to such firmware skips the newer settings record and reads the other sector or the defaults; settings changed while on it can be lost when you update again.

## The other fields

- 시각 표시: 24시간 or 12시간 (API `h12`).
- 화면 색: 자동 (default), 어두움 or 밝음 (API `theme` 0, 1, 2). 자동 is light from sunrise to sunset at the 위도·경도 (06:00 to 18:00 without them, and before the clock is set); the screen is redrawn once at each change. 밝음 draws the weather, clock and chart faces on white with the light colours of the [design tokens](../reference/design-tokens.ko.md), the aircraft takeover and its strip on a light map, fish and sand as a light picture with a dark clock, and birds as a day sky; aurora, fire, jelly, lenia and ridges look the same in every theme.
- 평소 밝기 and 밤 밝기, 밤 시간 (local hour; the same hour twice = no night; 23 to 7 runs over midnight). Both sliders run 0 to 100 % in 5 % steps on a log scale: 5 % is the dimmest the backlight goes (level 1 of 255, 0.4 % duty), 40 % is level 8, 50 % is 14 and 100 % is 255, each step above 40 % about 1/3 brighter; 0 turns the glass off ("0% = 꺼짐"; the page still answers, so it can be turned back up). Until the clock is set the day brightness applies.
- 시간대: a list of common zones; "직접 입력 (고급)" opens a box for a POSIX string such as `KST-9`.
- 위도 and 경도: the place of the weather and the transit views, in degrees (the API takes micro-degrees). The transit views also need an area pack ([show what moves nearby](transit.md)).
- 교통 정보 파일: the form that uploads `area.pack` (transit builds only).
- 펌웨어 업데이트: a link to `/update` ([update](update.md)).

The face buttons, 화면 자동으로 넘기기, 시각 표시, 화면 색 and the brightness sliders save on change, the rest with 저장. A refused value shows "값을 확인해 주세요" next to its field. The HTTP API behind the page is [api.yaml](../reference/api.yaml).

## Without the page

On the setup access point `/` is the Wi-Fi form instead ([join Wi-Fi](../start/wifi.md)). To check a device from a computer: [check the device](verify.md).
