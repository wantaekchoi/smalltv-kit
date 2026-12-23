# 메모리 맵

ESP8266(ESP-12F) 두 보드의 플래시 4 MB와 칩 내부 RAM 배치를 정리했습니다. ESP32-C2 보드(SDC2)의 파티션은 [hardware.ko.md](hardware.ko.md)의 SDC2 절과 [ADR-0011](../adr/0011-sdc2-stock-slot-and-fs.md)에 있습니다. 숫자의 출처는 각 표 아래에 적었습니다. 크기는 `pio run`(더미 secrets 아님) 결과이고 `xtensa-lx106-elf-size -A .pio/build/<env>/firmware.elf`로 다시 뽑습니다.

## 플래시 (4 MB, 오프셋 = 주소 − 0x40200000)

| 오프셋 | 크기 | GeekMagic Ultra (`geekmagic_ultra`, 4m2m) | JUZIPi SD Pro (`juzipi_sdpro`, 4m2m, Ultra와 같음) |
|---|---|---|---|
| 0x000000–0x000FFF | 4 KB | eboot(부트로더, 새 이미지를 0x1000으로 복사) | 같음 |
| 0x001000– | 펌웨어 크기 | 실행 이미지(`.irom0.text` 등). 지금 크기는 [budgets.ko.md](budgets.ko.md) | 같음 |
| FS 시작 바로 아래 | 이미지 크기를 4 KB로 올림 | OTA 받는 자리: 0x200000 − 이미지 | 같음 |
| 0x100000–0x1FFFFF | 1 MB | (비어 있음, OTA 자리가 여기까지 내려올 수 있습니다) | 같음 |
| 0x200000–0x3F7FFF | 2016 KB | LittleFS, 블록 0x2000 × 252 | 같음 |
| 0x3F8000, 0x3F9000 | 4 KB × 2 | 설정 섹터 A·B(번갈아 쓰기, seq) | 같음 |
| 0x3FA000 | 4 KB | 부트 장부(짧은 부팅 횟수 → 3회면 복구) | 같음 |
| 0x3FB000 | 4 KB | EEPROM 자리(`_EEPROM_start`) | 같음 |
| 0x3FC000–0x3FFFFF | 16 KB | SDK: RF 보정(0x3FC000)·와이파이 시스템 파라미터 | 같음 |

- 출처: `boards/geekmagic_ultra/eagle.flash.4m2m.geekmagic_ultra.ld:1-31`, `boards/juzipi_sdpro/eagle.flash.4m2m.juzipi_sdpro.ld`(Ultra ld의 사본), ESP8266 코어 3.1.2 `core_esp8266_main.cpp:466-468`(RF_CAL = 크기 − 0x4000), `Updater.cpp:124-126`(새 이미지는 FS 시작 바로 아래에 받습니다).
- 이미지 한도: `irom0_0_seg` 길이 0xFEFF0(약 1 MB), 보드별 `kBinMax`(두 보드 모두 1,000,000 B). 두 이미지(돌고 있는 것 + 받는 것)가 FS 시작 아래에 들어가야 합니다 — `docs/make/porting.ko.md` 3.3절.
- Ultra 첫 설치 한도: `kFirstInstallMax` 532,480 B. 순정 펌웨어(FS 0x100000)의 업데이트가 받는 최대 크기 `((0x100000 − 순정 이미지를 4 KiB로 올림) − 0x1000)`를 4 KiB로 내린 값 가운데 공개된 순정 버전(9.0.24–9.0.50)의 가장 작은 값입니다(9.0.31·9.0.40). 첫 설치 이미지 `geekmagic_ultra-first`(기능 최소)에만 걸립니다(`gate.sh pre`).
- SD Pro 첫 설치 한도: `kFirstInstallMax` 0x7E000(516,096 B). 순정 펌웨어(4m3m, FS 0x100000)가 이 펌웨어 이미지를 0x100000 아래에 받기 때문입니다. 순정 배치(FS 0x100000)로 빌드한 펌웨어에서 이 배치로 가는 LAN 업데이트도 같은 한도를 받습니다. 이 한도는 첫 설치 이미지 `juzipi_sdpro-first`(기능 최소)에만 걸립니다(`gate.sh pre`, 환경 이름이 `<보드>-first` 일 때). 이 배치에서 도는 기기의 업데이트 이미지 `juzipi_sdpro`는 `kBinMax`만 봅니다. `lan-update.sh`가 기기의 `/api/diag` `bin_max`(없으면 옛 펌웨어로 보고 `kFirstInstallMax`)로 이미지 크기를 거릅니다 — ADR-0006.
- 순정 배치(4m3m: FS 0x100000–0x3F9FFF, 설정은 그 안의 파일 `/smalltv-set.a`·`.b`)로 빌드한 SD Pro 펌웨어에서 이 배치로 올리면 그 FS 내용은 0x100000–0x1FFFFF에 남아 무시되고, 설정은 기본값으로 돌아갑니다(ADR-0006).
- 다른 보드 빌드를 올리는 것은 `lan-update.sh`와 기기가 보드 이름으로 막습니다(배치가 같아도 핀이 다르다).

