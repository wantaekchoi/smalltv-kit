# ADR-0010: 근처에서 움직이는 것을 모델 하나로 — 클린 아키텍처, 포트와 어댑터

Status: proposed (2026-12-06). 설계만 담았고 코드는 아직 바꾸지 않았다. [ADR-0009](0009-ports-and-adapters.md)를 대체한다.

> 2026-12-23 덧붙임: 구현됐다(`lib/model`, `lib/transit`, `features/transit`, 중계 `GET /t`, `studio/area.py`). 아래의 옛 문서 경로는 이렇게 읽는다: `docs/relay.ko.md` → `docs/use/relay.ko.md`, `docs/architecture.md`·`docs/api.yaml`·`docs/budgets.ko.md`·`docs/release-checklist.ko.md` → 같은 이름의 `docs/reference/` 파일.

번호는 이 배포판의 ADR이다. 코드 주석의 「ADR-0010」(LAN 업데이트, `src/net/lan_update.h:3`)과 「ADR-0012」(`tools/studio.py:2`)는 원본 코어 펌웨어의 기록이고 이 문서와 다르다. 아래 파일:줄과 수치는 `release-blockers` 브랜치 `fdfca30` 기준이다.

## 왜

kit 는 공개된다. 쓰는 사람은 어디에든 산다. 지금 kit 에는 근처에서 움직이는 것을 보여 주는 기능이 둘 있다. 비행(`features/flight`)과 열차(`features/rail`)다. 둘은 상태, 지도 파일, 중계 답 형식, 폴 방식이 모두 따로다. 열차는 서울 경부선 1호선만 그릴 수 있다. 서울이라는 사실이 기기 펌웨어, 글꼴, 지도 도구, 중계에 흩어져 있다(층별 위치는 [ADR-0009](0009-ports-and-adapters.md) 「현재 구조 실측」). 열차는 Cloudflare Worker 없이는 돌지 않는다(`relay/relay.py:493-521`).

소유자 요구는 아홉 가지다. 클린 아키텍처, 다이어그램, 사실을 한 곳에만 두기, 독자 기준 문서 넷이 그 뒤에 더해졌다.

| 요구 | 답하는 절 |
|---|---|
| 1. 1호선은 예시다. 프레임워크에는 지역 지식이 없고, 지역 출처는 어댑터다 | 2.1 의존 규칙, 2.5 어댑터, 2.11 검사 |
| 2. 포트와 어댑터. 기기와 중계 코어가 포트를 정하고 제공자·지도 출처는 어댑터다 | 2.5, 7(한국 버스) |
| 3. 근처에서 움직이는 모든 것(지하철·기차·트램·버스·배·비행기)을 모델 하나로. 지도 보기와 도착 안내판 보기, 기기 예산 안에서 | 2.2, 2.6 |
| 4. 지나갈 때마다 묻지 않는다. 시간표는 드물게, 실시간은 보정으로, 기기는 스스로 센다 | 2.4 |
| 5. 모드마다 범위·질의 단위·시간 범위·보기가 다르다. 계약에 넣는다 | 2.3 |
| 6. 스튜디오와 펌웨어 역할 분리, 프레임워크가 다 품는다 | 2.7 |
| 7. 개인판은 공개판을 upstream 으로 따라가는 비공개 저장소다 | 2.8, 5 |
| 8. 보안과 프라이버시 | 2.9, 7(한국 버스) |
| 9. 지금 코드 기준 이전 순서, 시험, 끝났을 때 개인 저장소와 기기 | 3, 4, 5(기기 셋) |
| 클린 아키텍처로 프레임워크답게 | 2.1 |
| 다이어그램을 관리할 수 있게 | 2.10 |
| 불일치를 만들지 않는다 | 2.11 |
| 문서는 독자가 할 일 기준 스냅샷 | 2.12 |

## 1. 지금 상태 실측

### 기기 예산

숫자를 다시 뽑는 명령이 정본이다. 아래 값은 이 결정을 내린 근거로만 적는다.

| 자원 | 한도 | `fdfca30` 값 | 다시 뽑는 명령 |
|---|---|---|---|
| 정적 RAM(`.data+.rodata+.bss`) | 49,152 B(`scripts/gate.sh:23`) | 두 보드 48,680 B, 여유 472 B | `make boards`(`gate.sh pre` 의 `sizes:`) |
| 비행 기능의 정적 RAM | — | 오브젝트 `data+bss` 641 B. `g_fp`(`FlightPlan`) 408 B 가 가장 크다 | `xtensa-lx106-elf-size -t .pio/build/geekmagic_ultra/features/flight/*.o`, `nm -S` |
| 열차 상태 | 페이스 상태 블록 `kGenStateMax` 3,424 B(`lib/core/src/gen_kit.h:107`), 힙에서 페이스가 보일 때만 잡는다 | `RailState`, 정적 RAM 0 | `static_assert`(`features/rail/rail.h`) |
| 이미지 | `kBinMax` 1,000,000 B. 순정에서 하는 첫 설치만 532,480 B(Ultra) | 542,688 B. 첫 설치 이미지는 시계·날씨만이라 464,400 B | `make boards` |
| HTTP 답 본문 | 2,048 B(`lib/core/src/http_body.h:6`) | 비행·날씨·피드 답이 이 안에 든다 | `test/test_http` |
| JSON 토큰 | 224 개(`lib/core/src/json_pool.h:10`) | 비행은 jsmn, 열차 답은 손 파서(`railParse`, jsmn 을 쓰지 않음) | — |
| 페이스 지도 | 320×320, 2 bpp = 25,600 B | 비행 150 m/px(`tools/flight_map.py:26`), 열차 25 m/px(`tools/rail_map.py:22`) | — |

묶는 한도는 정적 RAM 이다. 이미지는 457 KB 가 남는다. 새 모델은 정적 RAM 을 지금보다 늘리지 않아야 한다.

### 디스패치

- 기능 등록은 ADR-0005 P4 다. 빌드가 만든 `kFeatures[]` 가 flash 의 서술자(함수 포인터)를 가리킨다. 기능을 더해도 RAM 비용이 없다(`src/feature_api.h`).
- 가상 함수는 `FlashPort` 하나뿐이다(`lib/core/src/flash_port.h:5`, `boot.lock` 으로 잠김).
- `-fno-rtti` 다(`platformio.ini` `build_flags`).

### 층으로 본 지금 코드

- `lib/core/src/*` 는 Arduino 헤더를 하나도 include 하지 않는다. 바깥 헤더는 `render.h:8` 의 `<pgmspace.h>` 하나다. 그래서 native 시험(`pio test -e native`)과 스튜디오 wasm 렌더러(`studio/wasm_api.cpp`, `scripts/wasm_check.sh`)가 같은 코드를 돌린다.
- `features/*/` 에서 Arduino·ESP8266 헤더를 include 하는 파일은 `feature.cpp` 넷(weather, flight, rail, feeds)뿐이다. 나머지 기능 파일(`flight_plan.cpp`, `rail.cpp` …)은 순수 C++ 이다.
- `src/` 는 Arduino 루프, 웹 서버, LittleFS, Wi-Fi, 디스플레이 드라이버, 복구 경로다. `src/feature_api.h`·`src/board_api.h` 가 기능·보드 쪽으로 열린 계약이다.
- `relay/relay.py` 는 634 줄 한 파일이다. HTTP 서버, 스케줄러, 상류 호출, 해석, 기기 형식이 섞여 있다.
- 검사는 `scripts/boundary.sh` 다. 보드 이름·매크로, 코어 안의 기능 이름, flash 주소를 막는다(ADR-0001, ADR-0005 F1·F2). include 방향은 보지 않는다.

### 디렉터리 역할

