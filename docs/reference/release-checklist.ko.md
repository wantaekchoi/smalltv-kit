# 공개 전 점검표

저장소를 공개하기 전에 최종 트리(커밋 하나로 합친 뒤의 내용)를 훑는 목록입니다. 이력은 합치면서 사라지므로 트리만 봅니다. 항목마다 다시 돌릴 명령을 적었습니다.

## 1. 비밀값

| 무엇 | 확인 | 결과 |
|---|---|---|
| 토큰·키·비밀번호 값 | `git grep -nIE 'sk-lol\|RELAY_TOKEN=.\|ADSBLOL_KEY=.\|api[_-]?key\|password'` | 값은 없습니다. `*.env.example`는 빈 값이나 `change-me-*`, CI는 공개 더미 `ci-dummy-*` |
| Worker·터널 설정 | `scripts/public_check.sh`(`tracked`, `tunnel`) | `wrangler`와 터널 도구의 설정 파일이 추적되지 않고, 터널 서비스 이름이 문서와 코드에 없습니다 |
| 무시해야 할 파일이 추적됨 | `git ls-files -ci --exclude-standard` | 없음 |
| 긴 키 모양 문자열 | `git grep -nIE '[A-Za-z0-9_-]{32,}'` | 테스트 매니페스트(`test/data/manifest/*.b64`)와 코드 식별자뿐 |

## 2. 개인 정보

| 무엇 | 확인 | 결과 |
|---|---|---|
| 집 좌표 | `make publiccheck`(`scripts/public_check.sh`: 서울 근처 소수 셋째 자리 이상의 좌표와 집 같은 좌표) | 출력 없음. 예외는 `scripts/public_check.allow`에 이유와 함께 있습니다: `contract/fixtures/area/seoul.json`의 OSM 공개 좌표(서울–천안 역), 서울시청 `37.5665,126.9780`, 지어낸 값, 0/0. 테스트 좌표는 서울시청 `37.57,126.98`, 천안역 `36.8103,127.1468` 같은 공개 지점입니다 |
| 개인 도메인 | `git grep -n wantaek` | `LICENSE`의 저작권자 이름, `vscode/package.json`의 `publisher`·`repository.url`(`https://github.com/wantaekchoi/smalltv-kit`)뿐. 도메인은 없습니다. 예시 호스트는 `relay.example.com`·`relay.example.invalid`·`stv.example` |
| 메일 | `git grep -nIE '@[a-z0-9-]+\.(com\|net\|kr\|io)'` | DOSGothic 라이선스의 원저자 주소뿐 |
| 기기 IP·MAC·Tailscale·Plus code | `make publiccheck`(`lan-ip`, `mac`, `tunnel`) | 출력 없음. 예외는 `scripts/public_check.allow`: 문서 예시 `192.168.0.10`·`192.168.0.0/24`(`nmap` 예), 테스트 `192.168.1.x`, AP 주소 `192.168.4.1` |
| 재직 회사 | 회사 이름으로 grep | 없음 |
| README 그림 | `tools/readme_shots.py` | 시뮬레이터와 테스트 데이터로만 그립니다. 비행 화면은 지도 없이, 근처 보기는 지어낸 영역 팩과 묶음, 설정 페이지는 서울시청 좌표 |
| 영역 지도·팩 | `.gitignore`, `scripts/public_check.sh`(`*.pack`), `studio/area.py`의 추적 경로 쓰기 거부 | 팩은 저장소에 없고(`contract/fixtures/pack/`의 지어낸 것만), 도구가 추적 경로에 쓰기를 거부합니다 |
| 영역 설정 | `relay/areas/` | 지어낸 예시(`example.json`)와 서울 예시(`example-seoul.json`: OSM 공개 노선·역)뿐입니다. 사는 곳을 좁히는 설정은 없습니다 |

## 3. 저장소 밖을 가리키는 것

