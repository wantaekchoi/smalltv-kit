# 구조

[English](architecture.md) · 한국어

kit는 네 층입니다. 안쪽 층은 바깥 층을 include하거나 import하지 않습니다. L1 엔티티(움직이는 것, 정류장과 출발,
거리와 시간의 모델), L2 유스케이스(범위 안의 것 고르기, 남은 시간 세기, 노선을 따라 차량 옮기기,
화면의 논리), L3 인터페이스 어댑터(형식: 중계의 답, 영역 파일, 제공자의 바이트),
L4 프레임워크와 드라이버(Arduino와 ESP8266 SDK, 디스플레이, 파일 시스템, 와이파이, 중계의 HTTP 서버,
PC 도구)입니다. 어떤 경로가 어느 층인지, 층마다 쓸 수 있는 헤더와 모듈이 무엇인지는 `scripts/arch.py`의 표에
있습니다. 어기면 `make boundary`가 파일과 줄을 대며 실패합니다.

그림은 저마다 바로 위에 적은 물음 하나에 답하고, 상자는 최대 12개입니다. 모듈 나무, 층, 의존 그림은 `make archdoc`이 만들고, 그 안의 글은 영어입니다. 나무는 git이 아는 디렉터리에서 나오며
(`scripts/arch.py`의 `SUBSYSTEMS`) 상자 하나가 디렉터리 하나입니다. 층과 의존 그림은 그 표와 코드의 `#include`·`import` 줄에서 나오며 상자 하나가 부분 하나입니다(`scripts/arch.py`의 `PARTS`).
그림이 코드와 다르거나 상자가 12개를 넘으면 `make boundary`가 실패합니다. 마지막 네 그림은 손으로 그렸습니다.
그 줄들이 보여 줄 수 없는 것입니다(자료가 언제 움직이는지, 개인 사본이 kit를 어떻게 따라가는지, 업데이트나 정전이 칩마다 무슨 일을 하는지).

## 모듈 나무

kit, 펌웨어, 중계가 각각 어떤 디렉터리로 돼 있는지 보여 줍니다.

<!-- generated:treekit -->
**What are the kit's parts?**

```mermaid
%%{init: {"flowchart": {"wrappingWidth": 110, "nodeSpacing": 16, "rankSpacing": 40, "padding": 6, "subGraphTitleMargin": {"top": 4, "bottom": 14}}}}%%
flowchart TD
  k["kit<br/><small>four subsystems, by the directories git lists</small>"]
  g1["firmware<br/><small>195 files</small>"]
  k --> g1
  n2["src/<br/><small>45 files · app/, boot/, display/, hal/, net/</small>"]
  g1 --> n2
  n3["boards/<br/><small>16 files · example_generic/, geekmagic_ultra/, juzipi_sdc2/, juzipi_sdpro/</small>"]
  g1 --> n3
  n4["lib/<br/><small>57 files · core/, model/, transit/</small>"]
  g1 --> n4
  n5["features/<br/><small>77 files · aurora/, birds/, companion/, feeds/, fire/, fish/, jelly/ +5</small>"]
  g1 --> n5
  n6["relay/<br/><small>29 files · adapters/, areas/, providers/</small>"]
  k --> n6
  n7["studio/<br/><small>14 files · stub/</small>"]
  k --> n7
  g8["tools<br/><small>78 files</small>"]
  k --> g8
  n9["tools/<br/><small>29 files</small>"]
  g8 --> n9
  n10["scripts/<br/><small>22 files</small>"]
  g8 --> n10
  n11["vscode/<br/><small>27 files · src/, test/</small>"]
  g8 --> n11
```
<!-- /generated:treekit -->

<!-- generated:treefirmware -->
**What is in the firmware?**