| 디렉터리 | 도는 곳 | 섞인 것 |
|---|---|---|
| `boards/`, `lib/core/`, `src/`, `features/*/` | 기기 | `features/flight/relay/flight-worker/`(Cloudflare Worker, JS)가 기기 기능 안에 있다 |
| `relay/` | 중계 컴퓨터 | 터널 예시 `cloudflared.yml.example` |
| `studio/` | PC 브라우저 | 화면 스튜디오와 wasm 렌더러 |
| `vscode/` | PC | VS Code 확장(화면·어댑터 편집, 미리보기) |
| `tools/` | PC | 빌드 스크립트(`features.py`, `secrets.py` 잠김, `gen_*`, `make_manifest.py`)와 사용자 도구(`flight_map.py`, `rail_map.py`, `studio.py`)가 섞여 있다 |
| `scripts/` | PC, CI | 검사·운영(`gate.sh`, `boundary.sh`, `lan-update.sh`) |

### 소유자 개인 저장소

`smalltv`(비공개)는 kit 를 `kit/` 서브모듈로 두고 위에 덧씌운다(`.gitmodules`, `platformio.ini` 의 `extra_configs = kit/platformio.ini`). 추적 파일(`git ls-files`):

- `personal/features/tomabaem/`, `personal/assets/tomato/`: 동반 캐릭터 그림
- `personal/relay/plugins/dump1090.py`: 집 수신기 플러그인. 수신기 JSON 경로가 코드에 박혀 있다
- `personal/relay/adapters/flight.json`, `personal/relay/deploy.sh`: 개인 중계 설정과 배포
- `relay/wrangler.toml`, `relay/README.md`, `relay/set-adsblol-key.sh`, `relay/set-rail-keys.sh`: Worker 설정과 키체인 → Worker secret 스크립트
- `archive/`: 순정 펌웨어 이미지와 측정 기록
- 루트 `platformio.ini`(env 둘: Ultra, SD Pro). 기기는 셋이다. 소유자 집에 Ultra 1 대와 SD Pro 1 대가 있고 집 중계 컴퓨터를 부른다. 다른 집에 SD Pro 1 대가 있고 소유자의 Cloudflare Worker 를 부른다. 그 집에는 중계 컴퓨터가 없다, `README.md`, `.gitignore`(`secrets.env`, `location.env`)

### 보안 관련 사실

- 중계는 루프백과 사설망 클라이언트에만 답한다(`relay/relay.py:556-560` `lan_client`). 로그에는 쿼리를 남기지 않는다(`:588`).
- 기기 → 중계 토큰은 평문 쿼리 `k` 다. 비밀이 아니라 문턱이다(`docs/relay.ko.md`).
- 비행 질의는 0.01°로 반올림한 점과 반경이다(`features/flight/flight_poll.h` `flightGeo`).
- 날씨는 기기가 Open-Meteo 에 설정 위치를 소수 여섯째 자리까지 보낸다(`features/weather/feature.cpp:25-37`).
- LAN 업데이트 매니페스트에는 서명이 없다. `X-SmallTV: 1` 헤더와 `Host` 검사가 다른 사이트의 폼과 DNS 리바인딩은 막는다. 같은 네트워크의 프로그램은 막지 못한다(`src/net/write_guard.h:6-8`).
- 공개 주소(Cloudflare Tunnel)가 선택지로 문서에 있다(`docs/relay.ko.md`, `relay/cloudflared.yml.example`).

## 2. 결정

### 2.1 클린 아키텍처: 네 층과 의존 규칙

| 층 | 무엇 | 기기(C++) | 중계(Python) | PC |
|---|---|---|---|---|
| L1 엔티티 | 움직이는 것·정류장·도착의 모델, 거리·시간 계산. I/O 없음 | `lib/model/`(새로) | `relay/model.py`(새로) | 중계의 것을 씀 |
| L2 유스 케이스 | 모드별 범위 고르기, 카운트다운, 선로 위 보간, 비행 추측 항법과 화면 차지 판정, 지도·안내판 보기 모델, 폴 일정 | `lib/core/`(그대로), `lib/transit/`(새로), `features/*/` 의 `feature.cpp` 아닌 파일 | `relay/plan.py`(범위, 묶음, `next`, 호출 예산) | `studio/area.py` 의 고르기·자르기 |
| L3 인터페이스 어댑터 | 형식 변환. 중계 HTTP 계약, 영역 파일 형식, 화면 컴포넌트를 띠 버퍼로, 제공자 답 해석 | `features/*/feature.cpp`(폴·파일·라우트 접착), 묶음 파서, 팩 리더 | `relay/contract.py`(기기 형식), `relay/providers/*.py`(바이트 → 관측, 네트워크 없음) | OSM·GTFS 정적 읽기 |
| L4 프레임워크·드라이버 | Arduino/ESP8266 SDK, ST7789, LittleFS, Wi-Fi, PlatformIO, HTTP 서버 | `src/`, `boards/`, `tools/` 빌드 스크립트 | `relay/relay.py`(`http.server`, 스레드, `urllib`, 상류 호출, 플러그인 실행) | `studio/` 웹, `vscode/`, `studio/serve.py` |

**의존 규칙.** 안쪽 층은 바깥 층을 include·import 하지 않는다. 층마다 허용하는 바깥 헤더는 이렇다.

- L1: `<stdint.h>`, `<stddef.h>`, `<string.h>`, `<math.h>`. Python 은 표준 라이브러리 `math`, `dataclasses`, `typing` 만.
- L2: L1 + `<pgmspace.h>`. `pgmspace.h` 는 표를 flash 에 두는 위치 지정일 뿐이고, native 와 wasm 에는 스텁이 있다. 정적 RAM 472 B 로는 표를 RAM 에 둘 수 없어서 L2 에 허용한다. Python 은 L1 + `json`, `zlib`, `csv`, `io`(`StringIO`·`BytesIO` 만, `io.open` 은 막는다).
- L3: L1·L2 + `src/feature_api.h`·`src/board_api.h`·`src/net/write_guard.h`(코어가 기능·보드에 여는 계약. 쓰기 경로를 지키는 검사도 기능이 라우트마다 부른다)와 그 계약의 호출이 쓰는 프레임워크 헤더(`<Arduino.h>`, `<ESP8266WebServer.h>`, `<LittleFS.h>`, `<FS.h>`). Python 은 L2 + `zipfile`, `struct`, `re`, `datetime`, `ast`, `operator` 만 import 한다(허용 목록. 네트워크·파일·스레드 모듈은 없다). 제공자는 받은 바이트만 해석한다. L1–L3 Python 은 `open`, `getattr`, `__import__`, `exec`, `eval` 을 부르지 않고 `__builtins__` 를 쓰지 않는다.
- L4: 제한 없음.

ADR-0001 의 경계는 이 그림 안에 들어간다. 보드는 L4 드라이버의 플러그인이고(`boards/<이름>/`, 훅 H1–H4), 코어(L2)는 보드 이름도 기능 이름도 모른다. 이 규칙은 그대로 두고 그 위에 include 방향 검사를 더한다.

**디스패치.** 가상 함수와 객체 계층을 새로 쓰지 않는다.

- 기능·컴포넌트: ADR-0005 P4 그대로. flash 의 함수 포인터 표이고 RAM 비용은 0 이다.
- 모드(지하철·기차·트램·버스·배·비행기): `uint8_t` 열거와 flash 의 모드 표(색, 마커 모양, 보간 방식). 그리는 코드는 `switch` 하나다.
- 차량 위치: 태그 붙은 공용체. 선로 위(`a`, `b`, `p`, `s`)와 자유 위치(`e`, `n`, 항적, 속도, 고도) 둘 중 하나다.
- 중계 제공자: `{"gtfs-rt": gtfs_rt.parse, …}` 같은 사전 하나. 플러그인은 지금처럼 `source()` 함수다.
- 가상 함수 예외는 지금의 `FlashPort` 하나로 남는다(잠긴 파일).

