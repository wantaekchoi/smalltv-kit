# ADR-0004: 복구 모드에서 화면을 켜고 복구 AP 접속 QR을 띄운다

Status: accepted (2026-11-18)

번호는 이 배포판의 ADR이다. 원본 smalltv의 ADR(이 저장소에 없음)과 번호가 겹친다.

## 왜

복구 모드(짧은 부팅 세 번)는 화면을 켜지 않았다. `app_main.cpp`가 부팅 직후 백라이트를 끄고(ADR-0002), `recovery.cpp`는 "No STA, no settings, no display"였다. 그래서 복구에 들어갔는지 화면으로는 알 수 없었고, AP 이름·비밀번호·주소는 `secrets.env`와 문서를 따로 찾아봐야 했다. 원본 ADR-0006은 설정 포털에 QR을 넣으면서 "Recovery is unchanged"라고 적었고, ADR-0003은 "A random password shown on the screen"을 화면 의존이라는 이유로 버렸다.

소유자 결정(2026-11-18):

> 화면이 켜져서 복구모드 ap qr이 켜지는게 내 생각이었다니까

> 복구 비번 알아서 뭐하게 복구모드를 해야 복구모드들어가지

위협 모델: 복구 화면에 비밀번호가 보이려면 기기를 손에 쥐고 전원을 세 번 껐다 켜야 한다. 그만큼 접근한 사람은 이미 복구에 들어갈 수 있으므로 화면에 비밀번호를 보여도 된다. 설정 포털 화면은 다르다. 포털은 Wi-Fi가 끊기면 저절로 열리고 누구나 볼 수 있으므로 `SETUP_AP_PASS`는 계속 `RECOVERY_AP_PASS`와 달라야 한다(빌드 검사 유지).

## 무엇

- 설정 포털과 같은 방식이다. QR은 빌드 때 만든다. 기기에는 QR 인코더가 없고 비트맵을 옮겨 그리기만 한다. `tools/wifi_qr.py`가 화면 두 장을 만든다(`SCREENS`).
  - `setup`: 전과 같다. `wifi_qr.h`(`WIFI_QR_*`), `setup_text.txt`. 생성물은 바이트 단위로 같다.
  - `recovery`: `recovery_qr.h`(`RECOVERY_QR_*`), 240×230 1bpp, PROGMEM. QR은 `WIFI:T:WPA;S:SmallTV-Recovery;P:<RECOVERY_AP_PASS>;;`이고, 아래에 `SmallTV-Recovery`, `192.168.4.1/update`가 들어간다. 글자는 `tools/recovery_text.txt`(DOSGothic 16 px). 2배로는 240 px를 넘어서(`SmallTV-Recovery`는 256 px) 1배로 그린다. `make_text`는 2배가 들어가면 2배, 아니면 1배를 쓴다.
  - 비밀번호는 `secrets.env`에서 읽는다. 형식 검사는 전처럼 `secrets.py`(잠금)가 하고, `wifi_qr.py`도 같은 정규식으로 한 번 더 본다.
- `src/boot/recovery.cpp`: `server.begin()` 다음에 `recoveryScreen()`을 한 번 부른다. `displayBegin(SPI_HZ)` 뒤 2줄 띠(스택 960 B)로 `qrRender`를 120번 부르고 `displayPush`한 다음 백라이트를 255로 올린다. 함수는 `noinline`이라 서버 루프에 들어가기 전에 스택이 풀린다. 새 RAM(bss)은 없다.
- 순서가 핵심이다. AP와 `/update`가 먼저 뜨고 화면은 그 뒤다. 화면 드라이버가 아무 일도 안 하거나 실패하고 돌아와도 복구는 그대로다.
- `app_main.cpp`는 바꾸지 않았다. 부팅 직후 백라이트를 끄는 것은 그대로고, 복구 화면이 다시 켠다. `board_api.h`의 주석만 그에 맞게 고쳤다.
- 잠금: 루트 `boot.lock`의 `src/boot/recovery.cpp` 한 줄만 바뀌었다. 세 보드의 `boards/*/boot.lock`은 그대로다(`.ld`를 안 건드렸다). 세 env마다 `scripts/gate.sh lock`을 돌렸다.
- 원본 ADR-0006의 "Recovery is unchanged"는 화면에 한해 이 ADR이 대신한다. 0006에 이 문서를 가리키는 말을 붙였다. 원본 ADR-0003의 "No STA, no settings, no display"와 "A random password shown on the screen"(버린 안)도 화면에 한해 같다. 비밀번호는 무작위가 아니라 `secrets.env`의 값이다.

