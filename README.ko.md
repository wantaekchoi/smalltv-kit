# smalltv-kit

[English](README.md) · 한국어

240×240 화면을 단 ESP8266·ESP32-C2 탁상 시계용 비공식 펌웨어입니다. 날씨, 움직이는 배경 페이스, 집 근처를 오가는 것(지하철·기차·버스·머리 위를 지나는 비행기)을 띄웁니다. 모양을 바꿀 때는 펌웨어를 다시 빌드하지 않고 JSON 파일만 고치면 됩니다.

<table align="center">
<tr><td><img src="docs/images/grid-weather.png" width="240" alt="날씨 시계"></td><td><img src="docs/images/grid-map.png" width="240" alt="근처 지도: 기차와 비행기"></td><td><img src="docs/images/grid-board.png" width="240" alt="도착 안내판: 기차와 버스"></td></tr>
<tr><td><img src="docs/images/grid-flight.png" width="240" alt="비행기 화면 전환"></td><td><img src="docs/images/grid-fish.gif" width="240" alt="움직이는 배경 페이스"></td><td><img src="docs/images/grid-map-light.png" width="240" alt="지도, 밝은 테마"></td></tr>
</table>

## 무엇을 하나요

- **날씨 페이스**(기본): 시각, 날짜, 기온, 12시간 강수 막대, 5일 예보. 자료는 Open-Meteo에서 받고 키가 필요 없습니다. 큰 시계 페이스도 있습니다.
- **움직이는 배경 페이스**: 물고기, 새 떼, 떨어지는 모래, 산수화, 오로라, 해파리, 불꽃, 레니아. 설정 페이지에서 30초부터 30분 간격까지 골라 페이스를 차례로 바꿔 띄울 수 있습니다.
- **근처를 오가는 것**(`transit` 기능): 한 장소의 지도 위로 지하철·기차·트램·버스·배·비행기가 지나가는 화면, 남은 시간을 기기가 직접 줄여 가며 보여 주는 도착 안내판, 비행기가 머리 위를 지나는 동안 지금 페이스 대신 뜨는 비행기 화면이 있습니다. 집 네트워크의 중계와, 컴퓨터에서 만드는 영역 파일이 필요합니다([근처 보기](docs/use/transit.ko.md)).
- **차트**: 선, 캔들, 히트맵, 게이지 등. 중계의 데이터 어댑터가 자료를 줍니다([차트 만들기](docs/make/adapters.ko.md)).
- **JSON 페이스**: 페이스 하나는 2,048 B 이하의 화면 파일 하나입니다. `PUT /api/screen`으로 올리면 기기가 펌웨어에 내장된 컴포넌트로 그려 주니 다시 빌드할 일이 없습니다([페이스 만들기](docs/make/face.ko.md)).
- **설정 페이지**(`http://<기기 주소>/`): 페이스 버튼, 페이스 자동 전환, 12/24시간 표시, 어두움·밝음·자동 테마, 낮·밤 밝기, 시간대, 장소, 영역 파일 올리기, 펌웨어 업데이트([설정](docs/use/settings.ko.md)). 인터넷 없이도 열립니다.
- **와이파이로 업데이트**: kit 펌웨어를 한 번 설치하면 이후 업데이트는 와이파이로 합니다([업데이트](docs/use/update.ko.md)). ESP8266 보드에는 펌웨어 안에 **복구 모드**도 들어 있습니다([복구](docs/use/recovery.ko.md)).
- **VS Code 스튜디오**: 보드 고르기, 빌드, 업로드, 진단, 미리보기, 시뮬레이터, 레이아웃 편집기, 픽셀 편집기([vscode/README.ko.md](vscode/README.ko.md)).

기기 안의 글(설정 페이지, 화면 표시)은 한국어입니다. 기능과 페이스 전체 목록은 [기능](docs/reference/features.ko.md)에 있습니다.

## 지원 기기

| 보드 | 칩 | PlatformIO env | 비고 |
|---|---|---|---|
| GeekMagic SmallTV-Ultra | ESP8266 (ESP-12F, 4 MB) | `geekmagic_ultra-first`(첫 설치), `geekmagic_ultra`(업데이트) | 기본 기능 전부 |
| JUZIPi-tech SD Pro (Smart Weather Clock) | ESP8266 (ESP-12F, 4 MB) | `juzipi_sdpro-first`(첫 설치), `juzipi_sdpro`(업데이트) | 기본 기능 전부 |
| JUZIPi SD PRO, ESP32-C2 판(순정 펌웨어 `SDC2 V1.2.x`) | ESP32-C2 | `juzipi_sdc2` | **시험 중, 설치하지 마세요.** 두 대를 잃었습니다. kit가 쓰거나 포맷한 볼륨으로 순정 펌웨어가 뜨자 다시는 네트워크에 붙지 못했습니다. 날씨만. 처음 한 번은 순정 펌웨어의 `/update_ota`에 `SDC2_smalltv.bin`으로 설치하고, 그 뒤로는 LAN 업데이트(`POST /update`)가 다른 앱 슬롯에 씀(첫 번째가 순정 펌웨어를 덮어씀). 복구 모드 없음: 3분 동안 버티지 못한 새 이미지는 업데이트 전에 돌던 슬롯으로 돌아감([ADR-0011](docs/adr/0011-sdc2-stock-slot-and-fs.md)) |

