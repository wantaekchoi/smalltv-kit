# ADR-0011: SD PRO ESP32-C2(SDC2) — 순정 슬롯을 남기고 FS 파티션을 우리 것으로

Status: accepted (2026-12-09), changed 2026-12-22 (판매자 펌웨어를 버리고 우리 A/B 업데이트로, 아래 「2026-12-22 바뀐 결정」)

## 2026-12-22 바뀐 결정

소유자 결정(2026-12-22): SDC2 의 판매자 펌웨어를 버린다. 판매자 앱 슬롯 이미지(`GET /api/stock/image`)와 두 기기의 판매자 FS 덤프(`GET /api/stock/fs`)는 비공개 저장소에 보관했다.

**왜:** 지금까지 모든 업데이트가 판매자 펌웨어를 거쳤다(`POST /api/stock` → 판매자가 뜸 → 판매자 `/update_ota`). 그 길의 첫 걸음이 소프트 재시작인데, 소프트 재시작 뒤 판매자 펌웨어가 와이파이에 붙지 못한 기기가 2대 중 2대였다(H1, 아래). 전원을 넣어 판매자가 뜨는 길은 잘 됐다. 판매자 펌웨어를 남겨 둘 이유는 돌아갈 곳이었는데, 보관한 이미지로 그 이유가 사라졌고 남은 것은 업데이트마다 깨지기 쉬운 길이다.

**무엇이 바뀌나:**

- 우리 `POST /update`(ESP8266 보드와 같은 계약: ADR-0010 manifest, `X-SmallTV`·`X-Board`·Host, `write_guard`, 웹 `/update` 화면)가 우리가 돌지 않는 앱 슬롯(`esp_ota_get_next_update_partition`)에 쓴다. 처음에는 그것이 `app0` 이고, 판매자 펌웨어를 덮어쓴다(아래 「업데이트」).
- 부팅 지침은 「이전 슬롯」 롤백이 된다(`lib/core/src/slot_guard.h`, 전 이름 `stock_guard`). 규칙은 그대로이고 다른 슬롯이 판매자 대신 우리 이전 이미지일 뿐이다(아래 「이전 슬롯으로 돌아가는 길」).
- `POST /api/stock`(`?restart=0` 포함)을 없앤다. 판매자로 일부러 돌아가는 길은 더 없다.
- `GET /api/stock/image` 는 다른 슬롯이 아직 판매자 이미지일 때만 보낸다. 우리 이미지면 404 `not_stock`. `GET /api/stock/fs` 는 그대로 둔다: 볼륨은 여전히 판매자의 것이고(아래), 백업 전인 기기는 이 백업으로 쓰기가 풀린다.
- FS 는 그대로다. 판매자 LittleFS 볼륨을 포맷하지 않고 우리 파일과 같이 쓴다(`shared`). 판매자 파일은 해가 없다. 판매자로 돌아가지 않으므로 이제 포맷해도 되지만, 하지 않는다(`kFsFormatOk = false` 유지). 포맷하려면 따로 결정한다.

**H1(소프트 재시작과 와이파이):** 관찰은 판매자 펌웨어에 대한 것이다. 우리 이미지에서 `ESP.restart()` 로 판매자로 넘어가면 판매자가 와이파이에 붙지 않았고(2/2), 전원을 넣어 판매자가 뜨면 붙었다. 우리 이미지는 판매자 `/update_ota` 뒤의 소프트 재시작으로 처음 떴고 그때 와이파이에 붙었다. 우리 이미지에서 우리 이미지로의 소프트 재시작은 재지 않았다. 그래서 업데이트 뒤 동작은 ESP8266 보드와 같이 둔다: 200 을 답하고 재시작한다(`scripts/lan-update.sh` 와 `/update` 화면이 새 `fw_seq` 를 기다린다). 바꿀 근거가 아직 없다. 새 이미지가 재시작 뒤 와이파이에 붙지 못하면 확정하지 못한다. 사람이 전원을 뽑았다 꽂으면 다음 부팅은 이전 슬롯이다(업데이트가 되돌려진다, 벽돌은 아니다). 그때는 전원을 넣은 상태에서 다시 올린다. 이런 일이 기기에서 보이면 그때 업데이트 뒤 재시작 대신 「전원을 뽑았다 꽂으세요」로 바꾼다.

