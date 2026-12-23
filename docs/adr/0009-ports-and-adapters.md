# ADR-0009: 열차·비행은 포트와 어댑터로 나눈다

Status: superseded by [ADR-0010](0010-one-model-clean-architecture.md) (2026-12-06). 1단계(`base_map`, `make maptest`, `fdfca30`)만 남는다.

이 문서는 기록이다. 지금 결정은 [ADR-0010](0010-one-model-clean-architecture.md)을 본다.

번호는 이 배포판의 ADR이다(원본 smalltv 의 ADR 과 번호가 겹친다). 아래 파일:줄은 `release-blockers` 브랜치 `70cbff5` 기준이다.

## 왜

kit 는 전 세계에 공개된다. 사용자는 어디에나 산다. 그런데 열차 페이스는 서울 경부선 1호선만 그릴 수 있다. 서울이라는 사실이 기기 펌웨어, 글꼴, 지도 도구, 중계 네 층에 흩어져 있기 때문이다. 소유자가 정한 구조는 이렇다. 기기와 중계 코어가 포트를 정의하고, 데이터 제공자(서울 실시간 지하철 API, 코레일 시간표, adsb.lol, adsb.fi, GTFS-realtime …)와 지도·노선 출처(OpenStreetMap)는 어댑터다. 서울 1호선은 어댑터와 설정의 예시 하나다.

실측해 보니 열차에는 문제가 하나 더 있다. 열차는 Cloudflare Worker 없이 돌지 않는다. `relay/relay.py` 의 `/rail` 은 `RAIL_UPSTREAM`(Worker)으로 넘기기만 하고(`relay/relay.py:493-521`), `RAIL_UPSTREAM` 이 비어 있으면 404 다(`:497`). [ADR-0007](0007-self-hosted-relay.md)은 집의 `relay.py` 를 기본으로, Worker 를 대안으로 정했다. 열차는 이 결정을 따르지 않는다. 이 결정으로 kit 의 중계는 `relay.py` 하나가 된다. 열차 코어는 `relay.py` 에만 있고, `features/flight/relay/flight-worker/` 는 kit 에서 나간다(4장 7단계).

## 현재 구조 실측

### 비행

기기는 제공자를 모른다. 제공자 지식은 중계 두 벌(Worker JS, `relay.py`)에 있다.

| 지식 | 위치 |
|---|---|
| adsb.lol URL, `x-api-key` | `features/flight/relay/flight-worker/worker.js:63`, `relay/relay.py:400-404` |
| adsb.fi URL(Worker 는 안 부름: 클라우드 IP 에 403) | `relay/relay.py:404`, `worker.js:58-59` |
| 키 401 이면 키 없이 다시, 429·시간 초과면 다시 안 묻기 | `relay/relay.py:402-426` |
| adsb.lol 반경 상한 250 nm | `worker.js:49` |
| 노선 조회 hexdb.io | `worker.js:19-29`, `relay/relay.py:429-441` |
| 밤 23–06시(김포 통행금지 기준), 경도로 낸 현지 시각 | `worker.js:42-56` |
| 상류 응답 모양(readsb `ac`·`aircraft`) | `worker.js:68`, `relay/relay.py:420` |

기기 쪽 `/near` 계약은 `features/flight/flight_poll.h:8-24` 다. `{"n","ac":[{"f","d","b","a","g","t","ty","r"}],"src","age","next"?}` 에서 `d` 는 질의점에서의 km(0.1), `b` 는 방위(도), `a` 는 ft, `g` 는 kt, `t` 는 항적(도)이다. `next` 는 10–180초로 자른다(`flight_poll.h:41`, 없으면 180초). 질의는 지도 중심을 0.01°로 반올림한 점과 `km=34`(지도 있음) 또는 `20`(`features/flight/feature.cpp:184-198`)이다. `kAltMaxFt` 5000 같은 판정 상수(`flight_plan.h:34`)는 지역과 상관없다. 비행은 이미 포트 모양을 갖췄다. 어댑터 목록이 코드에 박혀 있는 것만 다르다.

### 열차