**검사.** `scripts/arch.py`(표준 라이브러리만)가 층 규칙의 정본이다. 파일 경로 패턴 → 층 표(`LAYERS`)와 층별 허용 목록이 이 파일 하나에 있다. `#include` 와 `import` 를 읽어 규칙을 어기면 파일:줄을 대고 실패한다. `make boundary` 가 부르므로 `make check` 와 CI 가 돌린다. 지금 코드에 적용하면 위 실측대로 위반이 없어야 한다. `lib/core` 에는 `pgmspace.h` 만 있고, 기능 파일 가운데 Arduino 헤더를 쓰는 것은 `feature.cpp` 뿐이다. 첫 커밋(3장 2단계)에서 `relay/relay.py` 는 통째로 L4 로 둔다. 쪼개는 커밋(4단계)부터 L1–L3 규칙이 걸린다. 지역·제공자 이름 검사(ADR-0009 결정 1을 넓힌 것)도 여기 둔다. `lib/`, `features/transit/`, `relay/model.py`, `relay/plan.py`, `relay/contract.py` 에서 제공자·지역·노선 이름(`SEOUL`, `KORAIL`, `KTX`, `ITX`, `LINE 1`, `경부`, `adsb`, `MBTA` …)이 나오면 실패한다. 이름은 `relay/providers/` 와 설정 파일에만 있을 수 있다.

### 2.2 모델(L1)

| 엔티티 | 칸 | 기기 크기 |
|---|---|---|
| `Mode` | subway, rail, tram, bus, ferry, air. GTFS `route_type` 0–4 와 비행 | 1 B |
| `Route` | 모드, 색(어두운·밝은 테마), 라벨 id | 6 B |
| `Stop` | 위치(지도 점 번호 또는 E/N m), 라벨 id | 4 B |
| `Departure` | 노선, 행선(headsign) 라벨, 정류장, 예정 시각(묶음 기준 초), 예측 지연(초), 깃발(실시간·추정·취소) | 8 B |
| `Vehicle` | 노선, 행선, 위치(공용체: 선로 위 `a,b,p,s` / 자유 `e,n,trk,gs,alt`), 관측 시각, 깃발 | 16 B |
| `Area` | 기준점, 모드별 범위(2.3), 노선·정류장·라벨 목록의 버전 `v` | 파일(2.6) |

Python 쪽 `relay/model.py` 는 같은 엔티티를 dataclass 로 둔다. 기기 구조체는 `lib/model/transit.h` 가 정본이다. 선 위의 형식은 `contract/bundle.schema.json` 이 정본이다(2.11).

라벨(노선 이름, 행선, 역 이름)은 문자열로 오가지 않는다. 기기 글꼴은 미리 구운 글리프 144 개라 전 세계 이름을 담을 수 없다. 영역 도구가 이름마다 높이 16 px, 1 bpp, 폭 112 px 이하 비트맵을 그려 영역 팩에 넣는다. 글꼴은 버전과 sha256 을 고정해 받는 OFL 1.1 Noto 다(이 부분은 ADR-0009 의 결정을 그대로 가져온다). 답에는 라벨 id 만 실린다. 팩에 없는 이름(실시간에만 있는 운행, 비행기 호출부호)은 기기 글꼴 글자로 거른 8 B 이하 ASCII 로 싣는다.

### 2.3 모드별 범위: 계약에 넣는다

영역 설정(`contract/area.schema.json`, 3장 3단계)의 `modes` 가 모드마다 아래를 정한다. 중계는 이 범위 밖의 것을 기기에 보내지 않는다.

| | 비행 | 지하철·기차·트램 | 버스·배 |
|---|---|---|---|
| 질의 단위 | 점 + 반경 | 노선(OSM 노선 관계 또는 GTFS `route_id`)을 지도 창으로 자른 구간 | 정류장(걸어갈 거리 안에서 고른 몇 곳) |
| 범위 | 기준점 0.01° 반올림, 반경 ≤ 34 km(지금 지도 범위), 고도 상한(ft), 공중에 있는 것만(지상 `alt_baro: "ground"` 은 버림) | 노선 ≤ 4, 역 ≤ 40, 선로 점 ≤ 250 | 정류장 ≤ 6, 기준점에서 걸어서 800 m(상한 1,500 m, 영역 도구가 막음) |
| 시간 범위 | 지금 위치. 중계는 60 s 넘은 위치를 버린다. 기기는 최대 480 s 추측 항법(`kMaxDrMs`) | 지금 창 안의 차량 + 다음 폴 전에 창에 들어올 예정 차량. 고른 역의 출발은 다음 60 분 | 다음 10–30 분(`horizon_min`, 기본 30) |
| 보기 | 지도. 지나갈 때 화면 차지 | 지도, 고른 역은 안내판도 | 안내판 |

OSM 노선 관계(OpenStreetMap 에서 한 노선의 역과 선로를 순서대로 묶어 둔 기록)는 영역 도구가 읽는다. 기기는 OSM 을 모른다.

### 2.4 요청 방식: 한 번 받고 기기가 센다

차량이 지나갈 때마다 묻지 않는다. 중계는 상류를 영역 단위로, 정해진 주기로 부른다. 기기는 폴 하나로 묶음 하나를 받는다.

- **GTFS 정적.** GTFS 는 교통 기관이 노선·정류장·시간표를 공개하는 표준 형식이다(CSV 파일 여럿을 묶은 zip). 중계가 하루 한 번 조건부 GET(`If-None-Match`/`If-Modified-Since`)으로 받는다. 받은 zip 에서 영역 설정의 정류장·노선에 해당하는 `stop_times` 만 스트리밍으로 골라 색인을 만든다.
- **GTFS-realtime.** 차량 위치와 도착 예측을 실시간으로 주는 피드다. 피드 전체를 한 번 받는다. 보정으로만 쓴다. 예정 시각에 지연을 더하고, 위치가 있으면 선로에 투영한다. 차량·정류장·기기 수와 상관없이 피드마다 주기당 한 번이다.
- **idle.** 마지막 기기 폴에서 10 분이 지나면 실시간 상류를 부르지 않는다. 기기의 밤 시간에는 기기가 묻지 않으므로 상류도 멈춘다.
- **묶음.** 출발은 묶음 시각 기준 예정 초와 지연으로, 차량은 관측 시각과 선로 위 위치(또는 자유 위치·항적·속도)로 온다. 기기는 출발을 스스로 세고(`남은 초 = 예정 + 지연 − (지금 − 받은 시각) − age`), 차량을 선로 위로 움직인다. 지금 열차(`railPos`)와 비행(`FlightPlan`)이 하는 일을 모드 하나로 묶는다.
- **다음 폴.** 중계가 `next` 로 알린다. `next = min(출처의 다음 갱신, 묶음 구성이 바뀌는 가장 이른 예정 사건(출발이 안내판 시간 범위를 벗어남, 예정 차량이 창에 들어옴))` 이다. 기기는 10–300 s 로 자르고, 없으면 120 s 다. 10 s 는 지금 비행 하한(`FlightPoll::kNextMinS`), 300 s 는 기기가 데이터 나이를 경고하는 5 분이다.

시간당 호출 수(한 영역, 기기 수와 무관):

| 출처 | 주기 | 시간당 |
|---|---|---|
| GTFS 정적 | 하루 1 회 조건부 | 0.04 |
| GTFS-rt TripUpdates | 60 s, 기기가 10 분 안에 물었을 때만 | ≤ 60 |
| GTFS-rt VehiclePositions | 30 s, 지도 보기가 켜져 있을 때만 | ≤ 120 |
| 서울 `realtimePosition`(예시 어댑터) | 노선마다 100 s, 하루 900, 01–05 시 쉼 | ≤ 36 |
| 코레일(예시 어댑터) | 하루 약 7–8 회(`rail.js:99-242`) | < 1 |
| 한국 버스 위치(`kr-bus`, 고른 노선 N 개) | 노선마다 `every` 초(기본 60), 안내판이 10 분 안에 물었을 때만. 키의 하루 한도 `per_day` 를 넘지 않게 코어가 늘린다: `every = max(60, ⌈N × 활동 시간 × 3600 ÷ per_day⌉)` | ≤ 60 × N. 예: 한도를 1,000 회/일로 두고 N = 3, 20 시간이면 216 s, 시간당 50 |
| 한국 버스 정류장 도착(`kr-bus-stop`, 정류장 N 개) | 정류장마다 `every` 초, 안내판이 10 분 안에 물었을 때만. 같은 식으로 `per_day` 를 지킨다. 정류장마다 간격을 달리하려면 소스를 나눈다(소스의 `stops`) | ≤ 60 × N |
| adsb.lol·adsb.fi | 0.01° 칸마다 캐시, 모든 칸 합쳐 `UPSTREAM_PER_HOUR` | ≤ 60(기본) |
| 집 수신기(readsb·dump1090 파일) | 로컬 파일 | 상류 0 |
| hexdb.io | 새 호출부호마다, 캐시(`relay.py` `routes`) | 새 비행기 수 |

