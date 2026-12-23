# 펌웨어 빌드하기

[English](build.md) · 한국어

PlatformIO(`pio`), git, Python 3이 필요합니다. 전체 시험(`make check`)에는 zig, node, uv, 호스트 C++ 컴파일러도 듭니다.

## 1. 설정 파일 두 개 만들기

저장소 맨 위의 예시 파일을 복사해 채우세요. 두 파일 모두 커밋되지 않습니다(`.gitignore`).

```sh
cp secrets.env.example secrets.env       # required
cp location.env.example location.env     # required
```

`secrets.env`:

| 키 | 무엇 |
|---|---|
| `RECOVERY_AP_PASS` | 복구 와이파이 `SmallTV-Recovery`의 비밀번호([복구](../use/recovery.ko.md)) |
| `SETUP_AP_PASS` | 설정 와이파이 `SmallTV-Setup`의 비밀번호([와이파이 연결](wifi.ko.md)). 복구 비밀번호와 다른 값 |
| `RELAY_HOST`, `RELAY_TOKEN` | 선택. 중계의 LAN 주소(`:port`는 선택)와 토큰([중계](../use/relay.ko.md)). 비워 두면 근처 보기, 비행기 화면, 차트가 꺼진 채로 있음 |
| `FEEDS_HOST`, `FEEDS_TOKEN` | 선택. 차트만 따로 쓰는 중계. 비우면 `RELAY_*` 두 값을 씀 |

두 비밀번호는 `A-Za-z0-9`와 ``!#%&()*+,./:;<=>?@^_{|}~-``로 된 8~63자입니다. 예시 값 그대로이거나, 비어 있거나, 둘이 같으면 빌드가 멈춥니다. 같은 이름의 환경 변수가 파일보다 우선하므로 한 기기만 다른 중계로 빌드할 수 있습니다: `RELAY_HOST=… RELAY_TOKEN=… pio run -e <env>`.

`location.env`에는 `LAT`와 `LON`(십진 도)이 들어갑니다. 날씨와 근처 보기가 처음에 쓰는 장소입니다. 나중에 설정 페이지에서 바꿀 수 있습니다([설정](../use/settings.ko.md)).

## 2. 빌드

git 체크아웃에서 빌드하세요. LAN 업데이트 순번 `FW_SEQ`가 HEAD 커밋 시각이기 때문입니다([ADR-0003](../adr/0003-fw-seq-commit-time.md)).

```sh
pio run -e geekmagic_ultra                   # -> .pio/build/geekmagic_ultra/firmware.bin (raw, first byte 0xE9)
ENV_NAME=geekmagic_ultra scripts/gate.sh pre # recovery path hash locks, size budgets, raw image, FS bounds
make boards                                  # every board built and gated
```

순정 펌웨어에서 처음 설치할 때는 env가 `<board>-first`이고, 그 뒤의 업데이트는 모두 `<board>`입니다. 보드는 `geekmagic_ultra`나 `juzipi_sdpro`입니다([보드](../reference/boards.ko.md)). 올릴 파일은 raw `.pio/build/<env>/firmware.bin`입니다. 빌드는 `.gz`를 만들지 않습니다.

`firmware.bin`에는 복구 비밀번호가 평문으로 들어 있으니 남에게 주지 마세요. CI 산출물은 공개된 가짜 비밀번호로 빌드한 것이니 올리지 마세요.

## 3. 기능 고르기

기능은 빌드할 때 고릅니다. `platformio.ini`의 `custom_features`에 목록이 있습니다([ADR-0005](../adr/0005-feature-modules.md)). 하나를 빼려면 내 env에 그 기능을 뺀 목록을 다시 적으세요. `companion`(화면 가장자리를 걷는 작은 텔레비전, 티비 친구)을 빼면 그 코드가 이미지에 들어가지 않습니다. 화면 파일의 `{"t":"companion"}` 항목은 받아들이되 그리지 않습니다(`PUT /api/screen`이 `dropped`에 적어 줍니다).

다음: [올리기](flash.ko.md).