세 보드 모두 쓸 수 있는 시리얼 포트가 없습니다. 자세한 내용은 [보드](docs/reference/boards.ko.md), [하드웨어](docs/reference/hardware.ko.md), [메모리 맵](docs/reference/memory-map.ko.md)를 보세요. 새 보드를 붙이려면 [보드 이식](docs/make/porting.ko.md)으로 가면 됩니다.

## 필요한 것

- PlatformIO(`pio`), git, Python 3. 업데이트 순번이 커밋 시각이라 git 체크아웃에서 빌드해야 합니다. 전체 시험(`make check`)에는 zig, node, uv, 호스트 C++ 컴파일러도 듭니다.
- 2.4 GHz 와이파이(ESP8266은 5 GHz를 못 씁니다).
- 시리얼 케이블도, 케이스 열기도 필요 없습니다. 첫 설치는 순정 펌웨어의 웹 업데이트 화면으로 합니다(Ultra는 `http://<기기 주소>/update`, SD Pro는 `POST /update_ota`).
- 근처 보기와 차트를 쓰려면 중계를 돌릴 컴퓨터 한 대가 집에 늘 켜져 있어야 합니다. 리눅스나 맥이면 되고, 중계(`relay/relay.py`)는 Python 3.9+ 표준 라이브러리만 씁니다.

## 빠른 시작

Ultra 기준입니다.

1. **빌드.** `secrets.env.example`를 `secrets.env`로 복사해 복구·설정 와이파이 비밀번호와 중계 주소를 채우고, `location.env.example`를 `location.env`로 복사해 내 장소를 채웁니다. 그다음 `pio run -e geekmagic_ultra-first`를 돌립니다. 자세히: [빌드](docs/start/build.ko.md).
2. **올리기.** 먼저 순정 펌웨어로 기기를 집 와이파이에 붙이고 기기 주소를 알아 둡니다(새것이거나 초기화한 Ultra는 접속점 `GIFTV`를 엽니다. 거기 접속해 `http://192.168.4.1`을 열고 집 네트워크를 고르세요). 순정 버전을 적어 두고 같은 버전의 순정 이미지도 받아 두세요. 순정으로 되돌릴 때 필요합니다. 그런 다음 순정 업데이트 화면 `http://<기기 주소>/update`에 `.pio/build/geekmagic_ultra-first/firmware.bin`을 올립니다. 순정 업데이터가 올릴 수 있는 크기를 제한하기 때문에 첫 설치 이미지에는 시계와 날씨만 들어 있습니다. 자세히: [올리기](docs/start/flash.ko.md).
3. **와이파이 연결.** 저장된 와이파이가 없거나 3분 안에 붙지 못하면 기기가 `SmallTV-Setup`을 열고 그 QR 코드를 화면에 띄웁니다. 접속해서 `http://192.168.4.1/`을 열고 집 네트워크를 고르면 됩니다. 이어서 전체 이미지를 LAN으로 올립니다: `ENV_NAME=geekmagic_ultra scripts/lan-update.sh <기기 주소>`. 자세히: [와이파이 연결](docs/start/wifi.ko.md), [업데이트](docs/use/update.ko.md).

SD Pro는 `juzipi_sdpro-first`와 `juzipi_sdpro`를 쓰세요. SD Pro의 순정 업데이트는 `POST /update_ota`이고, 파일 이름이 `SDP`로 시작해야 합니다(예: `SDP_smalltv.bin`). SDC2는 `juzipi_sdc2`를 빌드합니다. 처음 설치만 `.pio/build/juzipi_sdc2/SDC2_smalltv.bin`을 순정 펌웨어의 `/update_ota`에 올리고, 그 뒤로는 다른 보드처럼 LAN 업데이트를 씁니다.

## 복구와 순정 되돌리기

ESP8266 보드(Ultra, SD Pro)에서는 전원 껐다 켜기를 세 번 연달아 하되, 매번 부팅 뒤 30초 안에 끕니다. 세 번째 부팅에서 기기가 접속점 `SmallTV-Recovery`(비밀번호는 빌드 때 넣은 `RECOVERY_AP_PASS`)를 열고 QR 코드를 띄웁니다. `http://192.168.4.1/update`를 열어 정상 동작이 확인된 raw `firmware.bin`을 올리면 됩니다.

