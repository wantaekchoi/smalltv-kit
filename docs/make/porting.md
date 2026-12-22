# 새 보드 포팅

ESP8266(4 MB 플래시) + ST7789 240×240 SPI 화면을 쓰는 보드를 이 펌웨어에 더하는 절차입니다. 이 문서만 보고 따라 할 수 있게 썼습니다. ESP32-C2 보드(`boards/juzipi_sdc2/`)는 `.ld` 대신 `partitions.csv`를 두고 복구 모드가 없는 등 이 절차와 다르니 [ADR-0011](../adr/0011-sdc2-stock-slot-and-fs.md)을 보세요. 왜 이렇게 나눴는지는 [ADR-0001](../adr/0001-framework-boundary.md)에 있습니다.

**규칙은 하나입니다. 보드를 더할 때 고치는 것은 `boards/<maker_model>/` 디렉터리 하나와 `platformio.ini`의 env 블록 하나뿐입니다.** `src/`, `lib/`, `scripts/`, `tools/`, `boot.lock`을 고쳐야 할 것 같으면 멈추고 아래 「보드가 바꿀 수 없는 것」을 보세요. 완성된 예는 `boards/example_generic/`(실기 없는 가짜 보드)입니다.

## 1. 보드가 정하는 것 (훅 4개)

| 훅 | 어디에 | 뜻 |
|---|---|---|
| H1 디스플레이 핀 | `board.h`의 `struct Display : DisplayDefaults` | `kCS`는 반드시 씀(`static constexpr int8_t`, CS 선이 없으면 -1). `kDC`(0)·`kRST`(2)·`kBL`(5, LOW에서 켜짐)는 기본값이 있고, 다르면 같은 이름, 같은 타입(`static constexpr uint8_t`)으로 다시 정의 |
| H2 설정 저장소 | `board.h`의 `extern … settingsA, settingsB;`와 `kSettingsReady`, 보드 `.cpp`의 정의 | 설정 레코드 두 벌을 번갈아 쓰는 `FlashPort` 객체 두 개. raw 섹터(`SectorFlash`)면 `SettingsReady::BeforeDisplay`, FS 안의 파일(`FileSector` + `LittleFsOps`)이면 `SettingsReady::AfterFsMount`. |
| H3 FS 포맷 허용 | `board.h`의 `kFsFormatOk` | 쓰기(`PUT /api/screen`, 비행 지도, 설정 파일 저장)가 마운트되지 않는 FS를 포맷해도 되는지. 부팅은 포맷하지 않음. 판매자 FS를 지우면 안 되는 보드만 `false`. ESP8266 보드는 모두 `true`(SD Pro는 ADR-0006), 판매자 볼륨을 같이 쓰는 SDC2만 `false`(ADR-0011). |
| H4 플래시 배치 | 보드의 `.ld` 하나, `board.h`의 `kBinMax` | FS 범위(`_FS_start`/`_FS_end`)와 LAN 업데이트 이미지 상한. `scripts/gate.sh`와 `tools/make_manifest.py`가 이 두 파일에서 직접 읽음. 다른 곳에 사본을 두지 않음. |

`src/board_api.h`가 이 계약의 정의입니다. 코어는 `#include "board.h"`만 하고, env가 `-iquote boards/<이름>`으로 그 보드의 `board.h`를 고릅니다.

## 2. 먼저 알아낼 것

새 보드에서 다음을 확인하세요. 판매자 펌웨어 이미지를 정적으로 분석하거나(TFT_eSPI 초기화 코드의 `pinMode`·`digitalWrite`), 커뮤니티 문서를 보면 됩니다. 근거는 `board.h` 주석에 적어 둡니다(`boards/juzipi_sdpro/board.h` 참고).