```mermaid
%%{init: {"flowchart": {"wrappingWidth": 110, "nodeSpacing": 16, "rankSpacing": 40, "padding": 6, "subGraphTitleMargin": {"top": 4, "bottom": 14}}}}%%
flowchart TD
  k["firmware<br/><small>src, boards, lib, features</small>"]
  n1["src/<br/><small>45 files · app/, boot/, display/, hal/, net/</small>"]
  k --> n1
  n2["boards/<br/><small>16 files · example_generic/, geekmagic_ultra/, juzipi_sdc2/, juzipi_sdpro/</small>"]
  k --> n2
  n3["lib/<br/><small>57 files · core/, model/, transit/</small>"]
  k --> n3
  n4["core/<br/><small>48 files · src/</small>"]
  n3 --> n4
  n5["model/<br/><small>4 files</small>"]
  n3 --> n5
  n6["transit/<br/><small>5 files</small>"]
  n3 --> n6
  n7["features/<br/><small>77 files · aurora/, birds/, companion/, feeds/, fire/, fish/, jelly/ +5</small>"]
  k --> n7
```
<!-- /generated:treefirmware -->

<!-- generated:treerelay -->
**What is in the relay?**

```mermaid
%%{init: {"flowchart": {"wrappingWidth": 110, "nodeSpacing": 16, "rankSpacing": 40, "padding": 6, "subGraphTitleMargin": {"top": 4, "bottom": 14}}}}%%
flowchart TD
  k["relay/<br/><small>29 files · contract.py, model.py, plan.py, relay.py</small>"]
  n1["adapters/<br/><small>4 files</small>"]
  k --> n1
  n2["areas/<br/><small>2 files</small>"]
  k --> n2
  n3["providers/<br/><small>8 files</small>"]
  k --> n3
```
<!-- /generated:treerelay -->

## 층과 디렉터리

코드가 어느 쪽으로 의존해도 되는지 보여 줍니다. 층은 자기 아래층만 쓸 수 있습니다. 예외는 하나로, L3는 코어의 계약을 쓸 수 있습니다.

<!-- generated:layers -->
**Which way may code depend?** Each layer may use only the layers below it; the one exception: L3 may use the core's contract.

```mermaid
block-beta
  columns 3
  L4name["L4<br/>frameworks<br/>and drivers"] pc["PC tools<br/><small>studio,<br/>tools,<br/>vscode,<br/>feature.py</small>"] contract["Core's<br/>contract<br/><small>L3 may use<br/>it: src/<br/>feature_api.h,<br/>board_api.h,<br/>write_guard.h</small>"]
  L4more[" "] shell["Firmware<br/>shell<br/><small>src, boards</small>"] server["Relay server<br/><small>relay/relay.py</small>"]
  L3name["L3<br/>interface<br/>adapters"] adapt["Device<br/>adapters<br/><small>feature.cpp,<br/>transit pack<br/>and bundle</small>"] providers["Providers<br/>(gtfs,<br/>gtfs-rt, …),<br/>bundle format<br/><small>relay/<br/>providers,<br/>contract.py</small>"]
  L2name["L2 use<br/>cases"] core["Screen core<br/><small>lib/core</small>"] logic["Transit logic<br/><small>lib/transit,<br/>features/transit,<br/>relay/plan.py</small>"]
  L2more[" "] scenes["11 screen<br/>features<br/>(aurora,<br/>birds, …)<br/><small>features/*</small>"]:2
  L1name["L1 entities"] model["Transit model<br/><small>lib/model,<br/>relay/model.py</small>"]:2
  classDef l4 fill:#E8EEF7,stroke:#8A96A3
  class pc,contract,shell,server l4
  classDef l3 fill:#E6F2EA,stroke:#8A96A3
  class adapt,providers l3
  classDef l2 fill:#FBF1DC,stroke:#8A96A3
  class core,logic,scenes l2
  classDef l1 fill:#F6E3E3,stroke:#8A96A3
  class model l1
  classDef band fill:none,stroke:none,font-weight:bold
  class L4name,L3name,L2name,L1name,L4more,L2more band
```

<details><summary>Which layer each path is</summary>

