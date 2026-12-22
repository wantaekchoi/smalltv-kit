# 컴퓨터에서 기기 점검하기

[English](verify.md) · 한국어

같은 와이파이 네트워크에서 `HOST`에 기기 주소를 넣고 돌립니다. 단계마다 돌아와야 할 답을 적었습니다. 다른 답이면 실패입니다. `jq`는 없어도 됩니다(`| jq .`는 보기 좋게 찍을 뿐입니다).

## 시계, 화면 파일, 시간대

1. 진단: `curl -s http://$HOST/api/diag`. `"fw":"t5"`, `"ntp":1`(와이파이에 붙고 1분 안에), 첫 부팅이면 `"screen":"default"`(아직 `/screen.json`이 없음), `fs`는 `mounted`나 `none`(부팅은 포맷하지 않음. SDC2에서는 `stock`, `shared`, `shared_full` 중 하나이고, `stock`이면 4단계가 거절됨), `spi_hz`는 40000000, `spi20_full_ms`와 `spi40_full_ms`는 둘 다 0이 아니어야 합니다.
2. 비교할 지금 파일을 받아 둡니다: `curl -s http://$HOST/api/screen > before.json`.
3. 잘못된 파일 세 가지. 모두 거절되고, 화면과 저장된 파일은 그대로여야 합니다.
   - 너무 큼(2049바이트): `head -c 2049 /dev/zero | tr '\0' ' ' | curl -s -w ' %{http_code}\n' -X PUT -H 'X-SmallTV: 1' -H 'Content-Type: application/json' --data-binary @- http://$HOST/api/screen`은 `{"error":"too_big"} 413`입니다.
   - 문법: `printf '{"v":1,' | curl ...`(같은 명령)은 `{"error":"syntax"} 400`입니다.
   - 화면 밖: `printf '{"v":1,"bg":"#000000","items":[{"t":"clock","x":200,"y":86,"c":"#FFFFFF","h12":false}]}' | curl ...`은 `{"error":"bounds"} 400`입니다.
   - 매번 뒤에: `curl -s http://$HOST/api/screen | cmp - before.json`이 아무것도 찍지 않아야 합니다.
4. 올바른 파일: `printf '{"v":1,"bg":"#000040","items":[{"t":"clock","x":0,"y":20,"c":"#FFD000","h12":false}]}' | curl ...`은 `{"saved":true,"fs":"mounted"} 200`입니다(부팅 때 파일 시스템이 마운트되지 않았으면 `"formatted"`). 시계가 곧바로 위로 올라가고 짙은 파랑 바탕에 노란색이 되며, `curl -s http://$HOST/api/screen`은 방금 보낸 파일을 돌려줍니다.
5. 재시작해도 남기: 마지막 부팅 뒤 30초 이상 기다립니다(전원을 껐다 켠 것이 복구 횟수로 세지 않게 하려는 것입니다). SDC2에서는 `GET /api/stock`이 `"guard":"kept"`라고 할 때까지 기다리세요(3분 이상). 그보다 일찍 전원을 끊으면 다른 앱 슬롯으로 부팅하고, 거기서 돌아오지 못할 수 있습니다([ADR-0011](../adr/0011-sdc2-stock-slot-and-fs.md)). 그런 다음 전원을 한 번 껐다 켜면 `/api/diag`가 `"screen":"file"`이고 화면은 4단계의 배치 그대로입니다.
6. 재부팅 없이 시간대 바꾸기: `curl -s -H 'X-SmallTV: 1' -d tz=UTC0 http://$HOST/api/settings`는 `"saved":true`를 돌려주고, 1초 안에 시계가 UTC가 됩니다(KST보다 9시간 늦음). `-d tz=KST-9`로 되돌리세요.
7. 큰 시계 화면으로 돌아가려면 `docs/screens/clock.json`을 `PUT`합니다(같은 명령에 `--data-binary @docs/screens/clock.json`).