**마지막 한 번(kit `ccb18c5` 를 돌리는 기기):** 그 펌웨어에는 우리 `/update` 가 없다(409 `via_stock`). 이 kit 로 옮기는 길은 판매자를 한 번 더 거친다. 소프트 재시작을 쓰는 `POST /api/stock` 대신 전원을 쓴다:

1. 이 kit 의 `juzipi_sdc2` 를 빌드한다: `.pio/build/juzipi_sdc2/SDC2_smalltv.bin`(778,240 B 이하).
2. 기기의 전원을 뽑았다 꽂는다. 우리 이미지(`ccb18c5`)가 뜨고 3분 안에(`GET /api/stock` 이 `"guard":"trial"` 인 동안) 전원을 다시 뽑았다 꽂는다. `ccb18c5` 의 지침이 부팅 첫 줄에 다음 부팅을 판매자 슬롯으로 돌려 두었으므로 이 부팅은 판매자 펌웨어다(전원으로 뜸, H1 을 피함).
3. 판매자 업데이트 화면(`http://<기기>/update_ota`, 파일 이름이 `SDC2` 로 시작)에 `SDC2_smalltv.bin` 을 올린다. 판매자는 자기가 돌지 않는 `app1` 에 쓰고 재시작한다.
4. 새 이미지가 뜨면 3분 동안 전원을 그대로 둔다. `GET /api/stock` 이 `"guard":"kept"` 가 되면 자리 잡은 것이다. 이 동안의 다른 슬롯은 아직 판매자다.
5. 그 뒤로는 우리 `POST /update` 다(`ENV_NAME=juzipi_sdc2 scripts/lan-update.sh <기기>` 또는 `/update` 화면). 첫 번째가 `app0` 의 판매자를 덮어쓴다. 판매자를 다시 거칠 일은 없다.

판매자 이미지를 보관하지 않은 기기라면 4와 5 사이에 `curl -o sdc2-app0.bin http://<기기>/api/stock/image`(786,432 B)를 받아 둔다. FS 백업(`/api/stock/fs`)은 그대로 쓰기의 조건이다.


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
| `otadata` | 0xE000 | 0x2000 | `esp_ota_set_boot_partition` 로만, 부팅마다 두 번과 업데이트마다 한 번(아래) |
| `app0` | 0x10000 | 0xC0000 | 순정. 우리 첫 `POST /update` 가 덮어쓴다(2026-12-22). 그 뒤로 A/B |
| `app1` | 0xD0000 | 0xC0000 | 우리 이미지. 처음 한 번은 순정 `/update_ota` 가 쓴다. 그 뒤로 A/B |
| `spiffs` | 0x190000–0x3FFFFF | 0x270000 = 2,555,904 B | 순정 LittleFS 볼륨. 백업 뒤 우리 파일을 옆에 둔다(공유). 포맷하지 않는다 |

