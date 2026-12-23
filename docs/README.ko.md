# 문서

[English](README.md) · 한국어

하고 싶은 일에서 시작하세요. 나무의 가지마다 한 단계씩 내려갑니다.

```mermaid
%%{init: {"flowchart": {"wrappingWidth": 150, "nodeSpacing": 20, "rankSpacing": 36, "padding": 6}}}%%
flowchart TD
  root["SmallTV kit 문서"]
  start["<b>start</b><br/>처음 켜기"]
  use["<b>use</b><br/>날마다 쓰기"]
  make["<b>make</b><br/>내 것 만들기"]
  ref["<b>reference</b><br/>사실 찾아보기"]
  exp["<b>explain</b><br/>왜 그런지"]
  s1["빌드 · 올리기 · 와이파이 연결"]
  u1["설정 · 업데이트 · 복구 · 중계 · 근처 보기 · 점검"]
  m1["페이스 · 기능 · 차트 · 보드 · 개인 사본"]
  r1["API · 스키마 · 예산 · 구조 · 하드웨어 · 검사"]
  e1["보안 · ADR"]
  root --> start --> s1
  root --> use --> u1
  root --> make --> m1
  root --> ref --> r1
  root --> exp --> e1
```

## 하고 싶은 일

| 목표 | 문서 |
|---|---|
| 펌웨어 빌드하기 | [start/build.ko.md](start/build.ko.md) |
| 처음 올리기 | [start/flash.ko.md](start/flash.ko.md) |
| 내 와이파이에 붙이기 | [start/wifi.ko.md](start/wifi.ko.md) |
| 페이스 고르기, 밝기 맞추기, 페이스 자동 전환 | [use/settings.ko.md](use/settings.ko.md) |
| 장소를 정하고 근처를 오가는 것(지하철, 버스, 비행기) 보기 | [use/transit.ko.md](use/transit.ko.md) |
| 와이파이로 펌웨어 업데이트하기 | [use/update.ko.md](use/update.ko.md) |
| 고장 난 기기 되살리기 | [use/recovery.ko.md](use/recovery.ko.md) |
| 집에서 중계 켜기 | [use/relay.ko.md](use/relay.ko.md) |
| 기기가 제대로 도는지 확인하기 | [use/verify.ko.md](use/verify.ko.md) |
| 코드의 어디에 무엇이 있는지 보기 | [모듈 나무](reference/architecture.ko.md#모듈-나무) |
| 페이스 만들기 | [make/face.ko.md](make/face.ko.md) |
| 기능 더하기 | [make/feature.ko.md](make/feature.ko.md) |
| 차트나 데이터 출처 더하기 | [make/adapters.ko.md](make/adapters.ko.md) |
| 새 보드에 옮기기 | [make/porting.ko.md](make/porting.ko.md) |
| 내 기능과 장소를 개인 사본에 두기 | [make/personal.ko.md](make/personal.ko.md) |

## 참조

- [boards.ko.md](reference/boards.ko.md), [hardware.ko.md](reference/hardware.ko.md)([데이터시트](reference/datasheet.html)), [memory-map.ko.md](reference/memory-map.ko.md): 보드, 핀, 플래시와 RAM
- [features.ko.md](reference/features.ko.md): 기능과 페이스
- [api.yaml](reference/api.yaml): 기기 HTTP API(OpenAPI)
- [relay-api.ko.md](reference/relay-api.ko.md)와 [contract/](../contract/): 중계의 답, 묶음과 영역의 스키마
- [screen.schema.json](reference/screen.schema.json)과 [docs/screens/](screens/): 화면 파일
- [asset-format.ko.md](reference/asset-format.ko.md): 그림 파일 `.stv`
- [budgets.ko.md](reference/budgets.ko.md)와 [face-budget.ko.md](reference/face-budget.ko.md): 기기 자원 한도와 페이스 부하
- [architecture.ko.md](reference/architecture.ko.md): 층, 부분, 데이터 흐름
- [design-tokens.ko.md](reference/design-tokens.ko.md)와 [glossary.ko.md](reference/glossary.ko.md): 색, 글자, 말
- [checks.ko.md](reference/checks.ko.md): 시험과 검사
- [release-checklist.ko.md](reference/release-checklist.ko.md)와 [sources.ko.md](reference/sources.ko.md): 공개하면 안 되는 것, 라이선스와 데이터 출처

## 설명

- [explain/security.ko.md](explain/security.ko.md): 무엇이 집 밖으로 나가고 무엇이 평문으로 오가는지
- [adr/](adr/): 결정 기록
