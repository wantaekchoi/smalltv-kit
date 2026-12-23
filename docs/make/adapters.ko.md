# 차트용 데이터 만들기: 어댑터와 플러그인

차트(`feeds` 기능)는 중계가 만든 `/d/<어댑터>` 답을 그립니다([형식](../reference/relay-api.ko.md)). 새 데이터를 붙이는 길은 둘입니다. 공개 API 면 어댑터 파일 하나로 되고, 내 코드가 필요하면 플러그인을 씁니다. 중계부터 켜 두세요: [중계 켜기](../use/relay.ko.md).

## 어댑터 파일

`relay/adapters/<이름>.json`. 이름은 `[a-z0-9_-]{1,11}`.

```json
{"name": "btc", "url": "https://api.coingecko.com/...", "every": 300, "limit": 30,
 "headers": {"x-api-key": "${MY_KEY}"},
 "out": {"k": "area", "l": "BTC USD",
         "t": {"path": "$.prices[*][1]", "pre": "$", "dec": 0},
         "c": {"path": "$.prices[*][1]", "expr": "(last-first)/first*100", "dec": 1, "suf": "%", "sign": true},
         "d": {"path": "$.prices[*][1]", "n": 96, "base": "first", "axis": true}}}
```

- 경로는 JSONPath 일부만 지원합니다: `$.a.b[0][-1]`, `[*]`(배열 원소나 객체 값 전부), `["키"]`.
- `${이름}`은 중계 쪽 `secrets.env`에서 채웁니다. 키는 어댑터 파일에 적지 마세요. `${DAYS_AGO:30}`은 30일 전 날짜가 됩니다.
- 숫자 칸 옵션: `scale`, `expr`(산술만 허용. `x`, 목록이면 `first last min max`), `dec`, `pre`, `suf`, `sign`.
- `d` 옵션: `n`(이 개수로 리샘플, `agg`: mean·last·max·min·sum), `min`·`max`(눈금 고정), `ohlc`(경로를 n칸 캔들 4행으로), `grid: [열, 행]` + `order: "col"`(열부터 채움, 잔디 그림), `base`(값 또는 `"first"`), `axis: true`(`r` 라벨). 행을 여러 개 쓰려면 spec 목록을 넣으면 됩니다(눈금은 행끼리 공유).
- 예시 어댑터: `btc`(영역), `btc-candle`(캔들), `usdkrw`(막대 + 표), `pm25`(게이지, `secrets.env`의 `PLACE_LAT`/`PLACE_LON`).

스튜디오 「SmallTV: 데이터 어댑터」에서 URL을 넣고 요청해 본 뒤, 응답 트리에서 값을 눌러 경로를 고르고 프리셋(시세 캔들, 기온 선, 잔디 히트맵, 진행 고리 등 12개)을 적용합니다. 기기 렌더러(wasm)로 바로 그려 보고 저장하세요. 요청과 변환은 `relay.py try` / `transform`이 하므로 미리보기와 중계 결과가 같습니다.

## 화면 파일에서

컴포넌트 네 개에 `src`(어댑터 이름)와 선택 키 `mark`를 답니다. `mark`를 빼면 답의 `k`를 따르고, 그것도 없으면 그 컴포넌트의 첫 방식으로 그립니다.

| 컴포넌트 | mark |
|---|---|
| `series` | line, area, step, bar, dot, candle |
| `grid` | heat |
| `radial` | gauge, ring, donut, pie |
| `text` | big, ticker, table |

예: [docs/screens/feeds.json](../screens/feeds.json). 한 화면에서 서로 다른 src 이름은 3개까지 쓸 수 있습니다.

## 플러그인

공개 API가 아닌 출처(집 안의 수신기, 사내망 서버 등)는 어댑터 파일만으로 부를 수 없습니다. 그럴 때는 중계 `secrets.env`에 `RELAY_PLUGINS=<디렉터리>`(중계 디렉터리 기준 상대 경로)를 적고, 그 안에 `<이름>.py`를 두세요. 파일 하나가 함수 하나를 내놓습니다.

```python
def source(adapter, env, place=None):
    ...
```

- 어댑터에 `"plugin": "<이름>"`을 적으면 `url` 대신 이 함수를 부릅니다. `env`는 중계 `secrets.env` 값이고, `place`는 `None` 입니다. 돌려준 문서는 `out`이 다른 어댑터와 똑같이 다듬습니다.
- 영역의 출처 `{"type": "plugin", "plugin": "<이름>"}`은 항공 모드에서 `place`가 `(lat, lon, km)`로 불립니다. `model.Fix` 목록이나 readsb `ac` 모양의 사전 목록을 돌려주면 그것을 쓰고, `None` 이면 건너뜁니다. 위치를 보고 「내 수신기 범위면 내 것, 아니면 None」 으로 고르면 됩니다.
- 예외가 나도 중계는 죽지 않고, 이유(`plugin <이름>: <예외 종류>`)만 남습니다. 어댑터가 없는 플러그인을 부르면 중계가 뜨지 않습니다.
- 플러그인은 중계 안에서 도는 내 코드입니다. kit에 넣지 말고 자기 저장소에 두세요([개인 저장소](personal.ko.md)). `relay/deploy.sh`는 플러그인 디렉터리를 보내지 않으니 따로 옮겨야 합니다. 집 수신기의 `aircraft.json`은 코드 없이 `readsb-file` 출처로 읽을 수 있습니다([근처 보기](../use/transit.ko.md)).
