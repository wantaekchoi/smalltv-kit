# ADR-0006: SD Pro 플래시 배치를 Ultra 와 같게

Status: accepted (2026-11-18)

## 왜

SD Pro 는 판매자 LittleFS 볼륨을 마운트하려고 코어 4m3m 배치를 그대로 썼다(ADR-0013). FS 가 0x100000–0x3F9FFF 이고, 설정은 그 안의 파일(`/smalltv-set.a`·`.b`, `FileSector`)이었고, LAN 업데이트 이미지 상한 `kBinMax` 는 0x7E000 이었다. 판매자 FS 를 남겨야 한다는 전제가 이 배치를 정했다.

소유자가 그 전제를 거뒀다. "순정 덮어 써도 된다했잖아 / 우리도 필요하면 파일시스템 만들지"(2026-11-18). 트레이드오프(옛 배치 기기는 다음 업데이트 때 설정이 기본값으로 돌아간다, 원격 .94 포함)를 듣고 배치 통일을 승인했다("응", 2026-11-18). 판매자 볼륨을 남길 이유가 없으니 두 보드의 배치를 하나로 줄인다.

## 무엇

- `boards/juzipi_sdpro/eagle.flash.4m2m.juzipi_sdpro.ld` 는 Ultra ld(`boards/geekmagic_ultra/eagle.flash.4m2m.geekmagic_ultra.ld`)의 바이트 사본이다. 옛 `eagle.flash.4m3m.juzipi_sdpro.ld` 는 지웠다. 보드 디렉터리마다 `.ld` 하나가 있어야 해서(`gate.sh`, `docs/make/porting.ko.md` 3.1) 공유하지 않고 복사했다.
- 새 SD Pro 배치(Ultra 와 같다): 스케치·OTA 자리 0x000000–0x1FFFFF, LittleFS 0x200000–0x3F7FFF(블록 0x2000 × 252), 설정 raw 섹터 0x3F8000·0x3F9000(`SectorFlash`, `SettingsReady::BeforeDisplay`), 부트 장부 0x3FA000(그대로), EEPROM 0x3FB000, SDK 0x3FC000–.
- `kBinMax` 0x7E000 → 1000000. Ultra 와 같은 규칙(`docs/make/porting.ko.md` 3.3): `2 × roundup(kBinMax, 4 KiB) ≤ 0x200000` 이고 `≤ 1044464`.
- 새 `board.h` 상수 `kFirstInstallMax = 0x7E000`. `gate.sh pre` 가 `firmware.bin` ≤ 이 값을 본다(없는 보드는 건너뛴다). 이유는 아래 「첫 설치」와 「옮겨 가는 업데이트」.
- 하드웨어 값은 그대로다: CS GPIO15 LOW 고정, MADCTL 0x00·INVON, 백라이트 GPIO5 active-low.
- `FileSector`·`LittleFsOps`·`SettingsReady::AfterFsMount` 는 지우지 않았다. 쓰는 보드는 없어졌지만, 판매자 FS 를 남겨야 하는 보드를 위한 포팅 선택지(`docs/make/porting.ko.md` H2)이고 `FileSector` 는 `test/test_file_sector` 와 ADR-0005 의 계획(`/ctr`)이 쓴다. 쓰지 않는 보드에서는 `--gc-sections` 가 버린다.
- 잠금: `boards/juzipi_sdpro/boot.lock` 을 다시 썼다(새 ld). 루트 `boot.lock` 은 바뀌지 않았다.

## 첫 설치(순정 SD Pro)

순정 펌웨어는 4m3m 이라 FS 가 0x100000 에서 시작한다. 순정의 Updater 는 우리 이미지를 `0x100000 − roundup(이미지)` 에 받고, 그 자리가 순정 스케치 끝보다 위여야 한다. 그래서 첫 설치 이미지는 `0x100000 − roundup(순정 스케치)` 이하여야 한다. 기기에 있는 `SD V1.1.7` 의 크기는 모른다. 판매자 드라이브의 `SDPro_V1.0.6` 은 488,304 B(0x78000 로 올림)이고, 2026-11-14 에 432,192 B 이미지로 첫 설치가 됐다. 옛 `kBinMax` 0x7E000 을 그대로 첫 설치 한도로 둔다. 순정 스케치가 0x82000(532,480 B) 이하면 맞는다.

새 순정 SD Pro: 이미지는 0x7E000(516,096 B) 이하여야 한다. 넘게 되면 작은 로더 이미지를 먼저 올리고 그 로더에서 전체 이미지를 올린다(pomodoro 포크가 쓰는 방식). 지금 이미지는 482,400 B 다.

## 옮겨 가는 업데이트(옛 SD Pro 펌웨어 → 새 배치)