| 무엇 | 결과 |
|---|---|
| 비공개 작업 기록(`flight-research.md`, `brain/…`, `tracks/…`, `oss-contrib-workspace`) | 코드·ADR에 없음(`git grep -nE 'flight-research|brain/|tracks/|oss-contrib'`) |
| 작업 메모 말투(「사용자 지적」, 「친구들과」, 날짜와 기기 IP 끝자리를 붙인 메모) | 코드·ADR에 없습니다 |
| 시험의 고정 응답 | `contract/fixtures/providers/seoul/`, `korail/`는 서울시·코레일 공개 API의 실제 답이고 키·좌표·도메인이 없음(`grep -iE "key\|token\|http" contract/fixtures/providers/*/*`). 그 밖의 고정 응답은 시험 안에서 지어낸 것입니다 |
| 원본 `smalltv` 저장소 | 원본 ADR 13개와 경계 조사 문서는 빼고 링크를 고쳤습니다. ADR-0001~0005·0008은 원본 ADR 번호와 커밋 해시를 기록으로만 듭니다 |
| `~/orca` 같은 개인 경로 | 없음(`git grep -nE '/Users/\|~/orca'`) |

## 4. 라이선스와 출처

| 무엇 | 결과 |
|---|---|
| 이 저장소 | `LICENSE` MIT |
| 글꼴 DOSGothic | `licenses/DOSGothic-MIT.txt`, [sources.ko.md](sources.ko.md) |
| QR-Code-generator, shan-shui-inf, fishdraw, Lenia | `licenses/`에 MIT 전문, [sources.ko.md](sources.ko.md)에 표기 |
| jsmn | 파일 머리(`lib/core/src/jsmn.h`)에 MIT 전문. [sources.ko.md](sources.ko.md)에 표기합니다 |
| tar1090 고도 색 | 코드는 가져오지 않았습니다. 색 띠의 기준점(2,000/10,000/40,000 ft의 색상)만 따라 다시 계산합니다. [sources.ko.md](sources.ko.md)에 출처를 적습니다. tar1090은 GPL 이지만 옮긴 것은 수치 몇 개라 코드 복제가 아닙니다 |
| OpenStreetMap(ODbL) | `licenses/OpenStreetMap-ODbL.txt`. 지도는 사용자 컴퓨터에서 만듭니다. [sources.ko.md](sources.ko.md) 「데이터 출처」 에 「지도와 그 그림을 남에게 줄 때 표기를 붙인다」 를 적었습니다 |
| Open-Meteo(CC BY 4.0) | [sources.ko.md](sources.ko.md) 「데이터 출처」 에 적었습니다 |
| adsb.lol(ODbL), adsb.fi(개인·비상업, 출처 표기), hexdb.io | [sources.ko.md](sources.ko.md) 「데이터 출처」 에 적었습니다 |
| 서울시 실시간 지하철, 코레일 여객열차 운행정보 | 이용허락범위 제한 없음. [sources.ko.md](sources.ko.md) 「데이터 출처」 에 출처 표기를 적었습니다. 화면 띠에도 `SEOUL/KORAIL/OSM`이 나옵니다 |
| `vscode/package-lock.json`의 npm 패키지 | 설치 때 받는 의존성이고 저장소에 들어 있지 않습니다 |

## 5. 문서

규칙: README와 `docs/` 아래 문서는 지금 상태만, 쓰는 사람 기준으로 씁니다. 바뀐 날짜, 「전·후」, 「바꿨다·원래·예전」, 커밋 해시를 이유로 드는 말, 「우리가 쟀다」 같은 자기 서술을 넣지 않습니다. 측정값은 다시 재는 명령과 함께 날짜 없이 적습니다. ADR은 결정 기록이라, 이 점검표는 패턴을 적어야 해서 예외입니다.

