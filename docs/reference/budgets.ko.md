# 기기 자원 예산

ESP8266 한 대의 한도와 지금 쓰는 양, 그 한도를 지키는 검사입니다. 이미지 행 말고는 모두 ESP8266 기준입니다. 정적 RAM·이미지는 `pio run` 뒤 `scripts/gate.sh pre` 출력이고, 기기 값은 `/api/diag`에서 읽습니다. 메모리 배치 전체는 [memory-map.ko.md](memory-map.ko.md)에, 페이스 부하 식은 [face-budget.ko.md](face-budget.ko.md)에 있습니다.

## 새 기능은 나눗셈부터

기능을 만들기 전에 아래 표에서 그 기능이 쓸 한도 행을 고르고, 남은 여유를 쓸 양으로 나누세요. 몫이 1보다 작으면 설계를 바꾸세요. 예를 들어 정적 RAM은 한도에서 아래 「지금 크기」를 뺀 만큼만 남으니 그보다 큰 표는 RAM에 둘 수 없습니다. 전체 화면 10 fps는 SPI만으로 CPU 42 %를 씁니다. 연결 하나는 힙을 3.4 KB까지 씁니다. 기능을 넣은 뒤에는 `make budgets`로 「지금 크기」를 다시 쓰세요. 「검사」가 「없음」인 행은 그 기능의 PR에서 수치를 직접 적으세요.

## 표