- 파티션 표는 바꾸지 않는다. `boards/juzipi_sdc2/partitions.csv` 는 순정 표의 사본이고 빌드(슬롯 크기)만 읽는다. 플래시에 쓰이지 않는다. `boards/juzipi_sdc2/boot.lock` 이 이 파일을 잠근다.
- FS 공유(2026-12-21): 부팅 때 `spiffs` 를 포맷 없이 마운트한다. 표시 파일 `/smalltv.fs` 가 있으면(전에 포맷해 차지한 기기) 우리 것이다(`/api/diag` fs `mounted`). 없으면 순정의 볼륨이고, 마운트한 채로 둔다(`src/net/screen_api.cpp` `screenLoad`, `lib/core/src/shared_fs.h`):
  - `stock`: 백업을 아직 읽지 않았다. 읽기만 하고 쓰지 않는다. 화면·설정·그림 저장은 `fs`(설정은 `flash`) 오류다.
  - `GET /api/stock/fs` 가 `spiffs` 파티션 전체(2,555,904 B)를 날것으로 끝까지 보내면 그때 `/smalltv.shared` 를 만든다. 우리의 첫 쓰기다. 그 뒤 부팅부터는 그 파일을 보고 바로 `shared` 다.
  - `shared`: 우리 이름의 파일만 쓴다. `/screen.json`·`/screen.tmp`, 설정 `/smalltv-set.a`·`.b`·`.tmp`, 그림 `/<슬롯>.stv`·`/asset.tmp`, `/smalltv.shared`. 순정이 읽는 경로(`/ico/…`·`/ico2/…`·`/weather/…`, `/photo_config.json`, `/theme_config.txt`, `/code.jpg`, 글꼴 `.vlw`, 웹 페이지)와 겹치지 않는다(`test/test_shared_fs`). 순정 파일은 읽지도 지우지도 않는다.
  - `shared_full`: 남은 공간이 `kSharedFreeMin`(그림 한 장 256 KiB + 64 KiB) 아래면 우리 쓰기를 거절한다. 우리 쓰기 하나가 가장 크게 잡는 것이 그림 한 장이라 그 뒤에도 순정에게 64 KiB 가 남는다. 우리 파일을 다 합해도 많아야 약 0.8 MB(그림 두 장과 임시 파일 하나, 화면 2 KB, 설정)다.
  - 포맷은 하지 않는다(`kFsFormatOk = false`). 2026-12-22 부터 판매자로 돌아가지 않으므로 포맷해도 되지만, 하지 않았다. 마운트가 안 되는 볼륨은 마운트하지 않은 채로 두고(`none`) 쓰지 않는다.
  - **왜 써도 되나(기기가 반박함, 2026-12-22):** 처음 근거는 「순정은 자기 경로만 읽으니 모르는 이름의 파일은 순정에게 보이지 않는 것과 같다」였다. 기기에서는 그렇지 않았다. kit 가 우리 파일을 쓴 볼륨(`shared`)으로 판매자 펌웨어가 뜬 기기 2대 모두, 부팅은 하지만 와이파이에 붙지 않고 빈 기본 화면만 보였다. 전원을 다시 넣어도 다음 부팅이 또 판매자라 같았고, 시리얼 없이는 되살릴 수 없다. 포맷된 볼륨(2026-12-12 기기)에서도 같았다. 원인은 모른다(아래 「디스크 판」은 후보 하나일 뿐 재지 않았다). 그래서 지금 규칙은 「`shared` 볼륨으로 판매자 펌웨어를 부팅하지 않는다」이다. 우리 쓰기가 괜찮은 것은 판매자로 돌아가지 않기 때문이다(2026-12-22 결정). LittleFS 는 쓰기마다 새 블록에 쓰고 메타데이터 쌍을 번갈아 쓰므로(copy-on-write), 쓰다가 전원이 나가도 전의 상태가 남는다. 첫 쓰기 전에 볼륨 전체를 백업으로 받는다. 받아 둔 이미지를 같은 주소에 되쓰면 순정 볼륨이 돌아온다(시리얼이 있어야 한다).
  - **왜 백업을 조건으로 거나:** 한 번 읽으면 영구히 풀리는 조건이라 비용은 한 번이다. 조건을 기억할 곳은 볼륨 자신뿐이다(NVS 는 쓰지 않는다). 그런데 그 표시 파일은 백업을 다 보낸 뒤에야 만들어지므로 "백업 전에는 아무것도 쓰지 않는다"가 코드로 지켜진다. 보낸 쪽이 끝까지 보냈다는 것이지 받은 쪽이 저장했다는 것은 아니다. 받은 파일의 크기(2,555,904 B)는 받는 사람이 본다.
  - 디스크 판: 우리 LittleFS 는 littlefs 2.11(디스크 2.1, `joltwallet__littlefs`)이다. 순정(Arduino-on-IDF 5.3.2)의 littlefs 판은 재지 않았다. 순정이 2.1 보다 옛 디스크 판만 읽는다면 우리 쓰기 뒤 순정이 볼륨을 못 읽을 수 있다. 그때 길은 백업 되쓰기다.
  - **틀린 전제(2026-12-12):** 처음 규칙은 순정 볼륨을 한 번 포맷하고 차지했다. 순정은 이 볼륨의 아이콘(`/ico`·`/ico2`·`/weather`)과 사진 설정을 쓴다. 포맷 뒤 순정으로 돌아간 기기는 화면이 깨지고 LAN 에 붙지 않았다. 그래서 한동안(2026-12-12–12-21) 순정 볼륨을 마운트하자마자 풀었고, 설정이 저장되지 않았다(`POST /api/settings` → `{"error":"flash"}`). 위의 공유로 바꾼 것은 소유자 지시다(2026-12-21).
