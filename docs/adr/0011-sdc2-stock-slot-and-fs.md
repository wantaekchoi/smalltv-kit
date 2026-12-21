# ADR-0011: SD PRO ESP32-C2(SDC2) — 순정 슬롯을 남기고 FS 파티션을 우리 것으로

Status: accepted (2026-12-09)

## 왜

JUZIPi SD PRO 에 ESP32-C2(ESP8684H) 판이 있다. 순정 펌웨어는 `SDC2 V1.2.x` 이고, 집 LAN 의 기기는 `/photo/list` 에 FS total 2,555,904 B 를 보고한다(기기 실측). 지금까지의 보드는 모두 ESP8266 이라 플래시 배치(`.ld`), 복구 경로(`src/boot/`, 부트 장부), LAN 업데이트(`Updater`)가 ESP8266 전용이다.

이 기기는 USB 가 전원뿐이라 시리얼이 없다. 부팅이 안 되는 이미지는 케이스를 열어야만 되돌릴 수 있다. 소유자 지시: 「그냥 질러봐, 파일시스템 공간도 새로 잡아」(2026-12-09). 조건: 부트로더·파티션 표·순정 앱 슬롯·NVS·otadata 는 건드리지 않는다, 순정 OTA 가 비어 있는 슬롯에 쓰는 방식만 쓴다, 우리 이미지는 부팅하면 먼저 순정으로 돌아갈 길을 깔아 둔다.

## 기기 사실(공개 자료, 우리 실측 아님)

출처: andrewng77/sdc2-desk-clock `docs/DEVICE-FACTS.md`(그 프로젝트의 기기 덤프·기기 관찰), giovi321/smalltv-mod `src/board_esp32c2.h`·`platformio.ini`.

