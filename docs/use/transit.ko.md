# 근처를 오가는 것 보기

[English](transit.md) · 한국어

`transit` 기능은 한 장소 둘레의 지하철, 기차, 트램, 버스, 배, 비행기를 보여 줍니다. 차량이 움직이는 지도(`transit_map`), 남은 시간을 기기가 직접 줄여 가는 도착 안내판(`board`), 비행기가 머리 위를 지나는 동안 어느 페이스든 대신하는 비행기 화면이 있습니다. 기기는 그 장소의 지도를 **영역 파일**(area pack)로 갖고 있고, 거기서 무엇이 움직이는지는 중계가 답합니다([묶음 형식](../reference/relay-api.ko.md)).

비행기 화면은 하늘을 올려다볼 만할 때만 뜹니다. 그 장소에서 본 높이가 지평선 위 6도 이상이면 뜨고, 5도 아래로 내려가면 끝납니다. 최소 30초는 떠 있고 밤 시간([설정](settings.ko.md))에는 뜨지 않습니다. 고도 5,000 ft 이하로 접근 경로를 따라 나는 비행기만 셉니다(경로가 없으면 그 장소 곁을 지나갈 비행기). 고도는 마지막으로 받은 값입니다. 가장 가까이 지나는 곳 16 km 앞부터는 비행기 화면이 뜰 때까지 편명이 적힌 띠가 페이스 위에 덮입니다. 마지막으로 받은 위치, 방향, 고도로 따져 가장 가까이 지날 때 6도 이상일 비행기에만 띠가 뜹니다. 그보다 낮게 지날 비행기는 띠가 뜨지 않고, 안내판에는 나옵니다.

안내판에는 같은 비행기가 출발편 사이에 시간 순서대로 최대 2줄 나옵니다. 한 줄에는 편명과 가장 가까이 지날 때까지 남은 시간이 나오고, 중계가 알면 출발지와 도착지도 나옵니다. 비행기가 없으면 줄도 없습니다. 안내판이 떠 있는 동안 기기는 안내판 답을 받을 때마다 곧바로 비행기도 묻습니다. 밤에는 비행기를 묻지 않습니다.