- 설정은 FS 안의 파일이다(`FileSector` + `LittleFsOps`, `SettingsReady::AfterFsMount`). FS 밖의 raw 플래시는 모두 순정의 것이라 섹터를 따로 두지 않는다. 부트 장부도 없다.

### 이전 슬롯으로 돌아가는 길 (`lib/core/src/slot_guard.h`, `src/hal/esp32/app_main.cpp`)

2026-12-21 까지 이름은 「순정으로 돌아가는 길」(`stock_guard`)이었다. 규칙은 같고, 다른 슬롯이 판매자 펌웨어이든 우리 이전 이미지이든 같다.

1. `appSetup` 의 첫 줄: 다음 부팅을 다른 슬롯으로 돌려 둔다(`esp_ota_set_boot_partition(다른 슬롯)`). 이 함수는 그 슬롯의 이미지를 먼저 검증하므로, 비었거나 망가져 있으면 쓰지 않는다(Unarmed).
2. 와이파이 연결·시계(NTP)·우리 웹 서버 응답이 **끊김 없이 180 s**(`SlotGuard::kConfirmS`) 유지되면 그때 자기 슬롯을 다시 부팅 파티션으로 정한다. 부팅마다 한 번.
   - 웹 서버 응답: 20 s 마다 자기 IP 의 `GET /api/stock` 을 보내고 다음 루프들에서 `HTTP/1.x 200` 을 받는다(`httpOk`). WebServer 는 요청의 판으로 답하므로 우리 HTTP/1.0 요청에는 `HTTP/1.0 200` 이 온다. 처음 코드는 `HTTP/1.1 200` 만 받아 확정이 한 번도 되지 않았다(2026-12-12 기기)(lwIP 루프백, `CONFIG_LWIP_NETIF_LOOPBACK`).