| 층 | 서울에 묶인 것 | 위치 |
|---|---|---|
| 지도 도구 | 역 이름 37개, 순서가 곧 역 id | `tools/rail_map.py:28-30` |
| | OSM 이름 별칭(서울 → 서울역), 선로 이름 `경부선·경부본선·경부제2선` | `:31`, `:33` |
| | 서울–천안 경계 상자 | `:42` |
| | 역 후보 고르기에서 운영사 `한국철도공사` 우선 | `:69` |
| | 표 버전 `v` = 역 이름의 crc32 하위 16비트 | `:37-38` |
| | `flight_map` 모듈 전역(`KEEP_M`, `W`, `H`)을 고쳐 가며 씀 | `:128`, `:220` |
| 글꼴 | 역 이름 글리프를 펌웨어 글꼴에 굽는다 | `tools/gen_font.py:20`, `:33` |
| 기기 | 화면 글자 `SEOUL/KORAIL/OSM`, `LINE 1`, `KTX`, `ITX`, `MU` | `features/rail/rail.cpp:21-24` |
| | 1호선 색 #0052A4, 등급별 색 | `rail.cpp:13-15` |
| | 등급 enum(1호선·KTX·ITX·무궁화), 급행 플래그 | `features/rail/rail.h:51-52`, `rail.cpp:83-96` |
| | 폴 간격 120초 = 서울 갱신 하한 | `features/rail/feature.cpp:15` |
| | 설명문 「경부선」 | `features/rail/feature.json`, `schema.json:6` |
| 중계(Worker) | 서울 `realtimePosition` URL, 응답 해석(`trainSttus` 0–3, `updnLine`, `directAt`) | `features/flight/relay/flight-worker/rail.js:292`, `:60-86` |
| | 하루 1,000건 중 900, 01–05시 KST 쉼, KST 고정 | `rail.js:26-29` |
| | 지제 → 평택지제 별칭 | `rail.js:32-33` |
| | 갈래(경인선, 광명, 서동탄), 상행 합류역 | `rail.js:36-41` |
| | 역 간 속도 11·15 m/s | `rail.js:28` |
| | 코레일: 역 8곳, 광명 앵커, 열차 번호로 등급 추정 | `rail.js:107-118` |
| | 역 표 | `rail_stations.js`(생성물, `v` 10359, 37역, 역마다 `n`·`lat`·`lon`·`m`) |
| 중계(`relay.py`) | 열차 어댑터 없음, Worker 로 넘기기만 | `relay/relay.py:493-521` |

### 키

| 키 | 어디 | 필수 | 없으면 |
|---|---|---|---|
| `FLIGHT_HOST`, `FLIGHT_TOKEN` | 기기 빌드 `secrets.env`(`features/flight/feature.py`). 열차도 같은 값(`features/rail/feature.cpp:9`) | 필수 | 비행·열차 꺼짐 |
| `RELAY_TOKEN` | `relay.py` | 필수 | 모든 요청 403 |
| `TOKEN` | Worker | 필수 | 403 |
| `ADSBLOL_KEY` | `relay.py` | 선택 | 키 없이 부름 |
| `RAIL_UPSTREAM`, `RAIL_UPSTREAM_TOKEN` | `relay.py` | 열차에 필수 | `/rail` 404 |
| `SEOUL_SUBWAY_KEY` | Worker secret(`set-rail-keys.sh`, macOS 키체인 전용) | 열차 실시간에 필수 | `src` "none", 열차 0 |
| `DATA_GO_KR_KEY` + `KORAIL_LIVE=1` | Worker secret, `wrangler.toml [vars]` | 선택 | 추정 열차 없음 |

### 기기 형식이 가정하는 것

- `/rail?lat=&lon=&km=6&k=` 의 답은 `[v, age, [[a, b, p, s, f, no], …], src, calls]` 다(`rail.js:16-22`). 기기는 `v`·`age`·열차만 읽는다(`rail.cpp:429-453`). `a`·`b` 는 역 id(0–39), `p` 는 0–255, `s` 는 0–1800초, `f` 는 0–31, `no` 는 0–65535 정수다. `f` 의 등급 비트가 서울·코레일 등급이다.
- `rail.map` v2(`rail.h:26-37`, `rail_map.py:167-176`)는 머리 24 B, 2bpp 지도, 역 (id, 점 번호), 선로 점(int16 픽셀), 역 이름 UTF-8(`kRailNameMax` 22 B), crc32 로 이뤄진다. 이름은 기기 글꼴로 그리므로 글꼴에 없는 글자는 그리지 못한다.
- 표 버전 `v` 는 지도 머리(`rail.h:29`)와 답 첫 칸에 있다. 둘이 다르면 기기는 답을 버리고 `MAP VER` 를 띄운다(`rail.cpp:435`, `feature.cpp:114`). 표는 역 이름만으로 정해진다.
- 선로 점은 역 id 순서(서울 → 천안)로 이어진다. 기기는 `kRailDown` 을 「id 가 커지는 쪽」으로 쓴다(`rail.cpp:399`). 이 점은 이미 지역과 상관없다.

## 결정

### 1. 기기가 끝까지 모르는 것

기기는 제공자 이름, 지역, 시간대, 키, 노선 이름, 열차 등급 체계를 모른다. 기기가 아는 것은 세 가지뿐이다. 지도 파일 형식, `/near` 와 `/rail` 답 형식, 그리고 그 형식의 상한(역 40, 열차 24, 점 250, 답 2,048 B)이다. 화면에 나오는 노선 이름, 등급 이름, 색, 출처 표기, 역 이름은 모두 지도 파일이나 답에 실려 온다. 이것을 검사로 막는다. `features/rail/` 과 `features/flight/*.cpp|h` 에서 제공자·노선·등급 이름(`SEOUL`, `KORAIL`, `KTX`, `ITX`, `LINE 1`, `경부`)이 나오면 `make boundary` 가 실패한다.