| Path | Layer |
|---|---|
| `lib/model/*` | L1 entities |
| `relay/model.py` | L1 entities |
| `lib/core/*` | L2 use cases |
| `lib/transit/*` | L2 use cases |
| `relay/plan.py` | L2 use cases |
| `features/*/feature.cpp` | L3 interface adapters |
| `features/*/feature.py` | L4 frameworks and drivers |
| `features/transit/pack.*` | L3 interface adapters |
| `features/transit/bundle.*` | L3 interface adapters |
| `features/*` | L2 use cases |
| `relay/contract.py` | L3 interface adapters |
| `relay/providers/*` | L3 interface adapters |
| `src/*` | L4 frameworks and drivers |
| `boards/*` | L4 frameworks and drivers |
| `relay/*` | L4 frameworks and drivers |
| `studio/*` | L4 frameworks and drivers |
| `tools/*` | L4 frameworks and drivers |
| `vscode/*` | L4 frameworks and drivers |

</details>
<!-- /generated:layers -->

## 모듈 의존

어떤 부분이 어떤 부분을 쓰는지 보여 줍니다. 화살표는 "include하거나 import한다"는 뜻입니다.

<!-- generated:deps -->
**Which part uses which?** An arrow means "includes or imports". One arrow per pair of parts, and none that two others already give; every module pair is in the table below.

```mermaid
%%{init: {"flowchart": {"wrappingWidth": 110, "nodeSpacing": 16, "rankSpacing": 40, "padding": 6, "subGraphTitleMargin": {"top": 4, "bottom": 14}}}}%%
flowchart TB
  shell["Firmware shell<br/><small>L4 · src, boards</small>"]
  contract["Core's contract<br/><small>L4 · L3 may use it: src/ feature_api.h, board_api.h, write_guard.h</small>"]
  scenes["11 screen features (aurora, birds, …)<br/><small>L2 · features/*</small>"]
  core["Screen core<br/><small>L2 · lib/core</small>"]
  adapt["Device adapters<br/><small>L3 · feature.cpp, transit pack and bundle</small>"]
  logic["Transit logic<br/><small>L2 · lib/transit, features/transit, relay/plan.py</small>"]
  model["Transit model<br/><small>L1 · lib/model, relay/model.py</small>"]
  providers["Providers (gtfs, gtfs-rt, …), bundle format<br/><small>L3 · relay/ providers, contract.py</small>"]
  server["Relay server<br/><small>L4 · relay/relay.py</small>"]
  pc["PC tools<br/><small>L4 · studio, tools, vscode, feature.py</small>"]
  adapt --> contract
  adapt --> logic
  adapt --> scenes
  contract --> core
  logic --> core
  logic --> model
  pc --> adapt
  pc --> providers
  providers --> model
  scenes --> core
  server --> logic
  server --> providers
  shell --> contract
```

<details><summary>All 46 module dependencies</summary>

| From | Uses |
|---|---|
| `boards` | `lib/core` |
| `boards` | `src` |
| `boards` | `src/board_api.h` |
| `features/aurora` | `lib/core` |
| `features/birds` | `lib/core` |
| `features/companion` | `lib/core` |
| `features/feeds` | `lib/core` |
| `features/feeds/feature.cpp` | `features/feeds` |
| `features/feeds/feature.cpp` | `src/feature_api.h` |
| `features/fire` | `lib/core` |
| `features/fish` | `lib/core` |
| `features/jelly` | `lib/core` |
| `features/lenia` | `lib/core` |
| `features/ridges` | `lib/core` |
| `features/sand` | `lib/core` |
| `features/transit` | `lib/core` |
| `features/transit` | `lib/transit` |
| `features/transit/feature.cpp` | `features/transit` |
| `features/transit/feature.cpp` | `src/feature_api.h` |
| `features/transit/feature.cpp` | `src/net/write_guard.h` |
| `features/weather` | `lib/core` |
| `features/weather/feature.cpp` | `features/weather` |
| `features/weather/feature.cpp` | `src/feature_api.h` |
| `lib/transit` | `lib/core` |
| `lib/transit` | `lib/model` |
| `relay/plan.py` | `relay/model.py` |
| `relay/providers` | `relay/model.py` |
| `relay/relay.py` | `relay/contract.py` |
| `relay/relay.py` | `relay/model.py` |
| `relay/relay.py` | `relay/plan.py` |
| `relay/relay.py` | `relay/providers` |
| `src` | `boards` |
| `src` | `lib/core` |
| `src` | `src/feature_api.h` |
| `src` | `src/net/write_guard.h` |
| `src/feature_api.h` | `lib/core` |
| `src/net/write_guard.h` | `lib/core` |
| `studio` | `features/companion` |
| `studio` | `features/transit` |
| `studio` | `features/weather` |
| `studio` | `lib/core` |
| `studio` | `relay/model.py` |
| `studio` | `relay/providers` |
| `tools` | `features/transit` |
| `tools` | `lib/core` |
| `tools` | `studio` |