`PUT /api/screen`은 `/screen.tmp`에 쓴 뒤 이름을 `/screen.json`으로 바꿉니다. 그래서 쓰는 중에 전원이 끊겨도 옛 파일이 남거나 파일이 없을 뿐, 반쪽짜리는 남지 않습니다. 부팅 때 읽지 못하는 저장 파일은 무시하고 내장 화면을 그립니다.

## 날씨, Chuva 12h

준비는 같습니다(`HOST` 설정, 같은 네트워크). 아래 명령은 `/api/state`에서 기기의 장소를 읽어, 기기가 묻는 것처럼 0.01°로 반올림해 셸 변수에 담습니다. 화면에 찍지는 않습니다.

1. 진단: `curl -s http://$HOST/api/diag`. `"wx_ok":1`, `"wx_err":"ok"`, `"wx_fails":0`, `wx_bytes`는 600에서 2048 사이, `wx_age_s`는 900 미만이어야 합니다(15분마다 받고, 부팅하면 와이파이에 붙은 뒤 몇 초 안에 받습니다). `heap`은 12000 이상을 유지합니다.
2. 비 화면: `curl -s -w ' %{http_code}\n' -X PUT -H 'X-SmallTV: 1' -H 'Content-Type: application/json' --data-binary @docs/screens/chuva12.json http://$HOST/api/screen`은 `{"saved":true,...} 200`입니다. 화면에 시각, 오늘 기온과 최고·최저가 있는 날짜 줄, 비 소식 문장, 막대 12개가 나옵니다.
3. 비슷한 시각에 컴퓨터에서 같은 것을 물어 견줍니다.
   ```sh
   LAT=$(curl -s http://$HOST/api/state | jq -r '(.lat/1e4|round)/100'); LON=$(curl -s http://$HOST/api/state | jq -r '(.lon/1e4|round)/100')
   curl -s "http://api.open-meteo.com/v1/forecast?latitude=$LAT&longitude=$LON&current=temperature_2m&hourly=precipitation_probability&daily=temperature_2m_max,temperature_2m_min&forecast_hours=12&forecast_days=1&timezone=auto&timeformat=unixtime" \
     | jq -c '{t: .current.temperature_2m, hi: .daily.temperature_2m_max[0], lo: .daily.temperature_2m_min[0], hp: .hourly.precipitation_probability, h0: (.hourly.time[0] | localtime | .[3])}'
   ```
   기온과 `hi`, `lo`(반올림)가 날짜 줄(`9° 12°/4°`)과 맞아야 합니다. 막대는 왼쪽부터 `h0`시부터의 `hp`이고, 시계로 이미 지난 시간은 빠집니다. 50 이상인 막대는 파란색입니다. 문장은 50 이상인 첫 막대의 시가 H이면 "<H>시부터 비"입니다. 그런 막대가 없으면 "<N>시간 비 없어요"이고, N은 왼쪽부터 첫 null 앞까지 값이 있는 막대의 수입니다(지금 시간도 하나로 셉니다). N이 0이면 "예보 없음"입니다. 세 막대마다 아래에 붙는 숫자는 현지 시각입니다.
4. 시간대를 바꾸면 숫자가 바로 바뀝니다: `curl -s -H 'X-SmallTV: 1' -d tz=UTC0 http://$HOST/api/settings`. 1초 안에 시계와 막대 숫자가 UTC가 되고 새로 받아 옵니다(`wx_age_s`가 다시 0 근처). `-d tz=KST-9`로 되돌리세요.
5. 와이파이 끊김: 공유기를 2분 넘게 꺼 둡니다. 120초가 지나면 상태 모서리에 "와이파이 끊김"이 나오고 문장과 막대가 흐려지며, 예보는 그대로 남습니다. 다시 켜면 기기가 네트워크에 돌아올 때 색도 돌아옵니다. `wx_age_s`는 다음에 받을 때까지 계속 늘다가(15분 안, 실패 뒤 재시도면 더 일찍) 다시 시작합니다.