### 2. 포트

포트는 셋이다. 노선 포트와 지도 포트는 사용자 컴퓨터의 지도 도구에서 한 번 돌고, 차량 위치 포트는 중계에서 폴마다 돈다.

#### (a) 노선 포트 — 「이 노선의 역 순서와 선로」

- **입력**: 노선 설정 JSON 하나(아래 3장 「노선 고르기」). 어느 어댑터를 쓰고 무엇으로 고를지가 여기 담긴다.
- **출력**: 노선 표 `line.json`. 중계가 읽는다.

```json
{"format": 3, "v": 41233, "name": "seoul-gyeongbu",
 "stations": [{"n": "서울", "lat": 37.55455, "lon": 126.97078, "m": 0, "ids": {"seoul": "서울"}}, …],
 "track": [[37.55455, 126.97078], …],
 "classes": [{"label": "LINE 1", "dark": "#488CF8", "light": "#0052A4", "est": false}, …],
 "attribution": "SEOUL/KORAIL/OSM", "v_mps": 11}
```

- `stations`: 1–40개(`kRailStMax`). 순서가 역 id 이고 `m`(선로 위 누적 m)은 순증가한다. `ids` 는 어댑터별 역 식별자(서울은 이름, GTFS 는 `stop_id` 목록)다. 중계만 읽고 기기에는 가지 않는다.
- `track`: 위경도 선로. 첫 역에서 끝 역까지 이어지고, 모든 역이 선로에서 50 m 안에 있다. 중계는 위경도로 온 차량을 이 선 위에 투영한다.
- `classes`: 0–4개. 답의 `f` 등급 비트가 이 목록의 번호다. `label` 은 7 B 이하이고 기기 글꼴 글자(`relay.py DEVICE_GLYPHS`)만 쓴다. 색은 어두운·밝은 테마 각각이다.
- `attribution`: 23 B 이하, 기기 글꼴 글자만. 화면 위 띠의 출처 표기가 된다.
- `v`: `zlib.crc32` 하위 16비트. 계산 대상은 `format` 과 역마다 `n`·`m` 이고, 0 이 나오면 1 로 바꾼다. 형식 번호를 넣었으므로 형식이 바뀌어도 기존 기기는 `MAP VER` 로 알아챈다.

**역 이름은 지도 파일 안의 비트맵으로 간다.** 기기 글꼴은 미리 구운 글리프 144개뿐이라 전 세계 역 이름을 담을 수 없다. 지도 도구가 이름마다 높이 16 px, 1 bpp 비트맵을 그린다. 글꼴은 지도를 만들 때 받아 쓰는 OFL 1.1 글꼴이다. 기본은 Noto Sans CJK(한·중·일)와 Noto Sans(라틴·키릴·그리스)이고, 도구가 버전과 sha256 을 고정해 받는다. 글꼴 파일은 커밋하지 않는다. 사용자는 `--font TTF` 로 다른 글꼴을 줄 수 있다. 글꼴에 없는 글자가 나오면 도구는 그 역과 글자를 대고 멈춘다. 빈 네모(두부)로 그리지 않는다. 폭 상한은 112 px 다. 37역 가운데 가장 긴 `가산디지털단지` 가 112 px 이다. 넘으면 도구가 오른쪽을 자르고 경고한다. 라틴 표기를 원하면 노선 설정의 `"name_tag": "name:en"` 으로 고른다. 이름 비트맵은 그 글꼴로 그린 파생물이다. OFL 1.1 은 글꼴로 만든 그림을 묶어 배포하는 것을 막지 않는다. `rail.map` 과 그 그림을 남에게 줄 때는 OSM 표기(README 「데이터 출처」)와 함께 글꼴 이름과 OFL 1.1 을 적는다. README 의 그 표에 한 줄을 더한다.

실측(37역). 지금 기기 글꼴(DOSGothic 16 px, 한글 한 자 16 px 폭)으로 쟀다. Noto 로 그린 폭은 2단계에서 다시 재서 이 표를 고친다.

| | 지금(UTF-8 + 펌웨어 글리프) | 비트맵 |
|---|---|---|
| `rail.map` 이름 영역 | 307 B | 2,880 B + 폭 표 37 B |
| 펌웨어 글꼴(플래시) | 역 전용 글리프 58개 = 비트 1,856 B + 표 464 B = 2,320 B | 0 B |
| 상태 블록(힙, 페이스가 보일 때만) | `stName[40][22]` 880 B | 이름 위치·폭 120 B |
| 최대 | 40 × 22 B | 40 × 224 B = 8,960 B(파일) |