순정으로 돌아갈 때도 같은 방법으로, 첫 설치 전에 받아 둔 순정 이미지를 raw `.bin`으로 올립니다. Ultra는 제조사가 이미지를 공개해 두었습니다. SD Pro는 기기에 깔린 버전의 이미지가 공개되지 않아서, 쓰던 순정 펌웨어 그대로 돌아갈 수는 없습니다.

새 이미지가 복구 코드가 실행되기도 전에 멈출 때, 플래시에서 앱 영역 밖이 덮어써졌을 때, 부트로더가 복사하는 중에 전원이 끊겼을 때는 복구로도 살릴 수 없습니다. 그때는 모듈 패드에 시리얼 프로그래머를 붙이는 수밖에 없고, 이 프로젝트는 그 방법을 다루지 않습니다. 자세히: [복구](docs/use/recovery.ko.md).

SDC2에는 복구 모드가 없습니다. 부팅할 때마다 먼저 다음 부팅을 다른 앱 슬롯으로 돌려 두고, kit 펌웨어가 와이파이·시계·웹 서버를 3분 동안 끊김 없이 유지해야 다시 자기로 돌립니다. 그래서 부팅 뒤 3분 안에 멈추거나 전원이 끊기면 다른 슬롯의 이미지로 부팅합니다. 첫 LAN 업데이트가 덮어쓰기 전에는 순정 펌웨어이고, 그 뒤로는 그 업데이트 전에 돌던 kit 이미지입니다. `POST /update`는 지금 돌지 않는 슬롯에 쓰고 재시작합니다. `GET /api/stock`이 지침 상태(`trial`, `kept`, `updated`, `unarmed`)를 알려 줍니다. 설정·화면·그림은 순정 볼륨을 백업으로 한 번 받은 뒤에야 저장됩니다: `curl -o sdc2-fs.bin http://<기기>/api/stock/fs`(2,555,904 B). 그 전에는 `/api/diag`가 `"fs":"stock"`, 그 뒤에는 `"shared"`입니다. 다른 슬롯에 순정 펌웨어가 남아 있는 동안은 `curl -o sdc2-app0.bin http://<기기>/api/stock/image`(786,432 B)로 사본을 받아 둘 수 있습니다. 자체 `/update`가 없는 kit 펌웨어(409 `via_stock`으로 답함)를 돌리는 기기는 순정 펌웨어를 거쳐야만 넘어갈 수 있고, **`/api/diag`가 아직 정확히 `"fs":"stock"`일 때만** 됩니다. 볼륨이 `"shared"`(kit 파일을 쓴 뒤)가 되면 순정 펌웨어가 부팅해도 네트워크에 붙지 않습니다. 두 번째 기기에서 해 보니 첫 기기와 똑같이 와이파이 전에 멈췄고, 시리얼 케이블로만 되살릴 수 있습니다. 그런 기기는 지금 도는 kit 펌웨어에 그대로 두고, 켠 뒤 3분 안에는 절대 전원을 끊지 마세요(`GET /api/stock`이 `"guard":"kept"`라고 할 때까지 기다리세요). 일찍 끊어도 순정 펌웨어로 부팅합니다. 다른 슬롯에 아직 순정 펌웨어가 있는 SDC2라면 모두 이 전원 규칙을 지켜야 합니다. 그런 펌웨어에서는 `/api/stock/fs` 백업을 받는 것만으로 `"stock"`이 `"shared"`로 바뀌니, 옮기기 전에는 받지 마세요([ADR-0011](docs/adr/0011-sdc2-stock-slot-and-fs.md)). kit 코드가 시작되기도 전에 멈추는 이미지는 돌아갈 수 없어, 케이스를 열어야 합니다.

## 중계와 개인정보

기기는 평문 HTTP 요청만 보냅니다. HTTPS, API 키, 응답 다듬기는 집 컴퓨터의 중계가 맡습니다. 중계는 루프백과 사설망 클라이언트에만 답합니다. 공유기에서 중계로 포트 포워딩을 설정하거나 터널을 두지 마세요([중계 켜기](docs/use/relay.ko.md)).

집 밖으로 나가는 것:

