# 기능과 페이스

[English](features.md) · 한국어

기능마다 `features/<name>/` 디렉터리가 하나씩 있고, `platformio.ini`의 `custom_features` 목록으로 빌드에 넣거나 뺍니다. 기기 안의 글(설정 페이지, 화면 표시)은 한국어입니다.

| 기능 | 화면 | 무엇 |
|---|---|---|
| `weather` | <img src="../images/face-weather.png" width="72" alt="날씨"> | 날씨 페이스(기본): 시각, 날짜, 기온, 12시간 비 막대, 5일 예보(Open-Meteo, 키 없음) |
| (코어) | <img src="../images/face-clock.png" width="72" alt="시계"> | 시계 페이스, 그리고 어느 페이스에나 놓는 내 그림(`picture`, 파일은 [`/picture.stv`](asset-format.ko.md)) |
| `fish` `birds` `sand` `ridges` | <img src="../images/face-fish.png" width="72" alt="물고기"> <img src="../images/face-birds.png" width="72" alt="새 떼"> <img src="../images/face-sand.png" width="72" alt="모래"> <img src="../images/face-ridges.png" width="72" alt="산수화"> | 움직이는 배경 페이스: 물고기, 무리 지어 나는 새 떼, 떨어지는 모래, 산수화 |
| `aurora` `jelly` `fire` `lenia` | <img src="../images/face-aurora.png" width="72" alt="오로라"> <img src="../images/face-jelly.png" width="72" alt="해파리"> <img src="../images/face-fire.png" width="72" alt="불꽃"> <img src="../images/face-lenia.png" width="72" alt="레니아"> | 움직이는 배경 페이스: 오로라, 해파리, 불꽃, 레니아 |
| `transit` | <img src="../images/face-transit.png" width="72" alt="근처 지도"> <img src="../images/face-board.png" width="72" alt="도착 안내판"> <img src="../images/face-flight.png" width="72" alt="비행기"> | 한 장소 근처를 오가는 모든 것: 지하철, 기차, 트램, 버스, 배, 비행기가 지나가는 지도(`transit_map`), 남은 시간을 기기가 직접 줄여 가는 도착 안내판(`board`), 비행기가 머리 위를 지나는 동안 어느 페이스든 대신하는 비행기 화면. 중계와 영역 파일이 필요함: [근처 보기](../use/transit.ko.md) |
| `companion` | | 페이스 가장자리를 걷는 캐릭터(기본 그림은 티비 친구, 걷는 작은 텔레비전. 날씨 그림의 오른쪽 아래에 있음) |
| `feeds` | | 중계 어댑터의 데이터 차트(선, 캔들, 히트맵, 게이지 …): [차트 만들기](../make/adapters.ko.md) |

화면 파일에 쓸 수 있는 컴포넌트(`{"t":"<name>"}`): 코어의 `rect`, `clock`, `picture`. `weather`의 `datetemp`, `rainmsg`, `rainbars`, `status`, `forecast`. `transit`의 `transit_map`, `board`. `feeds`의 `series`, `grid`, `radial`, `text`. 그리고 `companion`과, 기능 이름이 곧 컴포넌트 이름인 움직이는 배경들.

페이스는 설정 페이지의 화면 버튼이나 "화면 자동으로 넘기기"로 고릅니다([설정](../use/settings.ko.md)). 예시 화면 파일: [docs/screens/](../screens/). 형식: [screen.schema.json](screen.schema.json).

문서의 모든 그림은 이 저장소의 그리기 코드가 그렸습니다(`tools/readme_shots.py`: 시뮬레이터, 받아 둔 예보, 지어낸 비행기, 지어낸 영역).