기기는 이름을 그릴 때 파일에서 하나씩 읽는다(스택 224 B 이하). 지도 줄을 프레임마다 파일에서 읽는 것(`features/rail/feature.cpp:28-33`)과 같은 방식이다.

#### (b) 차량 위치 포트 — 「지금 이 노선의 차량」

중계 코어와 어댑터의 경계는 관측 하나다. 어댑터는 상류 하나를 부르고 해석해서 관측 목록을 돌려준다. 코어는 그 관측을 노선 표 위의 위치로 바꾸고, 반경으로 거르고, 줄이고, 캐시하고, 호출 수를 아낀다.

어댑터 → 코어 (관측, 열차 하나):

| 칸 | 뜻 |
|---|---|
| `id` | 같은 차량을 묶는 키(중복 행은 `at` 가 새것만 남김) |
| `at` | 이 관측이 참인 시각(유닉스 초) |
| `dir` | +1 id 증가 쪽, −1 감소 쪽, 0 모름 |
| `cls` | `classes` 번호 0–3 |
| `est` | true: 시간표 추정, false: 실시간 |
| `label` | 6 B 이하 표시 글자(열차 번호, `X123`, `KTX` …). 코어가 기기 글꼴 글자로 거른다 |
| 위치 | 둘 중 하나. 역 기준 `{"stop": id, "status": "at"\|"arriving"\|"to"\|"left"}`, 또는 좌표 `{"lat", "lon", "bearing"?}` |
| `next_stop` | 선택. 좌표로 왔을 때 방향을 정하는 데 쓰는 다음 역 id |

`status` 넷은 두 출처의 상태를 그대로 받는다. 서울 `trainSttus` 1·0·3·2 와 GTFS-realtime `STOPPED_AT`·`INCOMING_AT`·`IN_TRANSIT_TO` 다. 서울의 2(출발)는 `left` 다. 지금 `seoulTrain`(`rail.js:60-86`)의 분기는 코어의 「관측 → (a, b, p, s)」 변환으로 옮긴다. 좌표 관측은 `track` 에 투영해 누적 m 를 얻는다. 그다음은 지금의 `onTable`(`rail.js:157-165`) 그대로다. 선로에서 300 m 넘게 떨어진 관측은 버린다. 방향은 `dir`, 없으면 `bearing` 과 선로 방향의 내적, 그것도 없으면 `next_stop` 으로 정한다. 셋 다 없으면 가까운 역에 세운다(a = b). `s` 는 남은 거리 ÷ `v_mps` 로 계산한다.

코어 → 기기: `GET /rail?v=<표 버전>&lat=&lon=&km=&k=`

- `v` 로 노선 표를 고른다. 중계는 노선 표를 `v` 로 색인하고, 같은 `v` 둘은 시작할 때 거절한다. 모르는 `v` 에는 409 를 주고, 기기는 409 를 `MAP VER` 로 보여 준다.
- 답: `[v, age, next, [[a, b, p, s, f, "label"], …], src]`
  - `age` 0–3600초, `next` 다음 폴까지 초(기기는 15–300으로 자르고, 없으면 120). 이 범위는 고른 값이다. 15초 아래로는 GTFS-realtime 피드가 대개 새 답을 내지 않는다. 300초는 기기 아래 띠가 데이터 나이를 경고하는 5분(`rail.cpp:140`)과 맞춘 것이다
  - 열차 24개 이하, 가까운 순. `a`·`b` < 역 수, |a − b| ≤ 1, `p` 0–255, `s` 0–1800
  - `f`: 비트 0 추정, 비트 2 id 증가 쪽, 비트 3–4 `cls`. 비트 1(급행)은 비운다. 급행 표시는 `label` 이 맡는다
  - `src` 는 진단용이다. 기기는 읽지 않는다
  - 본문은 2,048 B(`kHttpBodyMax`) 아래다. 24행 × 약 30 B = 720 B
- 폴 간격은 기기가 정하지 않는다. 코어가 어댑터의 갱신 주기로 `next` 를 정한다. 서울은 120, GTFS-realtime 은 보통 30이다.

호출 수 아끼기는 어댑터 설정 값으로 일반화한다. 지금 `RailCache.ttl()`(`rail.js:264-274`)이 하는 일을 코어가 어댑터마다 한다. 설정 값은 `every`(최소 간격 초), `per_day`(하루 상한), `quiet`([시작, 끝) 시, `tz` IANA 이름, 표준 라이브러리 `zoneinfo`)다.

비행의 차량 위치 포트는 지금 `/near` 그대로 둔다. 어댑터 출력은 readsb `ac` 모양(`flight`, `lat`, `lon`, `alt_baro`, `gs`, `track`, `t`)이다. 플러그인이 이미 이 모양을 돌려준다(`relay/relay.py:14-17`). 코어는 지금의 `flight_rows` 다. 기기 비행 코드는 바뀌지 않는다.