기기 → 중계(기기 한 대):

| 보기 | 보통 `next` | 시간당 |
|---|---|---|
| 지도(열차, GTFS-rt) | 30–120 s | 30–120 |
| 지도(비행, 집 수신기) | 15 s(개인 설정, 지금 값) | 240 |
| 안내판 | 60–120 s | 30–60 |
| 보이지 않음·밤·백라이트 0 | 폴 없음(`poll_sched.h` R1–R3) | 0 |

### 2.5 포트와 어댑터

포트는 넷이다. 계약은 코드가 아니라 형식과 골든 쌍이다(2.11).

| 포트 | 정의하는 쪽 | 입력 → 출력 | 정본 |
|---|---|---|---|
| 묶음 포트(기기 ← 중계) | 기기 | `GET /t?v=&view=map\|board&k=` → 묶음 | `contract/bundle.schema.json`, `contract/fixtures/bundle/` |
| 제공자 포트(중계 코어 ← 어댑터) | 중계 코어 | 상류 바이트 → 관측·출발·차량 목록(`relay/model.py`) | `relay/model.py`, `contract/fixtures/providers/` |
| 노선·지도 출처 포트(영역 도구 ← 어댑터) | 영역 도구 | OSM pbf·GTFS 정적 → 노선·정류장·선로·바탕 지도 | `contract/area.schema.json` |
| 영역 팩 포트(기기 ← 영역 도구) | 기기 | 영역 설정 → `area.pack` | 기기 리더 헤더 `features/transit/pack.h`, `contract/fixtures/pack/` |

어댑터:

| 어댑터 | 포트 | 도는 곳 | 키 | 공개/개인 |
|---|---|---|---|---|
| `gtfs`(정적) | 제공자(시간표), 노선 출처 | 중계, 영역 도구 | 피드마다 | 공개, 전 세계 기본 |
| `gtfs-rt` | 제공자(TripUpdates, VehiclePositions) | 중계 | 피드마다 | 공개, 전 세계 기본. protobuf 는 표준 라이브러리로 해석(varint·길이·fixed32) |
| `seoul` | 제공자(열차 실시간) | 중계 | `SEOUL_SUBWAY_KEY` | 공개, 예시 |
| `korail` | 제공자(열차 추정) | 중계 | `DATA_GO_KR_KEY` | 공개, 예시 |
| `kr-bus` | 제공자(버스 위치 → 도착). 서울 TOPIS `getBusPosByRtid`, 경기 버스 위치 API 처럼 노선 하나의 차량 위치를 묻는 API | 중계 | 지역 API 키 | 공개, 선택 |
| `kr-bus-stop` | 제공자(정류장 도착). 서울 TOPIS `getStationByUid` 처럼 정류장 하나의 모든 노선 도착을 묻는 API. 영역이 이름 붙인 노선만 안내판에 싣는다 | 중계 | 지역 API 키 | 공개, 선택. 정류장을 보낸다(아래 표) |
| `readsb` | 제공자(비행). adsb.lol·adsb.fi 는 URL 만 다르다 | 중계 | 선택(`x-api-key`) | 공개 |
| `readsb-file` | 제공자(비행). dump1090·readsb 의 `aircraft.json` 을 읽는다 | 중계 | 없음 | 공개. 파일 경로·수신 반경은 영역 설정(개인) |
| `hexdb` | 비행 노선 보강 | 중계 | 없음 | 공개 |
| `osm` | 노선 출처, 바탕 지도 | 영역 도구 | 없음 | 공개. Geofabrik pbf 를 로컬에서 읽는다 |
| 플러그인 | 제공자 | 중계 | 사용자 코드 | `source()` 가 모델 목록을 돌려준다 |

kit 의 중계 호스트는 `relay.py` 하나다. kit 밖 호스트(소유자의 Worker 등)가 기기에 답하려면 같은 골든 쌍을 통과해야 한다. kit 는 그 호스트를 담지도 시험하지도 않는다.

### 2.6 보기와 예산

`features/flight` 와 `features/rail` 은 기능 하나 `features/transit` 으로 바뀐다. 이 기능의 컴포넌트는 둘이다. 화면 파일에서 `{"t":"transit-map"}` 와 `{"t":"board"}` 로 쓴다.

- **지도 보기.** 바탕 지도, 노선, 정류장 이름, 움직이는 차량. 줌 둘을 둔다. 가까이(25 m/px, 열차)와 넓게(150 m/px, 비행)다.
- **안내판 보기.** 고른 정류장마다 노선 라벨, 행선, 남은 분. 1 초마다 센다.
- **화면 차지.** 비행기가 지나갈 때 지도 보기가 화면을 차지하는 동작은 그대로 남는다. `FlightPlan` 의 판정(접근선, 고도, 진입·이탈 거리)은 `lib/transit/` 의 비행 유스 케이스가 된다. 다른 모드의 차지 규칙은 만들지 않는다.

| 예산 | 한도 | 설계값 |
|---|---|---|
| 정적 RAM | 지금 합계 48,680 B 를 넘지 않는다 | 배경에서 도는 비행 차지 상태만 정적(지금 `g_fp` 408 B와 폴 상태). 나머지는 상태 블록. `features/flight`·`features/rail` 의 정적 641 B 가 빠지고 `features/transit` 의 정적이 들어온다. 이 값이 641 B 이하인지 `make boards` 로 확인한다 |
| 상태 블록(힙, 보일 때만) | `kGenStateMax` 3,424 B | 지도: 선로 점 250 × 6 B(x, y, 누적) 1,500 + 정류장 40 × 5 B 200 + 차량 24 × 16 B 384 + 노선 16 × 6 B 96 + 머리 약 64 ≈ 2,250 B. 안내판: 출발 24 × 8 B 192 + 정류장 6 × 4 B 24 + 노선 96 + 머리 ≈ 380 B |
| 답 본문 | 2,048 B | 지도: 머리 약 60 + 선로 위 차량 24행 × 약 28 B 672 + 비행기 8행 × 약 40 B 320 ≈ 1,050 B. 안내판: 머리 60 + 출발 24행 × 약 22 B 528 ≈ 590 B. 중계가 상한을 넘기 전에 먼 것부터 자르고, 계약 시험이 본문 ≤ 2,048 B 를 본다 |
| 답 해석 | 토큰 풀 224 | jsmn 을 쓰지 않고 손 파서로 행을 바로 상태 블록에 쓴다(`railParse` 방식). 24행 × 7칸만으로 토큰 168 개라 풀에 맞추기 빠듯하다 |
| 영역 팩(LittleFS) | FS 약 2 MB(Ultra 0x200000–0x3F8000) | 머리 + 바탕 지도 둘 51,200 B + 선로·정류장 약 2 KB + 라벨 64 × 224 B 이하 14,336 B ≈ 68 KB 이하 |
| 이미지 | 1,000,000 B(첫 설치 이미지에는 들어가지 않는다) | 지금 비행 오브젝트 text 25,250 B 와 열차 코드를 합친 것보다 작아야 한다. 커밋에서 잰다 |

### 2.7 펌웨어·스튜디오·중계의 경계와 디렉터리

kit 는 넷을 품는다. 기기 펌웨어, PC 의 스튜디오(화면 편집기, 어댑터·영역 편집기, 지도 도구, VS Code 확장), 중계, 그리고 공유 계약이다. 무엇이 어디서 도는지는 디렉터리로 정한다.