1. 디스플레이 CS·DC·RST·백라이트 핀. SPI의 SCK(GPIO14)·MOSI(GPIO13)는 칩이 정하므로 따로 알아낼 필요가 없습니다. 핀을 고를 수 있다면 다음은 피하세요.
   - GPIO12·13·14: HSPI. 화면은 쓰기만 하지만 `SPI.begin()`이 GPIO12(MISO)도 가져갑니다.
   - GPIO6–11: 플래시 칩 선입니다.
   - GPIO0·2·15: 부트 스트랩 핀입니다. 리셋 순간 0·2는 HIGH, 15는 LOW여야 플래시에서 부팅합니다. 코어(`bootPinsHigh`, `src/boot/boot_pins.cpp`)가 부팅 직후와 재시작 전에 GPIO0·2를 HIGH 출력으로 잡습니다. 기본값 DC 0·RST 2와 SD Pro CS 15는 이 레벨과 맞아서 쓸 수 있습니다.
   - GPIO16: 출력으로는 쓸 수 있습니다(`example_generic`의 CS). 다만 인터럽트와 내부 풀업이 없습니다.
2. 플래시 크기. 이 펌웨어는 4 MB를 전제로 합니다(원장 섹터 0x3FA000).
3. 판매자 FS를 남겨야 하는지. 남겨야 하면 판매자 이미지의 FS 범위(시작·끝·블록 크기)를 그대로 써야 하고, 설정은 그 FS 안의 파일로 두며 `kFsFormatOk = false`로 정합니다. SD Pro는 Ultra 배치를 씁니다(ADR-0006). 판매자 FS를 남기는 보드는 ESP32-C2인 SDC2 하나입니다(ADR-0011).
4. 화면 회전·색 반전·MADCTL. 지금 코어는 MADCTL 0x00, INVON, 240×240 고정입니다. 이것이 다른 보드라면 포팅이 아니라 코어 변경이 됩니다(4절).

## 3. 절차

아래 `<b>`는 새 보드 이름입니다. `제조사_모델` 형식의 소문자와 `_`만 씁니다(예: `acme_clock2`). `-`는 쓰지 않습니다. gate는 env 이름에서 첫 `-` 앞부분을 보드 이름으로 읽습니다(`geekmagic_ultra-rehearsal` → `geekmagic_ultra`).

### 3.1 디렉터리 복사

Ultra를 복사하세요. CS 선이 있는 보드는 SD Pro(`kCS = 15`, 첫 설치 한도 `kFirstInstallMax`)를 복사해도 됩니다. 두 보드의 플래시 배치는 같습니다.

```sh
cp -R boards/geekmagic_ultra boards/<b>     # 또는 boards/juzipi_sdpro
rm boards/<b>/boot.lock boards/<b>/*.ld     # 잠금과 ld 는 새로 만든다
```

**보드 디렉터리에는 `board.h`, `.cpp`, `.ld` 하나, `boot.lock`만 둡니다. 하위 디렉터리도 안 됩니다.** 이 디렉터리는 따옴표 include 경로(`-iquote`)에 들어갑니다. 프레임워크 헤더도 따옴표로 include하므로(`WiFiClient.h`의 `#include "Arduino.h"`), 여기 `Arduino.h` 같은 이름의 파일이 있으면 프레임워크 것을 대신합니다. 잠긴 복구 경로 파일도 예외가 아닙니다. `gate.sh pre`는 다른 파일을 찾으면 실패합니다. 꺾쇠 include(`<Updater.h>`)는 가로채지 못합니다(실측, ADR-0001 「구현」).

### 3.2 `.ld` (H4)

`~/.platformio/packages/framework-arduinoespressif8266/tools/sdk/ld/eagle.flash.4m*.ld` 중 FS 크기가 맞는 것을 `boards/<b>/eagle.flash.4mXm.<b>.ld`로 복사하세요. **파일 이름에 `eagle.flash.4m`이 들어가야 합니다.** 플랫폼이 이 이름에서 플래시 크기를 읽고, 이름이 다르면 `elf2bin.py: invalid choice: '1019K'`로 빌드가 실패합니다. 디렉터리에는 `.ld`를 하나만 둡니다.