3. 그 전에 리셋·크래시·워치독(루프 WDT 15 s, panic)·전원 차단이 나면 다음 부팅은 다른 슬롯이다. 판매자 펌웨어는 부팅을 우리에게 돌려주지 않는다. 우리 이전 이미지는 같은 규칙으로 3분 뒤 자기를 지킨다.
4. 업데이트(`POST /update`, 아래)가 다른 슬롯에 새 이미지를 다 쓰고 검증하면 `SlotGuard::handOver` 가 다음 부팅을 그 슬롯으로 정한다. 지침은 `Updated` 가 되어 다시 자기로 확정하지 않는다. 그리고 재시작한다. 새 이미지는 1번부터 같은 규칙으로 돈다: 3분 안에 건강하지 않으면 다음 부팅은 방금 업데이트를 받은 이미지다.
5. 웹: `GET /api/stock` 은 `{"guard":"trial|kept|updated|unarmed",...}`(이름은 예전 것을 둔다). `GET /api/stock/image` 는 다른 슬롯이 판매자 이미지일 때만 날것으로 보낸다. 우리 것인지는 `esp_app_desc_t` 의 `project_name` 이 돌고 있는 이미지와 같은지로 본다(판매자 `SDC2 V1.2.x` 는 비어 있다, 보관한 이미지에서 읽음). `GET /api/stock/fs` 는 `spiffs` 파티션을 날것으로 보낸다. 둘 다 읽기만, NVS 는 보내지 않는다. `POST /api/stock` 은 없다(2026-12-22).
6. 부트로더 롤백에 기대지 않는다. 우리 업데이트 뒤의 otadata 도 UNDEFINED 다: 롤백을 끈 빌드에서 `esp_ota_set_boot_partition` 은 새 항목의 `ota_state` 를 `ESP_OTA_IMG_UNDEFINED` 로 쓴다(ESP-IDF 5.5.6 `esp_ota_ops.c` `set_new_state_otadata`, 판매자 updater 와 같음). 그래서 어떤 이미지도 PENDING_VERIFY 가 되지 않고, 되돌림은 위 1–4번이 otadata 를 직접 바꾸는 것뿐이다. 3번 실패를 세는 규칙(sdc2-desk-clock: 전원 투입에 0, 그 밖의 리셋마다 +1, `.noinit` DRAM)은 두지 않는다. 우리 규칙은 첫 리셋 한 번에 다른 슬롯으로 가므로 셀 것이 없다.
7. 롤백 끔: `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=n`. 켜져 있으면 `esp_ota_set_boot_partition` 이 다른 슬롯을 NEW 로 쓰고, 롤백을 아는 부트로더라면 스스로 확인하지 않는 이미지(판매자)를 버린다. `tools/esp32_image.py` 가 sdkconfig 를 보고 켜진 빌드를 거부한다.

결과로 생기는 동작: 전원을 넣고 3분 안에 뽑으면 다음 부팅은 다른 슬롯이다. 두 슬롯이 모두 우리 것이면 그것은 이전 판이다(그 판이 3분 뒤 자기를 지키므로, 사람은 업데이트를 다시 올린다). 「새로 설치한 이미지만」 시험하지 않고 부팅마다 시험하는 이유: 확정한 뒤에 생기는 크래시 루프(설정·화면 파일·서버 응답 때문)도 3분 안이면 이전 슬롯으로 빠진다. 시리얼이 없는 기기에서 이것이 유일한 안전망이고, 대가는 이른 전원 차단 한 번에 이전 판으로 내려가는 것이다.

증명: `test/test_slot_guard`(native, 17 건). 부트로더처럼 otadata 가 가리키는 슬롯을 다음 리셋에 부팅하는 가짜 기기에서: 부팅 즉시 크래시 → 다른 슬롯, 179 s 에 리셋 → 다른 슬롯, 180 s 건강 → 우리, 확정 뒤 다음 부팅에서 30 s 크래시 → 다른 슬롯, 와이파이·시계·웹 중 하나라도 없으면 확정 안 됨, 한 번 끊기면 다시 셈, 확정 쓰기 실패는 다음 초에 다시, 다른 슬롯 검증 실패면 아무것도 쓰지 않음, 업데이트 넘김 뒤에는 다시 확정하지 않음(시험 중의 넘김도), otadata 쓰기는 부팅당 두 번, A/B: 업데이트 → 새 이미지가 30 s 에 실패 → 이전 슬롯이 자기를 지킴, 업데이트 → 새 이미지 180 s 건강 → 그 뒤 부팅마다 새 이미지, 상태 줄은 `HTTP/1.0 200`·`HTTP/1.1 200` 만 성공.

### 업데이트

