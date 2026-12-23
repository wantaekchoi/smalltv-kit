# 시험과 검사

[English](checks.md) · 한국어

| 명령 | 무엇 |
|---|---|
| `pio test -e native`(`make test`) | 호스트 단위 시험(`test/test_*`). 하나만: `pio test -e native -f test_frame_ring` |
| `make check` | 아래의 `make` 검사 가운데 "`make check`에 없음"이라고 적지 않은 것 전부. `pio` 말고도 zig, node, uv, 호스트 C++ 컴파일러가 필요함 |
| `make pagetest` | 설정 페이지와 업데이트 페이지, 그림 편집기의 파일 왕복을 node에서(`test/page/`) |
| `make vscodetest` | `pagetest`를 돌린 뒤 VS Code 확장의 단위 시험(`vscode/test/*.test.mjs`) |
| `make wasmcheck` `make wasmgolden` `make simgolden` | 그리기 코드가 wasm으로 빌드됨. 네이티브와 wasm이 같은 프레임을 그림. 시뮬레이터의 프레임과 상태가 둘에서 같음 |
| `make wifiqr` | 복구와 설정 QR 코드가 맞는 네트워크로 풀림(`test/test_wifi_qr.py`) |
| `make noalloc` | 그리는 경로에 힙 할당 없음(`scripts/no_alloc_check.sh`) |
| `make boundary` | `boards/` 밖에 보드 이름이나 주소가 없음, 코어는 어떤 기능도 모름, 층의 include와 import 규칙, 지역 이름, [구조](architecture.ko.md)의 생성된 그림, 계약의 상수(`tools/contract.py check`) |
| `make archdoc` | `make check`에 없음. [구조](architecture.ko.md)의 생성된 그림을 다시 씀 |
| `make build` | `make check`에 없음. 모든 보드를 게이트 없이 빌드 |
| `make boards` | `make check`에 없음. 모든 보드를 빌드하고 게이트를 돌림: 해시 잠금, 크기 예산, raw 이미지, FS 경계 |
| `make budgets` | `make check`에 없음. `make boards`가 빌드한 이미지의 게이트 출력으로 [자원 예산](budgets.ko.md)의 "지금 크기"를 다시 씀. `make budgets ARGS=--check`는 표가 다르면 실패함. 자체 시험 `make budgetstest`는 `make check`에 있음 |
| `make features` | `make check`에 없음. 기본 기능 목록에서 어느 하나를 빼도 빌드됨 |
| `make schemacheck` | 커밋된 [screen.schema.json](screen.schema.json)이 생성한 것과 같고 모든 화면 파일이 통과함 |
| `make tokencheck` | 색과 글자 단계가 [디자인 토큰](design-tokens.ko.md)과 같음. 그 문서를 고친 뒤에는 `make tokens`(`make check`에 없음)가 `lib/core/src/ui_tokens.h`와 `studio/ui.css`를 다시 씀 |
| `make gatetest` `make lanuptest` `make measuretest` `make relaydeploytest` | `gate.sh`, LAN 업데이트(스크립트, 매니페스트 도구, 기기의 MAC 규칙), `measure_faces.py`, `relay/deploy.sh`의 자체 시험(기기 없이) |
| `make publiccheck` | 추적되는 파일에 공개하면 안 되는 것이 없음: 집처럼 보이는 좌표, 사설 LAN 주소, MAC, `scripts/public_check.allow` 밖의 호스트, 키 모양 문자열, env 파일, `personal/`. `scripts/personal_diff.sh`의 자체 시험도 함께([개인 사본](../make/personal.ko.md)) |
| `make doclinks` | `.md` 파일의 상대 링크와 그림이 모두 있음, 독자용 문서에 바뀐 날짜나 전후 비교 문구가 없음, 모든 문서가 README에서 이어짐, Mermaid 블록은 규칙이 허락한 곳에만 있음, 한국어 사용자 문서는 합니다체로 문장을 맺고 라틴 낱말, 숫자, 코드 뒤의 조사를 붙여 씀, 모든 영어 문서에 한국어판이 있고(`X.md`와 `X.ko.md`) 둘이 서로 링크하며 절마다 제목, 코드 블록, 표의 행 수, 인라인 코드, 숫자가 같음 |
| `make maptest` | 지어낸 지도, 노선, 피드로 돌리는 영역 도구(`studio/area.py`): 행, 노선 규칙, 기준 영역과 영역 파일 |
| `cd relay && python3 -m unittest test_relay.py test_unit.py test_model.py test_providers.py test_transit.py test_regions.py` | `make check`에 없음. 중계, 제공자, 격리 유닛 |
| `python3 -m unittest test/studio/test_studio_py.py` | `make check`에 없음. 스튜디오 서버(`studio/serve.py`) |

푸시하기 전마다 가벼운 검사(`schemacheck boundary lanuptest gatetest noalloc tokencheck doclinks`)를 돌리려면 훅을 켜세요: `git config core.hooksPath .githooks`. CI는 [api.yaml](api.yaml)의 lint(`npx -y @redocly/cli@2.72.1 lint docs/reference/api.yaml`)와 VS Code 안에서 확장을 돌리는 시험(`vscode/`에서 `npm run test:integration`)도 합니다: [.github/workflows/ci.yml](../../.github/workflows/ci.yml).