`_FS_start`·`_FS_end`(그리고 같은 값의 `_SPIFFS_*`)를 정합니다. 지켜야 할 것:

- 0x3FA000(부트 원장)은 FS 밖이어야 합니다. `gate.sh pre`가 검사합니다.
- 0x3FB000부터는 EEPROM·RF 보정·SDK Wi-Fi 영역입니다. FS가 넘어가면 안 됩니다(코어 기본 ld도 0x3FA000에서 끝납니다).
- ld의 값은 플래시 오프셋에 0x40200000을 더한 주소입니다(`_FS_end = 0x405F8000`은 오프셋 0x3F8000).
- `_FS_start`·`_FS_end`는 `_FS_block`(코어 ld는 0x2000) 경계에 둡니다. LittleFS는 `(_FS_end − _FS_start) ÷ _FS_block`의 몫만큼만 블록을 씁니다(`LittleFS.h`의 `block_count = _size / _blockSize`). 나머지가 있으면 끝의 자투리는 아무도 쓰지 않는 채 FS 범위 안에 남습니다. 코어 ld 세 개(4m1m·4m2m·4m3m)는 모두 블록 수가 정수로 떨어집니다.
- raw 섹터 설정을 쓰면 그 두 섹터도 FS 밖에 있어야 합니다. 복사한 코어 ld는 FS가 0x3FA000(원장 바로 앞)에서 끝나 빈 섹터가 없습니다. 그래서 `_FS_end`와 `_SPIFFS_end`를 블록 단위로 내려 자리를 만듭니다. 0x2000 블록 하나를 내리면(0x405FA000 → 0x405F8000) 0x3F8000·0x3F9000 두 섹터가 빕니다. Ultra와 `example_generic`이 이렇게 합니다.
- 판매자 FS를 남기는 보드는 판매자 이미지의 값을 그대로 씁니다. 한 블록이라도 다르면 마운트되지 않습니다.
- raw 섹터 설정(`kSettingsA`·`kSettingsB`)은 각각 4 KiB 정렬이고, FS 밖이고, 원장(0x3FA000)이 아니고, 0x3FB000 아래이며, 서로 달라야 합니다. `gate.sh pre`가 `board.h`에서 읽어 검사합니다.

파일 맨 위 주석에는 플래시 지도를 적어 두세요(Ultra ld 참고).

### 3.3 `board.h`

```cpp
#pragma once
// <제조사 모델>, env:<b>. 핀 근거: ...
#include "board_api.h"
#include "hal/esp8266/sector_flash.h"       // 파일 방식이면 "file_sector.h"
namespace board {
struct Display : DisplayDefaults {
  static constexpr int8_t kCS = 15;      // -1 = CS 선 없음
  // static constexpr uint8_t kRST = 4;  // 기본값(DC 0, RST 2, BL 5)과 다를 때만
};
static constexpr uint32_t kSettingsA = 0x3F8000, kSettingsB = 0x3F9000;   // raw 섹터 방식만. 한 줄, 이 형식
extern SectorFlash settingsA, settingsB;  // 파일 방식이면 extern FileSector settingsA, settingsB;
static constexpr SettingsReady kSettingsReady = SettingsReady::BeforeDisplay;
static constexpr bool kFsFormatOk = true;
static constexpr uint32_t kBinMax = 1000000;
}  // namespace board
```