#### (c) 지도 포트 — 「이 자리의 바탕 지도」

- 입력: 중심 위경도, m/px, 폭·높이(320 이하, 4의 배수), Geofabrik `.osm.pbf`.
- 출력: 2 bpp 행(4 px/B, MSB 먼저). 0 땅, 1 물, 2 다른 선(도로·다른 선로), 3 그 기능의 강조(비행 접근선, 열차 노선).
- 구현은 `tools/flight_map.py` 의 `extract`·`raster`·`pack` 을 인자로 받는 함수 하나(`base_map(pbf, centre, m_per_px, w, h, lines)`)로 바꾼다. `rail_map.py` 는 모듈 전역을 고치지 않고 이 함수를 부른다. 바탕 지도는 이미 전 세계에서 돈다. 걸리는 것은 `rail_map.py:42` 의 경계 상자뿐이다. 상자는 지도 중심 ± `KEEP_M` 으로 바꾼다.

### 3. 어댑터

| 어댑터 | 포트 | 도는 곳 | 키 | 비고 |
|---|---|---|---|---|
| `osm` | 노선 | 지도 도구 | 없음 | 전 세계 기본 |
| `gtfs` (정적) | 노선 | 지도 도구 | 없음(피드 zip) | `ids.gtfs` 를 채운다 |
| `osm` | 지도 | 지도 도구 | 없음 | `flight_map.py` 의 지금 코드 |
| `gtfs-rt` | 차량(열차) | `relay.py` | 피드마다. 없는 피드가 많다 | 전 세계 기본. VehiclePositions protobuf 를 표준 라이브러리로 해석(varint·길이·fixed32 몇 필드) |
| `seoul` | 차량(열차) | `relay.py` | `SEOUL_SUBWAY_KEY` | 예시. 집 IP 에서 답함(소유자 집 네트워크에서 1호선 87행, 평택지제는 「지제」) |
| `korail` | 차량(열차, 추정) | `relay.py` | `DATA_GO_KR_KEY` | 예시. 지난주 같은 요일 정차 기록 + 오늘 계획(`rail.js:99-242`). 집 IP 에서 답함(`travelerTrainRunPlan2` HTTP 200, resultCode "0", 2026-12-06) |
| `readsb` | 차량(비행) | `relay.py` | 선택(`x-api-key`) | adsb.lol·adsb.fi 는 같은 어댑터에 URL 만 다르다 |
| `hexdb` | 비행 노선 보강 | `relay.py` | 없음 | 지금 코드 |
| 플러그인 | 차량(비행·열차) | `relay.py` | 사용자 코드 | `source()` 가 관측 목록이나 `ac` 목록을 돌려준다 |

**kit 의 호스트는 `relay.py` 하나다.** 열차 코어와 모든 어댑터는 `relay.py` 에서 돈다([ADR-0007](0007-self-hosted-relay.md)). kit 밖의 호스트가 기기에 `/near`·`/rail` 을 주려면 같은 골든 답을 내야 한다. 계약은 코드가 아니라 답 형식(2장)과 시험 자료다.

- 어댑터 고정 응답은 `relay/fixtures/rail/` 에 둔다. 경우마다 입력(노선 표, 상류 답, 시각, 질의)과 기대하는 `/rail` 답(골든)이 한 쌍이다. 비행은 `relay/fixtures/near/` 에 같은 방식으로 둔다.
- `relay/test_relay.py` 가 이 쌍을 읽고, `relay.py` 의 답이 골든과 바이트까지 같은지 본다. 쌍은 언어와 상관없는 JSON 이다. kit 밖의 호스트는 자기 저장소에서 같은 쌍을 읽어 자기 답을 맞춘다.
- `relay.py` 안의 새 열차 코드는 `relay.py` 한 파일에 둔다. 격리 서비스가 `python3 -I` 로 띄우는데(`relay/smalltv-relay.hardened.service:16`), `-I` 는 스크립트 디렉터리를 `sys.path` 에 넣지 않으므로 옆 파일 `import` 가 깨진다. 노선 표는 `relay/lines/*.json` 에 두고 `deploy.sh` 가 어댑터와 함께 보낸다.

**설정은 어댑터 파일 하나다.** `relay/adapters/*.json` 과 같은 방식이다. `"kind": "rail"` 파일 하나가 노선 표 하나와 출처 여러 개를 묶는다. 키는 출처가 필요로 할 때만 `${이름}` 으로 `secrets.env` 에서 받는다. 키가 비어 있으면 그 출처는 부르지 않고 `src` 에 `<출처>:nokey` 를 남긴다.

