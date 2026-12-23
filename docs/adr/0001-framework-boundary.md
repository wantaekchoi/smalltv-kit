# ADR-0001: 코어와 보드 훅의 경계

Status: accepted (2026-11-18 사용자 승인, 2단계 구현은 아래 「구현」 절)

> 2026-12-23 덧붙임: Decision 5 가 범위 밖으로 둔 다른 칩은 [ADR-0011](0011-sdc2-stock-slot-and-fs.md)이 ESP32-C2 보드로 더했다(`src/hal/esp32/`). 그 보드는 `.ld` 대신 `partitions.csv` 를 두고 `kFsFormatOk = false` 다. 지금 절차는 [porting.ko.md](../make/porting.ko.md)를 본다.

## Context

이 저장소(smalltv-kit)는 smalltv 펌웨어에서 떼어 낸, 다른 ESP8266 보드로 옮길 수 있는 배포판이다(MIT). 원본 smalltv 저장소는 따로 남는다(라이선스·코드 모두). 아래 파일:줄과 커밋은 모두 원본 smalltv 기준이다. 실측은 원본 저장소의 경계 조사(기준 `d0b1781`)에 있다. 이 ADR은 그 실측 가운데 결정에 쓰는 사실만 옮긴다.

- 두 보드에서 실제로 갈린 것은 네 가지다. 디스플레이 CS 핀, 설정 저장 백엔드와 그 준비 시점, FS 포맷 허용, 플래시 배치(ld·FS 범위·이미지 상한). 핀 DC/RST/BL, 백라이트 첫 밝기, MADCTL(회전), INVON, SPI 클럭, 화면 크기는 두 보드가 같다. 키 입력은 두 보드 모두 없다(조사 표 #1-#11, #28).
- 갈린 것 가운데 셋은 코어 파일 안의 `#ifdef BOARD_STOCK_FS`로 구현돼 있다: `src/app/normal.cpp:44,358,366`, `src/net/screen_api.cpp:66,174`. 보드 헤더 선택도 `include/board.h:5`의 `#if/#else`다. 그래서 지금은 보드를 하나 추가할 때마다 코어 diff가 생긴다. SD Pro를 추가한 `36d6f3c`는 코어 쪽 파일 3개를 고쳤다.
- 이미지 상한 같은 보드 상수는 세 곳에 사본이 있다: `include/board_*.h`, `scripts/gate.sh:23-24`, `tools/make_manifest.py:15`.
- 묶는 한도는 RAM이다. `gate.sh` 예산 `data+rodata+bss` 49152 B 가운데 여유가 Ultra 1580 B, SD Pro 1524 B다.
- 빌드 옵션은 `-fno-rtti`(`platformio.ini:15`)다. RTTI를 끄면 `dynamic_cast`와 `typeid`는 못 쓰지만 가상 함수는 쓸 수 있다. 실제로 `FlashPort`(`lib/core/src/flash_port.h:5`)가 이미 가상 인터페이스이고, 구현체가 둘(`SectorFlash`, `FileSector`)에 테스트 가짜도 있다.
- `d70f778`: LittleFS를 include하는 새 .cpp를 만들자 링크 순서가 바뀌었고 Ultra 이미지의 코드가 움직였다.

## Decision

1. **경계 기준.** 두 실기에서 갈린 것만 보드 훅으로 만든다. 나머지는 코어다. 세 번째 보드에서 실제로 갈리는 값이 나오면 그때 훅으로 올린다. 그 판단은 이 ADR을 고쳐서 기록한다.
2. **훅은 네 개다.**
   - H1 `display` 핀: CS. DC/RST/BL은 코어 기본값으로 두고, 보드가 덮어쓸 수 있게 한다.
   - H2 설정 저장소: `FlashPort&` 두 개를 돌려준다. 저장소가 언제 준비되는지(디스플레이 전인지, FS 마운트 후인지)도 훅이 알려 준다.
   - H3 FS 포맷 허용 여부: `constexpr bool`.
   - H4 플래시 배치: ld 파일, `_FS_end` 기대값, LAN 이미지 상한. **정본은 보드 디렉터리 하나에만 둔다.** `gate.sh`, `make_manifest.py`, CI는 그 정본에서 값을 읽고 사본을 두지 않는다.
3. **구현 방식은 컴파일 시점 선택으로 한다.** 보드는 디렉터리 하나다(예: `boards/<maker_model>/`). env는 `-I boards/<name>`과 그 보드의 ld만 지정한다. 코어는 `#include "board.h"`만 쓴다. 보드 헤더가 상수를 정의하고, 보드 .cpp가 훅 함수를 정의한다. 링크에는 env가 고른 보드 디렉터리 하나만 들어간다. 코어 파일에는 `BOARD_*` 전처리 분기를 두지 않는다.
   - 구현에서 두 가지가 바뀌었다(아래 「구현」). include 경로는 `-I`가 아니라 `-iquote`이고, H2는 훅 함수가 아니라 보드 `.cpp`가 정의하는 객체 `settingsA`·`settingsB`다. 위 문장은 결정 당시 그대로 둔다.
4. **이미 있는 가상 인터페이스 `FlashPort`는 그대로 둔다.** H2는 "어떤 `FlashPort` 구현을 쓸지"를 컴파일 시점에 고르는 훅이다. 새 가상 계층은 만들지 않는다.
5. 칩 수준 HAL(`src/hal/esp8266/`, `bootPinsHigh`의 GPIO0/2, `ADC_MODE`)은 이번 범위 밖이다. 다른 칩으로 옮기는 작업은 이 ADR에서 다루지 않는다.

## Invariants

다음은 코어가 지킨다. 보드 훅은 이것을 바꾸지 못한다. 각각에 대해 gate가 검사한다.

- I1 부트 원장(ADR-0002, 0014): 섹터 하나, 짧은 부팅 3번이면 복구로 간다, 남의 데이터 위에서는 새로 시작한다. 보드는 원장 섹터를 FS 범위와 설정 섹터 밖에 둬야 한다. **이 조건을 검사하는 장치는 아직 없다.** 지금 gate는 `_FS_end` 값만 비교한다. 원장 주소가 FS 범위에 들어가는지 검사하는 항목을 `gate.sh pre`에 더한다.
- I2 복구 AP(ADR-0003): STA·설정·디스플레이 없이 `SmallTV-Recovery` AP와 `/update`만 연다. 보드 분기는 두지 않는다.
- I3 raw 이미지만(ADR-0004): 첫 바이트가 0xE9인지 판정하는 코드(`imageHeaderOk`)는 보드와 무관하다. 보드가 주는 것은 크기 상한뿐이다(H4).
- I4 `boot.lock`: 복구 경로 파일과 **각 보드의 ld**가 잠금 대상이다. 잠금을 갱신할 때는 ADR을 함께 쓴다(`gate.sh:6`). 새 보드의 `boards/<이름>/boot.lock`을 처음 만드는 것은 갱신이 아니다. 기존 잠금을 바꾸지 않으므로 ADR 없이 한다(`docs/make/porting.ko.md` 3.6).

## Alternatives

- **가상 함수(`class Board`, 런타임 다형성).** `-fno-rtti`에서도 동작한다. 하지만 객체마다 vptr 4 B가 RAM에 든다. vtable은 flash에 놓인다(이 코어의 기본값 `VTABLES_IN_FLASH`). 더 큰 손해는 지금 컴파일러가 접는 분기(`board::kCS >= 0`, `st7789.cpp:46`)와 상수 인라인이 사라진다는 점이다. 구현체가 보드마다 한 개씩만 빌드되므로 런타임 선택으로 얻는 것이 없다. 채택하지 않는다. 증가분이 정확히 얼마인지는 실측하지 않았다.
- **지금 방식 유지(`board.h`의 `#if` 체인 + 코어 안의 `#ifdef`).** 보드가 둘일 때는 가장 짧다. 하지만 보드가 늘 때마다 코어 diff가 생긴다. 완료 기준 ①을 만족하지 못한다.
- **CRTP·템플릿 보드 파라미터.** 크기 비용은 컴파일 시점 선택과 같다. 대신 코어 전체가 템플릿이 된다. 같은 결과를 더 어려운 코드로 얻으므로 채택하지 않는다.

## 완료 기준

다섯 가지를 모두 만족하면 Status를 accepted로 바꾼다.

1. **코어 diff 없이 세 번째 가짜 보드가 빌드된다.** 예를 들어 `boards/fake_board/`(핀·ld·상한이 다른 값)와 env 하나를 추가한다. 그 커밋의 `git diff --stat -- lib/core src include/board.h`가 비어 있어야 하고, `pio run -e fake_board`와 `gate.sh pre`가 통과해야 한다.
2. **두 실기에서 회귀가 같다.** Ultra와 SD Pro 각각에서 `gate.sh pre`가 PASS하고, `gate.sh judge`의 판정이 리팩터링 전과 같다. 실기로 확인할 항목은 다음과 같다. 정상 부팅, 짧은 부팅 3회 뒤 복구 AP, 복구 `/update`에서 .gz 거부, LAN 업데이트. (원래 있던 "SD Pro에서 판매자 FS 보존"은 뺐다. 소유자 결정 2026-11-18: "순정 덮어 써도 된다했잖아 / 우리도 필요하면 파일시스템 만들지". SD Pro도 Ultra처럼 `kFsFormatOk = true`다.)
3. **메모리 맵이 늘지 않는다.** 두 env 모두 `pio run -t size`의 text·data·bss와 `gate.sh`의 iram, data+rodata+bss, bin이 기준선(원본 저장소의 경계 조사 3절) 이하여야 한다. Ultra의 `_FS_end`, 원장·설정 섹터 주소는 그대로다.
4. **맥락 없는 에이전트가 문서만 읽고 포팅한다.** 저장소 문서(포팅 안내 + 이 ADR)만 받은 새 에이전트가 기준 ①의 가짜 보드를 코어 diff 없이 만들어 내야 한다. 시도 기록을 남긴다.
5. **라이선스: 이 배포판은 MIT**(`LICENSE`). 원본 smalltv 는 all rights reserved 그대로다. 원본에서 가져오는 서드파티(DOSGothic MIT, QR-Code-generator MIT, OSM ODbL)는 `licenses/` 로 같이 옮겨 표기 의무를 지킨다.

## Consequences

- 보드를 추가할 때 건드리는 것은 보드 디렉터리 하나와 `platformio.ini`의 env 하나다. CI 목록도 정본에서 만들면 같은 범위 안에 든다.
- `src/app_main.cpp`(원장 주소 `:9`, 백라이트 핀 `:10`)는 `boot.lock` 안에 있다. 이 파일에서 보드 값을 읽게 바꾸면 relock이 필요하고, 그와 함께 이 ADR을 accepted로 바꿔야 한다. 두 값은 두 보드에서 같다. 그래서 1차 리팩터링에서는 이 파일을 그대로 두는 쪽이 안전하다.
- 파일을 옮기다 링크 순서가 바뀌면 Ultra 이미지가 달라질 수 있다(`d70f778`). 그래서 기준 ③은 크기만이 아니라 `boot.lock` 해시로도 확인한다.

## 구현 (2단계, 브랜치 `stage2-boards`)

- 계약은 `src/board_api.h`, 절차는 `docs/make/porting.ko.md`. 보드 디렉터리 = `board.h` + `.cpp` 하나 + `.ld` 하나 + 그 `.ld`의 잠금 `boot.lock`. env는 `extends = kit`, `custom_board`, `board_build.ldscript` 세 줄이다. `[kit]`이 `custom_board`로 `-iquote <프로젝트>/boards/<이름>`과 `build_src_filter`를 만든다.
- H1: `struct Display : DisplayDefaults`. DC/RST/BL 기본값은 코어에 있고 보드가 같은 이름으로 덮어쓴다. kBlOn·MADCTL·INVON은 두 보드에서 같아서 `st7789.cpp`의 코어 상수로 옮겼다.
- H2: 함수가 아니라 객체다. `board.h`가 `extern <FlashPort 하위 클래스> settingsA, settingsB;`를 선언하고 보드 `.cpp`가 정의한다. 처음에는 `FlashPort& settingsA()` 함수로 만들었는데 Ultra text가 +52 B, RAM이 +12 B 늘었다. 객체로 바꾸자 `SettingsStore`가 주소를 컴파일 시점에 묶어서 증가분이 거의 사라졌다. raw 섹터 보드는 주소를 `board.h`의 `kSettingsA`·`kSettingsB` 상수로 내보내고 `.cpp`는 그 상수로만 만든다. 준비 시점은 enum `SettingsReady { BeforeDisplay, AfterFsMount }`이다(Open의 두 번째 질문). `LittleFsOps` 구현은 링크 순서 때문에 `screen_api.cpp`에 그대로 두었다. 쓰지 않는 보드에서는 `--gc-sections`가 버린다.
- H3: `constexpr bool kFsFormatOk`. H2와 합치지 않았다(Open의 첫 번째 질문). 동작이 둘이기 때문이다.
- H4: `.ld` 파일 이름은 `eagle.flash.4m…`을 유지해야 한다. 플랫폼(`builder/main.py` `_parse_ld_sizes`)이 이름에서 플래시 크기를 읽고, `board.ld`로 바꾸면 `elf2bin.py`가 `'1019K'`로 실패한다. 그래서 env가 ld 경로를 직접 적는다. `gate.sh`는 `kBinMax`를 보드 `board.h`에서, `_FS_end`를 보드 디렉터리의 `.ld` 하나에서 읽는다. `make_manifest.py`는 `kBinMax`를 읽는다. 셋 다 사본이 없다. 두 도구는 줄 맨 앞의 `static constexpr uint32_t kBinMax = <수>;`만 같은 정규식으로 읽고, 주석 줄은 읽지 않는다. env 이름에서 첫 `-` 앞부분이 보드 이름이다. 도구에는 기본 보드가 없다. `gate.sh pre/lock`과 `lan-update.sh`는 `ENV_NAME`이, `make_manifest.py`는 BIN 경로가 꼭 있어야 한다.
- I1: `gate.sh pre`에 원장 섹터 검사를 더했다. 원장 섹터(`src/app_main.cpp`의 `kLedgerSector`)가 ELF의 `[_FS_start, _FS_end)`와 겹치면 실패한다. `gate_selftest.sh`에 경우 3개를 더했다. H2 검사도 더했다. raw 설정 섹터는 4 KiB 정렬, FS 밖, 원장 아님, 0x3FB000(EEPROM·RF·SDK) 아래, 둘이 서로 달라야 한다. 리뷰에서 재현한 경우(`example_generic`의 `kSettingsA = 0x3FA000`)는 이제 FAIL이고, `.cpp`에 `SectorFlash board::settingsA(0x3FA000)`처럼 숫자를 쓰는 우회도 FAIL이다. 이 검사는 관례 수준이다. 다른 이름의 상수나 계산식으로 주소를 넘기면 잡지 못한다. selftest는 가짜 보드 디렉터리 `boards/zz_gate_selftest`를 만들어 쓰고 끝나면 지운다.
- I4: 잠금을 둘로 나눴다. 코어 16개 파일은 루트 `boot.lock`, 각 보드의 `.ld`는 `boards/<이름>/boot.lock`이다. 보드를 하나 더해도 루트 잠금이 바뀌지 않는다. 원본의 18개 해시는 값이 모두 그대로이고, ld 두 개의 경로만 바뀌었다.
- 보드 디렉터리와 include: 처음의 `-Iboards/<이름>`은 보드 디렉터리가 `<Updater.h>`·`<Arduino.h>`를 가로챌 수 있게 했다(잠긴 `raw_upload.cpp`·`app_main.cpp`도 해당). `-iquote`로 바꾸고 example_generic에서 깨끗한 빌드로 실측했다. `-I`일 때는 보드 디렉터리의 가짜 `Arduino.h`가 쓰였다. `-iquote`에서는 가짜 `Updater.h`가 쓰이지 않았다(`raw_upload.cpp`의 `<Updater.h>`, 빌드 성공). 그래도 가짜 `Arduino.h`는 여전히 쓰였다. 프레임워크가 따옴표로 include하기 때문이다(`WiFiClient.h`의 `#include "Arduino.h"`). 그래서 `gate.sh pre`가 보드 디렉터리에 `board.h`, `*.cpp`, `.ld`, `boot.lock` 말고 다른 파일이나 하위 디렉터리가 있으면 실패한다. 보드의 `board.h`에 `#error`를 넣으면 빌드가 그 `#error`로 멈추므로, `"board.h"`는 보드 것이 쓰인다.
- 한계: 보드 `.cpp`는 원래 아무 코드나 링크될 수 있다(전역 생성자, 코어 함수와 같은 이름의 정의 등). gate는 파일 이름, 설정 주소, 잠금, ELF 기호 몇 개만 본다. 보드 코드 검토는 사람이 한다.
- CI: `make boards`가 `custom_board`가 있는 env를 모두 빌드하고 각각 `gate.sh pre`를 돌린다. 산출물로 모든 보드의 `firmware.bin`을 올린다. 그 전에 `make boundary`(`scripts/boundary.sh`)가 코어(`src lib scripts tools test`, Makefile, CI)를 검사한다. `BOARD_` 매크로, `boards/` 아래 보드 이름, `src lib`의 플래시 주소 리터럴(0x3Fxxxx, 0x403…–0x405…)이 있으면 실패한다. 잠금 파일은 relock 때만 바뀌므로 검사에서 뺀다.
- 원본과 다른 점: 비행 릴레이 호스트를 `FLIGHT_HOST`(secrets.env)로 뺐다. 원본은 개인 도메인을 하드코딩했다. 비어 있으면 토큰도 비운 것으로 보고 화면을 끈다.
- 기준 ③: 원본 `d0b1781`과 보드 분리 브랜치(리뷰 반영 시점)를 둘 다 커밋된 깨끗한 트리(GIT_REV에 `+` 없음)에서 `.pio/build/<env>`를 지우고 빌드했다. secrets는 CI 더미(`ci-dummy-pass`/`ci-dummy-setup`, FLIGHT_* 없음, LAT/LON 0), 두 트리에서 파일 해시가 같다. 앞서 적은 수치(Ultra RAM 47540, flash +20 B 등)는 커밋 전 dirty 빌드 값이라 이 표로 바꾼다.

  | env | | PIO RAM | PIO Flash | text | data | bss | bin |
  |---|---|---|---|---|---|---|---|
  | geekmagic_ultra | d0b1781 | 47544 | 466703 | 464983 | 1780 | 40656 | 470848 |
  | | 보드 분리 | 47528 | 466719 | 464999 | 1780 | 40656 | 470864 |
  | | 차이 | **−16** | +16 | +16 | 0 | 0 | +16 |
  | juzipi_sdpro | d0b1781 | 47608 | 467335 | 465611 | 1784 | 40680 | 471488 |
  | | 보드 분리 | 47596 | 467339 | 465611 | 1788 | 40680 | 471488 |
  | | 차이 | **−12** | +4 | 0 | +4 | 0 | 0 |

  PIO RAM은 `gate.sh`의 data+rodata+bss와 같은 값이다(예산 49152, 둘 다 통과). RAM이 준 것은 릴레이 URL에서 개인 도메인이 빠진 몫(rodata −16)이다. Ultra text +16 B는 보드 `.cpp`의 정적 초기화 함수가 따로 생긴 비용이다(+31, `normal.cpp` 쪽 −23, 나머지는 코드 이동). SD Pro data +4 B는 기호 크기가 같으므로(nm 비교, `g_fsOps`→`g_fs` 4 B 그대로) 섹션 정렬 패딩으로 본다. 엄밀히 보면 기준 ③("text·data 이하")을 Ultra text 16 B, SD Pro data 4 B만큼 넘는다. 묶는 한도인 RAM은 줄었다. 주신 기준선(Ultra 47572/466843, SD Pro 47628/467475)은 실제 secrets로 잰 값이라 이 비교에는 쓰지 않았다.
- 잠금 파일 안의 주석 두 곳(`src/hal/esp8266/sector_flash.cpp:5`의 `ld/…` 경로, SD Pro `.ld` 3행의 `BOARD_STOCK_FS`)은 옛 이름을 가리킨다. 해시를 그대로 두려고 고치지 않았다. 다음 relock(`docs/adr/0002-backlight-pin.md`) 때 고쳤다. `src/display/st7789.h:4`의 낡은 핀 주석은 잠금 파일이 아니어서 고쳤다. SD Pro의 "Not flashed yet" 문구는 ADR-0014에 맞춰 지웠다.
- `app_main.cpp`(원장 주소, 백라이트 핀 5)는 Consequences대로 손대지 않았다. 백라이트 핀은 뒤에 H1 `kBL`로 옮겼다(`docs/adr/0002-backlight-pin.md`).

- 원본 이력의 개인 정보: 초기 실측 문서에 기기 IP 끝자리가 있던 이력은 공개 전에 커밋 하나로 합치며 없앴다.

## Open

- 가상 함수와 컴파일 시점 선택의 실제 크기 차이는 실측하지 않았다. 함수 훅과 객체 훅의 차이(위 H2)가 간접 근거다.
- 완료 기준 ②(실기 회귀)는 아직 하지 않았다.
- 완료 기준 ④는 2026-11-18에 했다. 저장소 문서만 받은 새 에이전트가 `boards/fake_board/`(핀 CS 15·DC 4·RST 16·BL 12, FS 끝 0x3F6000, 설정 섹터 0x3F6000·0x3F7000, `kBinMax` 0x78000)를 만들었다. 코어 diff 없이 `pio run -e fake_board`, `gate.sh pre`, `make boundary`가 통과했다. 그때 짐작해야 했던 일곱 곳(첫 잠금과 ADR, Decision 3, FS 정렬, 핀, env 위치, `kBinMax` 규칙, `gate.sh` 주석)은 `docs/make/porting.ko.md`와 이 문서에 보강했다.
