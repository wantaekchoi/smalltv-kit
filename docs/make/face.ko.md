# 페이스 만들기

[English](face.md) · 한국어

페이스 하나는 JSON 화면 파일 하나입니다. 펌웨어를 다시 빌드하지 않고 바꿉니다. 스튜디오에서 만들어 올리면, 기기가 펌웨어에 내장된 컴포넌트로 그립니다.

시작하기 전에 두 가지를 알아 두세요. 화면 전체를 다시 그리는 움직이는 배경은 SPI 버스만으로도 부하가 듭니다([페이스 부하](../reference/face-budget.ko.md)). 화면 파일은 최대 2,048 B입니다([자원 예산](../reference/budgets.ko.md)).

## VS Code 스튜디오에서

확장은 보드 고르기, 빌드, 업로드, 진단, 미리보기, 시뮬레이터를 하고, 레이아웃 편집기, 픽셀 편집기, 기능 고르기, 데이터 어댑터 편집기도 있습니다([vscode/README.md](../../vscode/README.ko.md)).

```sh
cd vscode && npm ci && npm run compile && npx -y @vscode/vsce@3.2.1 package   # -> smalltv-studio-0.0.1.vsix
code --install-extension smalltv-studio-0.0.1.vsix
```

## 브라우저 스튜디오에서

VS Code가 없으면 `studio/serve.py <device address>`를 돌리고(Python 3 표준 라이브러리. `studio/renderer.wasm`이 없거나 소스보다 오래됐으면 빌드하고, 그때 `zig`가 필요합니다) `http://127.0.0.1:8240/`을 엽니다(바꾸려면 `--port`). 이 컴퓨터에서만 듣습니다.

페이지는 [chuva12.json](../screens/chuva12.json)에서 시작하고, 기기와 똑같은 그리기 코드로 미리 보여 줍니다. 데이터(비 오는 날, 맑음, 와이파이 끊김, 시각 못 맞춤, 오래된 예보)와 시각을 고르고, 항목을 더하고 지우고 순서를 바꾸고, 미리보기에서 끌거나 값을 적고, 배경을 정합니다. 바꿀 때마다 기기의 파서가 돕니다. 기기가 거절할 파일이면 오류 이름(`bounds`, `too_many`, `field`, ...)이 나오고, 미리보기는 마지막으로 맞았던 파일에 머물고, 올리기 버튼은 꺼져 있습니다. "Upload to device"는 `X-SmallTV: 1`을 붙인 `PUT /api/screen`으로 파일을 서버를 거쳐 보내고 기기의 답을 보여 줍니다. 기기가 꺼져 있거나 주소가 틀리면 5초 안에 `502 {"error":"device",...}`가 나오고, 고친 내용은 페이지에 남습니다. 서버는 그 밖의 요청을 넘기지 않으며, 기기는 IP로 부릅니다(`Host` 확인). 페이지를 새로 고치면 `chuva12.json`부터 다시 시작합니다.

## 파일

- 항목과 키: [screen.schema.json](../reference/screen.schema.json). 예시: [docs/screens/](../screens/).
- 뒤에 적은 항목이 앞의 것 위에 그려집니다. `{"t":"jelly"},{"t":"clock",...}`이면 해파리 위에 시계가 놓입니다. `jelly` 같은 배경 항목에는 위치가 없습니다.
- 칸 배치와 상속: [ADR-0008](../adr/0008-layouts-and-inheritance.md).
- 빌드에 없는 컴포넌트의 항목은 빠지고, `PUT /api/screen`의 답 `dropped`에 적힙니다.
- 차트는 중계 어댑터에서([차트 만들기](adapters.ko.md)), 근처 보기는 영역 파일에서([근처 보기](../use/transit.ko.md)) 자료를 받습니다.

파일은 `/screen.tmp`에 쓴 뒤 이름을 `/screen.json`으로 바꿉니다. 그래서 쓰는 중에 전원이 끊겨도 옛 파일이 남거나 파일이 없을 뿐입니다.

## 새 코드가 필요한 페이스

새 컴포넌트나 움직이는 배경은 기능입니다: [기능 만들기](feature.ko.md).