- 2026-12-22 부터: `POST /update` 는 ESP8266 보드와 같은 계약이다(`src/hal/esp32/lan_update.cpp`, `lib/core` `upload_session`). manifest(보드·형식·크기·seq)를 쓰기 전에 검사하고, 첫 조각은 이 칩의 ESP 이미지 헤더여야 한다(0xE9, chip id `CONFIG_IDF_FIRMWARE_CHIP_ID`). 우리가 돌지 않는 슬롯에 `esp_ota_begin(OTA_WITH_SEQUENTIAL_WRITES)`(쓰는 만큼 지움: 슬롯을 한 번에 지우면 루프 워치독을 넘긴다)로 쓴다. 받은 크기와 SHA-256(mbedtls)이 manifest 와 같고 `esp_ota_end` 가 이미지 전체를 검증하면 `handOver` 하고 200 을 답한 뒤 재시작한다. 그 밖의 결과는 `esp_ota_abort` 이고 otadata 는 그대로다. 올리다가 끊기거나 전원이 꺼져도 돌고 있는 이미지와 otadata 는 그대로다.
- `GET /update` 는 같은 화면(`kUpdatePage`)에 이 보드의 안내를 앞에 붙인다(복구 모드 대신 다른 슬롯과 3분).
- `kBinMax` = 778,240(순정 updater 의 참고 상한). 마지막 한 번의 판매자 경유 설치도 이 크기를 지나야 하므로 우리 `/update` 도 같은 값을 쓴다(`/api/diag` `bin_max`). 빌드가 `firmware.bin` 을 이 값과 `partitions.csv` 의 앱 슬롯(786,432) 둘 다와 비교하고, 넘으면 실패한다. 판매자를 거칠 기기가 더는 없으면 슬롯 크기까지 올릴 수 있다.
- 2026-12-21 까지: 다른 슬롯은 순정뿐이라 우리 펌웨어는 앱 슬롯을 쓰지 않았다. `POST /update` 는 409 `via_stock` 이었고, `tools/esp32_image.py` 가 앱 슬롯 쓰기 코드(`esp_ota_begin` 등)의 링크를 막았다. 그 검사는 없앴다.

### 툴체인

- pioarduino `platform-espressif32` 55.03.313 = Arduino 코어 3.3.13, ESP-IDF 5.5.6. 공식 espressif32 는 C2 를 지원하지 않는다. C2 의 Arduino 라이브러리는 `custom_sdkconfig` 로 컴파일한다.
- `-march=rv32imc_zicsr_zifencei -mabi=ilp32` 를 컴파일·어셈블·링크 모두에(`tools/esp32_isa.py`). `tools/esp32_image.py` 가 ELF 에서 `amo*.w`·`lr.w`·`sc.w` 를 찾으면 실패한다.
- sdkconfig: 26 MHz, 롤백 끔, 루프 WDT panic 15 s, 루프백, 크기 줄이기(BT·IPv6·WPA3·로그·assert 끔, newlib nano). mDNS 는 넣지 않는다(43 KB). IP 배너에 `.local` 줄이 없다.
- 코드: ESP32 쪽은 `src/hal/esp32/`(부팅, `rtc_diag` = `.noinit` DRAM, `lan_update`)와 `src/hal/esp32/compat/`(`ESP8266WebServer.h` 등 이름 shim)에 있고, 공용 파일의 차이는 `#if defined(ESP32)` 로 둔다. ESP8266 복구 경로 파일(`boot.lock`)은 그대로다. 루트 `boot.lock` 은 바뀌지 않았다.

## 하지 않은 것과 남은 위험

