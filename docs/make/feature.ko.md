# 기능 만들기

[English](feature.md) · 한국어

기능은 펌웨어에 함께 컴파일하는 컴포넌트나 움직이는 배경입니다. 기능마다 `features/<name>/` 디렉터리를 하나씩 두고, `platformio.ini`의 `custom_features` 목록으로 빌드에 넣거나 뺍니다.

## 계산부터 하기

코드를 쓰기 전에 [자원 표](../reference/budgets.ko.md)에서 내 기능이 쓸 한도 행을 고르세요. 정적 RAM이 얼마나 남았는지, 연결 하나가 힙을 얼마나 쓰는지, 애니메이션에 CPU가 얼마나 드는지 보면 됩니다. 움직이는 배경의 부하는 [페이스 부하](../reference/face-budget.ko.md) 「만들기 전에」의 식으로 어림하세요. 남은 몫이 1보다 작으면 설계를 바꾸세요.

## 디렉터리

가장 작은 예는 [features/fire/](../../features/fire/)입니다: `fire.cpp`, `fire.h`, `schema.json`, `face.json`, `feature.json`.

- 디렉터리에 둘 수 있는 파일과 `feature.json`의 키는 `tools/features.py` 맨 위 주석에 있습니다.
- 기기 쪽 계약은 `src/feature_api.h`입니다.
- 설계는 [ADR-0005](../adr/0005-feature-modules.md) "Decision"에 있습니다. 코어는 어떤 기능도 모릅니다. 알게 되면 `make boundary`가 실패하고, `make features`는 기본 목록에서 기능을 하나씩 빼고 빌드해 봅니다.
- 움직이는 배경의 비용을 `test/test_gen`에 적고(`kCosts`. 없으면 시험이 실패합니다), 기기에서 재어([페이스 부하](../reference/face-budget.ko.md) 「기기에서 재기」) 숫자를 고치세요.
- 다 되면 `custom_features`에 이름을 더하세요.

## 내 저장소에서

내 기능은 내 kit 사본에 두세요([개인 사본](personal.ko.md)).
