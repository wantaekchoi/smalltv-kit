# LAN으로 펌웨어 업데이트하기

[English](update.md) · 한국어

새 빌드는 일반 모드에서 집 와이파이로 올립니다. 전원을 껐다 켤 일도, 복구 접속점을 쓸 일도 없습니다. ESP8266 보드에서 옛 빌드로 돌아가거나 같은 빌드를 다시 설치하려면 [복구](recovery.ko.md)를 쓰세요. SDC2에는 복구 모드가 없으니 이 목적으로 전원을 껐다 켜지 마세요.

## 기기가 요구하는 것

`POST /update`에는 `X-SmallTV: 1`과 `X-Manifest` 헤더(빌드의 순번, 크기, SHA-256)가 필요합니다([ADR-0010](../adr/0010-one-model-clean-architecture.md)). 이것과 그 밖의 모든 쓰기(`POST /api/settings`, `PUT /api/screen`, `POST`와 `DELETE /api/asset`, `POST /api/area-pack`, `POST /api/measure`)는 `Host` 헤더가 기기의 IP나 mDNS 이름 `smalltv-xxxx.local`이어야 합니다(그대로 또는 `:80`을 붙여). 아니면 403 `{"error":"host"}`입니다. `curl http://<ip>/...`처럼 둘 중 하나로 기기를 부르세요.

**막는 것과 못 막는 것.** 집 LAN의 업데이트는 인증하지 않습니다. 기기는 무결성만 확인합니다. 매니페스트의 SHA-256을 받은 바이트와 견주므로 잘리거나 깨진 업로드는 잡지만 공격자는 못 막습니다. 순정 펌웨어와 마찬가지로 같은 네트워크의 누구나 기기를 플래시할 수 있고, 전송은 평문 HTTP입니다. 그들이 보낸 이미지에 복구가 들어 있으리라는 법이 없으니, 전원을 세 번 껐다 켜도 돌아오지 않을 수 있습니다. 그러면 시리얼뿐입니다. 기기에는 집 와이파이 비밀번호가 저장돼 있고, 새로 올린 이미지는 그것을 읽어 밖으로 보낼 수 있습니다. `Host` 확인은 DNS 리바인딩으로 기기에 닿은 브라우저 페이지를 막을 뿐, 같은 네트워크의 프로그램은 막지 못합니다. 기기는 믿을 수 있는 네트워크에 두고, 손님과 다른 사람의 기기는 별도 와이파이에 두세요.

기기는 무엇이든 쓰기 전에 매니페스트를 확인합니다. 자기 순번(`/api/diag`의 `fw_seq`)보다 큰 순번만 받고, 받은 바이트가 매니페스트의 크기와 해시에 맞을 때만 이미지를 확정합니다. 거절하면 400, 403, 500 가운데 하나와 `{"error":"<name>"}`으로 답하고, 재시작 없이 쓰던 펌웨어를 계속 돌립니다. 마지막 결과는 `/api/diag` `upd_last`에 있습니다. 올리는 중에 연결이나 전원이 끊기면 아무것도 확정되지 않습니다. 다음 부팅은 설정이 그대로인 옛 펌웨어입니다.

ESP8266 보드에서 막지 못하는 것: 200을 받은 뒤 부트로더가 새 이미지를 옛 이미지 위에 복사하는 몇 초 사이의 정전입니다. 반만 복사된 이미지가 남아 시리얼로만 고칠 수 있게 될 수 있으니, `/api/diag`가 다시 답할 때까지 전원을 건드리지 마세요.

SDC2는 아무것도 복사하지 않습니다. 이미지는 지금 돌지 않는 앱 슬롯에 들어가고, 재시작한 뒤 와이파이와 시계와 웹 서버를 3분 동안 유지해야 합니다. 그 전에 멈추거나 전원이 끊기면 바꾸기 전의 이미지로 부팅합니다. 그러니 `GET /api/stock`이 `"guard":"kept"`라고 할 때까지 전원을 켜 두세요([ADR-0011](../adr/0011-sdc2-stock-slot-and-fs.md)). 복구 모드가 없어서, 옛 빌드는 새 커밋으로 만들어야만 올라갑니다.

## `scripts/lan-update.sh`로

먼저 커밋하세요. 순번이 커밋 시각이고, 커밋하지 않은 변경이 있으면 거절합니다. 같은 커밋을 다시 빌드하면 순번이 같아서 `seq`로 거절됩니다. `secrets.env`나 `location.env`만 바꿨을 때도 그렇습니다(커밋되지 않는 파일입니다). 이때는 새 커밋을 만드세요: `git commit --allow-empty -m 'rebuild'`. 그다음:

```sh
ENV_NAME=geekmagic_ultra scripts/lan-update.sh <device address>
```

`ENV_NAME`은 꼭 있어야 합니다(`geekmagic_ultra`, SD Pro는 `juzipi_sdpro`, SDC2는 `juzipi_sdc2`). 스크립트가 하는 일:

1. `$ENV_NAME`을 빌드하고 `gate.sh pre`를 돌린 뒤, 지금 도는 펌웨어가 받을 수 있는 크기와 이미지를 견줍니다(`/api/diag` `bin_max`. 이 값이 없는 펌웨어는 보드에 첫 설치 한도 `kFirstInstallMax`가 있으면 그 한도, 없으면 `kBinMax`로 봅니다). 이미지가 넘으면 보내기 전에 멈추고 `<board>-first` env를 알려 줍니다.
2. `tools/make_manifest.py`로 매니페스트를 만듭니다(화면에 찍지 않습니다).
3. `/api/diag` `"board"`를 env의 보드와 견주어, 다르거나 `"board"`가 없으면 멈춥니다. 그 보드인 것을 아는 기기라면 `--other-board`로 그래도 보냅니다.
4. `X-Board` = env의 보드(`ENV_NAME`에서 첫 `-` 앞까지)를 붙여 올립니다.