</details>
<!-- /generated:deps -->

## 데이터 흐름

기차의 위치는 운영 기관에서 화면까지 어떻게 올까요?

<!-- hand:dataflow -->
```mermaid
%%{init: {"flowchart": {"wrappingWidth": 110, "nodeSpacing": 16, "rankSpacing": 40, "padding": 6, "subGraphTitleMargin": {"top": 4, "bottom": 14}}}}%%
flowchart TB
  tt["기관의 시간표<br/><small>GTFS 정적 zip</small>"]
  live["기관의 실시간 피드<br/><small>GTFS-realtime</small>"]
  read["중계가 바이트를 읽음<br/><small>relay/providers</small>"]
  place["중계가 기차를 노선 위에 놓음<br/><small>relay/plan.py</small>"]
  send["중계가 답 하나로 묶음, 최대 2,048 B<br/><small>relay/contract.py</small>"]
  move["기기가 매초 선로를 따라 옮김<br/><small>lib/transit</small>"]
  screen["지도 보기<br/><small>features/transit</small>"]
  area["내 PC의 영역 도구: 노선의 모양<br/><small>studio/area.py, area.pack</small>"]
  tt -- "하루 한 번" --> read
  live -- "30-60초마다, 기기가 묻는 동안만" --> read
  read --> place --> send
  send -- "GET /t, 다음 폴은 10-300초 뒤" --> move
  area -- "한 번 올림" --> move
  move --> screen
```
<!-- /hand:dataflow -->

## kit와 개인 사본

무엇이 공개 kit에 있고, 무엇이 내 개인 사본에만 있을까요?

<!-- hand:repos -->
```mermaid
%%{init: {"flowchart": {"wrappingWidth": 110, "nodeSpacing": 16, "rankSpacing": 40, "padding": 6, "subGraphTitleMargin": {"top": 4, "bottom": 14}}}}%%
flowchart TB
  kit["공개 kit<br/><small>펌웨어, 중계, 스튜디오, 지어낸 예시</small>"]
  mine["내 개인 사본(비공개)<br/><small>kit의 이력에 personal/을 더한 것: 내 영역, 기기, 키 스크립트</small>"]
  fw["기기 이미지<br/><small>personal/*.ini, 키는 환경 변수에서</small>"]
  host["중계 컴퓨터<br/><small>secrets.env, 모드 600</small>"]
  keys["내 키 보관소<br/><small>macOS 키체인</small>"]
  kit -- "git rebase upstream/main" --> mine
  mine -- "pio run" --> fw
  mine -- "relay/deploy.sh" --> host
  keys -- "personal/keys/" --> host
```

`scripts/personal_diff.sh`는 개인 사본이 `personal/` 밖을 바꾸지 않았는지 확인합니다.
<!-- /hand:repos -->

## SDC2의 부팅과 업데이트 흐름(본 그대로)

[ADR-0011](../adr/0011-sdc2-stock-slot-and-fs.md)과 함께 보는 그림입니다. 아래 화살표는 모두 기기가 실제로 한 일이고 횟수를 적었습니다. 짐작한 것은
없습니다. 빨간 상자는 막다른 곳입니다. 네트워크 요청으로도 전원을 껐다 켜는 것으로도 나올 수 없고, 시리얼 케이블로만 나옵니다.