```json
{"name": "rail-seoul", "kind": "rail", "line": "lines/seoul-gyeongbu.json", "limit": 30,
 "sources": [
  {"type": "seoul", "key": "${SEOUL_SUBWAY_KEY}", "line": "1호선", "cls": 0,
   "every": 100, "per_day": 900, "quiet": [1, 5], "tz": "Asia/Seoul",
   "aliases": {"서울": "서울역", "지제": "평택지제"},
   "leave_down": {"구로": ["구일", "개봉", "…", "인천"], "금천구청": ["광명"], "병점": ["서동탄"]},
   "merge_up": ["구로", "병점"], "express_v_mps": 15},
  {"type": "korail", "key": "${DATA_GO_KR_KEY}", "stations": ["서울", "용산", "영등포", "안양", "광명", "수원", "평택", "천안"],
   "anchors": {"광명": {"via": "금천구청", "m": 5000}}, "grades": [[1000, 1, "KTX"], [1200, 2, "ITX"], [2000, 3, "MU"], [3000, 2, "ITX"]],
   "quiet": [1, 5], "tz": "Asia/Seoul"}]}
```

```json
{"name": "rail", "kind": "rail", "line": "lines/my-line.json",
 "sources": [{"type": "gtfs-rt", "url": "https://example.invalid/gtfs-rt/vehiclepositions",
              "route_ids": ["S1"], "cls": 0, "every": 30}]}
```

`KORAIL_LIVE` 스위치는 없어진다. `korail` 출처를 적으면 켜진 것이다.

**노선 고르기(어느 도시든).** 지도 도구가 노선 설정 JSON 을 읽는다.

- `--near` 는 지도 중심의 8 km 네모 안에 정차 노드가 있는 OSM 노선 관계(`type=route`, `route=train|subway|light_rail|tram|monorail`)를 늘어놓는다. 관계마다 `id`, `ref`, `name`, `operator`, `network`, 네모 안 정차 수를 찍는다. 사용자는 그 가운데 하나를 고른다.
- `{"osm": {"relation": 123}}` 또는 `{"osm": {"route": {"ref": "S1", "operator": "…"}}}` 로 고른다. 태그로 고를 때 둘 이상이 맞으면 도구가 후보를 찍고 멈춘다. 역은 관계의 `stop`·`stop_entry_only`·`stop_exit_only`·`platform` 구성원을 순서대로 읽고, 같은 이름은 하나로 합친다. 선로는 관계의 길(way) 구성원을 이어 붙인다. pbf 는 두 번 읽는다(관계 → 구성원 좌표).
- 서울 예시는 관계 id 하나와 자르기다. `{"osm": {"relation": 8692707, "from": "서울역", "to": "천안"}}`. south-korea pbf 에는 `ref=1` 노선 관계가 105개 있다. 8692707 은 「수도권 전철 1호선: 광운대 → 신창」(운영사 `한국철도공사;서울교통공사`, 구성원 248)이다. 이름 목록은 도구에 두지 않는다. 서울 API 의 역 이름(「서울」, 「지제」)과 OSM 이름(「서울역」, 「평택지제」)의 차이는 `seoul` 출처의 `aliases` 가 맡는다.
- `{"gtfs": {"feed": "feed.zip", "route": "S1"}}` 는 `route_short_name` 이나 `route_id` 로 고른다. 그 노선에서 운행이 가장 많은 정차 순서를 고르고 선로는 `shapes.txt` 로 그린다. 그 정차 순서의 `direction_id` 를 「id 증가 쪽」으로 노선 표에 적는다. `gtfs-rt` 는 이 값으로 `dir` 를 정한다.
- 자르기: `from`·`to` 를 주면 그 두 역 사이(양 끝 포함)만 남긴다. 주지 않으면 지도 중심에서 가장 가까운 역을 가운데 두고 이어진 역을 40개까지 남긴다. 어느 쪽이든 40개를 넘으면 도구가 멈춘다.

### 4. 변경 범위와 순서

커밋마다 그 커밋이 건드린 시험이 초록이어야 한다. 문서(`docs/relay.ko.md`, README 열차 행, `release-checklist.ko.md`)는 해당 커밋에서 같이 고친다.

