# ADR-0005: 기능 모듈 — 넣고 빼고, 밖에서 더한다

Status: accepted (2026-11-19, 사용자 "응" — 빌드 때 기능 선택·등록 표·협력 스케줄러를 그대로, RTOS 는 고르지 않음)

번호는 이 배포판의 ADR이다. 원본 smalltv의 ADR(이 저장소에 없음)과 번호가 겹친다.

> 2026-12-23 덧붙임: 아래의 `flight` 기능은 [ADR-0010](0010-one-model-clean-architecture.md)에서 `transit` 하나로 합쳤다(`features/transit/`). 아래에 나오는 옛 문서 이름은 이렇게 옮겨졌다: `docs/install.md` → [build.ko.md](../start/build.ko.md)·[flash.ko.md](../start/flash.ko.md)·[update.ko.md](../use/update.ko.md), `docs/features.md` → [feature.ko.md](../make/feature.ko.md)(만드는 법)·[features.ko.md](../reference/features.ko.md)(목록).

## 왜

ADR-0001은 보드만 꽂아 쓰게 만들었다(`boards/<이름>/`). 화면에 나오는 기능은 아직 전부 코어 안에 있다. 날씨·비, 비행기, 동반 캐릭터, 해파리가 `lib/core/src`와 `src/`에 섞여 있다. 화면 파일(`docs/reference/screen.schema.json`)은 런타임에 컴포넌트를 고른다. 하지만 컴포넌트는 모두 이미지에 들어가 있고, 하나를 더하려면 코어 파일 다섯 곳 이상을 고쳐야 한다(아래 조사). 사용자 요구는 두 가지다. 기능을 **자기가 넣고 뺄 수 있어야** 하고, **확장할 수 있어야** 한다. 이 ADR의 중심은 뒤쪽이다. 사용자가 키트 밖 자기 디렉터리에 새 기능(화면 컴포넌트, 폴러, 라우트, 설정)을 만들고 `lib/core`·`src`를 고치지 않고 붙일 수 있어야 한다. 내장 기능도 그와 똑같은 계약으로 옮긴다.

## 조사

기준: 이 저장소 `9b858f8`의 깨끗한 클론($TMPDIR), `geekmagic_ultra`, CI와 같은 더미 secrets(`ci-dummy-pass`, FLIGHT_* 없음, LAT/LON 0). 크기는 `scripts/gate.sh pre`의 `bin`과 `data+rodata+bss`(RAM 예산 49152)다. 기준선은 **bin 481584 B, RAM 47528 B**이고 RAM 여유는 1624 B다. 기능을 끈 수치는 클론에서 그 기능을 호출하지 않게 고친 **스텁 빌드 실측**이다. 커밋하지 않았고 클론은 지웠다. 동반 캐릭터는 이미 있는 `-DWITH_COMPANION=0`로 쟀다(조사 때 이름은 `WITH_TOMATO`였다. 지금 그림은 같은 크기의 티비 친구이고 옛 이름도 받는다).

| 기능 | 코어·앱과 맞물린 곳 | 끈 빌드 bin | RAM |
|---|---|---|---|
| 날씨·비 (`src/net/weather.cpp`, `lib/core/src/weather_parse.*`, `rain.*`, `sprite_wx.h`; 컴포넌트 datetemp·rainmsg·rainbars·status·forecast) | 약 20곳. `normal.cpp:17,19`(include), `:61`(`g_wx`), `:86`(`Frame.wx`), `:392-393`(`weatherBegin`, 타일 버퍼 대여), `:402`(`weatherLoop`); `render.h:27`(ItemT 5개), `:35-45`(`Weather`), `:48`(`Frame.wx`); `render.cpp:3,8`(include), `:62-117`(`textView` 3 case), `:119-260`(막대·예보), `:443-447`(`componentBox`), `:483-490`(`screenDirty`), `:531-532`(`screenRender`); `screen_file.cpp:114-118`; `screen_default.h:5-8`(기본 화면); `diag_api.cpp:12,79-81`(`wx_*`); `flight_net.cpp:6-7`(비행기가 `kWxMax`·`wxReadBody`를 빌려 씀); `scripts/build_wasm.sh:7`, `wasm_check.sh:7`; 테스트 `test_weather`·`test_rain`·`test_chuva` | 474000 (**−7584**) | 46952 (**−576**) |
| 비행기 (`lib/core/src/flight_*.cpp`, `src/net/flight_net.cpp`, `relay/flight-worker/`) | 약 25곳. `normal.cpp:11,23,25`(include), `:68-81`(전역 14줄), `:103`(배지), `:177-200`(`drawFlight`), `:211`(회전 보류), `:224`(face 4), `:231,236-240,257`(`displayLoop` 분기), `:261-317`(`flightLoop`), `:319-323`, `:355-356`(지도 로드), `:382`(라우트), `:403`; `normal.h:3,18-32`; `diag_api.cpp:9,23,82-92`(`fl_*` 18개); `screen_api.cpp:90-170`, `screen_api.h:4,16-24`(`/api/flight-map`); `platformio.ini:20`(`tools/flight_token.py`); `secrets.env.example`; `wasm_check.sh:7`; CI `ci.yml:24`(worker 테스트) | 467808 (**−13776**) | 46532 (**−996**) |
| 동반 캐릭터 (`sprite_companion.h`) | 약 15곳, 이미 `#if WITH_COMPANION`로 감쌌다. `render.h:16-20,27,47-68`; `render.cpp:5,17,261-282,417-430,448,477-482,533-535`; `screen_file.cpp:119,122,217`; `screen_default.h:9-13`; `normal.cpp:56,87,233,241-242,359`(`Frame.companion` 틱); 테스트 3곳; `docs/install.md:10` | 478864 (**−2720**) | 47512 (−16) |
| 해파리 (`sprite_jelly.h`, `screen_jelly.h`, `tools/gen_jelly.py`) | 약 17곳. `render.h:27,31,48,70-82`; `render.cpp:4,284-415,449,475-476,536`; `screen_file.cpp:120,122`; `normal.cpp:28,57,88,206,216-218,233,241-242,359`; `web_page.cpp:4,19,35`; `face_rotate.h:7`(face 3개 고정); `diag_api.cpp:23`(`kFaces`) | 462736 (**−18848**) | 47540 (+12, 링크 순서) |
| QR·포털, 시계, 설정, 복구, LAN 업데이트, 화면 파일 엔진 | 코어로 남긴다(결정 3) | — | — |

읽은 것:

- 이미지에서 가장 큰 기능은 해파리다. 거의 다 스프라이트 표(`kJellyBits` 13908 B, `nm -S`)다. 비행기는 RAM을 가장 많이 쓴다(`g_fp` 368 B 등 996 B).
- `nm` 기호 합(해파리 16924, 동반 캐릭터 2167, 날씨 4715, 비행기 10078 B flash)은 스텁 실측보다 작다. `drawJelly`·`drawCompanion` 같은 static 함수가 `screenRender`에 인라인돼 기호로 잡히지 않는다. 그래서 크기는 스텁 빌드로 잰다.
- 날씨 스텁은 `Frame.wx`를 남겼다. 계약으로 옮기면 RAM이 더 준다(`Weather` 약 70 B가 `g_wx`·`g_shown`·`frameAt` 사본에 든다).
- 기능끼리도 얽혀 있다. 비행기는 날씨의 본문 읽기(`wxReadBody`, `kWxMax`)를 쓴다. 날씨와 비행기는 같은 타일 버퍼를 스크래치로 빌린다(`normal.cpp:308,392`). 둘 다 장소(`Settings.latE6/lonE6`)를 읽는다.
- 끄는 방법의 선례는 이미 있다. `WITH_COMPANION=0`일 때 화면 파일의 `{"t":"companion"}`는 오류가 아니라 **버려진다**(`screen_file.cpp:217`, `docs/install.md:10`).
- 쓸 수 있는 RTC 메모리가 남아 있다. `rtcmap` 워드 29..94(66워드 = 264 B)가 "later tracers"용 예약이다(`diag_ring.h:35`).
- Ultra 플래시에는 FS 밖에 빈 섹터가 없다. FS가 0x200000–0x3F8000이고, 설정 0x3F8000·0x3F9000, 원장 0x3FA000, EEPROM 0x3FB000, 그 위는 RF·SDK다(`boards/geekmagic_ultra/*.ld:24-28`, `board.h`). SD Pro도 2026-11-18부터 같은 배치다(ADR-0006, 그전에는 FS 0x100000–0x3FA000).