| 자원 | 한도(출처) | 계산식 | 지금(근거) | 여유 | 검사 |
|---|---|---|---|---|---|
| CPU(페이스 하나) | 예측 `busy_pct` 50 %, 한 프레임은 틱 안에. 50 %를 넘는 불·물고기·Lenia는 상한이 따로 있음(81·75·64, `test/test_gen/test_main.cpp:139-143` `kCosts`·`kBudget`, ADR-0005 F7) | base 4 + (step + 띠 × (10 µs + band) + px × (draw + 690 ns)) ÷ tick — [face-budget.ko.md](face-budget.ko.md) | 예측 토마토 5, 모래 39, 산수화 28, 새 떼 21(낮)/35(밤), 오로라 40, 해파리 46, Lenia 62, 물고기 72, 불 80 %. 기기 실측: 모래 38–46(한 겹을 한 줄기로 붓던 때, 예측 16), 새 떼 45. 바뀐 곳만 그리는 이 둘은 예측보다 높고, 아직 원인을 모름(face-budget.ko.md 「보정 2」) | 페이스마다 50 − 예측 | `test/test_gen` `gen_face_budget`(`pio test -e native`, CI) |
| 정적 RAM(DRAM) | `.data + .rodata + .bss` ≤ 49,152 B(`scripts/gate.sh:23` `DATA_MAX`). 데이터시트의 「힙 + 데이터 약 50 kB」에 힙 몫을 남긴 값(`scripts/gate.sh:21`) | `xtensa-lx106-elf-size` 세 섹션의 합 | 아래 「지금 크기」 | 한도 − 지금 | `scripts/gate.sh pre`(`make boards`, CI) |
| IRAM | 32,768 B(`scripts/gate.sh:22` `IRAM_MAX`) | `.text + .text1` | 아래 「지금 크기」 | 한도 − 지금 | `scripts/gate.sh pre` |
| 이미지(플래시) | 1,000,000 B(`boards/geekmagic_ultra/board.h:14`, `boards/juzipi_sdpro/board.h:20` `kBinMax`). 두 이미지가 FS 시작 0x200000 아래에 들어가야 함. 순정에서 하는 첫 설치 이미지만 더 작음: Ultra `geekmagic_ultra-first` 532,480 B(`boards/geekmagic_ultra/board.h:19` `kFirstInstallMax`), SD Pro `juzipi_sdpro-first` 516,096 B(`boards/juzipi_sdpro/board.h:23` `kFirstInstallMax`). SDC2는 778,240 B(`boards/juzipi_sdc2/board.h:25` `kBinMax`, 앱 슬롯 786,432 B 안), `example_generic`은 983,040 B(`boards/example_generic/board.h:16`) | `firmware.bin` 크기 | 아래 「지금 크기」 | 한도 − 지금 | `scripts/gate.sh pre` |
| 힙 | 코드에 정한 한도 없음. 정적 RAM을 뺀 DRAM이 힙이고, Wi-Fi·lwIP 버퍼도 거기서 사용 | 부팅 뒤 남은 힙 − 그때그때 잡는 것. 큰 것은 계산형 페이스의 상태 블록 3,440 B(`lib/core/src/gen_kit.h:107-108`)와 TCP 연결(아래 행) | `heap_min` 21–27 KB(기기 `/api/diag`, 계산형 페이스를 돌릴 때). 시계·날씨 페이스의 한 부팅: `heap` 28,576 B, `heap_min` 26,416 B([memory-map.ko.md](memory-map.ko.md)) | 최저점에서 약 21 KB. 최악의 연결 합계(아래)와 같은 크기 | 없음. 기기에서 `/api/diag` `heap_min`, 상태 블록을 못 받은 횟수 `gen_nomem`으로 확인 |
| TCP 연결 | `MEMP_NUM_TCP_PCB` 5(`lwipopts.h:444`)는 **지켜지지 않음**. `MEMP_MEM_MALLOC` 1(`lwipopts.h:279`)이라 PCB를 힙에서 받음. `liblwip2-536-feat.a`의 `memp_malloc`은 개수를 세지 않고 `mem_malloc(184)`만 호출(디스어셈블, `memp_TCP_PCB` 크기 0xB8). 실제 한도는 힙. 연결 하나가 쓰는 버퍼: `TCP_MSS` 536(`-DPIO_FRAMEWORK_ARDUINO_LWIP2_LOW_MEMORY`, `tools/platformio-build.py:248`), 받기 `TCP_WND` 4 × 536 = 2,144 B(`lwipopts.h:1251`), 보내기 `TCP_SND_BUF` 2 × 536 = 1,072 B(`lwipopts.h:1326`) | 연결 하나 ≤ 184 + 2,144 + 1,072 ≈ 3.4 KB. 기기가 여는 연결: 웹 서버 대기 1(80번, listen PCB) + 처리 중 1 + 기다리는 연결 ≤ 5(`WiFiServer.cpp:39` `MAX_PENDING_CLIENTS_PER_PORT`) + 날씨·비행·피드가 같이 쓰는 HTTP 클라이언트 1(`src/net/http_get.cpp:1-3`, 한 번에 하나: `lib/core/src/poll_sched.h` `pollTurn`). 관리 요청(설정·화면·LAN 업데이트·diag)은 웹 서버 쪽. 활성 ≤ 7개, 최악 7 × 3.4 ≈ 24 KB. 기기가 먼저 닫은 연결은 TIME-WAIT로 2 × `TCP_MSL` = 120 s 동안 PCB 184 B를 더 차지(`lwip/priv/tcp_priv.h:137`) | 보통 2개(diag 요청 + 폴 하나). 실측 수단: `/api/diag` `tcp_active`·`tcp_tw`(지금 열린 PCB, 이 요청 포함)·`http_conn_fails`(connect 실패 누적). 아직 기기 값 없음 | 활성 7개 최악이 힙 최저점과 같음. 웹 클라이언트가 동시에 셋 넘게 붙으면 폴 연결이 힙을 못 받을 수 있음 | 없음. 기다리는 연결이 5개를 넘으면 lwIP가 SYN을 소리 없이 버려서 셀 수 없음 |
| 화면 파일 | 2,048 B(`lib/core/src/screen_file.h:18` `kScreenMax`). 띠 버퍼 7,680 B에 들어가야 함(`src/app/normal.cpp:231` `static_assert`). 토큰은 224 개(`lib/core/src/json_pool.h:10` `kJsonTok`) | 파일 바이트 수 | 가장 큰 기본 화면 454 B(`docs/screens/feeds.json`) | 1,594 B | `test/test_screen_file`(2,048 B 통과, 2,049 B `TooBig`), `static_assert` |
| HTTP 응답 본문 | 2,048 B(`lib/core/src/http_body.h:6` `kHttpBodyMax`). 본문 전체가 lwIP 받기 창(2,144 B) 안에 있어야 한 턴에 복사됨(`lib/core/src/http_get.h:10-12`) | Content-Length | 비행·날씨·피드 답은 이 안에 듦. 넘으면 읽지 않고 거절 | 96 B(창 − 본문 상한) | `test/test_http`(2,048 B 받기, 넘으면 거절). 창과의 관계는 주석뿐 |
| 중계 호출 | 기기 → 중계: `GET /t`를 묶음의 `next` 초마다(10–300 s, 없으면 120 s: `lib/model/contract_limits.h` `kNextMinS`·`kNextMaxS`·`kNextDefaultS`), 보여 줄 화면이 없으면 60 s마다 확인만(`features/transit/feature.cpp` `kIdleMs`), 밤에는 4 배 길게(`lib/core/src/poll_sched.h` `kNightStretch`). 중계 → 공개 상류(adsb.lol, adsb.fi): 상류 하나마다 시간당 `UPSTREAM_PER_HOUR`(기본 60). 중계는 [../use/relay.ko.md](../use/relay.ko.md) | 기기 하나 ≤ 86,400 ÷ 120 = 720 회/일(`next`가 10 s면 8,640). 안내판이 떠 있고 영역에 비행기가 있으면 `next`마다 비행기도 한 번 더 물어 두 배(1,440, 10 s면 17,280). 상류 하나 ≤ 60 × 24 = 1,440 회/일. 실시간 호출은 기기가 10 분 넘게 묻지 않으면 중단(`relay/plan.py` `IDLE_S`) | `next`가 120 s일 때 기기 하나면 720 회/일 이하, 안내판이 떠 있으면 1,440 회/일 이하. 밤에는 4 배 긺 | 상류 한도 안에서 기기 수와 무관 | `test/test_transit`(`next` 자르기), `relay/test_transit.py` `test_calls_an_hour` |