## 칩 내부 RAM

| 영역 | 주소 | 크기 | 들어 있는 것 (SD Pro 빌드) |
|---|---|---|---|
| DRAM | 0x3FFE8000–0x3FFFBFFF | 80 KB | `.data` 1,752 B · `.noinit` 60 B · `.rodata` 4,636 B · `.bss` 41,688 B → 정적 48,136 B. 나머지가 힙 |
| IRAM | 0x40100000–0x40107FFF | 32 KB | `.text` 394 B + `.text1` 28,313 B = 28,707 B (인터럽트·플래시 캐시 밖에서 도는 코드) |
| 플래시 캐시로 실행 | 0x40201010– | ≤ 0xFEFF0 | `.irom0.text` 512,972 B (대부분의 코드와 PROGMEM 상수) |
| RTC 사용자 메모리 | 0x60001200– | 512 B | 재시작해도 남는 진단(`src/net/rtc_diag.cpp`) |

- 섹션 크기는 한 빌드의 내역입니다. 지금 합계는 [budgets.ko.md](budgets.ko.md) 「지금 크기」 에 있습니다.
- 출처: SDK `eagle.app.v6.common.ld.h:10`(iram1_0_seg, MMU_IRAM_SIZE), 보드 ld `dram0_0_seg org = 0x3FFE8000, len = 0x14000`, ELF 섹션은 위 `size -A`. RTC 사용자 메모리 512 B는 ESP8266 기술 레퍼런스 값(기기 실측 아님).
- 게이트 한도(`scripts/gate.sh`): IRAM 32,768, data+rodata+bss 49,152.
- 힙: 기기 실측 남은 힙 28,576 B, 부팅 뒤 최저 26,416 B(`/api/diag` `heap`·`heap_min`, 시계·날씨 페이스). 와이파이·lwIP 버퍼가 힙에서 씁니다. 계산형 배경(fish·birds·lenia·sand·fire)이 보이는 동안은 상태 블록 `kGenBlock` 3,440 B(`gen_kit.h`)가 힙에서 나갑니다 — 페이스 진입 때 한 번 받고 떠날 때 돌려줍니다.

### DRAM 정적 영역의 큰 덩어리 (이 펌웨어의 코드)

| 심볼 | 크기 | 무엇 |
|---|---|---|
| `g_tile` | 7,680 B | 화면 띠 버퍼 240 × 16줄 × 2 B |
| `g_tok` | 3,584 B | JSON 토큰 표(jsmn): 화면 파일·기능 응답 파서만 씁니다 |
| `g_ic` | 1,704 B | SDK 와이파이(`libnet80211.a`) |
| `g_ssids` | 660 B | 포털 스캔 결과 |
| `wvfState` | 512 B | 코어의 소프트웨어 PWM 상태(`core_esp8266_waveform_pwm.cpp`, 백라이트) |
| `dns_table` | 432 B | lwIP |
| `g_img` · `g_fp` | 384 · 368 B | 이미지 검사 · 비행 계획 |

출처: `xtensa-lx106-elf-nm -S -C firmware.elf`에서 0x3FFE8000–0x3FFFFFFF 주소만. 이 펌웨어 코드가 잡은 정적 RAM은 약 22.8 KB, 나머지는 SDK·코어·와이파이 몫입니다. 그림 표(`kJellyBits` 13,908 B, `kCompanionBits` 1,944 B)는 RAM이 아니라 플래시(`.irom0.text`)에 있습니다.