### 비행기는 소유자 API를 부르지 않는다

코드로 확인했다. 기기가 부르는 주소는 `http://" FLIGHT_HOST "/near?...`(`src/net/flight_net.cpp:27`)뿐이다. `FLIGHT_HOST`는 빌드 때 사용자 `secrets.env`에서 읽는다(`tools/flight_token.py:10-29`). 코드에 기본 호스트는 없다. 비어 있으면 토큰도 비우고(`flight_token.py:25-26`) 화면은 `no_token`으로 꺼진다(`normal.cpp:291`). README 「비행기 화면(선택)」 1단계(지금은 `docs/relay.ko.md` 「대안: 비행만 Cloudflare Worker 로」, 기본은 ADR-0007 의 자기 서버 중계)대로 **사용자가 자기 Cloudflare Worker를 배포**한다(`relay/flight-worker/wrangler.toml.example:5`). 그 worker가 adsb.lol·adsb.fi·hexdb.io를 부른다(`worker.js:18,34-35`). 원본이 하드코딩했던 개인 도메인은 ADR-0001 구현 때 뺐다.

## 선행 사례

1차 자료를 읽고, ESP8266 조건(RAM 여유 1.6 KB, `-fno-rtti`, 힙 금지, `--gc-sections`, 잠긴 보드 `.ld`)에 맞는 것만 가져온다.