- 기기에 올리지 않았다. 부팅·화면·와이파이·확정·순정 복귀는 모두 기기에서 확인해야 한다.
- 2026-12-22 의 우리 `POST /update`(쓰기·검증·넘김·재시작), 우리 이미지에서 우리 이미지로의 소프트 재시작 뒤 와이파이(H1), `GET /api/stock/image` 의 `project_name` 판정은 기기에서 확인하지 않았다. 빌드와 native 시험뿐이다.
- `app_main` 이전에 멈추는 이미지(IDF 시작, 정적 생성자, 잘못된 sdkconfig)는 1번 단계에 닿지 못한다. 그때는 순정 부트로더가 같은 이미지를 계속 부른다 = 벽돌. 같은 툴체인 계열(IDF 5.5.x, 26 MHz, rv32imc)로 이 기기에서 부팅한 기록은 sdc2-desk-clock 의 순수 IDF 이미지뿐이고, Arduino 이미지가 이 기기에서 부팅한 기록은 giovi321 의 것(다른 sdkconfig)뿐이다.
- 이미 포맷된 기기(2026-12-12 전 규칙)는 순정으로 돌아가도 순정 파일이 없다.
- 공유한 볼륨으로 순정이 뜨면 와이파이에 붙지 않는다(기기 2대, 2026-12-22, 위 「왜 써도 되나」). 원인은 모른다.
- Arduino 의 `nvs_flash_init` 은 NVS 가 꽉 찼거나(`NO_FREE_PAGES`) 새 형식이면 NVS 파티션을 지운다. 그러면 순정의 와이파이 자격도 지워진다(벽돌은 아님).
- 포털로 넣은 새 네트워크는 RAM 에만 있다(재부팅하면 순정이 저장한 네트워크로 돌아간다).
- `transit` 기능은 ESP32 에서 컴파일되지 않는다(`WiFiClient::keepAlive`). 이 보드의 기능 목록은 `weather` 하나다.

## 검증 모델(2026-12-22)

[0011-sdc2-tla/Sdc2Update.tla](0011-sdc2-tla/Sdc2Update.tla) 는 두 슬롯, otadata, 부팅마다의 지침(다른 슬롯으로 돌려 두고 180 s 뒤 되돌림), 판매자 `/update_ota`, kit 두 판(`ccb18c5`: `POST /api/stock`, 자체 `/update` 없음; `35faf9f`: 자체 A/B `/update`), 볼륨(`stock` → `shared`, 되돌릴 수 없음)을 담는다. 판매자 부팅 결과는 관찰을 그대로 넣었다: 전원 + `stock` 이면 와이파이, 소프트 재시작이면 전원을 다시 넣을 때까지 와이파이 없음, `shared` 면 늘 와이파이 없음. 「죽음」은 다음 부팅이 판매자이고 볼륨이 `shared` 인 상태다. 판매자는 otadata 를 바꾸지 않으므로 네트워크로도 전원으로도 나올 수 없다(TLC 가 `DeadStays` 로 확인).

| 설정 | 절차 | 결과 |
|---|---|---|
| A | 옛 README(판매자를 한 번 더 거침, 언제든), `ccb18c5`, 볼륨 `stock` | 죽음에 닿음: 부팅 → 백업 뒤 저장(`shared`) → 3분 안에 전원 → 판매자 |
| B | 새 README(`3e6bce4`: `stock` 일 때만), 같은 기기, 절차 밖 전원 차단 없음 | 닿지 않음. 이동은 끝까지 간다(두 슬롯 모두 kit) |
| C | 새 README, `ccb18c5`, 볼륨 `shared`, 전원 차단·크래시가 아무 때나 | 닿음: 부팅 → 3분 안에 전원 차단(또는 크래시) → 판매자 |
| D | 새 README, 두 슬롯 모두 `35faf9f`(첫 자체 업데이트 뒤), `shared`, 아무 때나 | 닿지 않음 |
| E | 새 README, `35faf9f` 이 `app1`, `app0` 은 아직 판매자, `shared`, 아무 때나 | 닿음: C 와 같은 두 걸음 |

뜻: `ccb18c5` 에 남아 `shared` 인 기기는 어느 부팅이든 3분 안의 정전·크래시 한 번이면 시리얼 없이는 못 살린다. 새 README 를 따라도 그렇다(README 는 일부러 판매자로 가지 말라고만 한다). 판매자를 거쳐 `35faf9f` 로 옮긴 기기도 첫 자체 `/update` 가 `app0` 의 판매자를 덮어쓰기 전까지 같은 위험이 있다(E). 그 뒤로는 안전하다(D).