집 네트워크의 중계([중계 켜기](relay.ko.md)), `RELAY_HOST`와 `RELAY_TOKEN`을 넣은 빌드([빌드](../start/build.ko.md)), 그리고 영역이 필요합니다. 아래는 영역을 만드는 순서입니다. 영역 도구는 [uv](https://docs.astral.sh/uv/)로 돌리고(돌릴 때 `osmium`과 `pillow`를 받습니다), 글꼴을 받느라 네트워크가 한 번 필요합니다.

## 1. 영역 설정 쓰기

영역 설정 파일에는 장소(`origin`), 출처, 보여 줄 교통수단을 적습니다. 형식은 [contract/area.schema.json](../../contract/area.schema.json)이고, 예시는 [relay/areas/example.json](../../relay/areas/example.json)(지어낸 장소: GTFS 피드, GTFS 실시간 피드, adsb.lol)과 [relay/areas/example-seoul.json](../../relay/areas/example-seoul.json)(서울 지하철과 코레일)입니다.

| 원하는 것 | 적을 것 |
|---|---|
| 지도 위의 노선 | 교통수단 `subway`, `rail`, `tram`에 `routes`를 최대 4개. OpenStreetMap 노선 관계(`"osm": <id>`, `"from"`과 `"to"` 사이로 자름)나 GTFS 노선(`"gtfs": "<route_id>"`). 관계 id는 OpenStreetMap 웹사이트에서 그 노선의 관계를 열면 나오는 `/relation/<id>`의 숫자. `from`과 `to`는 관계의 정류장에 적힌 그대로의 역 이름. 맞지 않는 이름은 알림 없이 무시되고 노선이 관계의 그쪽 끝까지 이어지니, `near.png`와 `wide.png` 확인 필요 |
| 도착 안내판 | `"stops"`: 영역 전체에서 GTFS 정류장 id 최대 6개. 비워 두고 아래의 `--near`를 써도 됨. `stops`도 `--near`도 없으면 영역 파일의 안내판 정류장이 0개이고 안내판에 `NO STOP` 표시 |
| 버스나 배 | 교통수단 `bus`나 `ferry`에 `walk_m`(걸어갈 거리 안의 정류장)과 도착 시각을 아는 출처 |
| 내 정류장의 한국 버스 도착 | 정류장마다 도착을 묻는 출처와 그 출처를 쓰는 버스 교통수단. 쓰는 법은 표 아래 참고 |
| 비행기 | 교통수단 `air`에 `radius_km`(최대 34)와 `alt_max_ft`. 출처는 `readsb`(adsb.lol이나 adsb.fi) 또는 `readsb-file`(내 수신기의 `aircraft.json`: `{"type": "readsb-file", "path": "<file on the relay host>", "every": 15}`, 절대 경로로 적을 것. 상대 경로는 relay.py가 있는 디렉터리가 아니라 중계 프로세스의 작업 디렉터리 기준). 교통수단의 `path`는 선택: `{"e": metres east, "n": metres north, "hdg": degrees}`, 접근 경로(`origin`에서 잰 그 선 위의 한 점과, 비행기가 그 선을 따라 나는 방향) |

내 정류장의 한국 버스 도착을 보려면 출처 `{"type": "kr-bus-stop", "url": "http://ws.bus.go.kr/api/rest/stationinfo/getStationByUid?serviceKey=${DATA_GO_KR_KEY}&arsId={stop}&resultType=json", "per_day": 1000, "every": 240, "quiet": [1, 5]}`와 그 출처를 쓰는 교통수단 `bus`를 적으세요. `stops`에는 5자리 정류장 번호(ARS), `routes`에는 보여 줄 노선을 적으세요(`{"name": "N12", "provider": {"kr-bus-stop": "N12"}}`, 노선 번호는 정류장의 답에 나오는 그대로. 영역 전체에서 최대 16개). 한 번 부르면 정류장 하나의 모든 노선이 옵니다. 영역에 적지 않은 노선은 빠집니다. 다만 노선 `{"name": "BUS", "provider": {"kr-bus-stop": "*"}}`를 두면 그런 버스가 이 노선 아래에 번호와 함께 나옵니다(A-Z와 0-9만).

안내판에 쓸 정류장 이름은 교통수단의 `names`에 적으세요(`{"90004": "Harbour"}`). 이름표는 최대 112 px, 한글로 8자쯤이고(넘으면 영역 도구가 자릅니다), 없으면 번호가 나옵니다. 안내판 정류장이 둘 이상이면 한 쪽에 정류장 하나씩 이름을 위에 두고 5초마다 다음으로 넘어가며, 중계는 24행을 정류장마다 고르게 나눠 보냅니다. 정류장이 하나이고 출발편이 두 편 이하이면 노선과 남은 시간을 두 배 크기로 그립니다.

키는 발급받은 그대로 `secrets.env`에 두세요. 인코딩은 중계가 합니다. 출처는 안내판이 떠 있는 동안 `every` 초마다 각 정류장을 묻고, `per_day`가 모자라겠으면 더 천천히 묻습니다. 일부 정류장만 간격을 달리하려면 그 정류장을 자기 `stops`에 적은 출처를 하나 더 두세요. 이 출처는 고른 정류장을 상류에 보냅니다. 영역 도구가 그렇다고 알려 줍니다.

출처의 키는 중계 `secrets.env`를 가리키는 `${NAME}` 자리표시자로만 쓰고 값은 적지 않습니다. 영역 설정 파일은 내 장소를 드러냅니다. 추적되는 경로에 두지 마세요([개인 사본](../make/personal.ko.md)의 `personal/areas/`). 영역 도구는 추적되는 디렉터리에 쓰기를 거부합니다.

## 2. 영역 파일 만들기

```sh
uv run --with osmium==4.0.2 --with pillow==13.0.0 studio/area.py AREA.json OUTDIR \
  [--pbf REGION.osm.pbf] [--gtfs FEED.zip] [--near] [--font FILE] [--upload <device address>]
```


`REGION.osm.pbf`는 Geofabrik에서 받은 자료이고 내 컴퓨터에서 읽으므로, 장소가 담긴 요청은 나가지 않습니다. `"osm"` 노선에는 꼭 있어야 하고, 없으면 지도에 도로, 해안, 물이 없습니다. 내 나라의 파일을 한 번 받아 두세요(예: `https://download.geofabrik.de/asia/south-korea-latest.osm.pbf`, 약 300 MB). 나라 하나를 읽는 데 2분쯤 걸립니다.

`--near`는 정류장을 정하지 않았을 때 교통수단의 걸어갈 거리 안에서 가까운 정류장을 고릅니다(최대 1,500 m, 6개). `--gtfs`가 있으면 GTFS 정류장, 없으면 그 교통수단의 `routes`에 있는 역입니다. 둘 다 없는 교통수단은 하나도 고르지 않습니다. 영역 파일의 정류장 수는 도구가 `board stops`로 찍습니다.

이름표는 Noto Sans KR로 그린 16 px 비트맵입니다(한 번 받고 버전과 체크섬을 고정합니다. `--font`로 다른 글꼴 파일을 씁니다). 글꼴에 없는 글자가 있으면 도구가 멈춥니다.

`OUTDIR`에는 `area.json`(만든 부분을 더한 영역 설정, 중계용), `area.pack`(기기용), 미리보기 `near.png`와 `wide.png`가 생깁니다. 영역 파일은 장소를 드러내니 `OUTDIR`을 커밋하지 마세요. git이 추적하는 디렉터리는 도구가 거절합니다. 새 디렉터리를 만들어 무시 목록에 넣으세요. 예를 들어 `personal/areas/out/`을 쓰고 `personal/.gitignore`에 `areas/out/`을 적습니다.

`--upload`는 `area.pack`을 기기로 보냅니다. 붙이지 않았으면 설정 페이지의 "교통 정보 파일" 양식에서 올리세요([설정](settings.ko.md)). 안내판이 정류장 6개를 받기 전의 펌웨어는 5개나 6개가 든 파일을 거절하고(`range`) 갖고 있던 것을 그대로 씁니다. 먼저 펌웨어를 업데이트하세요.

## 3. 중계에 영역 주기

`area.json`을 중계 컴퓨터의 relay.py가 있는 디렉터리에 복사하고, 중계 `secrets.env`에 `RELAY_AREA=<its name, relative to that directory>`를 적고, 영역의 출처가 부르는 키를 더하세요. 그리고 중계를 다시 띄우세요([중계 켜기](relay.ko.md)). 파일 모드는 600으로 두세요. 격리 서비스(`/opt/smalltv-relay/`)는 권한 없는 임시 사용자라 거기 있는 root 소유 600 파일을 열지 못합니다. `secrets.env`를 받는 방식처럼 자격 증명으로 주세요. `area.json`을 root 소유 600으로 `/etc/smalltv-relay/`에 두고 drop-in에 `LoadCredential=area.json:/etc/smalltv-relay/area.json`을 더하세요([중계 켜기](relay.ko.md)). `RELAY_AREA=area.json`입니다. `readsb-file`의 `path`는 그 사용자가 읽을 수 있어야 합니다(수신기의 `aircraft.json`처럼 누구나 읽는 파일). `GET /t?v=<built.v from area.json>&view=map&k=<token>`으로 확인하세요. 404(`RELAY_AREA` 없음)나 409(다른 버전)가 아니라 묶음이 와야 합니다.

## 4. 기기 확인하기

설정 페이지에서 "지하철·기차 지도"나 "버스·지하철 도착" 화면을 고르거나, `{"t":"transit_map"}`이나 `{"t":"board"}`가 든 화면을 올리세요([페이스 만들기](../make/face.ko.md)). 빠진 것은 맨 아래 띠에 나옵니다.

| 글 | 뜻 |
|---|---|
| `NO MAP` | 영역 파일이 없음. 업로드 필요 |
| `BAD MAP` | 영역 파일이 검사에 걸림. 다시 제작 필요 |
| `NO STOP` | 안내판에만 나옴. 영역 파일에 안내판 정류장이 없음. `stops`를 더하거나, "화면 자동으로 넘기기"에서 "버스·지하철 도착"의 체크 해제 |
| `MAP VER` | 중계의 영역이 영역 파일과 다른 버전. 중계가 읽는 영역 설정으로 파일을 다시 만들어 업로드 |
| `와이파이 끊김` | 기기가 네트워크에 없음 |

`/api/diag`에는 `tr_v`(영역 파일의 버전), `tr_err`(0 정상, 1 파일 없음, 2 잘못된 파일, 3 다른 버전, -1 보기가 떠 있지 않음), `tr_oks`, `tr_fails`, `tr_code`, `tr_age_s`, `tr_veh`, `tr_dep`가 있습니다([api.yaml](../reference/api.yaml)).