- **ESPHome** ([external_components](https://esphome.io/components/external_components/), [component.h](https://github.com/esphome/esphome/blob/dev/esphome/core/component.h), [개발자 문서](https://developers.esphome.io/architecture/components/)). GeekMagic Ultra도 이미 지원하는, 가장 가까운 사례다.
  - 가져온다: (1) `setup()`·`loop()` 두 단계. (2) `PollingComponent`의 `update_interval` + `update()`: 주기는 기능이 선언하고 부르는 일은 코어가 한다. (3) `setup_priority`(BUS 1000 … WIFI 250 … LATE −100): 우리는 float 대신 작은 enum 셋. (4) 컴포넌트별 상태 `status_set_warning/error`: diag에 기능별 상태로 낸다. (5) `dump_config`: 기능별 diag 훅. (6) YAML 선택 + 코드 생성(`to_code`가 `App.register_component(var)`를 main.cpp에 써 넣는다): 우리는 `platformio.ini` 목록과 pre 스크립트가 생성하는 등록 표. (7) external_components의 `local` 소스(경로로 가리키는 컴포넌트 디렉터리, 내장 컴포넌트 덮어쓰기 가능): 키트 밖 경로의 기능 디렉터리.
  - 버린다: 컴포넌트마다 가상 클래스 객체(vptr과 객체가 RAM에 든다), `std::function` 스케줄러(`set_interval`, 힙), Python 스키마 시스템, git 소스 자동 갱신(`refresh: 1day`). 빌드가 네트워크에 의존하게 된다.
- **Spring Boot 자동 구성** ([developing auto-configuration](https://docs.spring.io/spring-boot/reference/features/developing-auto-configuration.html)).
  - 가져온다: "목록에 넣으면 스스로 등록된다". Spring은 `AutoConfiguration.imports` 한 파일에 클래스 이름을 줄마다 쓴다. 우리는 `custom_features` 한 줄이다. 스타터(기본 묶음)는 `[kit]`의 기본 목록, 빼기는 env에서 목록을 다시 쓰는 것이다. `@AutoConfigureAfter`·`@AutoConfigureOrder`는 setup 우선순위다. `@ConditionalOnProperty`는 **런타임** 조건으로만 둔다(예: FLIGHT_HOST가 없으면 `no_token`, 지금 동작 그대로).
  - 버린다: 클래스패스 스캔·리플렉션(RTTI 없음), `@ConditionalOnMissingBean` 식 기능끼리 덮어쓰기. 필요한 사례가 아직 없다.
- **Zephyr** ([iterable sections](https://docs.zephyrproject.org/latest/kernel/iterable_sections/index.html)). Kconfig, west 모듈, `STRUCT_SECTION_ITERABLE`.
  - 가져온다: 등록 표를 손으로 관리하지 않는다는 목표. west 모듈처럼 정해진 구조의 디렉터리를 경로로 가리키는 외부 모듈.
  - 버린다: 링커 섹션 등록. Zephyr 문서도 섹션마다 링커 스크립트 항목(`ITERABLE_SECTION_ROM/RAM`)이 있어야 한다고 적는다. 우리 `.ld`는 보드마다 잠겨 있다(ADR-0001 I4). 아래 실측대로 섹션은 링커 스크립트 없이 DRAM에 놓이고, 아카이브 안의 기능은 조용히 빠진다. Kconfig도 버린다. 선택지가 기능 이름 목록 하나라 메뉴 시스템은 과하다.
- **Tasmota** (`tasmota/tasmota_xx2c_global/xdrv_interface.ino`, GPL-3.0). `bool (* const xdrv_func_ptr[])(uint32_t)` 표에 드라이버마다 `#ifdef XDRV_nn` / `&Xdrvnn,`을 넣고, `XdrvCall`이 표를 돌며 `FUNC_*` 코드를 넘긴다.
  - 가져온다: 함수 포인터 표를 flash에 두고 디스패치 함수 하나가 돈다.
  - 버린다: 사람이 고치는 중앙 표와 `#ifdef` 슬롯 번호. 기능을 하나 더할 때마다 코어 파일 diff가 생긴다.
- **PlatformIO 라이브러리** ([libArchive](https://docs.platformio.org/en/latest/manifests/library-json/fields/build/libarchive.html)). `libArchive` 기본값은 `true`다. 라이브러리 오브젝트를 `.a`로 묶는다. `lib/core`도 실제로 `libcore.a`로 링크된다(`.pio/build/geekmagic_ultra/lib7c8/libcore.a`). 아무도 참조하지 않는 아카이브 멤버는 링커가 끌어오지 않는다. 그래서 정적 등록자는 아카이브 안에서 사라진다(아래 실측). 결론: 외부 기능을 `lib_deps` 라이브러리로 받아도 되지만, 등록은 **생성된 표가 기호를 직접 참조**해서 끌어와야 한다.

### 등록 방식 실측

클론에 가짜 기능 둘을 넣었다. A는 `src/`, B는 `lib/probe/`(라이브러리)다. `normalLoop`가 표를 돌며 부르게 했다. 기준은 호출만 있는 빈 표(bin 481600, RAM 47540)다.

| 방식 | B를 아카이브로 (기본) | B를 `libArchive:false`로 | 표가 놓인 곳 |
|---|---|---|---|
| P1 링커 섹션(`section("feat")` + `__start_feat`/`__stop_feat`) | **B 빠짐**(오류 없음) | bin +96, RAM +4 | DRAM 0x3ffe9b20 (ld 없이 flash로 못 보낸다) |
| P2 정적 등록자(생성자가 연결 목록에 넣음) | **B 빠짐**(오류 없음) | bin +160, RAM +44 | 노드 RAM, 생성자 코드 |
| P3 생성된 표(`const Feature* const kFeats[] = {&featA, &featB}`) | bin +96, RAM +20, 둘 다 들어감 | bin +96, RAM +20 | 서술자가 rodata(DRAM) |
| **P4 생성된 표 + PROGMEM 서술자** | — | **bin +144, RAM 0** | 0x4025…/0x4026… flash |

P4로 정한다. 코어 diff가 없고, 아카이브든 아니든 기능이 빠지지 않는다. 기능을 더해도 RAM 비용이 없다. 표를 만드는 것은 사람이 아니라 빌드 스크립트다.

## 실행 기반: 협력 루프, RTOS, 작은 스케줄러

사용자는 RTOS도 물었다. 세 가지를 비교한다.

- **지금: Arduino 코어의 협력 루프.** Arduino ESP8266 코어 3.1.2는 NONOS SDK 위에 있다(`framework-arduinoespressif8266/tools/sdk/lib`에 `NONOSDK221`…`NONOSDK305`). 사용자 코드는 스택 하나(`CONT_STACKSIZE 4096`, `cores/esp8266/cont.h:27`)에서 돈다. 추가 스택 비용은 0이다. 문제는 블로킹이다. 날씨 받기는 최악 약 15 s 루프를 붙잡고(`src/net/weather.h:12-14`), 비행기는 타임아웃이 8 s다(`flight_net.cpp:11`). 그동안 애니메이션이 멈춘다. 지금 규칙은 "한 루프에 블로킹 폴은 하나"(`normal.cpp:261,403`)다.
- **ESP8266_RTOS_SDK (FreeRTOS).** 데이터시트가 Espressif 공식 개발 프레임워크라고 적는다(`ds.txt:951`, CPU 절 `ds.txt:406`의 "Real-Time Operating System (RTOS) and Wi-Fi stack"). 기술 참조서 `:759`의 FreeRTOS는 SDIO 데모의 **호스트(STM32)** 쪽 이야기라 근거가 아니다. GitHub README에는 유지보수 종료 공지가 없다. 대신 SDK 프레임워크가 "quite outdated"라고 스스로 적고 있다(2026-11-18 확인).
  - RAM: 태스크마다 스택이 따로 든다. 우리 여유 1624 B는 Arduino 스택 하나(4096 B)보다 작다. 기능마다 태스크를 주려면 타일 버퍼(`g_tile` 240×16×2 = 7680 B)부터 줄여야 한다. FreeRTOS 커널 자체는 6~12 kB ROM이다.
  - 깨지는 것: `ESP8266WebServer`·`ESP8266WiFi`·`LittleFS` 래퍼·`Updater`·`ESP8266HTTPClient`는 Arduino 코어 것이다. 모두 바꾸거나 다시 짜야 한다. 복구 경로(`src/boot/`, `src/app_main.cpp`, eboot 명령을 쓰는 RTC 블록 0..31, `diag_ring.h:4`)는 `boot.lock`으로 잠겨 있다. 바꾸려면 relock, ADR, 실기 복구 재검증이 필요하다. 보드 `.ld` 셋도 바뀐다.
  - 이전 비용: 펌웨어 거의 전부와 ADR-0001의 완료 기준 ②(실기 회귀)를 다시 해야 한다.
  - 전력: FreeRTOS tickless idle은 할 일이 없을 때 틱을 멈추고 잔다. 하지만 같은 효과의 대부분은 협력 루프에서도 "다음 마감까지 `delay`" 하나로 얻는다. Arduino `delay()`는 SDK에 양보하고, STA 모뎀 슬립(`WiFi.setSleepMode`, `ESP8266WiFiGeneric.h:86`)은 NONOS에서도 된다. 실측은 따로 진행 중인 전력 조사에 맡긴다.
- **작은 협력 스케줄러(마감 표).** Arduino 코어 안에서 기능마다 "다음에 불릴 시각"을 두고, 루프가 가장 이른 마감까지 잔다. 스택 추가 0, 힙 0이다. 표 크기는 기능당 몇 바이트다. 코어의 `schedule_recurrent_function_us`(`Schedule.h:88`)는 `std::function`이라 힙을 쓴다. 그래서 쓰지 않는다.

**권고: 작은 협력 스케줄러.** RTOS는 지금 고르지 않는다. 다음 중 하나가 생기면 다시 연다. (a) 블로킹을 끊을 수 없는 일(예: TLS HTTPS 폴)과 애니메이션이 동시에 돌아야 하는데, 비블로킹 HTTP 상태 기계로 풀 수 없다. (b) 칩을 ESP32로 옮긴다. ESP-IDF는 FreeRTOS가 기본이라 이전 비용이 바뀐다. (c) RAM 여유가 태스크 스택 둘 이상(약 8 KB)으로 늘어난다.

## Decision

1. **기능은 디렉터리 하나다. 컴파일 시점에 고른다.** 보드와 같은 방식이다. 런타임 플러그인(동적 로딩, 플래시에서 읽는 코드)은 ESP8266에서 쓰지 않는다. 실행 코드는 링크된 이미지에서만 돈다. 동적 로딩을 하려면 IRAM이나 힙에 코드를 올려야 하는데 IRAM은 28707/32768 B다. 선택은 `platformio.ini` 한 줄이다.
   ```ini
   [kit]
   custom_features = weather, flight, companion, jelly, files
   ; env 에서: custom_features = weather, ../my-features/hello   (빼기 = 목록에서 지우기, 더하기 = 이름이나 경로)
   ```
   항목이 이름이면 키트의 `features/<이름>/`, `/`가 들어 있으면 그 경로(키트 밖도 된다)다. 키트 밖 기능을 PlatformIO 라이브러리로 두고 `lib_deps`로 받아도 된다. 그때도 이름은 `custom_features`에 쓴다.
2. **계약은 `src/feature_api.h` 하나다**(`board_api.h`와 짝). 기능 디렉터리에는 `feature.cpp` 하나 이상, `schema.json`(그 기능 컴포넌트의 `$defs` 조각), 필요하면 `feature.py`(PlatformIO pre 스크립트, 예: 지금의 `flight_token.py`)가 있다. 기능은 서술자 하나를 PROGMEM으로 정의한다.
   ```cpp
   // feature_api.h (요지)
   enum class Phase : uint8_t { BeforeDisplay, AfterDisplay, AfterWifi };   // ESPHome setup_priority 축소판
   struct Component {            // 화면 파일 "t" 하나
     const char* name;           // PROGMEM, 예 "rainbars"
     uint8_t need, may;          // 허용 키 비트(x y w h c h12 size p0 p1), 지금 parseItem 의 need/may 그대로
     bool once;                  // 화면에 한 번만
     uint16_t tickMs;            // 0 = 데이터가 바뀔 때만 다시 그림(invalidate), 아니면 이 주기로
     Rect (*box)(const Item&);
     bool (*same)(const Item&, const Frame& prev, const Frame& cur);   // 더티 판정
     void (*draw)(const Item&, const Frame&, uint16_t bg, Rect area, uint16_t* buf);
   };
   struct Feature {
     const char* name;                       // PROGMEM, 기능 이름 = 디렉터리 이름
     Phase phase;
     void (*setup)(Core&);                   // 라우트·설정 슬롯을 받는다. nullptr 가능
     uint32_t pollMs;                        // ESPHome update_interval. 0 = 폴 없음
     bool blocking;                          // 네트워크로 루프를 붙잡나. 한 루프에 블로킹 폴은 하나
     uint32_t (*poll)(Core&);                // 다음 폴까지 ms를 돌려준다(실패 백오프는 기능이 정한다)
     const Component* comps; uint8_t nComps;
     const char* face;                       // PROGMEM 내장 화면 JSON(회전·설정 페이지 버튼), nullptr 가능
     const char* faceLabel;                  // "해파리"
     bool (*takeover)(Core&);                // 화면 전체를 가져가나(비행기). nullptr 가능
     void (*drawFull)(Core&, Rect band, uint16_t* buf);   // takeover 동안
     void (*diag)(DiagOut&);                 // "<이름>_..." 필드를 덧붙인다
     const SettingKey* keys; uint8_t nKeys;  // 기능 설정(아래 6)
   };
   #define SMALLTV_FEATURE(id) extern const Feature feature_##id PROGMEM
   ```
   `Core`는 코어가 기능에 주는 서비스 묶음이다. `server()`(라우트), `scratch(n)`(폴 동안 타일 버퍼 대여, `n ≤ sizeof g_tile`), `invalidate()`(다시 그려 달라), `status(Ok|Warning|Error, why)`, `settings()`, `log()`, `counter()`, `now()`가 있다. 가상 함수가 아니라 정적 함수다. ADR-0001 Alternatives와 같은 이유다.
3. **코어에 남는 것:** 시계(`clock`)와 사각형(`rect`) 컴포넌트, 설정 저장소와 장소(`latE6/lonE6/city`, 날씨와 비행기가 같이 씀), tz·밝기·밤 시간·회전 주기, Wi-Fi·포털·설정 QR, IP 배너, 복구(잠김), LAN 업데이트, 화면 파일 엔진(파서, 더티, 렌더 루프), `/api/diag`·`/api/state`·`/api/settings`·`/api/screen`, 아래 코어 서비스. **기능이 되는 것:** `weather`(폴러 + datetemp·rainmsg·rainbars·status·forecast + 날씨 화면), `flight`(폴러, takeover 화면, 배지, `/api/flight-map`, `feature.py`, `relay/`), `companion`, `jelly`(컴포넌트 + 해파리 화면), `files`(새 기능, 아래 7). `rect`·`clock`도 같은 `Component` 구조체로 코어 표 앞에 등록한다. 렌더 루프에는 컴포넌트 이름별 분기가 없다.
4. **등록은 생성된 표로 한다(P4).** `tools/features.py`(pre 스크립트)가 할 일:
   - 목록을 읽고 각 디렉터리의 소스를 빌드에 넣는다(`env.BuildSources`).
   - 디렉터리를 `-iquote`에 올린다.
   - 각 `feature.py`를 실행한다.
   - `$BUILD_DIR/features_gen.cpp`에 PROGMEM 표 `kFeatures[]`(`&feature_<id>`)와 face 표를 쓴다.
   - `schema.json` 조각을 모아 `$BUILD_DIR/screen.schema.json`을 만든다.

   코어 파일에는 기능 이름도 `#ifdef FEATURE_*`도 없다. 기능끼리는 서로의 헤더를 include하지 않는다. 두 기능이 같이 쓰는 것은 코어 서비스로 올린다. 첫 사례는 HTTP 본문 읽기 `wxReadBody`와 `kWxMax`다. 키트 기능의 이름 충돌이나 같은 컴포넌트 이름 중복은 생성 단계에서 실패한다.
5. **화면 파일 검증.** `ItemT` enum은 컴포넌트 표의 색인 `uint8_t`로 바꾼다. 파서는 `t`를 표에서 찾는다. 찾으면 그 컴포넌트의 `need/may`로 키를 검사한다(지금 규칙 그대로). **못 찾으면 오류 대신 그 항목을 버린다.** `WITH_COMPANION=0`의 선례(`screen_file.cpp:217`)를 모든 컴포넌트로 넓힌 것이다. 같은 화면 파일이 기능 구성이 다른 기기에서도 뜬다. 오타가 조용히 묻히지 않게, `PUT /api/screen` 응답에 `"dropped":["foo"]`를 넣고 `/api/diag`에 `screen_dropped`를 둔다. 스튜디오는 빌드의 스키마로 경고한다. 버린 항목도 JSON 문법과 "값은 원시값·문자열 하나"는 검사한다. `docs/reference/screen.schema.json`은 기본 구성으로 생성한 결과다. CI가 생성물과 커밋본이 같은지 본다.
6. **설정 슬롯.** 지금 `Settings` v3의 필드는 모두 코어 몫이다(`settings.h:6-17`). 기능 설정은 v4 레코드 끝의 TLV 영역에 둔다. 항목은 기능 id(이름의 crc16), 길이, 값이다. 영역 크기는 생성 단계에서 켜진 기능 슬롯의 합으로 정한다. 기본 구성의 기능들은 지금 자기 설정이 없으므로 **0 B**이고, RAM은 늘지 않는다. 기능은 `SettingKey { name, type(u8/i32/str), offset, lo, hi }` 표를 선언한다. `/api/state`·`/api/settings`·설정 페이지가 그 표로 읽고 쓴다. `settings_api.cpp`에 기능별 코드는 없다. id로 찾으므로 기능을 더하거나 빼도 다른 기능 값은 그대로다. 모르는 id는 저장할 때 그대로 옮긴다. 다시 켜면 값이 돌아온다.
7. **diag·상태·라우트.**
   - `/api/diag`는 코어 필드 뒤에 `"features":{"weather":"ok","flight":"warning:no_token",…}`(ESPHome status)를 두고, 각 `diag()`가 접두사 붙은 필드를 덧붙인다. 비행기의 `fl_*` 18개는 이름을 바꾸지 않고 flight 기능으로 옮긴다. `gate.sh judge`와 도구가 쓰는 이름은 그대로다.
   - 라우트는 `/api/<기능이름>`으로 시작해야 한다(`/api/flight-map`은 이미 맞다). 쓰기 라우트는 코어의 `write_guard.h`를 거친다. 생성 단계가 서술자를 검사할 수는 없으니, `Core::server()`가 접두사가 다르면 등록을 거부하고 `status(Error)`를 남긴다.
8. **스케줄은 코어가 한다(전력·발열).** 기능은 `pollMs`·`blocking`·컴포넌트 `tickMs`·`invalidate()`만 선언한다. 루프가 매번 계산하는 다음 마감은 다음 중 가장 이른 것이다. 다음 폴, 지금 화면에 보이는 컴포넌트 중 가장 짧은 `tickMs`의 다음 틱, 시계의 다음 분·초, takeover 프레임. 그때까지 `delay`한다(지금은 `delay(1)` 반복, `normal.cpp:411`). 화면에 없는 컴포넌트의 틱은 깨우지 않는다. 예: 날씨 화면에서는 해파리 100 ms 틱이 루프를 깨우지 않는다. 지금 `displayLoop`는 동반 캐릭터·해파리 틱을 화면과 상관없이 본다(`normal.cpp:233,241`). 블로킹 폴은 한 루프에 하나(지금 규칙)다. 실제 절전 효과는 별도 전력 조사가 잰다. 이 ADR은 그 조사가 손댈 자리를 계약에 만든다.
9. **코어 서비스**(기능은 `Core`로만 쓴다):
   - **영속 로그(코어).** FS 파일 링 `/log/0`·`/log/1`, 파일당 16 KiB, 레코드 16 B `{boot u16, sev u8, feat u8, ms u32(부팅 후), utc u32(NTP 전 0), code u16, crc16}`. 한쪽이 차면 다른 쪽을 지우고 쓴다. 쓰기 전 레코드는 RTC 예약 워드(29..94, 264 B)에 모은다. 그래서 웜 리셋·예외에도 남고, 다음 부팅의 첫 flush가 쓴다. flush는 16개마다, 10분마다, `Error` 즉시 셋 중 먼저 오는 때다. 전원이 끊기면 RTC에 있던 몫은 잃는다. 읽기는 `GET /api/log`. **수명 계산:** Ultra FS는 2016 KiB = LittleFS 블록(`_FS_block` 0x2000) 252개다. 플래시는 섹터당 통상 10만 회 지우기다(칩 데이터시트 값은 아직 확인하지 않았다). 상한을 하루 1024 레코드(16 KiB)로 둔다. 링 두 파일이 같은 블록에 머무는 최악(LittleFS 마모 분산이 안 된다고 볼 때)에도 하루 지우기는 8 KiB 블록 2~4회 + 메타데이터 몇 회, 많게 잡아 10회다. 10만 ÷ 10 = 1만 일(27년)이다. 상한을 넘은 레코드는 버리고 그 수를 센다(`log_dropped`). FS가 없는 보드에서는 `log()`가 false를 돌려준다. SD Pro도 이제 FS를 쓰므로(소유자가 순정 FS 덮어쓰기를 허용, 다른 작업에서 진행 중) 같은 코드를 탄다.
   - **단조 카운터(코어).** 평생 부팅 수, 누적 가동 초, 기능별 이벤트 카운터(기능당 최대 2개)다. 값은 RTC에 살고, `/ctr` A/B 레코드(지금 `SettingsStore`의 seq·crc 두 섹터 방식, `settings.h:30-47`, `FileSector`로 파일)에 체크포인트한다. 부팅 수는 부팅마다, 나머지는 1시간마다 쓴다. 읽을 때는 `max(flash, RTC가 유효하면 RTC)`다. 전원이 끊겨도 **뒤로 가지 않는다**(체크포인트 이후 몫만 덜 센다). 로그 id처럼 겹치면 안 되는 값은 임대 방식을 쓴다. 미리 `현재+256`을 체크포인트하고 그 안에서 나눠 준다. 다음 부팅은 체크포인트 값부터 시작한다(구멍은 생기고 겹침은 없다). 쓰기는 하루 30회 정도이고 LittleFS가 분산한다. `BootLedger`(`boot_ledger.h`)는 복구 판정용이고 OK 때 지워지므로 평생 수로 쓰지 않는다. 잠긴 파일이라 건드리지 않는다.
   - **HTTP 본문 읽기, 스크래치 대여(코어).** 날씨·비행기가 같이 쓰는 것을 올린다(결정 4).
   - **`files` 기능(첫 예제 기능).** `GET /api/files`(목록), `GET /api/files?p=`(받기), `POST /api/files`(올리기, multipart, X-SmallTV), `DELETE /api/files?p=`. 코어 파일(`/screen.json`, 설정 파일, `/log/*`, `/ctr`)은 읽기만 된다. 컴포넌트는 없고 라우트·diag·status만 써서 계약의 라우트 쪽을 검증한다. 크기는 아직 재지 않았다. `ESP8266WebServer`·`LittleFS`는 이미 링크돼 있으므로 핸들러 몫만 늘 것으로 본다.

## Invariants

- F1 코어는 기능을 모른다. `src`·`lib`에 `features/` 아래 이름(키트 기능 디렉터리 이름), `#include "features/…"`, `FEATURE_` 매크로가 없다. `scripts/boundary.sh`가 보드 검사와 같은 식으로 검사한다.
- F2 기능을 하나씩 끈 빌드가 모두 통과한다. 기본 목록에서 하나를 뺀 env마다 `pio run`과 `gate.sh pre`가 PASS여야 하고, 그 빌드에 `git diff -- lib/core src`가 비어 있어야 한다. `boundary.sh --builds`(또는 `make features`)가 돌린다. CI 시간은 빌드 하나 약 25 s × 기능 수다.
- F3 크기. 기본 구성의 bin과 data+rodata+bss는 **오늘 이하**다(기준 481584 / 47528, 같은 더미 secrets, 깨끗한 트리). 기능 한 개를 끈 빌드는 위 조사 표의 수치 이하다.
- F4 힙 0, RTTI 0. 서술자·표는 PROGMEM이다. `scripts/no_alloc_check.sh`가 기능 디렉터리도 훑는다.
- F5 잠금은 그대로다. `boot.lock`·보드 잠금은 바뀌지 않는다. 기능은 복구 경로에 없다.
- F6 화면 파일 호환. 오늘의 `docs/screens/*.json`은 기본 구성에서 바이트까지 같은 그림을 그린다(`wasm_golden.sh`). 기능이 꺼진 빌드에서는 그 기능의 항목만 빠진다.
- F7 부하 예산. 틱이 있는 컴포넌트는 기기 비용(스텝 µs, 띠당 µs, 그린 픽셀당 ns)을 선언하고, 그 식으로 낸 예측 `busy_pct` 가 예산(50 %) 안이어야 한다. 식·보정값·새 페이스를 만들기 전에 비용을 어림하는 법은 `docs/reference/face-budget.ko.md`, 검사는 `test/test_gen` `gen_face_budget`.
- F8 자원 예산. 기능은 만들기 전에 `docs/reference/budgets.ko.md` 표에서 자기가 쓸 한도(CPU·정적 RAM·힙·TCP 연결·화면 파일·응답 본문·상류 호출)의 여유를 쓸 양으로 나눠 본다. 넣은 뒤 그 표의 「지금」 칸을 다시 잰다.

## 완료 기준

모두 만족하면 Status를 accepted로 바꾼다.

1. **밖의 기능이 코어 diff 없이 뜬다.** 저장소 밖 디렉터리(예: `$TMPDIR/hello-feature/`)에 컴포넌트 `hello` 하나(글자 하나 그리기, 설정 키 하나, diag 필드 하나, 1분 폴 하나)를 만든다. env에 `custom_features = ${kit.custom_features}, $TMPDIR/hello-feature`를 쓴다. 다음이 모두 성립해야 한다: 빌드와 `gate.sh pre` 통과, `git diff --stat -- lib/core src`가 빔, `render_dump`/스튜디오에서 `{"t":"hello"}`가 그려짐, 실기에서는 소유자가 사진으로 확인. `lib_deps` 라이브러리 형태로도 한 번 한다.
2. **내장 기능이 같은 계약을 쓴다.** weather·flight·companion·jelly에 계약 밖 경로가 없다. 렌더 루프와 `normal.cpp`에 기능 이름이 없고, F1이 그것을 검사한다.
3. F2·F3·F4·F6 통과. `WITH_COMPANION`는 없어진다(`custom_features`에서 companion를 빼는 것으로 대체).
4. **맥락 없는 에이전트가 문서만 보고 새 기능을 만든다.** `docs/features.md`(포팅 안내와 짝)와 이 ADR만 받은 새 에이전트가 기준 ①의 hello를 코어 diff 없이 만들어 낸다. 짐작해야 했던 곳을 기록하고 문서에 보강한다(ADR-0001 기준 ④와 같은 절차).
5. 로그·카운터가 재부팅과 전원 차단을 건너 이어진다. 네이티브 테스트(가짜 플래시·가짜 RTC)와 실기 한 번으로 확인한다. 카운터가 뒤로 가는 경우가 없어야 한다.

## 이전 순서 (작은 커밋)

1. `src/feature_api.h`, `tools/features.py`(빈 목록 → 빈 표), 코어가 표를 도는 자리. 크기 확인(P0 수준 +16 B 안팎).
2. 코어 서비스로 올리기: HTTP 본문 읽기, 스크래치 대여, `status`, `invalidate`. 동작 변화 없음.
3. 화면 엔진: `ItemT` → 표 색인, `rect`·`clock`을 `Component`로, "모르면 버림" + `dropped`, 스키마 조각 생성과 CI 비교.
4. `companion` → `features/companion/` (`WITH_COMPANION` 제거).
5. `jelly` → `features/jelly/` (face 표 생성, `face_rotate.h`의 3 고정과 `web_page.cpp`·`diag_api.cpp` 목록이 생성물로).
6. `weather` → `features/weather/` (`Frame.wx` 제거, 폴러가 기능 안으로).
7. `flight` → `features/flight/` (`flight_token.py` → `feature.py`, `relay/`도 그 아래, `fl_*` 이름 유지).
8. 코어 스케줄러(마감 표, 보이는 컴포넌트 틱만).
9. 로그·카운터 서비스, `files` 기능.
10. `boundary.sh` F1 검사와 `--builds`, CI. 외부 hello 예제, `docs/features.md`, 맥락 없는 에이전트 시도.

단계마다 F3 표를 갱신한다. 4~7은 각각 "기능 끈 빌드" 수치가 위 조사 표와 맞는지 본다.

## 구현 기록 (이전 1–7, 2026-11-19)

커밋 `83e19d9`…(이 브랜치 `layout-editor`). 단계마다 `geekmagic_ultra`, 더미 secrets, `scripts/gate.sh pre`.
픽셀·시뮬레이터 출력은 단계마다 `cf75177` 트리와 바이트 비교(render_dump 50장, sim_dump)로 같았다.

| 단계 | bin | data+rodata+bss |
|---|---|---|
| 기준 `cf75177` | 489440 | 47928 |
| 1 `83e19d9` 빈 표 | 489616 | 47928 |
| 2 `a18d710` 코어 서비스 | 489552 | 47928 |
| 3 `4db9e61` 컴포넌트 표 | 490960 | 47912 |
| 4 `d3bc4ca` companion | 491216 | 47844 |
| 5 `4514306` jelly·화면 표 | 491520 | 47632 |
| 6 `622dba2` weather | 491952 | 47632 |
| 7 `93f344a` flight (+ 검사·정리 `a320a07`) | 492688 | 47632 |
| 8 `777d01b` 생성형 배경 7종 병합(`gen-faces`) | 510768 | 47632 |

기능 하나를 끈 빌드(`scripts/boundary.sh --builds`, F2). 기본은 8단계(기능 11개), 조사 표는 이전 전 값:

| 끈 기능 | bin (기본 대비) | RAM (기본 대비) | 조사 표 |
|---|---|---|---|
| weather | 500672 (−10096) | 46988 (−644) | −7584 / −576 |
| flight | 493904 (−16864) | 46492 (−1140) | −13776 / −996 |
| companion | 507744 (−3024) | 47620 (−12) | −2720 / −16 |
| jelly | 491584 (−19184) | 47632 (0) | −18848 / +12 |
| fish | 507296 (−3472) | 47632 (0) | — |
| birds | 507200 (−3568) | 47632 (0) | — |
| ridges | 509376 (−1392) | 47632 (0) | — |
| lenia | 508352 (−2416) | 47632 (0) | — |
| sand | 508944 (−1824) | 47632 (0) | — |
| fire | 508928 (−1840) | 47632 (0) | — |
| aurora | 508128 (−2640) | 47632 (0) | — |

F3: RAM 은 기준보다 296 B 적다. bin 은 기준보다 3248 B 크다(+0.66 %): 등록 표 자체보다, 한 함수(screenRender)에 인라인되던 컴포넌트 그리기가 함수 포인터 표로 갈라진 몫(약 1.3 KB)과 diag `features`·`dropped`·화면 표·그림 슬롯 표가 크다. **F3 의 bin 조건은 아직 못 맞췄다.** 이전 9(비블로킹 HTTP, `ESP8266HTTPClient` 제거 약 −4.5 KB)에서 다시 잰다(아래 이전 8 기록). SD Pro 첫 설치 한도 여유는 26624 → 23392 B, 생성형 배경 7종 병합 뒤 5312 B(510784 / 516096).

계약이 이 ADR 본문과 다른 곳(구현하며 정한 것):

- `Feature` 서술자: `name[16]`(flash 안), `setup`, `loop(mayBlock)`(블로킹했으면 true), `diag`, `status(&why)`(밀어 넣는 `status()` 대신 diag 가 물어본다, RAM 0), `frame`, 화면 훅 `step`·`shows`·`takeover`·`overlay`·`overlayBox`. `Phase`·`pollMs`·`blocking`·`keys` 는 아직 없다(스케줄러는 이전 8, 설정 슬롯은 이전 9 이후). 훅은 `Core&` 없이 `core::` 함수(`server`, `settings`, `online`, `scratch`, `invalidate`, `push`, `heapMin`, `fsMounted`, `fsWritable`)를 부른다. 라우트 접두사 강제(`/api/<이름>`)는 하지 않았다.
- `Component.same` 대신 `dirty(it, bg, prev, cur, out, span)`: 시계는 칸 다섯, 동반 캐릭터는 옛·새 상자를 합친 상자를 돌려줘야 해서다. 이름은 `name[17]`("companion\0tomato" 처럼 옛 이름 포함).
- 생성기가 코드 밖에서 알아야 하는 것은 기능 디렉터리의 `feature.json`(`face`, `frame`, `asset`, `note`)과 `schema.json` 의 `$defs` 키(= 컴포넌트 이름)다. 생성물은 `.pio/features/<빌드 디렉터리 id>/`(`features_pure.cpp` 는 기기·native·wasm·골든 공통, `features_gen.cpp`·`features_gen.h` 는 기기만).
- 기능의 프레임 몫은 `Frame.data[64]` 의 생성 오프셋(`kFrameOff_<이름>`). 날씨가 64 B 를 다 쓴다. 더 필요한 외부 기능은 `kFrameDataB` 를 늘려야 한다(RAM).
- 그림 파일 슬롯은 기능용 하나(`kAssetFeature`, 기본 구성은 companion)와 코어 picture 하나.
- 내장 화면 순서: 첫 기능 화면(기본 화면), 코어 시계, 나머지 기능 화면.
- 설정 페이지의 회전 안내문("비행기 화면이 떠 있을 때와 밤 시간에는…")은 아직 코어 글이다.

## 구현 기록 (이전 8 코어 스케줄러 + 비블로킹 HTTP, 2026-11-20)

spec 9단계(research 01 B안, 05, 06). 같은 조건(더미 secrets, `scripts/gate.sh pre`). 앞 단계 `4c43aee`(생성형 배경 병합 뒤).

| 보드 | bin 전 → 후 | data+rodata+bss 전 → 후 |
|---|---|---|
| geekmagic_ultra | 510768 → 507552 (−3216) | 47632 → 47764 (+132) |
| juzipi_sdpro | 510784 → 507568 (−3216) | 47616 → 47748 (+132) |
| example_generic | 510800 → 507584 (−3216) | 47632 → 47752 (+120) |

- bin: `ESP8266HTTPClient` 가 링크에서 빠진 몫 약 −6.9 KB(text), 새로 든 것 약 +3.6 KB(HttpGet 상태 기계 약 1 KB, 스케줄·잠 계산 약 0.8 KB, 비행 폴을 loop/poll 로 나눈 몫). 01 시제품의 −4480 B 보다 덜 준 것은 스케줄러(06 추정 +50 B 는 과소)와 R2 판정 때문이다.
- RAM: HttpGet 44 B + WiFiClient 32 B(요청 하나를 같이 씀), 요청 줄·키 문자열, 폴 슬롯 8 B × 2, 스케줄 상태 몇 B. 01 「다듬으면 +100 B」 추정과 비슷하다.
- F3: RAM 은 기준(`cf75177` 47928)보다 164 B 적다. bin 은 생성형 배경 7종 몫(18080 B, 7단계 492688 → 병합 510768)을 빼면 489472 로 기준 489440 보다 32 B 크다. 사실상 맞췄지만 엄밀히는 32 B 남는다.
- SD Pro 첫 설치 한도 여유: 5312 → 8528 B(507568 / 516096).
- F2(`make features`, 기능 하나 끈 빌드 11개) 통과. 날씨를 끄면 497504 / 47108(기본 대비 −10048 / −656), 비행을 끄면 490656 / 46620(−16896 / −1144). 나머지는 앞 표와 같은 몫이다.

틱 지연(네이티브, `test/test_http` — 가상 시계 위에서 normal.cpp 와 같은 순서로 `pollTurn` → 보이는 컴포넌트 틱(컴패니언 200·물고기 100·불꽃 80 ms) → 다음 마감까지 잠, 요청은 진짜 `HttpGet` 을 가짜 소켓에 붙임. 요청 시작 위상 15가지 중 최악. 루프 0.3 ms·그리기 2 ms·파싱 3 ms·connect RTT 30 ms 는 가정값):

| 경우 | 최대 | p99 | 결과 코드 |
|---|---:|---:|---|
| 느린 서버(첫 바이트 3 s, 100 B / 300 ms) | 28.5 ms | 1.2 ms | 200 |
| 무응답(기한 10 s) | 28.5 ms | 1.2 ms | −11 |
| 본문 중간 끊김(FIN) | 28.5 ms | 1.2 ms | −5 |
| connect 정지(SYN 무응답) | 1498.5 ms | 1.2 ms | −1 |

최대값은 connect 한 번(RTT)이 틱 마감과 겹친 칸이다. 상한은 `kHttpConnectMs`(1.5 s) + 한 턴 일이고 테스트가 assert 한다.

계약이 이 ADR 본문과 다른 곳(이번에 정한 것):

- `Feature` 에 `loop()`(인자·반환 없음, 네트워크 금지), `poll()`(다음 폴까지 ms, 0 = 요청 진행 중), `slot`(기능 RAM 의 `PollSlot`, 코어가 일정을 적는다)이 들어갔다. `pollMs`·`blocking` 필드는 두지 않았다: 기본 주기는 `poll()` 의 반환값이고(시스템 덮어쓰기 슬롯은 06 대로 닫아 둠), connect 대기는 기능이 아니라 코어 상수 `kHttpConnectMs` 가 묶는다. 「한 루프에 블로킹 폴 하나」 는 「한 번에 요청 하나」 가 됐다(`poll_sched.h` `pollTurn`).
- 「지금 받아」 는 기능이 자기 `slot->waitMs = 0` 을 쓴다(날씨: 장소·tz 변경, 비행: hold 가 풀린 순간).
- R1 에 「오프라인」 을 같이 넣었다(받을 길이 없는 폴은 시작하지 않는다. 다시 붙으면 마지막 폴 시작부터 잰다). R2 의 「보임」 은 지금 화면(`g_screen`)에 그 기능의 컴포넌트가 있거나, takeover 훅이 있고 밤이 아닌 것. 기능별 컴포넌트 범위는 생성 표 `kFeatureComps[]`(features_gen.cpp)다.
- `flightHold` 는 night·off 를 그대로 돌려준다. `fl_state` 문자열과 비행 계획의 시계 붙잡기(`g_flBlock`), 시뮬레이터(`studio/sim_api.cpp`)가 쓰기 때문이다. 폴을 멈추는 일만 코어로 옮겼다. `FlightPoll::due`·`hold` 는 지웠고 그 테스트(첫 폴 즉시, 주기, 실패도 한 주기, millis 넘김, 꺼짐)는 `test_sched` 의 `pollDue` 테스트로 옮겼다. `httpReadBody` 도 지웠고 FIN 뒤 남은 바이트 테스트는 `test_http` 로 옮겼다.
- 잠: 루프는 `delay(1)` 대신 다음 폴(요청 중이면 1 ms)·화면에 있는 컴포넌트의 다음 틱 중 이른 것까지, 최대 `kSleepMaxMs` 50 ms 잔다. 시계 초·웹 요청·mDNS·takeover 프레임은 자기 마감 없이 이 상한(최대 50 ms 늦음)에 맡겼다. 포털 모드는 1 ms 그대로. `displayLoop` 의 틱 판정도 화면에 있는 컴포넌트만 본다(`screenTicked`).
- `fl_last_code` 는 HTTPClient 와 같은 음수 번호를 우리 코드가 낸다(−1 DNS·connect, −2 요청 못 보냄, −5 끝까지 못 받고 닫힘, −7 HTTP 아님, −11 요청 기한). 기한은 요청 전체로 바뀌었다(날씨 10 s, 비행 12 s; 예전은 단계마다 3 s·8 s). 본문이 Content-Length 보다 짧게 끊기면 예전엔 파서 오류였고 이제 `net`(−5)이다.
- 기기 미확인: connect RTT·파싱 시간 실측, `busy_pct` 전후, 날씨 요청 중 토마토 사진.

## 구현 기록 (생성형 배경 따라잡기 예산, 2026-11-21)

> **대체됨(2026-11-22, 아래 「계산형 배경 상태 소유」).** 따라잡기 예산(`kGenBudgetMs`·`genClock`·`GenBudget`)과 「보이는 프레임은 `Frame.ms` 만의 함수이거나 맨 배경」 정의는 지웠다. 아래 문제 기록·리셋 원인 조사는 그대로 유효하다.

문제(기기 .93 실측, 11-20): 계산형 배경으로 바꾸면 작업 영역(`gen_kit.h`, 빌린 JSON 토큰 풀)이 비어 있어 주기 처음부터 지금까지 한 그리기에서 다시 계산했다. `/api/diag` `draw_ms_max` 1958 ms. 9단계의 「루프 턴 1.5 s 이하」를 어겼다. 몇 번 급히 전환하자 리셋이 한 번 났다(rst 6, `DIAG_RESET`, `EXC_SAVED` 없음).

바꾼 것:

- `genAdvance`(fish·birds·lenia·sand)와 `fireHeat` 가 뒤처진 상태를 **한 프레임에 `kGenBudgetMs` 20 ms 만큼만** 스텝한다. 시계는 `genClock()`(기기 `normalSetup` 에서 `millis`). 스텝마다 시계를 보고 예산을 넘긴 스텝에서 멈춘다. 예산은 프레임의 첫 띠에서만 쓴다(같은 `Frame.ms` 의 다음 띠는 스텝하지 않고, 아직 못 따라잡았으면 그 프레임 전체가 맨 배경이다. 띠마다 20 ms 씩 쓰면 15배가 된다).
- 따라잡는 동안은 **배경만**(물고기: 물·거품, 새: 하늘, lenia·sand·fire: 맨 색). 따라잡은 뒤 프레임은 전처럼 `Frame.ms` 만의 함수다.
- 새 전환이 이전 따라잡기를 버린다: 다른 생성기가 영역을 잡거나 화면 파싱이 토큰 0 을 덮으면 `fresh` 라 주기 시작에서 다시 간다. 일이 쌓이지 않는다(한 프레임 일은 늘 예산 + 한 스텝).
- 스튜디오·골든·native 결정성 테스트는 `genClock()` 이 null 이라 예산이 없다(점프를 바로 그린다). 그래서 wasm·골든 출력은 그대로다.

결정성 정의(판단): 「따라잡기 스텝 수 상한을 넘으면 지금 시각 근처에서 주기를 새로 시작」은 **하지 않았다**. 그러면 같은 시각의 그림이 전환 시각에 따라 달라져 스튜디오·골든·다른 기기와 어긋난다. 상한은 이미 주기다: 상태는 주기마다 처음부터라 따라잡기는 최대 `epoch − 1` 스텝(fish·birds 1799, sand 1199, lenia 399, fire 창 57)이고, 한 프레임에 예산만큼 줄어드니 끝이 있다. 정의: **보이는 프레임은 `Frame.ms` 만의 함수이거나, 맨 배경이다.** 맨 배경은 따라잡기 중에만, 최대 아래 표의 시간 동안.

한 턴 최대 그리기 일(native `test_gen` `gen_switches_stay_within_the_budget`: 전환 10번 50 ms 간격 + 생성기마다 주기 60 % 지점에서 따라잡기. 가상 `millis()` 는 시계를 한 번 읽을 때마다 그 생성기 스텝 비용만큼 간다. 스텝 비용은 호스트 측정 × 45 — lenia 한 주기가 기기 실측 1958 ms 가 되게 맞춘 **추정**이다. 1958 ms 가 어느 배경에서 나왔는지 기록은 없다. 사이클 어림(lenia 840 칸 × 49 커널 × 약 15 사이클 × 400 스텝 ≈ 1.5 s @160 MHz, birds ≈ 0.5 s)으로 lenia 로 봤다):

| 배경 | 스텝 비용(추정) | 전: 주기 끝 한 그리기 | 후: 한 프레임 최대 | 주기 60 % 에서 따라잡기 |
|---|---:|---:|---:|---:|
| fish | 0.12 ms | 216 ms | ≤ 22 ms | 0.7 s |
| birds | 0.54 ms | 971 ms | ≤ 22 ms | 3.1 s |
| lenia | 5.0 ms | 1995 ms | ≤ 26 ms | 12 s |
| sand | 0.53 ms | 635 ms | ≤ 22 ms | 2.0 s |
| fire | 8.3 ms | 473 ms(창 57) | ≤ 30 ms | 2.2 s |

테스트가 보는 것: 모든 프레임 일 ≤ (20 + 1) ms + 한 스텝(millis 는 ms 단위), 전환 10번 동안 `operator new` 0 번(생성기 상태는 고정 영역 안, `make noalloc` 이 malloc 을 따로 본다), 따라잡기가 주기 이음매 덕이 아니라 실제로 따라잡음, 따라잡은 뒤 3 프레임이 예산 없는 차가운 점프와 CRC 같음. 스텝 비용은 `gen_host_step_cost` 가 호스트 값을 찍으니 기기 실측이 생기면 `kCostUs` 를 고친다. 예산을 바꾸려면 `kGenBudgetMs` 하나다(lenia 12 s 맨 배경이 길면 올린다, 루프 턴과 맞바꿈).

리셋 원인 조사(코드 근거, 결론은 추정):

- 워치독이 아니다(근거 강함). SDK 이유 코드는 하드 WDT 1, 소프트 WDT 3, 예외 2(`user_interface.h` `REASON_*`)인데 기록은 6(`REASON_EXT_SYS_RST`)이다. 소프트 WDT(약 3.2 s)는 `loop()` 가 돌아올 때·`yield`/`delay` 에서 먹는다. 긴 계산 중에는 먹이지 않았다(`genAdvance`·`drawRects` 에 yield 없음). 그래도 한 턴은 그리기 한 번(≤ 약 2 s; 같은 턴의 다른 띠·다른 사각형은 같은 `ms` 라 다시 계산하지 않음) + connect 정지 ≤ 1.5 s 라, 둘이 겹친 최악은 3.5 s 로 소프트 WDT 근처였다. 이번 수정으로 그 몫이 30 ms 이하가 됐다(시험 최악 24 ms).
- 스택 넘침이 아니다(근거 강함). `-fstack-usage` 빌드(geekmagic_ultra, 11-21)에서 그리기 경로는 `normalLoop` 320 + `fishDraw` 224(가장 큼, birds 208·lenia 128) + `boidsStep` 112 + `screenRender` 몇십 B 로 1 KB 안쪽이다. 루프 스택은 4096 B(`cont.h` `CONT_STACKSIZE`). 큰 지역 배열은 생성기에 없다(가장 큰 것 `ridges` `crest[kRidgesLayers]`). 코어의 스택 가드가 걸렸다면 panic → 이유 2/3 이고 RTC 가 남는다.
- 메모리 부족이 아니다(근거 중간). 생성기는 할당하지 않는다(위 테스트, `make noalloc`). heap 27.4–27.9 KB 는 평소 값이다. `heap_min` 368 B 는 부팅 뒤 한 번 크게 떨어진 적이 있다는 뜻이지만, 할당 실패의 끝(예외·abort)은 이유 2/4 이고 RTC 가 남는다.
- **`DIAG_RESET` 이 가장 큰 단서다.** `diagBoot`(`lib/core/src/diag_ring.cpp`)는 이유가 0 이 아닌데도 RTC 사용자 메모리 이미지가 틀릴 때만 이 깃발을 세운다. RTC 메모리는 WDT·예외·소프트 리셋·외부 리셋을 모두 넘기고 전원이 끊길 때만 잃는다. 그래서 **전원이 순간 끊겼거나 떨어진 것(브라운아웃)으로 추정한다.** ESP8266 은 전원 투입을 6 으로 보고하는 보드가 흔하다(RST 핀이 CH_PD 보다 늦게 오름). 다른 가능성: 사람이 전원을 뽑았다 꽂음, `rtcDiagSave` 쓰기 도중 리셋으로 CRC 가 깨짐(드묾).
- 전원 추정이 맞다면 원인은 이번 코드가 아니라 공급(USB 전원·선)이다. 전환 때 40 MHz 전체 그리기 + Wi-Fi 송신이 겹쳐 전류가 튈 수 있다. 확인은 기기에서: 급전환 중 `/api/diag` `vcc`(`ADC_MODE(ADC_VCC)`, `normal.cpp`) 하락, 다른 어댑터·짧은 선으로 같은 급전환 반복.

## 구현 기록 (계산형 배경 상태 소유, 2026-11-22)

문제: 계산형 배경의 상태가 JSON 파서 풀(`g_tok`)을 빌려 살아서 파싱마다 지워졌다. 스튜디오·골든과 「같은 시각 같은 프레임」을 맞추려고 지워질 때마다 주기 처음부터 지금까지 다시 계산했다. 그 재계산이 11-20 의 1958 ms 정지였고, 11-21 예산은 정지를 빈 배경(lenia 최대 12 s)으로 바꿔 덮었을 뿐이다. 뿌리는 결정성 정의와 상태 소유였다.

결정:

- **결정성 = 같은 규칙·같은 진입에서 같은 진행.** 스튜디오·시뮬레이터와 기기가 같아야 하는 것은 「진입 틱 T 에서 시작해 N 프레임 진행한 그림」이지 「같은 시각 같은 프레임」이 아니다. 진입 때 `init(e, k)`(e·k = 진입 틱의 주기·주기 안 틱), 그 뒤 틱이 바뀐 프레임마다 `step` 한 번, 주기 끝에서 `init(e + 1, 0)`(`gen_kit.h` `genSim`). 늦은 프레임도 한 스텝이라 시뮬레이션이 느려질 뿐 따라잡기가 없다 → 빈 화면이 없다.
- **상태는 페이스가 가진다.** 페이스의 첫 `kCompState` 항목(fish·birds·lenia·sand·fire)이 블록 하나(`kGenBlock` 3,440 B: 머리 16 B + 가장 큰 상태 60 × 57 B 격자)를 가진다. 받기·돌려주기는 코어 한 곳, `genFace`(`screenRender` 첫머리)다. 페이스의 첫 상태 컴포넌트가 바뀌면 진입으로 보고 예전 블록을 돌려주고 새로 받는다. 같은 컴포넌트면(같은 페이스 다시 올림, 설정 저장, takeover 뒤 복귀) 블록을 두고 이어서 간다(가려진 동안은 멈춤). 같은 페이스의 두 번째 계산형 배경은 맨 배경이다(예전과 같음).
- **메모리는 힙, 할당자는 기기가 넘긴다.** `genMem()` 훅: 기기는 `normalSetup` 에서 `malloc`/`free`. 정적 RAM 은 여유가 약 500 B(48,656/49,152)라 3.4 KB 고정 영역을 둘 수 없고, 띠 버퍼는 그리기 중에 쓴다. 코어 소스는 할당자를 부르지 않는다(F4 `no_alloc_check` 그대로 통과, wasm 은 libc 가 없다). 훅이 없으면(스튜디오·골든·테스트) 호스트 정적 블록 하나.
- **못 받으면 맨 배경.** 블록이 없으면 생성기가 상태 없는 부분만 그리고(fish 물·거품, birds 하늘, lenia·sand·fire 단색), `/api/diag` `gen_nomem` 이 진입마다 1 늘어난다.
- 진입 그림: fish·birds 는 주기 중간 진입이면 처음부터 화면 안(주기 시작 진입은 예전처럼 옆에서 들어옴), sand 는 빈 판에서 붓기 계속, lenia 는 씨앗 세 덩이, fire 는 차가운 판에서 불길이 올라온다(바닥 불씨는 첫 프레임부터, `kFireH` 스텝 동안 차오름).
- 지운 것: `genAdvance` 의 주기 재생, `genClaim`·`GenHead` 꼬리표·소유자 번호, `kGenBudgetMs`·`genClock`·`GenBudget`, `fireHeat` 의 창 재계산, 생성기의 `g_tok` 빌리기(`json_pool` 은 다시 파서만 쓴다).

한 프레임 최대 일(native `test_gen` `gen_switches_take_and_give_one_block`: 전환 10번 50 ms 간격, 그 뒤 생성기마다 30 프레임, 그중 한 프레임은 10틱 늦게. 가상 시계 = 스텝 수 × 기기 스텝 비용 추정 `kCostUs`, 진입 init 은 한 스텝으로 셈):

| 배경 | 스텝 비용(추정) | 11-21 전: 한 그리기 최대 | 11-21 예산: 한 프레임 / 빈 배경 | 11-22: 한 프레임 최대 / 빈 배경 |
|---|---:|---:|---:|---:|
| fish | 0.12 ms | 216 ms | ≤ 22 ms / 0.7 s | 0.12 ms / 0 |
| birds | 0.54 ms | 971 ms | ≤ 22 ms / 3.1 s | 0.54 ms / 0 |
| lenia | 5.0 ms | 1995 ms | ≤ 26 ms / 12 s | 5.0 ms / 0 |
| sand | 0.53 ms | 635 ms | ≤ 22 ms / 2.0 s | 0.53 ms / 0 |
| fire | 8.3 ms | 473 ms | ≤ 30 ms / 2.2 s | 8.3 ms / 0 |

테스트가 보는 것: 진입 T + 40 프레임이 두 번·띠로·통째로·중간에 JSON 파싱을 끼워도 같은 CRC, 같은 ms 다시 그리기는 스텝 없음, 전환마다 블록 받기 1·살아 있는 블록 1, 모든 프레임 스텝 ≤ 1(10틱 늦은 프레임 포함), 떠나면 받기 = 돌려주기·살아 있는 블록 0·`operator new` 0, 메모리 없음 → school 없음·`gen_nomem` 진입당 1. 골든(`make wasmgolden`): 페이스 12개(생성기 7개 포함)를 떠났다가 3,779,000 ms 에 진입해 100 ms 간격 40 프레임 진행한 그림이 native = wasm.

크기(`pio run` + `gate.sh pre`, 네 env PASS. 전은 `5ba6aa5`):

| env | bin | 정적 RAM(/49,152) | 계산형 배경이 보이는 동안 힙 |
|---|---:|---:|---:|
| geekmagic_ultra | 520192 → 520144 (−48) | 48656 → 48676 (+20) | −3,440 B(+ malloc 머리) |
| juzipi_sdpro | 520208 → 520160 (−48) | 48664 | 같음 |
| juzipi_sdpro-first(weather 만) | 453456 → 453696 (+240, `genFace` 가 코어에 듦) | 46688 | 생성기 없음 |
| example_generic | 520224 → 520176 (−48) | 48676 | 같음 |

힙은 실측이 아니라 계산이다: 평소 27 KB·최저 25 KB 에서 보이는 동안 약 23.5 KB·21.5 KB. 기기에서 `heap`·`heap_min`·`gen_nomem` 을 볼 것.

## Open

- 컴포넌트 키 어휘. 지금 키는 `x y w h c h12 size`뿐이다. 새 기능이 자기 키를 원하면 `p0`·`p1`(int16) 두 개를 일반 키로 열지, 기능이 키 이름 표를 주게 할지 정해야 한다. 뒤쪽은 `Item` 크기(16개 × 바이트 수)가 RAM에 든다.
- `datetemp`(날짜 + 기온)와 `status`(Wi-Fi + 예보 나이)는 반은 코어 정보다. weather를 끄면 날짜 한 줄도 사라진다. 코어에 `date` 컴포넌트를 둘지 정해야 한다.
- 스튜디오(wasm)는 `Frame`에 날씨를 직접 넣어 그린다. 기능 상태가 기능 안으로 들어가면 스튜디오가 기능별 "가짜 상태 주입" 훅을 불러야 한다. 훅을 계약에 넣을지 정해야 한다.
- 외부 경로 기능을 `env.BuildSources`로 넣는 방식은 실측하지 않았다. `lib_deps` + 생성된 표는 실측했다(P3, 아카이브여도 들어감).
- 비블로킹 HTTP 는 들어갔다(위 구현 기록). connect 정지(최대 1.5 s)까지 없애려면 비동기 connect 가 필요하다. RTOS 재검토 조건 (a)와 묶인다.
- 플래시 칩의 실제 지우기 수명(Ultra·SD Pro 칩 표기 확인).
- 계약 버전. 외부 기능이 오래된 계약으로 빌드되면 어떻게 막을지. 지금 생각은 `kFeatureApi` 정수 하나를 서술자에 넣고 생성 단계에서 비교하는 것이다.