- `kBinMax`와 `kSettingsA`/`kSettingsB`는 위 예처럼 줄 맨 앞에 `static constexpr uint32_t …`로, 10진수나 0x16진수로 씁니다. `gate.sh`와 `make_manifest.py`가 같은 정규식으로 이 줄을 읽습니다. 주석 안의 값은 읽지 않습니다.
- `kBinMax` 정하기: `gate.sh pre`가 `firmware.bin` ≤ `kBinMax`를 보고, LAN 업데이트(`src/net/lan_update.cpp`)는 manifest 크기가 `kBinMax`를 넘으면 거절합니다. 그래서 기기에서 돌고 있는 이미지와 새 이미지가 둘 다 `kBinMax` 이하입니다. 새 이미지는 코어 `Updater::begin`(U_FLASH)이 FS 시작 바로 아래에 받습니다. 두 이미지를 각각 4 KiB로 올린 크기의 합이 FS 시작 오프셋을 넘으면 `begin`이 실패합니다. 따라서 규칙은 이 두 줄입니다.
  - `2 × (kBinMax를 4 KiB로 올림) ≤ FS 시작 오프셋`. 즉 `kBinMax ≤ FS 시작 오프셋 ÷ 2`(4 KiB 단위로 내림).
  - `kBinMax ≤ 1044464`(스케치 최대, `platformio.ini`의 `board_upload.maximum_size`).

  Ultra와 SD Pro는 FS 시작 0x200000이라 앞 줄의 상한이 0x100000이고 둘째 줄이 더 작습니다. 그래서 1000000을 씁니다. 복구 `/update`는 이 값을 쓰지 않습니다(`ESP.getFreeSketchSpace()`, 4절).
- `kFirstInstallMax`(선택): 판매자 펌웨어로 첫 설치를 할 때의 상한입니다. 판매자 펌웨어의 Updater가 우리 이미지를 **판매자** FS 시작 아래에 받으므로 `판매자 FS 시작 − (판매자 스케치 크기를 4 KiB로 올림)` 이하여야 합니다. 있으면 첫 설치 환경 `[env:<보드>-first]`(기능을 줄인 목록)를 두고, `gate.sh pre`는 그 환경에서만 `firmware.bin` ≤ 이 값을 봅니다. 다른 환경은 새 배치에서 도는 기기의 업데이트 이미지라 `kBinMax`만 봅니다. SD Pro는 판매자 FS 시작이 0x100000이라 0x7E000을 씁니다(판매자 스케치 ≤ 0x82000 가정, `SDPro_V1.0.6`은 488,304 B). 넘으면 작은 로더 이미지를 먼저 올려야 합니다(ADR-0006).

### 3.4 보드 `.cpp` (H2)

raw 섹터(Ultra 방식):

```cpp
#include "board.h"
SectorFlash board::settingsA(board::kSettingsA), board::settingsB(board::kSettingsB);   // 주소는 board.h 상수로만
```

FS 안의 파일(`kSettingsReady = SettingsReady::AfterFsMount`). 판매자 FS를 남겨야 하는 보드용이고, 지금은 SDC2(`boards/juzipi_sdc2/board.cpp`)만 이 방식을 씁니다(ADR-0011):

```cpp
#include "board.h"
#include "net/littlefs_ops.h"
static LittleFsOps g_fs;
FileSector board::settingsA(g_fs, "/smalltv-set.a", "/smalltv-set.tmp"), board::settingsB(g_fs, "/smalltv-set.b", "/smalltv-set.tmp");
```

두 객체의 클래스는 `FlashPort`를 상속하기만 하면 됩니다. 코어(`src/app/normal.cpp`)가 `SettingsStore g_store(board::settingsA, board::settingsB)`로 묶습니다. 생성자에서는 플래시를 건드리지 마세요(정적 초기화 중에 만들어집니다). 보드 디렉터리의 `.cpp`는 env의 `build_src_filter`로 빌드에 들어가고, 다른 보드의 것은 링크되지 않습니다. `SectorFlash`에 숫자 주소를 직접 쓰면 `gate.sh pre`가 실패합니다(상수만 검사하기 때문입니다).

### 3.5 `platformio.ini`