- Open-Meteo: 날씨 위치를 0.01°(약 1.1 km)로 반올림해 보냅니다.
- adsb.lol이나 adsb.fi(영역 파일이 고른 쪽): 0.01°로 반올림한 영역 기준점과 해리 단위 정수 반경을 보냅니다. hexdb.io에는 호출부호만 갑니다.
- GTFS 피드: 피드 URL만 요청하고, 거르기는 중계 안에서 합니다. 한국 제공자에는 노선 이름(서울 지하철), 주요 역 이름(코레일), 노선 id(`kr-bus`)를 보내고, 고른 정류장은 보내지 않습니다. 영역에 `kr-bus-stop` 소스를 적었을 때만 고른 정류장마다 묻습니다. 지도는 나라 단위 OpenStreetMap 자료로 내 컴퓨터에서 만듭니다.
- 예시 차트 어댑터 `pm25`: 중계 `secrets.env`의 `PLACE_LAT`·`PLACE_LON`을 **반올림하지 않고** 30분마다 air-quality-api.open-meteo.com에 보냅니다. 중계는 `relay/adapters/`의 파일을 모두 읽어 기기가 묻든 말든 주기적으로 부르고, `PLACE_LAT`·`PLACE_LON`이 비어 있어도 위치만 빠진 채 요청은 나갑니다. 원치 않으면 `pm25.json`을 지우세요.
- 중계는 캐시를 메모리에 두고, 디스크에는 GTFS 정적 zip과 그 `ETag`·`Last-Modified`(공개 자료), 영역 파일(모드 600)만 남깁니다. 로그에는 요청의 메서드·경로·상태 코드와 상류 호출 결과(거절하면 그 본문 앞부분)가 남고 쿼리, 위치, 토큰은 없습니다.

알아 둘 것:

- 중계 토큰은 집 네트워크 안에서 평문 HTTP로 오갑니다.
- 집 LAN의 업데이트는 인증하지 않습니다. 기기는 무결성(SHA-256)만 확인하므로, 순정 펌웨어와 마찬가지로 같은 네트워크의 누구나 기기를 플래시할 수 있습니다. 기기는 믿을 수 있는 네트워크에 두세요.
- `firmware.bin`에는 복구 비밀번호가 평문으로 들어 있으니 남에게 주지 마세요. CI 산출물은 공개된 가짜 비밀번호로 빌드한 것이라 절대 올리면 안 됩니다.

자세히: [보안과 프라이버시](docs/explain/security.ko.md).

## 한계

- 순정에서 올리기와 순정으로 돌아가기는 제작자 본인의 기기에서만 해 봤습니다. 여분이거나 잃어도 괜찮은 기기에서 먼저 해 보세요.
- 순정에서 첫 설치를 해도 저장된 와이파이가 남을 것으로 보지만, 실제 기기에서 확인하지는 않았습니다.
- ESP8266 보드에는 쓸 수 있는 시리얼 포트가 없어서, 잘못 올렸을 때 돌아올 길은 복구 모드뿐입니다.
- 업데이트가 HTTP 200 응답을 보낸 뒤 부트로더가 새 이미지를 복사하는 몇 초 사이에 전원이 끊기면, 시리얼로만 살릴 수 있는 상태가 될 수 있습니다.
- `relay.py`는 파이썬 `http.server` 위의 작은 서버라 검증된 웹 서버만큼 단단하지 않습니다.
- SDC2: Arduino의 `nvs_flash_init`은 NVS가 꽉 찼거나 새 형식이면 NVS 파티션을 지웁니다. 그러면 순정 펌웨어에 저장된 와이파이 정보도 지워집니다(벽돌이 되지는 않음). 설정 포털로 넣은 새 네트워크는 RAM에만 있어서, 재부팅하면 순정 펌웨어가 저장한 네트워크로 돌아갑니다([ADR-0011](docs/adr/0011-sdc2-stock-slot-and-fs.md)).

## 문서 지도

- [docs/start/](docs/start/build.ko.md): 빌드, 올리기, 와이파이 연결
- [docs/use/](docs/use/settings.ko.md): 설정, 업데이트, 복구, 중계, 근처 보기, 기기 점검
- [docs/make/](docs/make/README.ko.md): 내 페이스, 기능, 차트, 보드, 개인 사본
- [docs/reference/](docs/README.ko.md#참조): API, 스키마, 예산, 구조, 하드웨어, 검사
- [docs/explain/](docs/explain/security.ko.md): 보안과 프라이버시. 결정 기록은 [docs/adr/](docs/adr/)

전체 문서 구조: [docs/](docs/README.ko.md).

## 라이선스와 출처

MIT 라이선스입니다([LICENSE](LICENSE)). 외부 저작물의 고지는 [licenses/](licenses/)에 있습니다. 글꼴, 다른 프로젝트에서 가져온 코드, 데이터 출처(각 출처가 요구하는 표기 포함)는 [docs/reference/sources.ko.md](docs/reference/sources.ko.md)에 정리해 두었습니다.
