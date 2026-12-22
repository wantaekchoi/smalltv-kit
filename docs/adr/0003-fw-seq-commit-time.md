# ADR-0003: LAN 업데이트 seq(`FW_SEQ`)를 HEAD 커밋 시각으로

Status: accepted (2026-11-18)

## 왜

원본 smalltv의 seq는 `git rev-list --count HEAD`(커밋 수)였다(원본 ADR-0010). 이 저장소는 커밋이 6개라 seq 6이 나왔고, 원본 펌웨어(seq 151)가 깔린 기기는 LAN 업데이트를 `seq` 403으로 거부했다. 공개 전에 이력을 커밋 하나로 뭉치면 seq 1이 되고, 친구가 자기 포크에서 빌드한 이미지도 이력 길이에 따라 거부된다. 커밋 수는 이력 모양에 묶여 있다.

## 무엇

- seq = HEAD 커밋 시각(`git log -1 --no-show-signature --format=%ct`, 유닉스 초). `tools/build_info.py`가 `FW_SEQ`로, `tools/make_manifest.py`와 `scripts/lan-update.sh`가 같은 명령으로 읽는다.
- 기기 쪽은 바꾸지 않는다. 매니페스트 seq는 u32(`lib/core/src/manifest.h`), 비교는 `m.seq <= curSeq`면 거부(`manifest.cpp`), `FW_SEQ`는 `%lu`로 찍힌다. 2026년 시각은 약 1.79e9로 u32 안이고 2106년까지 넘치지 않는다. 기존 기기의 커밋 수(6, 151)보다 크므로 이 판으로 가는 첫 LAN 업데이트도 받는다. `build_info.py`는 0 이하나 2³² 이상이면 빌드를 멈춘다.
- 얕은 클론도 HEAD 커밋 시각은 정확하다. `fetch-depth: 0` 요구와 shallow 검사를 지웠다(CI, `build_info.py`). git 체크아웃이 아니면(zip 내려받기) 전처럼 빌드가 멈춘다.
- `--amend`·rebase·cherry-pick은 커밋 시각을 새로 찍으므로 새 seq가 된다(커밋 수 방식에서는 같거나 작아졌다).

## 남는 것

- 시계가 틀린 컴퓨터에서 만든 커밋이나 `GIT_COMMITTER_DATE`로 과거를 찍은 커밋은 seq가 작아 거부된다. 그때는 전처럼 복구로 올린다.
- 같은 초에 만든 두 커밋은 seq가 같아 뒤엣것이 거부된다.
- `secrets.env`·`location.env`만 바꿔 다시 빌드해도 seq는 같다(커밋되지 않는 파일). LAN으로 올리려면 빈 커밋을 하나 만든다(`docs/use/update.md` 「With `scripts/lan-update.sh`」).
- `log.showSignature=true`이면 `git log`가 서명 줄을 먼저 찍는다. 세 곳 모두 `--no-show-signature`를 붙였다.
- 이 판을 올린 기기에 커밋 수 seq를 쓰는 원본 smalltv 펌웨어를 LAN으로 다시 올릴 수는 없다. 복구로 올린다.

## 버린 것

- 빌드 시각: 같은 커밋도 빌드마다 seq가 달라지고, `make_manifest.py`가 이미지에서 seq를 다시 읽어야 한다.
- 손으로 올리는 버전 번호: 올리는 걸 잊으면 거부된다. 포크마다 따로 관리해야 한다.