```
boards/<이름>/        기기  L4  보드 훅(ADR-0001)
lib/model/            기기  L1  새로: transit.h, geo.h
lib/core/             기기  L2  그대로(boot.lock 파일 포함, 옮기지 않는다)
lib/transit/          기기  L2  새로: 보기 모델, 보간, 카운트다운, 비행 차지 판정
features/<이름>/      기기  L2 + feature.cpp 만 L3
features/transit/     기기  새로: 컴포넌트 transit-map·board, pack.h, feature.cpp
src/                  기기  L4(feature_api.h·board_api.h 는 L3 가 쓰는 계약)
relay/                중계  relay.py(L4), model.py(L1), plan.py(L2), contract.py·providers/(L3),
                            adapters/*.json(차트 설정, 지금 그대로), areas/example.json
contract/             공유  bundle.schema.json, area.schema.json, fixtures/(골든 쌍, 팩)
studio/               PC    지금 웹 스튜디오 그대로 + area.py(영역 도구) + serve.py(지금 tools/studio.py)
vscode/               PC    VS Code 확장. 영역 편집은 studio/area.py 를 부른다
tools/                PC    빌드 때만 도는 스크립트(features.py, secrets.py, gen_*, make_manifest.py, tokens.py …)
scripts/              PC·CI 검사·운영(gate.sh, boundary.sh, arch.py, lan-update.sh, public_check.sh, personal_diff.sh)
test/                 PC    기기 native 시험
docs/                 —     2.12 의 트리
```

옮기는 것은 셋뿐이다. `features/flight/relay/flight-worker/` 는 kit 에서 나간다(개인 저장소로). `tools/flight_map.py`·`tools/rail_map.py` 는 `studio/area.py` 로 합쳐진다. `tools/studio.py` 는 `studio/serve.py` 가 된다. 기기 디렉터리(`lib/core`, `src`)는 옮기지 않는다. `boot.lock` 이 경로를 고정하고 있어서, 옮기려면 relock 과 ADR 과 실기 복구 재검증이 필요하다. 층은 디렉터리 이동이 아니라 `scripts/arch.py` 의 표로 매긴다.

### 2.8 공개 kit 와 개인 저장소

**모델.** 개인판은 kit 를 upstream 원격으로 따라가는 비공개 저장소다. GitHub 에서 공개 저장소의 포크는 비공개로 만들 수 없다. 그래서 포크 버튼을 쓰지 않는다. kit 를 clone 하고 `git remote add upstream <kit>` 를 한 뒤 비공개 원격으로 push 한다. 개인 커밋은 그 위에 쌓인다. kit 를 올릴 때는 `git fetch upstream && git rebase upstream/main` 이다.

- 개인 커밋은 `personal/` 아래만 더한다. kit 파일을 고치지 않으므로 rebase 가 충돌하지 않는다. `scripts/personal_diff.sh`(kit 에 둔다, 누구나 쓴다)가 `git diff upstream/main -- . ':!personal'` 이 비었는지 본다. 개인 저장소의 pre-push 훅이 이것을 돌린다.
- kit 의 `platformio.ini` 에 `extra_configs = personal/*.ini` 를 둔다. 맞는 파일이 없으면 아무것도 읽지 않는다. 읽히면 같은 env 의 같은 옵션은 `personal/` 쪽이 이긴다. 둘 다 PlatformIO 로 확인했다(임시 프로젝트에서 `pio project config`).
- kit 의 공개 검사 `scripts/public_check.sh` 는 `personal/` 가 추적되면 실패한다.

**가르는 규칙.** 남이 그대로 쓸 수 있으면 공개(kit)다. 소유자가 사는 곳이나 기기를 드러내거나 소유자의 키가 있어야 돌면 개인이다.

| 지금(개인 저장소) | 어디로 | 근거 |
|---|---|---|
| `kit/` 서브모듈 | 없어진다. 저장소 자체가 kit 이력 + 개인 커밋이 된다 | upstream 모델 |
| 루트 `platformio.ini` | `personal/platformio.ini`(env 의 `custom_features`) | 기기 구성 |
| `personal/features/tomabaem/`, `personal/assets/tomato/` | 그대로 `personal/` | 소유자 캐릭터 |
| `personal/relay/plugins/dump1090.py` | 일반 부분은 kit `relay/providers/readsb_file.py`. 파일 경로·수신 반경·집 좌표는 개인 영역 설정 `personal/areas/home.json` | 남이 쓸 수 있는 해석 / 집을 드러내는 값 |
| `personal/relay/adapters/flight.json` | `personal/areas/home.json` 의 `air` 모드 | 집 |
| `personal/relay/deploy.sh` | kit `relay/deploy.sh` 에 호스트 인자로. 호스트 이름은 개인 저장소 README 에만 | 기기·호스트 |
| Cloudflare Worker(kit `features/flight/relay/flight-worker/` 소스, 개인 `relay/wrangler.toml`·`relay/README.md`) | 개인 `personal/worker/`. kit 는 담지도 시험하지도 않는다. 개인 저장소의 시험이 kit `contract/fixtures/` 골든 쌍을 통과해야 한다. 중계 컴퓨터가 없는 다른 집의 기기가 이것을 부른다(5장) | 소유자 계정·키, 다른 집 위치 |
| `relay/set-adsblol-key.sh`, `relay/set-rail-keys.sh` | `personal/keys/`. 키는 macOS 키체인에만 두고, 스크립트가 키체인에서 꺼내 중계 호스트의 `secrets.env`(600, systemd `LoadCredential`)와 빌드 환경변수로 넘긴다. 저장소와 작업 트리에는 키 파일이 없다 | 키 |
| `archive/` | `personal/archive/` | 순정 이미지(재배포 권리 없음), 기기 측정 |
| `secrets.env`, `location.env` | 추적 안 함(kit `.gitignore` 그대로). 빌드는 환경변수가 파일보다 이긴다(README 「Configuration files」) | 키·집 |
| 영역 팩 `area.pack`, 영역 설정 | `personal/areas/` 의 설정만 추적(비공개 저장소). 팩은 생성물이라 추적하지 않는다. kit 의 영역 도구는 kit 쪽 추적 경로에 쓰기를 거부한다(지금 `refuse_tracked`) | 집 |

### 2.9 보안과 프라이버시

**집 밖으로 나가는 것.**

| 상류 | 보내는 것 | 정밀도 |
|---|---|---|
| adsb.lol, adsb.fi | 영역 기준점과 반경 | 0.01°(약 1.1 km). 집 수신기 반경 안이면 아무것도 보내지 않는다 |
| hexdb.io | 호출부호 | 위치 없음 |
| GTFS 정적·실시간 피드 | 피드 URL 만 | 위치 없음. 거르기는 중계 안에서 한다 |
| 서울 `realtimePosition` | 노선 이름 | 위치 없음 |
| 코레일 | 주요 역 이름 8 곳(설정) | 사는 곳을 좁히지 않는다 |
| 한국 버스 위치 API(`kr-bus`) | 고른 노선 id | 노선은 많은 사람이 같이 쓰므로 사는 곳을 좁히지 않는다. 고른 정류장은 보내지 않는다 |
| 정류장 단위로 묻는 API(`kr-bus-stop`) | 고른 정류장 | 동네가 드러난다. 소유자가 고를 때만 쓴다(kit 의 기본값·예시에는 없다). 영역 도구가 알린다. 플러그인이 쓰면 설정에 `"reveals": "stop"` 을 적는다 |
| Geofabrik | 나라 단위 pbf 다운로드 | 위치 없음(지도는 로컬에서 만든다) |
| Open-Meteo | 날씨 위치 | 지금은 소수 여섯째 자리(기기가 직접). 0.01°로 반올림한다 |

**토큰.** 기기 → 중계의 `RELAY_TOKEN` 은 평문 쿼리다. 같은 LAN 안에서만 오가는 문턱이고, 상류 한도를 남이 쓰지 못하게 막는다. 기기 토큰은 상류로 넘기지 않는다(지금 `/rail` 의 토큰 바꿔 넘기기는 사라진다). 상류 키는 중계 호스트의 `secrets.env`(600)에만 있다. 원본은 키체인이다(2.8).

**LAN 만.** 중계는 사설망·루프백에만 답한다(`lan_client`, 그대로). 터널은 kit 에서 뺀다. `relay/cloudflared.yml.example` 과 `docs/relay.ko.md` 「멀리 있는 기기가 있을 때만」·「위험」 의 터널 절을 지운다. 격리 서비스(`smalltv-relay.hardened.service`)는 남긴다. 터널 없이도 쓸 만하다.

