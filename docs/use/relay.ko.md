# 중계 켜기

기기는 평문 HTTP 요청 하나만 보냅니다. HTTPS, API 키, 응답 다듬기는 늘 켜 두는 리눅스나 맥 한 대의 `relay/relay.py`(Python 3.9+ 표준 라이브러리만 씀)가 맡습니다. 결정 배경은 [ADR-0007](../adr/0007-self-hosted-relay.md)에 있습니다.

```
기기(같은 집 네트워크) ──HTTP──▶ 중계 컴퓨터 192.168.x.x:8090 relay.py ──HTTPS──▶ 공개 API·교통·항공 자료
```

모든 것이 집 안에서 끝납니다. 중계는 루프백과 사설망 클라이언트에만 답하니, 라우터 포트를 중계로 넘기지도 터널을 두지도 마세요. 기기가 부르는 주소와 답의 형식은 [중계 API](../reference/relay-api.ko.md)에 있습니다.

## 설치

1. 리눅스(systemd): 개발 컴퓨터에서 `relay/deploy.sh <ssh 호스트>`(스튜디오 「중계로 배포…」도 확인창을 거쳐 설정 `smalltv.relayHost`로 같은 명령을 돌립니다). `secrets.env`는 보내지 않습니다. 첫 실행 때 `install.sh`가 `~/smalltv-relay/secrets.env`를 예시로 만들고 멈추니, 그 파일을 채우고 다시 돌리세요. 그러면 systemd 사용자 서비스 `smalltv-relay`(`relay/smalltv-relay.service`)가 8090에서 뜹니다. 호스트에 격리한 시스템 서비스(아래)가 있으면 `deploy.sh`는 그쪽을 갱신하고 사용자 서비스는 켜지 않습니다.
2. 맥이나 systemd 없는 리눅스: `relay/`를 복사하고 `secrets.env`를 채운 뒤 `python3 relay.py serve --host 0.0.0.0 --port 8090`을 늘 돌려 둡니다(launchd 등은 각자 설정). `--host`를 빼면 127.0.0.1 에서만 듣습니다.
3. 공유기에서 중계 컴퓨터의 주소를 고정합니다(DHCP 예약). **공유기 포트는 열지 마세요.** 중계는 루프백과 사설망 클라이언트에게만 답하고(`relay.py` `lan_client`, 파이썬 `ipaddress`의 `is_private`: 10/8, 172.16/12, 192.168/16, fc00::/7과 링크로컬 등), 나머지는 요청을 읽기 전에 끊습니다. 포트를 실수로 열어도 밖에서는 답을 받지 못합니다.
4. 기기: 빌드 환경의 `RELAY_HOST`에 `192.168.x.x:8090`(중계 컴퓨터의 LAN 주소), `RELAY_TOKEN`에 중계 `secrets.env`의 `RELAY_TOKEN`을 적습니다([빌드](../start/build.ko.md)). 그다음 빌드해서 기기에 올리면 됩니다.
5. 중계 컴퓨터에 방화벽이 있으면 8090을 집 네트워크에만 여세요. ufw: `sudo ufw allow from 192.168.x.0/24 to any port 8090 proto tcp comment 'smalltv-relay (LAN)'`.

`secrets.env`(`relay/secrets.env.example`)의 키는 다음과 같습니다.

| 키 | 뜻 |
|---|---|
| `RELAY_TOKEN` | 기기와 나누는 토큰. 8–128자 `A-Za-z0-9_-` |
| `RELAY_AREA` | `GET /t`가 답할 영역 파일(`studio/area.py`가 만든 `area.json`, 중계 디렉터리 기준 경로, 모드 600). [근처 보기](transit.ko.md) |
| `SEOUL_SUBWAY_KEY`, `DATA_GO_KR_KEY` | 영역 파일의 출처가 `${이름}`으로 부르는 상류 키. 쓰는 것만 |
| `ADSBLOL_KEY` | 선택. adsb.lol 키(틀리면 401 이고, 중계는 키 없이 다시 묻는다) |
| `UPSTREAM_PER_HOUR` | 공개 상류 하나당 시간당 호출 상한(기본 60) |
| `PLACE_LAT`, `PLACE_LON` | `pm25` 어댑터가 묻는 자리 |
| `RELAY_PLUGINS` | 내 코드 디렉터리([어댑터 만들기](../make/adapters.ko.md)) |

### 격리 서비스(권장)

사용자 서비스 대신 `relay/smalltv-relay.hardened.service`를 설치합니다(설치 명령은 그 파일 머리에 있습니다). 이 유닛은 기본으로 모든 인터페이스에서 듣고, 루프백과 사설망(192.168/16, 10/8, 172.16/12)하고만 오갑니다. 그 밖의 사설·링크로컬 주소(공유기 밖의 다른 사설 구간)는 막고, 공개 주소는 상류 API를 부르려고 열어 둡니다. 듣는 주소는 중계 컴퓨터의 LAN 주소로, 허용 구간은 자기 집 네트워크 한 칸으로 좁혀 두는 것이 좋습니다.