- 파티션 표(덤프에서 읽음): `nvs` 0x9000/0x5000, `otadata` 0xE000/0x2000, `app0` ota_0 0x10000/0xC0000(순정), `app1` ota_1 0xD0000/0xC0000, `spiffs` data 0x190000/0x270000. 0x270000 = 2,555,904 B 로 우리 기기의 FS total 과 같다.
- 순정 `POST /update_ota`(필드 `update`, 인증 없음)는 자기가 돌고 있지 **않은** 슬롯에 쓴다. 파일 이름은 `SDC2` 로 시작해야 한다(페이지의 JS 검사). 상한은 약 0xBE000 = 778,240 B(참고값, 765,728 B 까지 받아진 기록).
- 순정 updater 는 otadata 를 UNDEFINED 상태로 쓴다. 그래서 부트로더 롤백이 **없다**. 우리 코드만이 안전망이다.
- 순정은 Arduino-on-IDF 5.3.2. 와이파이 자격은 NVS `nvs.net80211` 의 `sta.ssid`·`sta.pswd`.
- 칩 ESP32-C2, 크리스털 26 MHz, 플래시 4 MB DIO. 핀 SCLK 1·MOSI 2·DC 0·RST 3·백라이트 5(LOW = 켜짐), CS 없음, ST7789 240×240 SPI mode 3.
- ESP8684H rev v2.0 은 원자 명령(A 확장)에서 멈춘다. 툴체인 기본값(RV32IMAFDC)으로 컴파일한 libstdc++·Arduino 코어가 그런 명령을 넣는다(giovi321 #173, #187).

## 무엇

### 플래시 배치

| 영역 | 주소 | 크기 | 누가 |
|---|---|---|---|
| 부트로더·파티션 표 | 0x0–0x8FFF | | 순정. 손대지 않는다 |
| `nvs` | 0x9000 | 0x5000 | 순정(와이파이 자격). 우리는 읽기만(드라이버가 로드, `WiFi.persistent(false)` 라 쓰지 않음) |
| `otadata` | 0xE000 | 0x2000 | `esp_ota_set_boot_partition` 로만, 부팅마다 두 번(아래) |
| `app0` | 0x10000 | 0xC0000 | 순정. 쓰지도 지우지도 않는다 |
| `app1` | 0xD0000 | 0xC0000 | 우리 이미지. 순정 `/update_ota` 가 쓴다 |
| `spiffs` | 0x190000–0x3FFFFF | 0x270000 = 2,555,904 B | 순정 LittleFS 볼륨. 백업 뒤 우리 파일을 옆에 둔다(공유). 포맷하지 않는다 |

- 파티션 표는 바꾸지 않는다. `boards/juzipi_sdc2/partitions.csv` 는 순정 표의 사본이고 빌드(슬롯 크기)만 읽는다. 플래시에 쓰이지 않는다. `boards/juzipi_sdc2/boot.lock` 이 이 파일을 잠근다.
- FS 공유(2026-12-21): 부팅 때 `spiffs` 를 포맷 없이 마운트한다. 표시 파일 `/smalltv.fs` 가 있으면(전에 포맷해 차지한 기기) 우리 것이다(`/api/diag` fs `mounted`). 없으면 순정의 볼륨이고, 마운트한 채로 둔다(`src/net/screen_api.cpp` `screenLoad`, `lib/core/src/shared_fs.h`):
  - `stock`: 백업을 아직 읽지 않았다. 읽기만 하고 쓰지 않는다. 화면·설정·그림 저장은 `fs`(설정은 `flash`) 오류다.
  - `GET /api/stock/fs` 가 `spiffs` 파티션 전체(2,555,904 B)를 날것으로 끝까지 보내면 그때 `/smalltv.shared` 를 만든다. 우리의 첫 쓰기다. 그 뒤 부팅부터는 그 파일을 보고 바로 `shared` 다.
  - `shared`: 우리 이름의 파일만 쓴다. `/screen.json`·`/screen.tmp`, 설정 `/smalltv-set.a`·`.b`·`.tmp`, 그림 `/<슬롯>.stv`·`/asset.tmp`, `/smalltv.shared`. 순정이 읽는 경로(`/ico/…`·`/ico2/…`·`/weather/…`, `/photo_config.json`, `/theme_config.txt`, `/code.jpg`, 글꼴 `.vlw`, 웹 페이지)와 겹치지 않는다(`test/test_shared_fs`). 순정 파일은 읽지도 지우지도 않는다.
  - `shared_full`: 남은 공간이 `kSharedFreeMin`(그림 한 장 256 KiB + 64 KiB) 아래면 우리 쓰기를 거절한다. 우리 쓰기 하나가 가장 크게 잡는 것이 그림 한 장이라 그 뒤에도 순정에게 64 KiB 가 남는다. 우리 파일을 다 합해도 많아야 약 0.8 MB(그림 두 장과 임시 파일 하나, 화면 2 KB, 설정)다.
  - 포맷은 그대로 금지다(`kFsFormatOk = false`). 마운트가 안 되는 볼륨은 마운트하지 않은 채로 두고(`none`) 쓰지 않는다.
  - **왜 써도 되나:** 순정은 자기 경로만 읽는다(위 목록). 모르는 이름의 파일은 순정에게 보이지 않는 것과 같다. LittleFS 는 쓰기마다 새 블록에 쓰고 메타데이터 쌍을 번갈아 쓰므로(copy-on-write), 쓰다가 전원이 나가도 전의 상태가 남는다. 그래도 루트 디렉터리의 메타데이터는 순정 파일과 같이 다시 쓰인다. 그래서 첫 쓰기 전에 볼륨 전체를 백업으로 받는다. 받아 둔 이미지를 같은 주소에 되쓰면 순정 볼륨이 그대로 돌아온다.
  - **왜 백업을 조건으로 거나:** 한 번 읽으면 영구히 풀리는 조건이라 비용은 한 번이다. 조건을 기억할 곳은 볼륨 자신뿐이다(NVS 는 쓰지 않는다). 그런데 그 표시 파일은 백업을 다 보낸 뒤에야 만들어지므로 "백업 전에는 아무것도 쓰지 않는다"가 코드로 지켜진다. 보낸 쪽이 끝까지 보냈다는 것이지 받은 쪽이 저장했다는 것은 아니다. 받은 파일의 크기(2,555,904 B)는 받는 사람이 본다.
  - 디스크 판: 우리 LittleFS 는 littlefs 2.11(디스크 2.1, `joltwallet__littlefs`)이다. 순정(Arduino-on-IDF 5.3.2)의 littlefs 판은 재지 않았다. 순정이 2.1 보다 옛 디스크 판만 읽는다면 우리 쓰기 뒤 순정이 볼륨을 못 읽을 수 있다. 그때 길은 백업 되쓰기다.
  - **틀린 전제(2026-12-12):** 처음 규칙은 순정 볼륨을 한 번 포맷하고 차지했다. 순정은 이 볼륨의 아이콘(`/ico`·`/ico2`·`/weather`)과 사진 설정을 쓴다. 포맷 뒤 순정으로 돌아간 기기는 화면이 깨지고 LAN 에 붙지 않았다. 그래서 한동안(2026-12-12–12-21) 순정 볼륨을 마운트하자마자 풀었고, 설정이 저장되지 않았다(`POST /api/settings` → `{"error":"flash"}`). 위의 공유로 바꾼 것은 소유자 지시다(2026-12-21).
- 설정은 FS 안의 파일이다(`FileSector` + `LittleFsOps`, `SettingsReady::AfterFsMount`). FS 밖의 raw 플래시는 모두 순정의 것이라 섹터를 따로 두지 않는다. 부트 장부도 없다.

### 순정으로 돌아가는 길 (`lib/core/src/stock_guard.h`, `src/hal/esp32/app_main.cpp`)

1. `appSetup` 의 첫 줄: 다음 부팅을 순정 슬롯으로 돌려 둔다(`esp_ota_set_boot_partition(다른 슬롯)`). 이 함수는 그 슬롯의 이미지를 먼저 검증하므로, 순정이 망가져 있으면 쓰지 않는다(Unarmed).
2. 와이파이 연결·시계(NTP)·우리 웹 서버 응답이 **끊김 없이 180 s**(`StockGuard::kConfirmS`) 유지되면 그때 자기 슬롯을 다시 부팅 파티션으로 정한다. 부팅마다 한 번.
   - 웹 서버 응답: 20 s 마다 자기 IP 의 `GET /api/stock` 을 보내고 다음 루프들에서 `HTTP/1.x 200` 을 받는다(`httpOk`). WebServer 는 요청의 판으로 답하므로 우리 HTTP/1.0 요청에는 `HTTP/1.0 200` 이 온다. 처음 코드는 `HTTP/1.1 200` 만 받아 확정이 한 번도 되지 않았다(2026-12-12 기기)(lwIP 루프백, `CONFIG_LWIP_NETIF_LOOPBACK`).
3. 그 전에 리셋·크래시·워치독(루프 WDT 15 s, panic)·전원 차단이 나면 다음 부팅은 순정이다. 순정은 부팅을 우리에게 돌려주지 않는다.
4. 웹: `POST /api/stock`(`X-SmallTV: 1`, Host 검사) → 순정 슬롯으로 정하고 재시작. `?restart=0`(또는 폼 필드 `restart=0`)이면 otadata 만 바꾸고 `{"stock":true,"restart":false}` 로 답한다. 재시작은 사람이 전원을 뽑았다 꽂아서 한다. 지침은 `Leaving` 이 되어 다시 우리로 확정하지 않는다. 소프트 재시작 뒤 순정이 와이파이에 붙지 못한 기기가 2대 중 2대였고, 전원을 넣어 순정이 뜨는 길은 잘 된다. 그래서 이 길을 따로 둔다. `GET /api/stock` 은 `{"guard":"trial|kept|leaving|unarmed",...}`. `GET /api/stock/image` 는 순정 앱 슬롯, `GET /api/stock/fs` 는 `spiffs` 파티션을 날것으로 보낸다(읽기만, NVS 는 보내지 않는다).
5. 롤백 끔: `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=n`. 켜져 있으면 `esp_ota_set_boot_partition` 이 순정 슬롯을 NEW 로 쓰고, 롤백을 아는 부트로더라면 스스로 확인하지 않는 순정을 버린다. `tools/esp32_image.py` 가 sdkconfig 를 보고 켜진 빌드를 거부한다.

결과로 생기는 동작: 전원을 넣고 3분 안에 뽑으면 다음 부팅은 순정이다(일부러 쓰는 탈출구이기도 하다).

증명: `test/test_stock_guard`(native, 14 건). 부트로더처럼 otadata 가 가리키는 슬롯을 다음 리셋에 부팅하는 가짜 기기에서: 부팅 즉시 크래시 → 순정, 179 s 에 리셋 → 순정, 180 s 건강 → 우리, 확정 뒤 다음 부팅에서 30 s 크래시 → 순정, 와이파이·시계·웹 중 하나라도 없으면 확정 안 됨, 한 번 끊기면 다시 셈, 확정 쓰기 실패는 다음 초에 다시, 순정 슬롯 검증 실패면 아무것도 쓰지 않음, 웹 복귀 뒤에는 다시 확정하지 않음, otadata 쓰기는 부팅당 두 번, 상태 줄은 `HTTP/1.0 200`·`HTTP/1.1 200` 만 성공.

### 업데이트

- 다른 슬롯은 순정뿐이라 우리 펌웨어는 앱 슬롯을 쓰지 않는다. `POST /update` 는 409 `via_stock` 이고 아무것도 쓰지 않는다(`src/hal/esp32/lan_update.cpp`). `tools/esp32_image.py` 가 `esp_ota_begin`·`esp_ota_write`·`esp_ota_end`·`UpdateClass` 가 링크되면 빌드를 실패시킨다.
- 업데이트 절차: `POST /api/stock` → 순정이 뜨면 순정 업데이트 화면(`/update_ota`)에 `SDC2_smalltv.bin` 을 올린다. 순정은 자기가 돌지 않는 `app1` 에 쓴다. manifest·sha256 검사는 기기가 아니라 올리는 쪽의 몫이 된다.
- `kBinMax` = 778,240(순정 updater 의 참고 상한). 빌드가 `firmware.bin` 을 이 값과 `partitions.csv` 의 앱 슬롯(786,432) 둘 다와 비교하고, 넘으면 실패한다.

### 툴체인

- pioarduino `platform-espressif32` 55.03.313 = Arduino 코어 3.3.13, ESP-IDF 5.5.6. 공식 espressif32 는 C2 를 지원하지 않는다. C2 의 Arduino 라이브러리는 `custom_sdkconfig` 로 컴파일한다.
- `-march=rv32imc_zicsr_zifencei -mabi=ilp32` 를 컴파일·어셈블·링크 모두에(`tools/esp32_isa.py`). `tools/esp32_image.py` 가 ELF 에서 `amo*.w`·`lr.w`·`sc.w` 를 찾으면 실패한다.
- sdkconfig: 26 MHz, 롤백 끔, 루프 WDT panic 15 s, 루프백, 크기 줄이기(BT·IPv6·WPA3·로그·assert 끔, newlib nano). mDNS 는 넣지 않는다(43 KB). IP 배너에 `.local` 줄이 없다.
- 코드: ESP32 쪽은 `src/hal/esp32/`(부팅, `rtc_diag` = `.noinit` DRAM, `lan_update`)와 `src/hal/esp32/compat/`(`ESP8266WebServer.h` 등 이름 shim)에 있고, 공용 파일의 차이는 `#if defined(ESP32)` 로 둔다. ESP8266 복구 경로 파일(`boot.lock`)은 그대로다. 루트 `boot.lock` 은 바뀌지 않았다.

## 하지 않은 것과 남은 위험

- 기기에 올리지 않았다. 부팅·화면·와이파이·확정·순정 복귀는 모두 기기에서 확인해야 한다.
- `app_main` 이전에 멈추는 이미지(IDF 시작, 정적 생성자, 잘못된 sdkconfig)는 1번 단계에 닿지 못한다. 그때는 순정 부트로더가 같은 이미지를 계속 부른다 = 벽돌. 같은 툴체인 계열(IDF 5.5.x, 26 MHz, rv32imc)로 이 기기에서 부팅한 기록은 sdc2-desk-clock 의 순수 IDF 이미지뿐이고, Arduino 이미지가 이 기기에서 부팅한 기록은 giovi321 의 것(다른 sdkconfig)뿐이다.
- 이미 포맷된 기기(2026-12-12 전 규칙)는 순정으로 돌아가도 순정 파일이 없다.
- 공유한 볼륨을 순정이 다시 읽는지는 기기에서 확인하지 않았다(위 「디스크 판」).
- Arduino 의 `nvs_flash_init` 은 NVS 가 꽉 찼거나(`NO_FREE_PAGES`) 새 형식이면 NVS 파티션을 지운다. 그러면 순정의 와이파이 자격도 지워진다(벽돌은 아님).
- 포털로 넣은 새 네트워크는 RAM 에만 있다(재부팅하면 순정이 저장한 네트워크로 돌아간다).
- `transit` 기능은 ESP32 에서 컴파일되지 않는다(`WiFiClient::keepAlive`). 이 보드의 기능 목록은 `weather` 하나다.

## 검증 모델(2026-12-21)

설치, 3분 확정, 판매자 펌웨어로 돌아가기, 저장의 순서를 TLA+로 모두 따져 보았습니다([0011-sdc2-tla/Sdc2Update.tla](0011-sdc2-tla/Sdc2Update.tla)). `kFsFormatOk`가 거짓이면 어떤 순서에서도 케이스를 열지 않고 되돌릴 수 있습니다. 반례는 두 가지입니다. `kFsFormatOk`를 참으로 바꾸면 저장 한 번 뒤 판매자 펌웨어가 망가지고, 우리 코드가 시작되기 전에 멈추는 이미지는 매번 다시 부팅됩니다.