env 블록 하나를 더하고, 다른 줄은 고치지 마세요. 자리는 마지막 보드 env(지금은 `[env:example_generic]`) 뒤, `[env:native]` 앞입니다. 위에 `;` 주석 한 줄로 어떤 보드인지 적습니다. 순서는 빌드에 상관없지만(`Makefile`는 `custom_board`가 있는 env를 순서와 상관없이 모읍니다), 보드 env를 한곳에 모아 둡니다.

```ini
[env:<b>]
extends = kit
custom_board = <b>
board_build.ldscript = ${kit.custom_kit_dir}/boards/<b>/eagle.flash.4mXm.<b>.ld
```

`[kit]`이 `custom_board`로 `-iquote boards/<b>`와 `build_src_filter`를 만듭니다. `make boards`와 CI는 `custom_board`가 있는 env를 모두 빌드하므로 따로 등록할 필요가 없습니다.

### 3.6 잠금 (I4)

보드의 `.ld`는 복구 경로의 일부라서 잠가야 합니다. 잠금 파일은 보드 디렉터리 안에 만들어집니다.

```sh
ENV_NAME=<b> scripts/gate.sh lock
```

`boards/<b>/boot.lock`이 생깁니다. 이 명령은 루트 `boot.lock`도 다시 쓰지만 코어 파일을 고치지 않았다면 내용이 같습니다. `git status`에 루트 `boot.lock`이 바뀌었다고 나오면 코어를 건드린 것이니 되돌리세요.

**새 보드의 첫 잠금에는 ADR이 필요 없습니다.** 명령 끝에 `Write an ADR for why the recovery path changed.`가 찍히지만, 새 보드의 잠금은 기존 복구 경로를 바꾸지 않습니다. ADR이 필요한 때는 이미 있는 잠금이 바뀔 때입니다. 루트 `boot.lock`, 다른 보드의 `boards/*/boot.lock`, 그리고 나중에 이 보드의 `.ld`를 고쳐 다시 잠글 때가 그렇습니다(ADR-0001 I4).

### 3.7 빌드와 검사

처음 한 번은 `secrets.env`와 `location.env`를 만들어야 합니다. 예시 파일을 그대로 복사하면 빌드가 `secrets.py: RECOVERY_AP_PASS is an example value`로 멈춥니다. 예시 비밀번호는 공개된 값이기 때문입니다. 기기에 올릴 이미지라면 `RECOVERY_AP_PASS`·`SETUP_AP_PASS`에 실제 값을 넣으세요. 빌드만 확인할 때는 예시 값 그대로 `ALLOW_DUMMY_PASS=1`을 붙이면 되고, 그 이미지는 기기에 올리지 않습니다.

```sh
cp secrets.env.example secrets.env; cp location.env.example location.env
ALLOW_DUMMY_PASS=1 pio run -e <b>      # 빌드 확인용. 실제 값을 넣었다면 ALLOW_DUMMY_PASS 없이
ENV_NAME=<b> scripts/gate.sh pre        # 통과 / pre: PASS 가 나와야 한다
make boundary                           # 코어에 보드 매크로·이름·플래시 주소가 없는지
git status --short                      # boards/<b>/, platformio.ini, docs/reference/boards.md 만 보여야 한다
```

`gate.sh pre`가 보는 것: 코어·보드 해시 잠금, IRAM ≤ 32768, data+rodata+bss ≤ 49152, `firmware.bin` ≤ `kBinMax`(`<보드>-first` 환경이면 `kFirstInstallMax`도), 첫 바이트 0xE9, `.gz` 없음, ELF의 `_FS_end`가 보드 `.ld`와 같은지, 원장 섹터가 FS 밖인지, raw 설정 섹터 겹침(3.2), 보드 디렉터리에 다른 파일이 없는지(3.1), 복구가 kit의 raw 핸들러인지.