거절되면(4xx) 답과 함께 `/api/diag`의 `fw_seq`, `up`, `upd_last`를 찍고(`fw_seq`가 같고 `up`이 계속 늘면 재시작하지 않은 것입니다) 종료 코드 2로 끝납니다. 이미지를 다 보낸 뒤 그 밖의 결과가 나오면(200, 5xx, 무응답. 200이 컴퓨터에 닿기 전에 기기가 재시작할 수 있습니다) "DO NOT UNPLUG"를 찍고 최대 90초 동안 `/api/diag`를 묻습니다. `fw_seq`가 새 순번이면 종료 코드 0입니다. 기기가 옛 `fw_seq`로 답하면 "not installed"입니다. 끝까지 답이 없으면 그렇다고 알리고 종료 코드 3으로 끝납니다. 이때는 전원을 몇 분 더 켜 두고 `/api/diag`를 확인한 뒤에 전원을 만지세요. 그 밖의 멈춤(사용법, 보드 확인, 커밋하지 않은 변경, 빌드, 게이트, 도중에 끊긴 업로드, 설치 안 됨)은 모두 종료 코드 1입니다.

## 브라우저로

`http://<device address>/update`를 엽니다(설정 페이지에 링크가 있습니다). 먼저 컴퓨터에서, 커밋이 끝난 상태로 파일을 만드세요: `pio run -e <env>`, 그다음 `tools/make_manifest.py .pio/build/<env>/firmware.bin`. 매니페스트를 찍고 `.pio/build/<env>/firmware.manifest`에도 씁니다(1행이 매니페스트, 2행이 보드). 페이지에서 `firmware.bin`과 `firmware.manifest`를 고르세요.

페이지는 기기의 보드(`/api/diag` `"board"`)와 파일의 보드를 보여 주고, 둘이 다르거나 파일에 보드 줄이 없으면 아무것도 보내지 않습니다. 맞으면 `X-SmallTV: 1`, `X-Manifest`, `X-Board`를 붙여 보내므로 기기는 스크립트와 똑같이 Host, 헤더, 매니페스트, 순번, 크기, 해시를 확인합니다. 페이지는 올리기 전의 `fw_seq`와 기기의 답(`{"ok":true,...}`, 또는 `{"error":"seq"}` 403이나 `{"error":"hash"}` 400 같은 거절)을 보여 주고, 200이거나 답이 없으면 스크립트처럼 3초마다 최대 90초 동안 `/api/diag`를 묻습니다. 올리는 동안 전원을 끄지 말라는 것과 실패했을 때 되살리는 법도 알려 줍니다. `gate.sh pre`는 돌리지 않으니 올리기 전에 직접 돌리세요.

## 거절해야 할 것을 거절하는지 확인하기

`export ENV_NAME=<env> HOST=<device IP>`를 한 뒤에 합니다. 확인할 때마다 `/api/diag`의 `fw_seq`가 그대로이고 `up`이 계속 늘어야 합니다.

1. 헤더 없이: `curl -s -w ' %{http_code}\n' -F firmware=@.pio/build/$ENV_NAME/firmware.bin http://$HOST/update`는 `{"error":"header"} 403`을 돌려줍니다.
2. 보드 없이: 같은 명령에 `-H 'X-SmallTV: 1'`을 붙이면 `{"error":"board"} 400`입니다. `-H 'X-Board: other'`도 같습니다.
3. 매니페스트 없이: 같은 명령에 `-H 'X-SmallTV: 1' -H "X-Board: ${ENV_NAME%%-*}"`를 붙이면 `{"error":"base64"} 400`입니다.
4. 잘리거나 바뀐 이미지: 매니페스트의 크기나 SHA-256이 바이트와 맞지 않으므로 기기가 `{"error":"length"}`나 `{"error":"hash"}`를 돌려주고 아무것도 쓰지 않습니다. `make lanuptest`가 이 규칙을 컴퓨터에서 증명합니다.
5. 잘못된 매니페스트: `-H 'X-SmallTV: 1' -H "X-Board: ${ENV_NAME%%-*}" -H 'X-Manifest: QUJDRA=='`는 `{"error":"length"} 400`입니다.
6. 지금 도는 빌드를 다시: 설치한 직후 `scripts/lan-update.sh $HOST`는 `{"error":"seq"} 403`입니다.
7. 바뀐 이미지: 기기보다 새 커밋에서 `scripts/lan-update.sh --tamper $HOST`는 진짜 이미지의 매니페스트로 한 바이트를 뒤집은 사본을 올립니다. 기기는 `{"error":"hash"} 400`을 돌려주고 스크립트는 종료 코드 0으로 끝납니다.
8. 올리는 중의 정전(SDC2에서는 `GET /api/stock`이 `"guard":"kept"`라고 한 뒤에만 하고, 다시 켠 뒤 3분 동안 전원을 켜 두세요): `scripts/lan-update.sh --limit-rate 20k $HOST`는 약 20초 걸립니다. 중간에 전원을 뽑았다 다시 꽂으세요. `/api/diag`는 옛 `fw_seq`와 `reset` `Power On`을 보여 주고, 설정과 화면은 그대로입니다. 그 뒤 같은 명령을 제 속도로 돌리면 설치됩니다.
9. 잘못된 호스트: `curl -s -w ' %{http_code}\n' -H 'X-SmallTV: 1' -H 'Host: rebind.example' -d tz=KST-9 http://$HOST/api/settings`는 `{"error":"host"} 403`입니다. `-H 'Host: ...'`를 빼면 200입니다.