**한도.** 어댑터별 기기 요청/분(`limit`, 기본 60, 넘으면 429), 상류별 시간당(`UPSTREAM_PER_HOUR`), 출처별 `every`·`per_day`·`quiet`(ADR-0009 의 설정 값을 그대로 가져온다), idle 10 분 정지.

**보관과 로그.** 중계는 캐시를 메모리에만 둔다. 디스크에는 GTFS 정적 zip 과 색인(공개 자료)과 영역 설정(600)만 있다. 요청 기록은 남기지 않는다. 로그 줄은 방법·경로·상태뿐이고 쿼리, 위치, 토큰은 없다(지금 `log_message`). 이것을 시험으로 막는다.

**펌웨어 업데이트.** 집 LAN 의 업데이트는 인증하지 않는다. 기기는 무결성만 확인한다: 52 B 매니페스트의 SHA-256·길이·seq·보드와 받은 바이트가 맞는지 본다. 끊기거나 깨진 업로드를 막는 것이고 공격자를 막는 것이 아니다. 같은 LAN 의 누구나 기기를 플래시할 수 있고 순정 펌웨어도 그렇다. 기기는 믿을 수 있는 네트워크에 둔다. 서명(HMAC)은 넣지 않기로 했다(2026-12-08). 미리 빌드한 펌웨어를 릴리스로 배포하게 되면, 배포본 확인은 기기가 아니라 브라우저가 한다: `/update` 페이지가 CDN 라이브러리(SRI 해시 고정)로 고른 파일의 SHA-256 을 릴리스 `SHA256SUMS` 와 대조해 다르면 경고만 한다. 기기 페이지는 http 라 WebCrypto(`crypto.subtle`)를 쓸 수 없다.

- 복구 모드 업로드(`src/boot/`, 잠김)는 바꾸지 않는다. 복구 AP 비밀번호와 물리 접근이 문턱이다.

**점검표에 더하는 검사**(`scripts/public_check.sh`, CI). `docs/release-checklist.ko.md` 는 이 스크립트를 가리키고 명령을 다시 적지 않는다.

- `personal/`, `*.pack`, `contract/` 밖의 영역 설정, `wrangler`·`cloudflared` 파일이 추적되면 실패
- 집 좌표 grep. 지금 점검표 「집 좌표」 의 규칙을 스크립트로 옮긴다. 예외 목록도 스크립트 안에 둔다
- 시험 고정 응답은 지어낸 것이어야 한다. 예외는 이미 허락한 서울시·코레일 공개 API 녹화본뿐이다(지금 `flight-worker/fixtures/`, 점검표 3절). 그 밖의 녹화본 파일이 있으면 실패
- `relay/test_relay.py`: 로그에 위도·경도·토큰이 없다, 사설망 밖 클라이언트에는 답이 없다
- `test/test_upload_session`(또는 새 시험): 해시나 길이가 틀리면 쓰지 않는다
- `scripts/arch.py`: 기기 코드와 중계 코어에 지역·제공자 이름이 없다

### 2.10 다이어그램

다이어그램은 `docs/architecture.md` 한 곳에 Mermaid 로 둔다(GitHub 이 그린다). ADR, README, 다른 문서는 링크만 한다.

- 코드 구조를 보여 주는 그림(층 지도, 모듈 의존 그래프)은 `scripts/arch.py` 가 만든다. 2.1 의 include·import 규칙과 같은 표·같은 해석을 쓴다. `make archdoc` 이 `docs/architecture.md` 의 `<!-- generated:layers -->`·`<!-- generated:deps -->` 블록을 다시 쓴다. `make boundary` 안의 `scripts/arch.py --check` 는 커밋된 블록이 코드와 다르면 실패한다.
- 손으로 쓰는 그림은 코드가 보여 줄 수 없는 흐름 둘뿐이다. 데이터 흐름과 저장소 모델이다. `<!-- hand:… -->` 블록에 두고 생성기는 건드리지 않는다.
- 그림은 [구조](../reference/architecture.ko.md) 에 있다. 층 지도와 모듈 의존은 생성 블록, 데이터 흐름과 공개 kit·개인 저장소 모델은 손 블록이다.

### 2.11 사실마다 한 곳

| 사실 | 정본 | 어긋나면 잡는 검사 |
|---|---|---|
| 기기 ↔ 중계 묶음 형식과 상한 | `contract/bundle.schema.json`. 기기 상수는 빌드 스크립트 `tools/contract.py` 가 이 스키마에서 `contract_limits.h` 를 만든다. 손으로 옮겨 적지 않는다 | `relay/test_relay.py`(출력이 스키마·골든과 같음), `test/test_transit`(같은 골든을 해석) |
| 영역 설정 | `contract/area.schema.json` | 영역 도구·중계 시험이 스키마로 검증 |
| 영역 팩 형식 | `features/transit/pack.h` 의 주석과 상수 | `contract/fixtures/pack/` 골든을 `tools`·`test` 양쪽이 바이트까지 비교 |
| 기기 HTTP API | `docs/api.yaml`(지금 그대로) | — |
| 화면 파일 | `docs/screen.schema.json`(`tools/features.py schema` 생성물) | `make schemacheck`(지금 그대로) |
| 층 규칙, 디렉터리 → 층 | `scripts/arch.py` `LAYERS` | `make boundary` |
| 층·의존 그림 | `docs/architecture.md` 생성 블록 | `scripts/arch.py --check` |
| 데이터 흐름·저장소 모델 그림 | `docs/architecture.md` 손 블록 | 사람(다른 문서에 사본이 없음을 `doc_links.py` 가 `mermaid` 블록으로 확인) |
| 정적 RAM·이미지·IRAM | `scripts/gate.sh pre` 출력. `docs/budgets.ko.md` 의 「지금」 칸은 `make budgets` 가 그 출력으로 다시 쓴다 | CI 가 `make boards` 뒤 `make budgets --check` |
| 공개/개인 구분 | 이 ADR 2.8 규칙, `scripts/public_check.sh`, `scripts/personal_diff.sh` | 두 스크립트 |
| 저장소 배치(README 「Repository layout」 표) | `docs/architecture.md` 생성 층 지도. README 는 링크만 한다 | `scripts/arch.py --check` |
| ADR 목록 | `docs/adr/` 디렉터리. README 는 디렉터리를 링크하고 목록을 두지 않는다 | — |
| 지역 예시(서울 37역) | `relay/areas/example-seoul.json`(관계 8692707, `서울역`–`천안`)과 그 시험 기대값 | `make maptest` |

이 ADR 의 수치와 형식 서술은 결정의 근거다. 구현된 뒤 바뀌는 값은 위 정본에서 읽는다. 이 ADR 은 고치지 않는다. ADR-0009 는 상태 줄과 대체 포인터만 고친다.

### 2.12 문서 구조