## 지금 크기

정적 RAM·IRAM·이미지는 `make boards`가 만든 이미지의 `scripts/gate.sh pre` 출력입니다(CI 더미 비밀값, 커밋된 트리). `make budgets`가 이 표를 그 출력으로 다시 쓰고, `make budgets ARGS=--check`는 표가 출력과 다르면 실패합니다.

<!-- generated:sizes -->
| env | 정적 RAM | IRAM | 이미지 |
|---|---|---|---|
| `geekmagic_ultra` | 48,124 / 49,152 B | 28,707 / 32,768 B | 541 / 976 KiB |
| `geekmagic_ultra-first` | 46,844 / 49,152 B | 28,707 / 32,768 B | 453 / 976 KiB |
| `juzipi_sdpro` | 48,108 / 49,152 B | 28,707 / 32,768 B | 541 / 976 KiB |
| `juzipi_sdpro-first` | 46,840 / 49,152 B | 28,707 / 32,768 B | 453 / 976 KiB |
| `juzipi_sdc2` | — | — | 710 / 760 KiB |
| `example_generic` | 48,124 / 49,152 B | 28,707 / 32,768 B | 541 / 960 KiB |
<!-- /generated:sizes -->

- 정적 RAM: 고치는 중인 트리는 `GIT_REV`에 `+`가 붙어 4 B 늘 수 있습니다(정렬). 측정 모드가 약 296 B를 씁니다: 프레임 고리 20 × 12 B + seq 4 B = 244 B(`lib/core/src/frame_ring.h`), `genSlot`의 스텝 사이클 4 B, 직전 프레임 시각 4 B, 측정 페이스 1 B, 나머지는 경로 이름·문자열. 고리를 16 칸으로 줄이면 48 B가 돌아옵니다. 실제 `RELAY_HOST`가 들어가면 그 길이만큼 줍니다.
- 이미지: 순정에서 하는 첫 설치 이미지만 한도가 작습니다(위 표). 크기는 KiB로 올림해 적습니다.

## 값을 다시 뽑는 법

- 정적 RAM·IRAM·이미지: `make boards` 뒤 `make budgets`(위 표). 한 보드만: `pio run -e <env> && ENV_NAME=<env> scripts/gate.sh pre`의 `sizes:` 줄.
- CPU 예측: `pio test -e native -f test_gen -v`의 `budget` 줄.
- 힙·TCP·CPU 실측: 기기 `/api/diag`의 `heap_min`, `gen_nomem`, `tcp_active`, `tcp_tw`, `http_conn_fails`, `busy_pct`, `draw_ms_last`.
- 페이스 하나의 프레임별 사이클(스텝·그리기·SPI)과 px·띠 수: 측정 모드, `scripts/measure_faces.py`([face-budget.ko.md](face-budget.ko.md) 「기기에서 재기」).
- lwIP 값: `~/.platformio/packages/framework-arduinoespressif8266/tools/sdk/lwip2/include/lwipopts.h`. 같은 패키지의 `tools/platformio-build.py`가 빌드 플래그마다 `TCP_MSS`와 라이브러리를 고릅니다.