- 옛 펌웨어의 LAN 업데이트는 **돌고 있는** 펌웨어의 `kBinMax`(0x7E000)로 manifest 크기를 거른다(`src/net/lan_update.cpp:19`, `:51` `manifestCheck`). 옛 Updater 도 옛 FS 시작 0x100000 아래에 받는다. 그래서 이 한 번은 이미지가 0x7E000 이하여야 하고, `kFirstInstallMax` 검사가 같은 값으로 이를 지킨다. 올린 1000000 은 새 배치가 돌기 시작한 뒤에만 쓰인다. `lan-update.sh` 는 호스트에서 새 빌드의 `gate.sh pre` 를 돌리고(첫 설치 한도 포함), 상한의 최종 판정은 기기 쪽이 한다.
- 복구 `/update`(`src/boot/raw_upload.cpp:36`, 잠김)는 `ESP.getFreeSketchSpace()` 를 쓴다. 이 값은 돌고 있는 펌웨어의 FS 시작에서 스케치를 뺀 것이라, 옛 배치에서는 0x100000 아래, 새 배치에서는 Ultra 처럼 0x200000 아래에 받는다. 코드는 바뀌지 않았다.
- 업데이트 뒤:
  - 옛 FS 내용은 0x100000–0x1FFFFF 에 남고 아무도 읽지 않는다.
  - 0x200000 의 새 FS 는 옛 볼륨의 중간이라 마운트되지 않는다. 부팅은 포맷하지 않으므로(`src/net/screen_api.cpp:32` `setAutoFormat(false)`) 내장 화면으로 돈다. 첫 쓰기(`PUT /api/screen`, 비행 지도)가 포맷한다(`kFsFormatOk`, `screen_api.cpp:19-20`).
  - 설정 섹터 0x3F8000·0x3F9000 에는 옛 FS 의 마지막 블록 바이트가 있다. `SettingsStore::scan`(`lib/core/src/settings.cpp`)은 magic·버전·길이·CRC 가 맞는 레코드만 받으므로 보통 기본값이 된다. 옛 설정 파일의 데이터 블록이 마침 0x3F8000 이었다면(112 B 레코드는 LittleFS 인라인 한도 64 B 를 넘어 블록 맨 앞에 놓인다) 그 옛 설정이 그대로 읽힌다. 어느 쪽이든 깨진 값은 들어오지 않는다.
  - 부트 장부 0x3FA000 은 두 배치에서 같은 자리라 영향이 없다. Wi-Fi 자격(SDK 영역 0x3FC000–)도 그대로다.
- 원격 SD Pro(.94, 다른 집)는 다음 업데이트 때 설정(시간대·위치·밝기)이 기본값으로 돌아간다. 그 자리에서 다시 넣어야 한다.

## 첫 설치 이미지 분리 (2026-11-21)

전체 이미지가 첫 설치 한도를 넘었다(feeds 포함 517,536 B > 516,096 B). 그래서 SD Pro 기본 목록에서 feeds 를 뺐었는데, 이미 새 배치인 기기에는 이 한도가 쓸모없다. 두 이미지로 나눴다.

- `[env:juzipi_sdpro]`: 업데이트 이미지. `[kit]` 기능 전부, 한도 `kBinMax`.
- `[env:juzipi_sdpro-first]`: 첫 설치 이미지(순정 `POST /update_ota`, 옛 배치에서의 LAN 업데이트 한 번). `custom_features = weather`, 한도 `kFirstInstallMax`. 이름의 `-first` 를 `gate.sh pre` 가 보고 그때만 `kFirstInstallMax` 를 건다. 보드는 `-` 앞(`juzipi_sdpro`)이라 manifest·`X-Board` 는 같다.
- `/api/diag` 에 `bin_max`(돌고 있는 펌웨어의 `kBinMax`)를 더했다. `lan-update.sh` 는 이미지가 그 값을 넘으면 보내기 전에 거부하고 `-first` 환경을 알려 준다. `bin_max` 가 없는 펌웨어(11-21 이전)는 보드에 `kFirstInstallMax` 가 있으면 그 값으로 본다. 옛 배치 기기가 실제로 받는 한도가 그것이고, 새 배치인데 옛 빌드인 기기는 한 번 작은 이미지를 거치게 될 뿐이다(안전한 쪽).
- 크기(`gate.sh pre`, 11-21): `juzipi_sdpro` bin 517,824 / 1,000,000, RAM 48,640 / 49,152(feeds 포함). `juzipi_sdpro-first` bin 451,072 / 516,096(여유 65,024), RAM 46,664. 기기에는 올리지 않았다.

## 검증

- `make check`: 통과(native 296/296, gate_selftest PASS — 첫 설치 한도 두 건 추가, boundary ok, wasm ok).
- `ENV_NAME=<env> ALLOW_DUMMY_PASS=1 scripts/gate.sh pre`: 세 보드 PASS. SD Pro `_FS_end` 405f8000, FS 0x200000–0x3F8000, 설정 0x3F8000·0x3F9000, bin 482,400/1,000,000, 첫 설치 482,400/516,096.
- 기기에는 올리지 않았다.
