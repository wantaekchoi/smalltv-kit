# 처음 올리기

[English](flash.md) · 한국어

이 기기에는 쓸 수 있는 시리얼 포트가 없습니다. 잘못된 이미지가 올라가면 펌웨어 안의 복구 모드로만 되살릴 수 있습니다([복구](../use/recovery.ko.md)). 이 문서는 Ultra와 SD Pro용입니다. SDC2에는 복구 모드가 없고 규칙도 다르니 설치하지 마세요([README](../../README.ko.md#지원-기기)). 먼저 [하드웨어](../reference/hardware.ko.md)를 읽으세요. 순정에서 올리기와 순정으로 돌아가기는 제작자 본인의 기기에서만 해 봤습니다.

## 1. 순정으로 돌아갈 길 남기기

기기에 든 이미지는 시리얼 없이는 읽어 낼 수 없습니다. 순정 웹 페이지에 나오는 순정 버전(예: `9.0.50`)을 적어 두고, 제조사에서 같은 버전을 받으세요.

- GeekMagic SmallTV-Ultra: 제조사 저장소 [GeekMagicClock/smalltv-ultra](https://github.com/GeekMagicClock/smalltv-ultra)에 버전마다 폴더가 하나씩 있습니다(`Ultra-V9.0.24` … `Ultra-V9.0.50`). 폴더의 파일이나 그 안의 zip에서 raw `FW-Smalltv-Ultra-V<version>.bin`을 꺼내고 `md5 -r FW-Smalltv-Ultra-V<version>.bin`(리눅스는 `md5sum`)으로 확인하세요.

  | 버전 | 이미지 | 공개된 md5 |
  |---|---|---|
  | 9.0.24, 9.0.26 | `.bin` | 폴더의 `md5.txt` |
  | 9.0.31 | `.bin`과 그 zip | 폴더의 `md5.txt` |
  | 9.0.40 | `.bin`만 든 zip | 없음. 제조사 파일의 md5는 `2cb55f1baec41e6bc4b043bb8d6f1103`(510,496 B) |
  | 9.0.46, 9.0.50 | zip | zip 안의 `md5sum.txt` |

  md5가 같아야 합니다. `.bin`은 보관하세요.
- JUZIPi-tech SD Pro: 이미지를 공개하는 제조사 저장소가 없습니다. 판매자의 다운로드 드라이브에는 `SDPro_V1.0.6`이 있었는데 기기들이 보여 주는 `SD V1.1.7`보다 오래된 것이고, `SD V1.1.7` 이미지는 공개된 적이 없습니다. 내 버전의 이미지가 없으면 쓰던 순정 펌웨어 그대로 돌아갈 수 없습니다.

이 저장소는 제조사 이미지를 담지 않습니다.

## 2. 첫 설치 이미지 빌드하기

[빌드](build.ko.md)를 마친 뒤 `pio run -e geekmagic_ultra-first`(또는 `juzipi_sdpro-first`)를 돌립니다. 순정 업데이터가 이미지 크기를 제한하기 때문에 시계와 날씨만 들어 있습니다. 순정 펌웨어는 파일 시스템을 0x100000에 두고 그 아래에 우리 이미지를 받습니다. 그래서 첫 설치 이미지는 `boards/<board>/board.h`의 `kFirstInstallMax`를 넘으면 안 됩니다. `ENV_NAME=<board>-first scripts/gate.sh pre`가 이 한도를 넘으면 실패합니다. 우리 펌웨어가 한 번 돌고 나면 기기는 우리 배치(파일 시스템 0x200000)가 되어 전체 이미지를 받습니다.

- GeekMagic SmallTV-Ultra: 순정 업데이터가 받는 최대 크기는 `((0x100000 − stock image size rounded up to 4 KiB) − 0x1000)`을 4 KiB 단위로 내린 값입니다. 540,672 B(9.0.24, 9.0.26, 9.0.46), 536,576 B(9.0.50), 532,480 B(9.0.31, 9.0.40)입니다. `kFirstInstallMax`는 가장 작은 532,480 B라서, 첫 설치 이미지는 어느 버전에서든 올라갑니다.
- JUZIPi-tech SD Pro: 순정 페이지는 `POST /update_ota`(필드 `update`)이고, 파일 이름이 `SDP`로 시작해야 합니다(예: `SDP_smalltv.bin`). `kFirstInstallMax`는 0x7E000 = 516,096 B입니다. 파일 시스템에 처음 쓸 때 포맷하므로 판매자의 파일은 남지 않습니다([ADR-0006](../adr/0006-sdpro-flash-layout.md)).

## 3. 이미지 올리기

1. 순정 펌웨어로 기기를 집 와이파이에 붙입니다. 새것이거나 초기화한 Ultra는 순정 펌웨어가 접속점 `GIFTV`를 엽니다. 거기 접속해 `http://192.168.4.1`을 열고 집 네트워크를 고르세요(2.4 GHz만 됩니다. ESP8266은 5 GHz를 못 씁니다). SD Pro의 순정 펌웨어에는 자체 설정 접속점이 있으니 화면이나 설명서를 따르세요.
2. 기기 주소를 찾습니다. 붙고 나면 순정 화면에 나옵니다. 안 보이면 공유기의 DHCP 목록을 보거나, 같은 네트워크의 컴퓨터에서 `arp -a`나 `nmap -sn <your network>/24`를 돌려 새로 생긴 항목을 고르세요.
3. 순정 펌웨어의 업데이트 페이지 `http://<device address>/update`(SD Pro는 위에 적은 것)를 열고 Firmware 칸에 `.pio/build/<board>-first/firmware.bin`을 올립니다. 기기가 새 펌웨어로 재부팅합니다. 새 펌웨어의 화면이 나올 때까지 전원을 끄지 마세요. 이미지를 복사하는 동안 전원이 끊기면 시리얼로만 살릴 수 있습니다.

뽀모도로 포크의 펌웨어에서 넘어올 때도 같습니다. raw `firmware.bin`만 올리세요. 순정 업데이터가 이미지를 거절하면(크기, 형식) 시리얼 없이 갈 수 있는 다른 안전한 길은 없으니 우회하지 마세요.

다음: [와이파이 연결](wifi.ko.md). 그 뒤 전체 이미지를 LAN으로 올립니다([업데이트](../use/update.ko.md)).

## 올리기 규칙

첫 설치, 복구, 되돌리기까지 모든 업로드에 적용됩니다.

- raw `.pio/build/<env>/firmware.bin`만 올리고 `.gz`는 절대 올리지 마세요. 뽀모도로 포크의 복구는 창 크기가 8 KB인 gzip만 받습니다(우리 것은 32 KB라 거절됩니다). gzip을 올리면 부트로더가 섹터 0을 다시 쓰는데, 우리 DIO 헤더는 업데이터가 남겨 둘 DOUT 헤더와 다릅니다(업데이터는 raw `.bin`일 때만 플래시 모드를 고쳐 줍니다). 뽀모도로 포크와 순정 업데이터는 이것을 대신 막아 주지 않습니다. 우리 복구는 첫 바이트가 `0xE9`가 아닌 업로드(gzip `1f 8b` 포함)를 HTTP 400으로 거절하고, 아무것도 쓰지 않은 채 계속 돕니다.
- 다른 펌웨어의 업데이트 페이지에서는 Firmware 칸만 쓰세요. Filesystem 칸은 0x200000부터 0x3F9FFF까지 덮어씁니다. 우리 복구 페이지에는 Filesystem 칸이 없습니다.
- CI 산출물은 복구 비밀번호가 공개된 가짜 빌드입니다. 절대 올리지 마세요.
- `firmware.bin`에는 복구 비밀번호가 평문으로 들어 있습니다. 남에게 주지 마세요.
