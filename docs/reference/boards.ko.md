# 보드

[English](boards.md) · 한국어

| 보드 | env | 디렉터리 |
|---|---|---|
| GeekMagic SmallTV-Ultra | `geekmagic_ultra`(업데이트), `geekmagic_ultra-first`(순정에서 첫 설치) | [boards/geekmagic_ultra/](../../boards/geekmagic_ultra/) |
| JUZIPi-tech SD Pro (Smart Weather Clock) | `juzipi_sdpro`(업데이트), `juzipi_sdpro-first`(순정에서 첫 설치) | [boards/juzipi_sdpro/](../../boards/juzipi_sdpro/) |
| JUZIPi SD PRO, ESP32-C2 판(순정 펌웨어 `SDC2 V1.2.x`) | `juzipi_sdc2`(**시험 중, 설치하지 마세요.** [README](../../README.ko.md#지원-기기) 참고. 날씨만) | [boards/juzipi_sdc2/](../../boards/juzipi_sdc2/) |
| 지어낸 보드(이식 예시, 실물 없음) | `example_generic` | [boards/example_generic/](../../boards/example_generic/) |

SDC2 보드는 앱 슬롯이 둘인 ESP32-C2입니다. 켠 뒤 3분 동안 정상을 유지하지 못하면 다음에는 다른 슬롯의 이미지로 부팅합니다. 첫 LAN 업데이트가 덮어쓰기 전에는 순정 펌웨어이고, 그 뒤로는 그 업데이트 전에 돌던 kit 이미지입니다. `/api/diag`가 `"fs":"stock"`이 아닌 다른 값을 보이면 순정 펌웨어로 절대 부팅하지 마세요([ADR-0011](../adr/0011-sdc2-stock-slot-and-fs.md)). ESP8266 보드 둘은 쓸 수 있는 시리얼 포트가 없는 ESP-12F(4 MB 플래시)라서, 잘못 올렸을 때 돌아올 길은 펌웨어 안의 복구 모드뿐입니다([기기 되살리기](../use/recovery.ko.md)). 핀과 칩은 [하드웨어](hardware.ko.md)에, 플래시와 RAM 배치는 [메모리 맵](memory-map.ko.md)에 있습니다. 보드를 더하려면 [보드 이식](../make/porting.ko.md)을 보세요.