```
sudo install -d /etc/smalltv-relay
echo 'RELAY_HOST=192.168.x.y' | sudo tee /etc/smalltv-relay/relay.env
sudo mkdir -p /etc/systemd/system/smalltv-relay.service.d
sudo tee /etc/systemd/system/smalltv-relay.service.d/lan.conf <<'EOF2'
[Service]
IPAddressAllow=
IPAddressAllow=localhost 192.168.x.0/24
EOF2
sudo systemctl daemon-reload && sudo systemctl restart smalltv-relay
```

근처 보기의 영역 파일(`RELAY_AREA`)도 같은 방식으로 받습니다. 이 서비스는 권한 없는 임시 사용자로 돌아서 `/opt/smalltv-relay/`의 root 소유 600 파일을 열지 못합니다. 그래서 `/etc/smalltv-relay/area.json`(root 소유, 600)에 두고 drop-in에 `LoadCredential=area.json:/etc/smalltv-relay/area.json`을 더합니다(`sudo tee /etc/systemd/system/smalltv-relay.service.d/area.conf`, 내용은 `[Service]`와 그 줄, 그다음 `daemon-reload`). `secrets.env`에 `RELAY_AREA=area.json`이 있으면 중계가 `$CREDENTIALS_DIRECTORY/area.json`을 먼저 읽습니다.

이후 배포도 `relay/deploy.sh <ssh 호스트>`로 합니다. 호스트에 `/etc/systemd/system/smalltv-relay.service`가 있으면(또는 `--system`을 주면) 중계 코드(`relay.py`, `model.py`, `plan.py`, `contract.py`, `providers/`)·어댑터·유닛 파일을 sudo로 `/opt/smalltv-relay/`와 `/etc/systemd/system/`에 넣고, 사용자 서비스를 끈 뒤 시스템 서비스를 다시 띄웁니다. `/etc/smalltv-relay/secrets.env`, `relay.env`와 drop-in(`lan.conf`)은 건드리지 않습니다. `DRY_RUN=1`을 붙이면 명령만 출력합니다. 플러그인 디렉터리(`RELAY_PLUGINS`)는 보내지 않으니 직접 `/opt/smalltv-relay/`에 복사하세요([어댑터 만들기](../make/adapters.ko.md)).

## 확인

같은 네트워크의 컴퓨터에서 `curl "http://192.168.x.x:8090/d/btc?k=<토큰>"`가 `k=area`로 시작하는 줄들을 돌려주는지 보세요. 기기 `/api/diag`의 `fd_err`가 `ok` 인지, 근처 보기를 쓴다면 `tr_err`가 0 인지도 확인합니다.

## 위험

중계는 집 네트워크 안에서만 씁니다. 공유기 포트를 열지 않고 터널도 두지 않으므로, 중계에 닿을 수 있는 쪽은 같은 집 네트워크의 기기뿐입니다.

- **드러나는 것**: `relay.py` 하나입니다. 파이썬 표준 `http.server` 위에 직접 짠 작은 서버라 검증된 웹 서버만큼 단단하지는 않습니다. 서버 쪽에 둔 방어는 이렇습니다. 요청 줄 1,024 B 상한(넘으면 414), 헤더는 `http.server` 자체 상한(100줄), 말없는 연결은 10초 뒤 끊기, 모든 경로의 첫 단계에서 토큰 검사, 사설망이 아닌 클라이언트는 읽기 전에 끊기, 응답 헤더에 파이썬 버전을 싣지 않기. 연결마다 스레드 하나를 쓰는데, 동시 연결 수에는 상한이 없습니다. 다만 몰려드는 요청은 같은 네트워크 안에서만 올 수 있습니다.
- **토큰은 평문**: 기기가 HTTPS를 못 해서 `?k=<토큰>`이 평문 HTTP 쿼리로 갑니다. 같은 집 네트워크 안에서만 보이고, 중계는 이 토큰을 로그에 남기지 않습니다.
- **토큰이 새면**: 같은 네트워크의 누군가가 중계를 통해 상류를 부를 수 있습니다. 어댑터별 분당 한도와 `UPSTREAM_PER_HOUR`가 호출 수를 묶지만 그 한도를 나눠 쓰게 되고, 키가 있는 상류(`ADSBLOL_KEY`, 어댑터 `headers`의 키)는 한도가 닳거나 정지될 수 있습니다. 회수하려면 `secrets.env`의 `RELAY_TOKEN`을 바꾸고 중계를 다시 띄운 뒤, 기기 `RELAY_TOKEN`을 같은 값으로 바꿔 다시 빌드하고 올리세요. 상류 키가 샜다고 볼 이유가 있으면 그 키도 상류에서 새로 받아야 합니다.
- **뚫리면 닿는 범위**: 기본 사용자 서비스는 중계를 설치한 계정 권한으로 돕니다. `relay.py`에 구멍이 있으면 그 계정의 파일(ssh 키, 다른 저장소)과 집 네트워크의 다른 기기(공유기 관리 화면, NAS)까지 닿습니다. 공격자가 이미 그 네트워크 안에 있어야 하는 일이라 이 위험은 받아들입니다. 더 줄이고 싶다면 격리 서비스를 쓰세요. 격리 서비스는 계정·홈 디렉터리·파일에 닿지 못하고, 네트워크도 허용한 집 구간과 공개 주소만 오갑니다.

집 밖으로 나가는 요청과 보안 모델 전체: [보안과 프라이버시](../explain/security.ko.md).