문서는 지금 상태를 독자가 할 일 기준으로 보여 준다. 프로젝트의 경위나 작성자의 작업 과정은 쓰지 않는다. 틀은 Diátaxis(<https://diataxis.fr>)의 네 갈래(튜토리얼, 하우투, 참고, 설명)다. 맨 위는 독자가 하려는 일이고, 한 단계씩 내려간다.

| 갈래 | 경로 | 내용 | 지금 문서에서 |
|---|---|---|---|
| 1 시작하기(튜토리얼) | `docs/start/` | 필요한 것, 빌드, 순정에서 첫 설치, `SmallTV-Setup` 으로 Wi-Fi 붙이기, 첫 화면 | README 「Requirements」·「Configuration files」·「Build」·「First install」, `install.md` 「Before you flash anything」·「First install from stock firmware」 |
| 2 쓰기(하우투) | `docs/use/` | 페이스와 보기, 설정 페이지, 정류장·노선·비행 범위 고르기, LAN 업데이트, 복구, 중계 켜기 | `install.md` 「Settings page」·「Update over the LAN」·「Entering recovery mode」·「Returning to the stock firmware」·「Face rotation」 등, `relay.ko.md` 의 설치·운영 부분 |
| 3 만들기(하우투) | `docs/make/` | 스튜디오로 화면 만들기, 어댑터·영역·지도, 새 어댑터 쓰기, 새 기능, 보드 포팅, 개인판(upstream 모델) | README 「Studio」·「Making your own faces and features」, `relay.ko.md` 「어댑터 파일」, `porting.ko.md`, `personal-build.md`(서브모듈 → upstream 으로 다시 씀), `face-budget.ko.md` 「만들기 전에」 |
| 4 참고 | `docs/reference/` | 기기 HTTP API `api.yaml`, 중계 계약 `contract/`, 화면 스키마, 예산(명령), 구조 그림 `architecture.md`, 용어집, 파일 형식, 디자인 토큰, 하드웨어, 메모리 맵, 공개 점검표 | `api.yaml`, `screen.schema.json`, `budgets.ko.md`, `memory-map.ko.md`, `face-budget.ko.md`(식), `asset-format.md`, `design-tokens.ko.md`, `hardware.md`, `glossary.ko.md`, `release-checklist.ko.md` |
| 5 설명 | `docs/explain/` | 왜 이렇게 됐나: ADR, 보안·프라이버시 모델 | `adr/`, 새 `security.ko.md`(2.9 를 지금 상태로) |

- README 는 짧은 입구다. 무엇인지, 그림, 시작하기 경로, 트리로 가는 링크가 전부다. 기능 표, 설정 파일 설명, 저장소 배치 표, ADR 목록은 트리로 옮기고 README 에는 링크만 남는다. `README.ko.md` 도 같은 모양이다.
- `docs/diagrams/code-structure.html`·`core-layers.html` 은 손으로 그린 코드 구조다. 생성되는 `docs/architecture.md` 로 대신하고 지운다.
- `scripts/doc_links.py` 를 넓힌다. 경위 표현 검사를 `docs/**/*.md` 전부에 건다(ADR 과 점검표는 지금처럼 뺀다). README 에서 링크로 닿지 않는 문서가 있으면 실패한다. `mermaid` 블록이 `docs/architecture.md` 밖에 있으면 실패한다.

## 3. 순서

커밋마다 그 커밋이 건드린 시험이 초록이어야 한다. 고정 응답은 저장소 안에서 지어낸다. 좌표는 점검표 「집 좌표」 규칙의 지어낸 값만 쓴다. 제3자 녹화본은 이미 허락한 서울시·코레일 답만 쓴다.

1. **지도 포트**(완료, `fdfca30`). `flight_map.base_map` 이 크기·축척·선을 인자로 받는다. `make maptest` 는 두 지도의 행을 바이트까지 본다. 그대로 둔다.
2. **층 검사와 그림.** `scripts/arch.py`(`LAYERS`, include·import 규칙, 지역 이름 검사, `--check`), `docs/architecture.md`(생성 블록 둘, 이 ADR 2.10 의 손 그림 둘을 옮김), `make archdoc`, `make boundary` 에 연결. 이 ADR 2.10 의 그림은 링크로 바뀐다. 시험: `scripts/arch.py --selftest`. 임시 트리에서 L2 파일이 `<Arduino.h>` 를 include 하거나 L1 Python 이 `urllib` 을 import 하면 실패하는지 본다. 지금 코드는 위반 0 이어야 한다.
3. **모델과 계약.** `lib/model/transit.h`·`geo.h`, `relay/model.py`, `contract/bundle.schema.json`·`area.schema.json`, `tools/contract.py`(`contract_limits.h` 생성), 지어낸 골든 묶음 몇 개. 시험: `test/test_model`(native), `relay/test_model.py`.
4. **중계 쪼개기.** `relay.py` 를 `model`·`plan`·`contract`·`providers/` 와 진입점으로 나눈다. 격리 서비스는 `python3 -I` 로 띄운다(`relay/smalltv-relay.hardened.service:16`). 그래서 진입점이 자기 디렉터리를 `sys.path` 에 넣는다. 지금 `tools/rail_map.py:19` 가 같은 방식이다. 비행 URL 둘(`relay.py:401-404`)은 `readsb` 제공자 설정으로 옮긴다. `readsb-file` 제공자를 더한다(지어낸 `aircraft.json`). 기존 `relay/test_relay.py` 는 바꾸지 않고 통과해야 한다. `arch.py` 가 relay 의 L1–L3 규칙을 켠다.
5. **GTFS·GTFS-rt 와 묶음 엔드포인트.** `providers/gtfs.py`(조건부 GET, 스트리밍 색인), `providers/gtfs_rt.py`(표준 라이브러리 protobuf), `plan.py`(모드별 범위, 시간표 + 보정, `next`, idle), `GET /t`. 계약 시험: 지어낸 GTFS(시험이 CSV 를 zip 으로 묶음)와 지어낸 protobuf(시험 안의 작은 인코더) → 골든 묶음. 제공자 계약 시험은 모든 제공자 유형에 같은 불변식을 돌린다. 범위 밖 없음, 행 수 상한, 가까운 순, 라벨이 기기 글자, 본문 ≤ 2,048 B, 시간당 호출 수(가짜 시계).
6. **서울·코레일·`kr-bus` 제공자.** `kr-bus` 는 지어낸 노선 위치 답 → 고른 정류장 도착(7장). `rail.js` 의 해석·추정·예산을 Python 으로 옮긴다. 녹화본은 `contract/fixtures/providers/seoul/`·`korail/` 로 옮긴다. `rail.test.mjs` 의 해석·밤·갈래·지제·자르기 시험은 골든 쌍으로, 예산 시험은 가짜 시계 시험으로 옮긴다. `/rail` 넘기기(`relay.py:493-521`)는 지운다.
7. **영역 도구.** `studio/area.py` 가 `tools/flight_map.py`·`tools/rail_map.py` 를 합친다. OSM 노선 관계·GTFS 정적 고르기, `--near`, 걸어갈 거리 안 정류장, 라벨 비트맵(Noto, 버전·sha256 고정), 출력 `area.json`(중계용)과 `area.pack`(기기용), 추적 경로 쓰기 거부. 서울 예시는 `relay/areas/example-seoul.json` 이다. 관계 8692707 을 `서울역`–`천안` 으로 잘라 지금 37역과 같아야 한다. `tools/studio.py` → `studio/serve.py`. 시험: `make maptest` 에 지어낸 `.osm` XML·GTFS 로 노선 불변식(역 1–40, 누적 m 순증가, 역이 선로 50 m 안, `v` ≠ 0, 라벨 폭 ≤ 112)과 팩 골든을 더한다.
8. **기기 transit.** `lib/transit/`(보기 모델, 보간, 카운트다운, `FlightPlan` 을 옮긴 비행 차지), `features/transit/`(컴포넌트 둘, `pack.h`, 손 파서, `/api/area-pack` 업로드). 시험: `test/test_transit` 가 골든 묶음과 골든 팩을 읽는다. 비행 재생 시험(`test_flight_plan`)은 그대로 통과해야 한다. `make boards` 로 정적 RAM ≤ 48,680 B 를 확인하고 이미지 크기를 잰다.
9. **옛 기능 빼기.** `features/flight`, `features/rail`, `/near`, `features/flight/relay/flight-worker/`(개인 저장소로), `make workertest`, CI 의 해당 줄. 확인: `git grep -n "flight-worker\|workertest\|wrangler\|/near\|/rail"` 이 ADR 말고는 비어야 한다.
10. **보안.** LAN 업데이트는 인증하지 않고 매니페스트 SHA-256 만 본다(서명 없음), 날씨 0.01°, 터널 예시·절 삭제, `scripts/public_check.sh`, `scripts/personal_diff.sh`, `platformio.ini` `extra_configs = personal/*.ini`, 로그 시험. `make lanuptest` 가 해시 틀림을 본다.
11. **문서 트리.** 2.12 대로 옮기고 합친다. README 를 입구로 줄인다. `docs/diagrams/*.html` 을 지운다. `doc_links.py` 를 넓힌다. `make budgets` 를 더한다. README·README.ko 의 ADR 목록은 디렉터리 링크로 바뀐다.
12. **개인 저장소 이전**(개인 저장소에서, kit 커밋 아님). 5장.

## 4. 남기는 것

ADR-0009 와 이 브랜치에서 그대로 가져오는 것:

- 1단계 `base_map` 과 `make maptest`(`fdfca30`)
- 라벨을 영역 파일 안 비트맵으로(OFL Noto, 폭 112 px, 두부 대신 멈춤), 형식 번호를 계산에 넣은 버전 `v`, 버전이 다르면 409 → `MAP VER`
- kit 의 중계 호스트는 `relay.py` 하나. Worker 는 kit 밖에서 골든을 맞춘다
- 출처별 호출 예산 설정(`every`, `per_day`, `quiet`, `tz`)과 서울 `aliases`·`leave_down`·`merge_up`
- 서울–천안 37역 표, 지제 별칭, `kRailStMax` 40. 37역은 예시의 시험 기대값이 되고, 40 은 기기 계약의 정류장 상한이 된다
- 비행의 판정 상수(`flight_plan.h`)와 재생 시험

버리는 것: ADR-0009 의 열차 전용 `/rail` 형식, `rail.map` v3, `line.json`, 비행 `/near` 유지. 모두 묶음 하나와 영역 팩 하나로 바뀐다.

## 5. 끝났을 때 개인 저장소와 기기

- 개인 저장소: kit 를 clone 하고 `upstream` 을 단다. `personal/` 에 다음을 둔다. `platformio.ini`(Ultra·SD Pro env 에 `transit`, `personal/features/tomabaem`), `features/tomabaem/`, `assets/tomato/`, `areas/home.json`(집 기준점, 고른 정류장·노선, 비행 반경·고도, 수신기 파일 경로와 반경), `keys/`(키체인 → 중계·빌드), `worker/`(선택, kit 골든 통과), `archive/`, `README.md`. 옛 서브모듈 저장소는 태그를 달아 둔다.
- 중계 호스트: kit `relay/deploy.sh <호스트>` 로 새 중계를 올린다. `areas/home.json` 을 600 으로 둔다. `secrets.env`(`RELAY_TOKEN`, `ADSBLOL_KEY`, `SEOUL_SUBWAY_KEY`, `DATA_GO_KR_KEY`)는 키체인에서 만든다. 수신기는 `readsb-file` 제공자가 읽는다.
- 기기 셋 모두: `transit` 빌드를 LAN 업데이트로 올린다. 화면 파일의 `flight`·`rail` 항목은 `transit-map`·`board` 로 바꾼다. 순정에서의 첫 설치 이미지는 영향이 없다.
- 집 Ultra(`geekmagic_ultra`)와 집 SD Pro(`juzipi_sdpro`): 중계 주소는 집 중계 컴퓨터의 LAN 주소다. `area.pack` 은 `personal/areas/home.json` 으로 만들어 두 기기에 같은 것을 올린다(`studio/area.py --upload`). 집 근처 비행은 수신기만 쓴다.
- 다른 집 SD Pro(`juzipi_sdpro`): 중계는 소유자의 Worker(`personal/worker/`)다. 필요한 것은 다음과 같다.
  - Worker 가 `GET /t` 를 kit 골든 쌍대로 답한다. 그 집의 영역 설정 `personal/areas/other.json` 은 Worker 설정으로 간다.
  - 클라우드 IP 에서는 adsb.fi 가 403, 키 없는 adsb.lol 이 429 다(ADR-0007). 그래서 Worker 는 `ADSBLOL_KEY` 로 부른다. 키는 키체인 → `personal/keys/` → Worker secret 이다.
  - 그 기기의 빌드는 중계 주소로 Worker 주소를 받고, `area.pack` 은 `other.json` 으로 만든다.
  - 기기는 평문 HTTP 만 하므로 토큰과 질의가 인터넷 구간에 보인다. 소유자 기기 하나에 대해서만 받아들이는 위험이고, kit 의 LAN 규칙(2.9) 밖이다. 토큰이 새면 Worker 토큰을 바꾸고 그 기기를 다시 빌드한다.
  - 업데이트는 그 집 LAN 에서 한다(`lan-update.sh`, 또는 빌드가 만든 이미지·매니페스트를 받아 브라우저 `/update` 폼으로).

## 6. 대가

- 기기: 비행·열차 두 기능의 코드와 시험을 모델 하나로 다시 짠다. 비행 판정과 재생 시험은 옮기기만 해서 동작이 같음을 증명한다. 화면 파일 항목 이름이 바뀐다(`flight`, `rail` → `transit-map`, `board`). 바꾸지 않은 화면 파일에서는 그 항목이 버려진다(지금 `WITH_COMPANION=0` 과 같은 규칙).
- 중계: kit 사용자는 비행·열차·버스 모두 집에 `relay.py` 를 돌려야 한다. 중계 디스크에 GTFS 정적 피드가 쌓인다(피드 크기만큼).
- 지도 도구: Noto 글꼴을 한 번 받는다. 지도 파일 둘과 라벨이 팩 하나에 들어가 약 68 KB 가 된다.
- 터널을 빼므로 중계 컴퓨터가 없는 곳의 기기는 kit 만으로는 쓸 수 없다. 소유자의 다른 집 기기는 kit 밖의 Worker 로 쓴다(5장).
- LAN 업데이트에 키가 필요하다. 키를 잃으면 복구 모드로 올려야 한다.
- kit 밖 호스트(Worker)는 골든이 바뀔 때 따라 고쳐야 한다.

## 7. 한국 버스 출처

- **정적.** 국가교통데이터베이스(KTDB)의 전국 GTFS(시내·마을버스와 도시철도·철도·시외·공항버스·연안해운·국내선의 평일 시간표 스냅숏)는 자료 신청과 승인을 거쳐서만 받는다(국가교통DB 「정보공개 > 자료신청 > 교통분석자료 신청 > 교통망 GIS DB > 대중교통」). KTDB 공지(<https://www.ktdb.go.kr/www/selectBbsNttView.do?key=45&bbsNo=2&nttNo=3764>, `nttNo=3785`)는 이것을 접근성 지표용으로 내부에서 만든 시범 자료라고 적는다. 배포용으로 만든 것이 아니고 ID 가 표준화되어 있지 않다. 그래서 kit 기본값도 예시도 아니고 저장소에 넣어 재배포하지 않는다. 소유자가 개인 용도로 신청해 받은 파일을 중계에 로컬 경로로 줄 수는 있다. `gtfs` 어댑터는 그 파일을 다른 GTFS 와 같이 읽는다. `kr-bus` 어댑터의 노선·정류장 정적 자료(노선별 정류장 순서)는 위치를 묻는 같은 제공자 API 의 노선 정류장 조회에서 받는다.
- **실시간.** 한국에는 GTFS-realtime 피드가 없다. `kr-bus` 어댑터(2.5)가 고른 노선마다 노선 전체의 차량 위치를 묻는다(서울 TOPIS `getBusPosByRtid`, 경기 버스 위치 API). 중계가 위치와 GTFS 정류장 순서로 고른 정류장 도착을 계산한다. 계산은 이렇다. 차량이 지난 정류장 순번에서 고른 정류장까지, GTFS 시간표의 구간 소요 시간을 더한다. 시간표와 실제의 차이(지연)는 그 차량이 마지막으로 지난 정류장의 예정 시각과 비교해서 낸다.
  - 노선 id 는 영역 설정에서 GTFS `route_id` 와 짝지어 둔다. 영역 도구가 `route_short_name` 으로 후보를 찾아 준다.
  - 고른 정류장은 제공자에게 보내지 않는다(2.9).
  - 시간당 호출은 노선 수 N 에 비례한다. 최대 60 × N 이고, 키의 하루 한도로 간격을 늘린다(2.4).
  - 시험은 지어낸 위치 답과 지어낸 GTFS 로 한다(3장 5단계와 같은 방식).
- **기본값.** 키가 필요한 어댑터(`kr-bus`, `seoul`, `korail`)는 선택이다. GTFS-realtime 이 있는 지역의 기본은 키 없는 `gtfs` + `gtfs-rt` 다.
