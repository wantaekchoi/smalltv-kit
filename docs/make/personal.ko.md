# 내 기능과 장소를 개인 사본에 두기

[English](personal.md) · 한국어

내 기능과 그림, 집 좌표, 키는 이 공개 저장소에 올리지 말고 kit를 따라가는 비공개 사본에 두세요.

GitHub에서는 공개 저장소의 포크를 비공개로 만들 수 없으니 포크 버튼은 쓰지 마세요. kit를 클론하고 `upstream`으로 등록한 뒤, 내 비공개 원격으로 푸시하세요.

```sh
git clone <kit> my-tv && cd my-tv
git remote add upstream <kit>
git remote set-url origin <your private remote>
```

커밋은 `personal/` 아래에만 하고 kit 파일은 고치지 마세요. 그러면 `git fetch upstream && git rebase upstream/main`으로 kit의 변경을 받아도 충돌이 나지 않습니다.

## 무엇을 어디에

```
my-tv/                       the kit, unchanged
  personal/
    platformio.ini or *.ini  your envs: [env:...] with custom_features
    features/<name>/         your features, same directory contract as the kit's
    assets/                  your pictures
    areas/                   your area files (home origin, stops, routes): private
    keys/                    scripts that put keys from your keychain into the relay host and the build
  secrets.env, location.env  device values (not tracked)
```

- `platformio.ini`는 `extra_configs = personal/*.ini`를 읽습니다. `personal/`에 `.ini`가 없으면 아무것도 읽지 않고, 있으면 같은 env에서 그 값이 kit의 값을 이깁니다. 내 env는 `personal/<name>.ini`에 적으세요.

  ```ini
  [env:geekmagic_ultra]
  custom_features = ${kit.custom_features}, personal/features/<name>
  ```

- `/`가 든 `custom_features` 항목은 저장소 맨 위에서 본 경로이고, 이름만 있으면 kit의 `features/<name>/`입니다([기능 만들기](feature.ko.md)).
- 컴패니언의 그림을 바꾸려면 내 기능 디렉터리에 `companion_sprite.h`(`features/companion/sprite_companion.h`와 같은 모양, `tools/gen_sprite.py`로 굽습니다)를 두고 목록에서 `companion` 뒤에 적으세요.
- 영역 설정과 거기서 만든 영역 파일은 내 장소를 드러냅니다. `personal/areas/`에 두고 영역 파일은 절대 추적하지 마세요([근처 보기](../use/transit.ko.md)). 영역 도구는 추적되는 디렉터리에 쓰기를 거부합니다.
- 중계 플러그인(내 수신기, 내 네트워크의 서버)도 내 코드이니 여기에 두세요([플러그인](adapters.ko.md#플러그인)).

## 빌드, 검사, 올리기

kit의 스크립트는 저장소 맨 위에서 그대로 돕니다.

```sh
pio run -e geekmagic_ultra
ENV_NAME=geekmagic_ultra scripts/gate.sh pre
ENV_NAME=geekmagic_ultra scripts/lan-update.sh <device address>
SMALLTV_FEATURES="weather, ..., personal/features/<name>" scripts/build_wasm.sh   # the studio's preview with your features
```

## `personal/` 밖의 변경 확인

- `scripts/personal_diff.sh [upstream/main]`은 HEAD가 `personal/` 밖에서 바꾼 파일을 나열하고, 하나라도 있으면 종료 코드 1로 끝납니다. 비공개 저장소의 pre-push 훅에서 돌리세요.
- kit의 `scripts/public_check.sh`는 `personal/`이 추적되면 실패합니다. 비공개 사본이 아니라 kit에서 돌리세요.