1. **지도 포트.** `flight_map.py` 에 `base_map(...)` 를 두고 `rail_map.py` 가 그것을 부른다(`:128`, `:220` 의 전역 고치기 삭제). `rail_map.py:42` 의 경계 상자를 지도 중심 기준으로 바꾼다. 시험: `tools/test_maps.py`(새 파일). 지어낸 `features.json` 으로 래스터 바이트가 고치기 전과 같은지 해시로 본다.
2. **노선 포트 + 서울 노선 설정.** `rail_map.py:28-33` 의 `STATIONS`·`OSM_NAME`·`TRACK` 과 `:69` 의 운영사를 지운다. 서울 예시는 `tools/rail_lines/seoul-gyeongbu.json`(관계 8692707, `서울역`–`천안`)이다. 도구는 `line.json` 을 쓰고, `osm` 관계 선택, `--near`, `gtfs` 정적 선택, Noto 글꼴 받기(버전·sha256 고정)를 더한다. 서울 37역 이름 목록은 시험의 기대값으로만 남는다. 관계를 잘라 나온 역이 그 37역과 같아야 한다. 시험: `tools/test_maps.py` 에 노선 포트 계약 시험을 둔다. 어댑터마다 입력(지어낸 작은 `.osm` XML, 5단계의 지어낸 GTFS 정적 고정본)을 넣고 출력 노선 표의 불변식을 본다. 역 1–40, `m` 순증가, 역이 선로 50 m 안, `v` ≠ 0, 이름 비트맵 폭 ≤ 112. 좌표는 `docs/reference/release-checklist.ko.md` 「집 좌표」 규칙의 지어낸 값만 쓴다. `make maptest` 를 만들고(`uv run --with osmium --with pillow`) `make check` 에 넣는다.
3. **열차 코어 + `seoul`·`korail`(`relay.py`).** `rail.js` 의 해석·추정·예산을 `relay.py` 에 Python 으로 다시 쓴다. 관측 → 위치 변환은 코어에, 상류 해석은 어댑터에 둔다. 새 답 형식과 `?v=` 를 쓴다. `RAIL_UPSTREAM` 넘기기(`relay.py:493-521`)와 그 시험은 지운다. 고정 응답 `flight-worker/fixtures/` 는 `relay/fixtures/rail/` 로 옮기고 경우마다 골든 답을 붙인다. 시험은 `relay/test_relay.py` 다.
   - 계약 시험: `kind: rail` 출처 유형마다 고정 응답으로 돌려 같은 불변식을 확인한다. 범위(`a`, `b`, `p`, `s`, `f`), |a − b| ≤ 1, 24행 이하, 가까운 순, 라벨이 기기 글꼴 글자, 본문 ≤ 2,048 B 다.
   - 서울·코레일 개별 시험: `rail.test.mjs` 22개 가운데 해석·추정·밤·갈래·지제·반경·24행 자르기 시험은 골든 쌍이 되고, 예산·하루 호출 수 시험은 `test_relay.py` 의 가짜 시계 시험으로 옮긴다. Durable Object·위상 시험은 Worker 와 함께 나간다.
   - 공유 골든: 시험이 만든 답을 `relay/fixtures/rail-answer.json` 과 비교한다. 같은 파일을 4단계의 기기 시험이 읽는다.