정전, 업데이트, 재시작은 SDC2를 각 상태에서 어디로 데려갈까요?

```mermaid
flowchart TD
  P([전원 켬 / 재시작]) --> O{otadata가 가리키는 곳}
  O -->|kit 슬롯| K1[kit 펌웨어 부팅<br/>먼저: otadata -> 다른 슬롯]
  O -->|판매자 슬롯| S{판매자 펌웨어가 어떻게 시작했고,<br/>볼륨은 손대지 않은 그대로인가?}

  K1 --> K2{180초 동안 정상?}
  K2 -->|예| KEPT[kept: otadata -> kit 슬롯<br/>전원을 한 번 꺼도 안전, 다시 켜면 180초를 새로 셈]
  K2 -->|180초 안에 정전이나 멈춤| O

  S -->|전원 켬, 볼륨 그대로<br/>4번 중 4번 정상| SOK[판매자 펌웨어가 와이파이에 붙음]
  S -->|kit에서 소프트웨어 재시작<br/>2번 중 2번 막힘| SST[판매자 펌웨어가 설정 QR을 띄움, 네트워크 없음]
  SST -->|전원 껐다 켬<br/>2번 중 2번 회복| S
  S -->|kit가 볼륨을 포맷했거나 씀<br/>2번 중 2번| DEAD[판매자 펌웨어: 날짜 1970, 시계 글꼴 없음,<br/>와이파이에 붙지 못함]:::dead
  DEAD -->|전원 껐다 켬: 다시 판매자 펌웨어| DEAD

  SOK -->|/update_ota: 다른 슬롯에 쓰고<br/>소프트웨어 재시작. kit가 4번 중 3번 와이파이에 붙음,<br/>한 번은 전원을 껐다 켠 뒤에야| K1
  KEPT -->|옛 kit ccb18c5: POST /api/stock<br/>판매자 펌웨어로 소프트 재시작| S
  KEPT -->|새 kit 35faf9f: POST /update<br/>다른 슬롯에 쓰고 재시작| K1

  classDef dead fill:#fdd,stroke:#c00
```

기기에 손대기 전에 이 그림이 알려 주는 것:

- 35faf9f보다 오래된 kit 펌웨어인데 볼륨이 이미 `shared`이면 **안전하게 나아갈 길이 없습니다**. 유일한 출구인 판매자 펌웨어는
  막다른 상자로 끝납니다. 그대로 두고, 켤 때마다 180초 이상 전원을 유지하세요(`GET /api/stock`이 `kept`라고 할 때까지). 그보다 일찍
  끊어도 그리로 갑니다.
- 판매자 펌웨어는 볼륨이 손대지 않은 그대로일 때만 안전한 단계입니다. `/api/diag`가 정확히 `"fs":"stock"`일 때입니다. 다른 값(`shared`, `shared_full`, `mounted`,
  `none`)은 안전하지 않습니다. ccb18c5에서는 `GET /api/stock/fs`를 끝까지 받으면 `stock`이 `shared`로 바뀝니다.
- 막다른 상자의 원인: 판매자 펌웨어는 LittleFS 디스크 버전 2.0에 고정돼 있는데, 35faf9f까지의 kit는 처음 쓸 때 볼륨을 2.1로 올렸습니다.
  그러면 판매자 펌웨어의 마운트가 실패하고, 시작 코드가 와이파이를 켜기도 전에 끝나 버립니다. 지금의 kit는 2.0으로 씁니다(ADR-0011).

## ESP8266의 부팅과 업데이트 흐름(코드에서)

기기가 아니라 코드에서 읽은 것입니다: 부트 원장(`lib/core/src/boot_ledger.cpp`), 그것을 쓰는 곳(`src/app_main.cpp`), 업데이트 핸들러
(`src/net/lan_update.cpp`, `src/boot/raw_upload.cpp`), 코어의 eboot. 주소는 [메모리 맵](memory-map.md)에, 사용자가 따라 할 순서는
[기기 되살리기](../use/recovery.ko.md)에 있습니다. 빨간 상자는 막다른 곳이고 시리얼 케이블로만 나옵니다.

