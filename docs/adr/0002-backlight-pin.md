# ADR-0002: 복구 경로의 백라이트 핀을 보드 값(H1 `kBL`)으로

Status: accepted (2026-11-18)

번호는 이 배포판의 ADR이다. 원본 smalltv의 ADR(이 저장소에 없음)과 번호가 겹친다.

## 왜

잠긴 `src/app_main.cpp`는 부팅 직후 백라이트를 끄려고 GPIO5를 HIGH로 구동했다(`kBacklightPin = 5`). 화면 코드(`st7789.cpp`)는 이미 보드의 `board::Display::kBL`(기본값 5, `src/board_api.h`)을 쓴다. 그래서 백라이트가 다른 핀인 보드에서는 복구 경로가 엉뚱한 GPIO5를 구동하고 복구 모드의 백라이트 상태가 정해지지 않았다(`docs/make/porting.ko.md` 4절의 옛 문구). ADR-0001 Consequences가 미뤄 둔 항목이다.

## 무엇

- `app_main.cpp`가 `"board.h"`를 include하고 `kBacklightPin = board::Display::kBL`로 쓴다. 세 보드의 `board.h`는 고치지 않는다. 셋 다 `DisplayDefaults`의 기본값 5를 물려받는다(H1 패턴: 다를 때만 덮어쓴다).
- active-low 여부는 보드 값으로 만들지 않는다. 코어 전체가 이미 active-low를 전제한다(`st7789.cpp`의 `digitalWrite(kBL, HIGH)`, `analogWrite(kBL, 255 - level)`). 그런 보드가 나오면 그때 훅으로 올린다(ADR-0001 Decision 1).
- `kLedgerSector`(0x3FA000)는 그대로 코어 값이다. 보드 차이가 아니라 불변식 I1이고, `gate.sh pre`가 이 파일에서 읽어 각 보드의 FS·설정 섹터와 겹치지 않는지 검사한다.
- relock 김에 ADR-0001이 미뤄 둔 잠금 파일의 낡은 주석 두 곳을 고쳤다(`sector_flash.cpp`의 ld 경로, SD Pro `.ld`의 `BOARD_STOCK_FS`). 주석만 바뀌었다.
- 잠금: 루트 `boot.lock`(`app_main.cpp`, `sector_flash.cpp`)과 `boards/juzipi_sdpro/boot.lock`(`.ld`)을 다시 썼다. 다른 두 보드의 잠금은 그대로다.

## 남는 것

보드의 `board.h`가 이제 잠긴 복구 경로에 값을 넣는다. `board.h`는 잠금 대상이 아니므로 `kBL`을 바꿔도 gate는 잡지 않는다. `app_main.cpp`가 이미 잠기지 않은 헤더(`app_main.h`, `app/normal.h`)를 include하는 것과 같은 수준이다.

## 검증

- `make boundary`: ok. `make gatetest`: PASS. `pio test -e native`: 302개 중 295 통과, 7 건너뜀(이전과 같음).
- 세 env를 `.pio/build/<env>`를 지우고 커밋된 트리에서 빌드했고, 셋 다 `gate.sh pre` 통과(잠금 해시 일치).
- 크기는 ADR-0001 표와 같은 방식(깨끗한 빌드, `ALLOW_DUMMY_PASS=1` 예시 secrets)으로 바꾸기 전 코드와 비교했다. 차이는 없다.

  | env | PIO RAM | PIO Flash | text | data | bss | bin |
  |---|---|---|---|---|---|---|
  | geekmagic_ultra (전·후) | 47524 | 466715 | 464995 | 1780 | 40656 | 470864 |
  | juzipi_sdpro (전·후) | 47596 | 467339 | 465611 | 1788 | 40680 | 471488 |

- 두 실기 env의 `appSetup` 역어셈블이 전후 같다(`movi.n a2, 5` 다음 `pinMode`·`digitalWrite(5, HIGH)`). `firmware.bin`의 다른 바이트는 빌드 정보(GIT_REV, FW_SEQ)와 체크섬뿐이다.
- 실기에는 올리지 않았다. 생성 코드가 같으므로 ADR-0001 완료 기준 ②의 실기 회귀와 따로 할 것은 없다.