4. **기기 형식 v3.** `rail.map` v3(이름 비트맵과 폭 표, `classes`, `attribution`, 머리 24 B 는 그대로 두고 버전 3)를 만든다. `/rail` 답 파서는 `next` 와 문자열 `label` 을 읽고, 질의에 `v=` 를 넣고, 409 를 `MAP VER` 로 보인다. `rail.cpp:13-15`·`:21-24`·`:83-96` 의 서울 글자·색·등급은 지운다. `gen_font.py:20`·`:33` 은 `STATIONS` 를 그만 읽는다(글리프 58개, 플래시 2,320 B 감소). `feature.json`·`schema.json` 설명은 노선 이름 없이 쓴다. 시험: `test/test_rail` 이 v3 지도와 `relay/fixtures/rail-answer.json` 을 읽는다. 새 문자열 검사도 이 커밋에서 `make boundary` 에 붙인다. `docs/reference/budgets.ko.md` 의 정적 RAM·이미지 크기는 다시 잰다.
5. **`gtfs-rt` 어댑터.** 고정 응답은 저장소 안에서 지어낸다. 작은 GTFS 정적 피드(CSV 몇 개를 시험이 zip 으로 묶음)와 VehiclePositions protobuf(시험 안의 작은 인코더가 만듦)이고, 남의 데이터는 넣지 않는다. 좌표는 `docs/reference/release-checklist.ko.md` 「집 좌표」 규칙의 지어낸 값이다. 3단계 계약 시험이 그대로 이것도 돈다. 좌표 관측 투영 시험을 더한다. 실제 피드로 한 번 돌려 보는 것은 손으로 하는 선택 확인이고, 녹화본은 커밋하지 않는다. 예: MBTA(보스턴, 키 없음) VehiclePositions `https://cdn.mbta.com/realtime/VehiclePositions.pb`, 정적 `https://cdn.mbta.com/MBTA_GTFS.zip`. MBTA 피드는 MassDOT Developers License Agreement 를 따른다(Transitland 요약: 출처 표기 필요, 파생물 허용. 협약 원문은 받지 못했다).
6. **비행 어댑터를 설정으로.** `relay.py:401-404` 에 박힌 URL 둘을 `adapters/flight.json` 의 `"sources"`(`readsb` 유형, URL 틀 `{lat}`·`{lon}`·`{nm}`, `headers`, `keyless_on_401`)로 옮긴다. `ADSBLOL_BASE`·`ADSBFI_BASE` 시험 훅은 출처 URL 로 대신한다. 기존 비행 시험이 동작이 같음을 증명한다. 같은 커밋에서 `/near` 골든 쌍을 `relay/fixtures/near/` 에 둔다(지어낸 readsb 답 → 기대하는 `/near` 답).
7. **`flight-worker/` 를 kit 에서 뺀다.** 3·6단계가 끝나 `relay.py` 가 `/near`·`/rail` 을 모두 답하고 고정 응답이 `relay/fixtures/` 로 옮겨진 뒤다. 소유자 개인 저장소 `smalltv`(kit 를 서브모듈로 가진다)로 옮기는 일은 그 저장소에서 한다. kit 커밋은 지우기와 고치기만 한다.
   - 지울 것: `features/flight/relay/flight-worker/` 전체(`worker.js`, `rail.js`, `rail_stations.js`, `clock.js`, `fakeclock.mjs`, `worker.test.mjs`, `rail.test.mjs`, `set-rail-keys.sh`, `wrangler.toml.example`, 남은 `fixtures/`), `.gitignore:11` 의 `wrangler.toml` 줄.
   - `Makefile:9-13` `workertest` 대상과 `:1`·`:45` 의 이름, `.github/workflows/ci.yml:27` 의 `make workertest`.
   - `test/test_rail/test_main.cpp:366` 은 `rail_stations.js` 대신 `relay/lines/seoul-gyeongbu.json` 을 읽는다. `test/test_flight_poll/test_flight_poll.cpp:13` 은 `relay/fixtures/near/` 의 골든 답을 읽는다.
   - 주석: `features/flight/feature.cpp:1`·`:176`, `flight_poll.h:5`, `relay/relay.py:297`, `features/flight/feature.py:1`, `secrets.env.example:4-5`, `features/flight/feature.json` 설명은 `relay/relay.py` 만 가리킨다.
   - `docs/relay.ko.md`: `:17`·`:18` 의 `/near`·`/rail` 행(열차는 `relay.py` 어댑터), `:102`, `:155` 의 Worker 언급, `:157-166` 「대안」 절 삭제. 「멀리 있는 기기가 있을 때만」 은 공개 주소 하나만 남는다.
   - `docs/install.md:162`, README·README.ko 의 열차 행(`:39`), 중계 안내(`:64`/`:62`), `make workertest` 행(`:137`/`:135`), 문서 목록의 「Worker 대안」(`:148`/`:144`), 데이터 출처 표의 adsb.fi 「`relay.py` 판만」 단서.
   - `docs/reference/release-checklist.ko.md:24`·`:33` 열차 행은 `relay/lines/`·`relay/adapters/rail-seoul.json`·`relay/fixtures/rail/` 기준으로 고친다. `:18` 의 `rail_stations.js` 예외는 `relay/lines/seoul-gyeongbu.json` 으로 바꾼다.
   - `docs/diagrams/code-structure.html:127` 의 Worker 상자를 지운다.
   - 확인: `git grep -n "flight-worker\|workertest\|wrangler"` 가 이 ADR 과 ADR-0007 기록 말고는 비어야 한다.

**이 브랜치의 일.** 서울–천안 37역 표(`rail_stations.js`, `v` 10359), `kRailStMax` 40, 지제 별칭(`rail.js:32-33`)은 서울 예시가 된다.

- 37역은 관계 8692707 을 `서울역`–`천안` 으로 자른 결과로 다시 만들어진다(`relay/lines/seoul-gyeongbu.json`). 지금 목록은 그 결과를 확인하는 시험 기대값이 된다.
- 지제(와 서울) 별칭과 갈래는 `relay/adapters/rail-seoul.json` 의 `aliases`·`leave_down`·`merge_up` 이 된다.
- `kRailStMax` 40 은 서울 숫자가 아니라 기기 계약의 상한으로 남는다.
- `v` 는 형식 번호가 계산에 들어가므로 한 번 바뀐다. 서울 지도는 한 번 다시 만든다.

## 대가

- 기기: 역 이름 비트맵 덕에 펌웨어 플래시가 2,320 B 줄고 상태 블록이 약 760 B 준다. 열차 라벨 문자열이 칸마다 6 B 를 더해 24칸에 144 B 가 는다. `rail.map` 은 37역 기준 2,610 B 커진다(최대 8,960 B 이름 영역). 정적 RAM 은 바뀌지 않는다.
- 중계: kit 사용자는 비행·열차 모두 집에 `relay.py` 를 돌려야 한다. 중계 컴퓨터 없이 Cloudflare 만으로 쓰는 길은 kit 에 없다.
- 서울 사용자: 키는 중계 `secrets.env`(`SEOUL_SUBWAY_KEY`, `DATA_GO_KR_KEY`)에 둔다.
- kit 밖의 호스트: 골든 쌍이 바뀌면 그 호스트도 따라 고쳐야 한다. kit 는 그 호스트를 시험하지 않는다.
- 지도 도구: 지도를 만들 때 Noto 글꼴을 한 번 받는다.