## 남는 것

- 복구 경로가 잠기지 않은 화면 코드에 기댄다. `src/display/st7789.cpp`, `lib/core/src/qr_render.cpp`, 생성 스크립트 `tools/wifi_qr.py`는 `boot.lock`에 없다. ADR-0002의 `board.h`와 같은 수준이다. 이 코드가 멈추면(무한 루프) AP는 떠 있어도 `/update`가 응답하지 않는다. 같은 드라이버를 일반 모드가 부팅마다 돌리므로 그런 이미지는 올리기 전에 드러난다고 본다. 잠금에 넣으면 화면 드라이버 수정마다 ADR이 필요해져서 넣지 않았다.
- 복구 이미지가 화면 핀(GPIO0 DC, GPIO2 RST)을 구동한다. `displayBegin`과 `cmd()`는 둘 다 HIGH로 끝내고, 업로드 뒤 재시작은 전처럼 `bootPinsHigh()`를 거친다(`raw_upload.cpp`, 그대로).
- QR에 복구 비밀번호가 들어간 `recovery_qr.h`는 `.pio/build/<env>/`에만 생긴다(gitignore). `firmware.bin`에는 원래 평문 비밀번호가 있으므로 새로 새는 것은 없다.
- 보드 H1 핀이 틀리면 복구 AP는 뜨지만 QR이 안 보인다(`docs/make/porting.ko.md`).

## 검증

- `make check`: 통과(`pio test -e native` 295/295, `wifi_qr ok`, `no_alloc_check: OK`, `gate_selftest: PASS`, `boundary: ok`, `wasm_check: OK`, `wasm_golden: OK`).
- `test/test_wifi_qr.py`에 더한 것: `build()`가 만든 `recovery_qr.h`를 `qrRender`로 그려 OpenCV로 읽으면 정확히 `WIFI:T:WPA;S:SmallTV-Recovery;P:recovery-only-1;;`이고, 같은 빌드의 설정 QR은 `SETUP_AP_PASS`만 담는다. 63자에 `;,:`가 들어간 복구 비밀번호도 화면에 들어가고 그대로 읽힌다. `RECOVERY_AP_PASS`가 없거나 짧으면 `build()`가 멈춘다.
- 세 env 모두 `ALLOW_DUMMY_PASS=1`로 빌드했고 `gate.sh pre` 통과. 바꾸기 전과 비교:

  | env | iram | data+rodata+bss | bin (전 → 후) |
  |---|---|---|---|
  | geekmagic_ultra | 28707 (같음) | 47572 (같음) | 471024 → 478032 (+7008) |
  | juzipi_sdpro | 28707 (같음) | 47632 (같음) | 471648 → 478672 (+7024) |
  | example_generic | 28707 (같음) | 47572 (같음) | 471040 → 478064 (+7024) |

  늘어난 것은 거의 `RECOVERY_QR_BITS`(6900 B, 플래시)와 `recoveryScreen()`(116 B)이다. `geekmagic_ultra-rehearsal`도 빌드된다.
- 실기에는 올리지 않았다. 복구 화면이 실제로 켜지는지, 휴대폰이 QR로 AP에 붙는지는 확인하지 않았다.