RAM이 묶는 한도입니다. 두 ESP8266 실기 보드의 여유는 1 KB 남짓이라([budgets.md](../reference/budgets.md) 「지금 크기」), 보드 `.cpp`에 큰 버퍼를 두면 안 됩니다.

### 3.8 보드 표

[boards.md](../reference/boards.md)의 보드 표에 한 줄을 더하세요(보드, env, 디렉터리). 보드를 더하면서 코어 밖에서 고치는 문서는 이것 하나뿐입니다.

### 3.9 기기에 처음 올리기

[flash it](../start/flash.md)의 「3. Put the image on」을 따라, 판매자 업데이트 페이지에 raw `firmware.bin`을 올립니다. 올리기 전에 판매자 이미지와 설정을 백업해 두세요. 이 기기들은 대개 시리얼이 없어서, 잘못 올리면 돌아올 길은 복구 AP뿐입니다. 첫 부팅에서 화면이 켜지고 `http://<기기 주소>/api/diag`가 답하면 다음을 차례로 확인합니다. 짧은 부팅 세 번 뒤 `SmallTV-Recovery` AP가 뜨는지, 복구 `/update`가 `.gz`를 거절하는지, `scripts/lan-update.sh`로 올라가는지. 판매자 FS를 남기는 보드라면 순정으로 되돌릴 수 있는지도 봐야 합니다.

## 4. 보드가 바꿀 수 없는 것

다음은 코어가 지키는 불변식이거나 아직 훅이 아닌 값입니다. 새 보드에서 이 값이 달라야 한다면, 보드 디렉터리에서 우회하지 말고 ADR-0001을 고쳐 훅으로 올리세요(ADR-0001 Decision 1).

- 부트 원장 섹터 0x3FA000(`src/app_main.cpp`, 잠금 파일). 짧은 부팅 3번이면 복구.
- 백라이트가 LOW에서 켜지는 것(active-low). 핀은 H1 `kBL`로 보드가 정하고, 복구 경로(`src/app_main.cpp`)도 부팅 직후 그 핀을 HIGH로 꺼 둡니다(`docs/adr/0002-backlight-pin.md`). HIGH에서 켜지는 백라이트라면 코어를 바꿔야 합니다.
- 복구 모드도 화면을 켭니다(`src/boot/recovery.cpp`, `docs/adr/0004-recovery-screen-qr.md`). H1 핀이 틀리면 복구 AP와 `/update`는 뜨지만 접속 QR이 안 보입니다. 짧은 부팅 세 번을 확인할 때 화면에 QR이 나오는지도 보세요.
- 복구 AP 이름·동작, raw 0xE9 이미지만 받는 것, 복구에서 받는 크기(`ESP.getFreeSketchSpace()`, ld가 정합니다).
- 화면 240×240 ST7789, MADCTL 0x00, INVON, SPI 40 MHz(`SPI_HZ`), 백라이트 첫 밝기 160.
- 키 입력 없음.

## 5. 하지 말 것

- 코어 파일에 `#ifdef`나 보드 이름, 플래시 주소를 넣지 않습니다. `make boundary`(`scripts/boundary.sh`)가 찾으면 실패합니다.
- `kBinMax`나 FS 끝 주소를 `gate.sh`, `make_manifest.py`, CI에 옮겨 적지 마세요. 그 도구들은 보드 디렉터리에서 바로 읽습니다.
- 다른 보드의 `boot.lock`이나 `.ld`는 건드리지 않습니다.
- 보드 디렉터리에 `board.h` 말고 다른 헤더를 두지 않습니다(3.1).
- 보드 `.cpp`에는 아무 코드나 링크될 수 있고, gate는 위 규칙만 검사합니다. 코어를 대신하는 코드는 넣지 마세요.
- 실제 비밀번호·토큰·기기 주소·좌표를 커밋하지 않습니다. `secrets.env`·`location.env`는 `.gitignore`에 들어 있고, 저장소에는 `*.example`만 있습니다.