정전, 업데이트, 재시작은 ESP8266 보드를 각 상태에서 어디로 데려갈까요?

```mermaid
flowchart TD
  P([전원 켬 / 재시작]) --> E{eboot: RTC 메모리에<br/>복사 요청이 있나?}
  E -->|아니요| L{부트 원장: 정상 표시 없이<br/>연달아 세 번째 부팅인가?}
  E -->|예| C[eboot가 받아 둔 이미지를<br/>돌던 이미지 위에 복사]
  C -->|복사 끝, 요청 지움| L
  C -->|정전: 반만 복사됨,<br/>요청도 사라짐| DEAD[부팅 안 됨]:::dead
  L -->|아니요| N[일반 모드]
  N -->|30초 안에 크래시나 정전| P
  N -->|30초를 버팀: 정상으로 표시,<br/>와이파이가 고장이어도| H[정상으로 표시됨]
  H -->|크래시나 재시작: 횟수가<br/>1부터 시작, 저절로 복구되지 않음| P
  H -->|정전 세 번, 두 번째와 세 번째는<br/>부팅 뒤 30초 안| R
  H -->|POST /update| V{헤더, 보드, 더 새로운 순번,<br/>크기, SHA-256이 모두 맞나?}
  V -->|아니요, 또는 업로드가 끊김:<br/>요청 없음, 옛 펌웨어가 계속 돎| H
  V -->|예: 복사 요청, 재시작| P
  L -->|예, 또는 원장을 못 읽음| R[복구 모드: 자체 와이파이,<br/>/update가 raw .bin을 받음]
  R -->|이미지 헤더가 맞음:<br/>복사 요청, 재시작| P
  R -->|전원 껐다 켬: 다시 일반 모드| P
  R -->|접속 화면을 그리다<br/>디스플레이 드라이버가 멈춤| HANG[네트워크는 뜨지만<br/>업로드 페이지 없음]:::dead

  classDef dead fill:#fdd,stroke:#c00
```

기기에 손대기 전에 이 그림이 알려 주는 것:

- **펌웨어 슬롯은 하나이고 저절로 돌아갈 길은 없습니다.** 일찍 죽는 새 이미지는 세 번째 부팅에서 복구 모드로 끝납니다.
  복사가 돌고 나면 옛 이미지는 없습니다. (SDC2는 슬롯이 둘이라 되돌아갑니다.)
- **30초 넘게 도는 나쁜 이미지는 저절로 복구에 이르지 못합니다.** 와이파이가 어떻든 30초에 정상으로 표시되고, 그 뒤 크래시마다
  횟수를 처음부터 셉니다. 나오는 길은 손으로 하는 것입니다. 전원을 세 번 끊되, 두 번째와 세 번째는 부팅 뒤 30초 안에 끊습니다
  ([기기 되살리기](../use/recovery.ko.md)).
- 복구는 접속 화면을 그린 뒤에야 업로드 페이지를 냅니다(`src/boot/recovery.cpp`). 거기서 멈추는 디스플레이 드라이버는
  네트워크만 띄우고 페이지는 내지 못합니다. 일반 모드도 웹 서버보다 먼저 같은 드라이버를 시작하므로 도움이 되지 않습니다.
- 복구 모드는 이미지의 일부입니다. 원장에 이르기 전에 죽는 이미지는 복구에 가지 못합니다. 시리얼뿐입니다.
- 정전이 기기를 죽이는 단계는 업데이트로 재시작한 직후 몇 초 동안 이어지는 복사뿐입니다. 올리는 동안의 정전은 아무것도 잃지 않습니다.
- 복구는 이미지의 헤더만 확인하고 매니페스트나 보드는 보지 않습니다. 맞는 파일을 고르는 것은 쓰는 사람의 몫입니다.