- 검사: `make doclinks`(`scripts/doc_links.py`)가 README와 `docs/` 아래 `.md`(이 점검표와 `docs/adr/`는 뺍니다)에서 월-일 날짜(`11-24`, 줄 범위 `:10-12`는 아님), `YYYY-MM-DD`, `전:`·`후:`, `바꿨다`·`원래`·`예전`을 찾으면 실패합니다. `.md`의 `<img src>`가 가리키는 파일도 확인합니다.
- 그 밖의 검사: README에서 링크로 닿지 않는 `docs/` 문서가 있으면 실패하고, `mermaid` 블록이 `docs/README.md`(문서 트리)와 `docs/reference/architecture.md`, 그 한국어판 밖에 있으면 실패합니다.
- 검사가 못 잡는 것(사람이 읽어 확인): 「했다」 투의 경위 서술, 「지금은」 처럼 옛 상태를 깔고 있는 말.

## 6. README 그림

`docs/images/`는 `uv run --with pillow==13.0.0 tools/readme_shots.py`가 만듭니다(호스트 C++ 컴파일러, pio, node, Chrome 필요). 기기 사진은 쓰지 않습니다.

| 파일 | 무엇 |
|---|---|
| `faces.gif` | 페이스 순회(날씨·시계·물고기·새 떼·모래·산수화·오로라·해파리·불꽃·레니아·비행기·근처 지도·도착 안내판) |
| `grid-*.png`, `grid-fish.gif` | README 맨 위 그림 여섯 칸 |
| `face-*.png` | 기능 표의 썸네일 120 px |
| `weather-dark.png`, `weather-light.png`, `transit-light.png` | 테마 비교 |
| `settings.png` | 설정 페이지(520 px 폭, 헤드리스 Chrome) |

전체 약 0.6 MB.

## 7. 이름과 언어

- 이름: `smalltv-kit`. 두 README는 특정 제조사 이름이 아니라 무엇인지(240×240 화면 ESP8266·ESP32-C2 탁상 시계용 비공식 펌웨어)로 시작합니다. 제조사·제품 이름은 소개·설명 문장에 쓰지 않고, 「지원 기기」 표와 보드를 실제로 가리키는 문서·코드(하드웨어·보드 문서, env 이름, 순정 펌웨어를 다루는 절차)에만 둡니다.
- 저작권자: `LICENSE`의 「wantaek」.
- 영어 문서에는 모두 같은 내용의 한국어판이 옆에 있습니다(`X.md`와 `X.ko.md`). 입구는 영어 `README.md`입니다. 두 판을 맨 위에서 서로 잇고, 한쪽을 고치면 다른 쪽도 고칩니다. 절마다 제목, 코드 블록, 표의 행 수, 인라인 코드, 숫자가 같은지 `make doclinks`가 봅니다. 문장의 뜻은 보지 못하니 사람이 읽어야 합니다.
- 한국어 문서의 링크는 한국어판이 있으면 그쪽으로 겁니다.
- 문서의 언어:

| 언어 | 문서 |
|---|---|
| 영어와 한국어 | `README.md`, `docs/README.md`, `docs/start/*`, `docs/use/`의 설정·업데이트·복구·근처 보기·점검, `docs/make/`의 페이스·기능·개인 사본, `docs/reference/`의 구조·하드웨어·보드·기능·검사·그림 형식·출처, `assets/tvbuddy/README.md` |
| 영어만 | `docs/reference/api.yaml`, 코드 주석 대부분 |
| 한국어만 | `docs/use/relay.ko.md`, `docs/make/adapters.ko.md`, `docs/reference/relay-api.ko.md`, `docs/explain/security.ko.md`, `docs/reference/glossary.ko.md`, `docs/reference/design-tokens.ko.md`, `docs/reference/face-budget.ko.md`, `docs/reference/budgets.ko.md`, `docs/reference/memory-map.ko.md`, `docs/make/porting.ko.md`, `docs/reference/release-checklist.ko.md`, `docs/adr/*`, `vscode/README.md` |
| 기기 화면·설정 페이지 | 한국어 |

## 8. 남은 것

- 커밋 하나로 합칠 때 작성자 메일이 그 커밋에 남습니다. 공개 메일로 둘지 GitHub noreply 주소로 둘지는 합치는 사람이 정합니다.
