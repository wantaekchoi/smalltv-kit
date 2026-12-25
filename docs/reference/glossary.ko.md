# 용어집: 사용자 말 ↔ 내부 이름

사용자가 보는 글(설정 페이지, 와이파이 설정 페이지, 기기 화면, 스튜디오, 안내문)은 왼쪽 말만 씁니다. 한 개념에 한 이름. 오른쪽은 개발자용이라 화면과 문서의 사용자 안내에 나오지 않습니다. 문장은 해요체, 라벨·표 칸은 명사형(`docs/reference/design-tokens.ko.md` 원칙 6).

| 사용자 말 | 내부 이름 | 메모 |
|---|---|---|
| 화면 | the 240×240 LCD | 기기의 물리적인 화면 자체. 페이스를 가리킬 때는 사용 금지 |
| 페이스 | face, screen file (`/api/screen`) | 화면에 그려지는 한 벌(시계·날씨·해파리 …). 설정 페이지의 "보여 줄 화면" 버튼들, 스튜디오의 페이스 목록 |
| 화면 파일 | `*.json` screen file, `docs/reference/screen.schema.json` | 페이스 하나를 담은 파일. 파일·형식을 말할 때만 |
| 레이아웃 | `layout` (full·halves·bands, `tools/features.py` LAYOUTS) | 이름 붙은 칸 묶음. 페이스가 하나 고르면 항목이 칸에 들어가고, 고르지 않으면 x·y로 놓임. 고치는 곳은 스튜디오 「레이아웃 편집기」 |
| 칸 | `slot` (main·top·bottom) | 레이아웃 안의 이름 붙은 자리. 띠도 칸. 항목은 칸 가운데에 놓이고 칸을 넘으면 기기가 거절 |
| 상속 | inherits (항목 → 페이스 → 시스템) | 항목이 키를 비우면 위 층 값을 사용. 시계 12시간제(h12)는 항목 → 페이스 → 시스템, 색(c)은 항목 → 페이스(ADR-0008) |
| 컴포넌트 | component, `t` (`kComponents[]`) | 항목의 종류(시계, 비 막대, 차트 …) |
| 항목 | item (`items[i]`) | 페이스에 놓인 컴포넌트 하나 |
| 장면 | scene (스토리보드) | 지금 화면에 나온 것: 페이스, 또는 고정 장면(비행기 화면, 와이파이 QR, 접속 주소, 복구) |
| 날씨 (페이스) | Chuva 12h, `chuva12.json`, `SCREEN_DEFAULT_JSON` | 기본 페이스. 시각·날짜·비 소식·막대 |
| 시계 (페이스) | clock, `clock.json` | 큰 시계 |
| 해파리 (페이스) | jelly, `jelly.json` | |
| 근처 보기의 두 페이스 (설정 페이지의 "지하철·기차 지도", "버스·지하철 도착") | `transit_map`, `board` (`features/transit/`) | 영역 지도와 도착 안내판. 중계와 영역 파일 필요 |
| 물고기, 새 떼, 산수화, 레니아, 모래, 불꽃, 오로라 (페이스) | `fish`, `birds`, `ridges`, `lenia`, `sand`, `fire`, `aurora` | 움직이는 배경 페이스. 기능 이름과 컴포넌트 이름이 같음 |
| 그림 | `picture`, `/picture.stv` | 페이스에 놓는 내 그림. 만들기는 스튜디오 픽셀 편집기, 올리기는 「그림 올리기」 |
| 컴패니언 | companion, `{"t":"companion"}`, `features/companion/`, `sprite_companion.h` | 페이스 테두리를 걷는 캐릭터 컴포넌트. 기본 그림은 티비 친구(`tools/draw_tvbuddy.py`). 옛 이름 `tomato`도 같은 것으로 처리. 빼려면 `custom_features`에서 삭제 |
| 티비 친구 | `/companion.stv` 기본 그림 | 컴패니언의 기본 그림. 그림을 바꾸면 그 그림의 이름으로 부름 |
| 직접 만든 페이스 | custom | 내장 페이스가 아닌 화면 파일이 올라가 있을 때 |
| 페이스 자동 전환 (설정 페이지의 "화면 자동으로 넘기기") | face rotation, `rotate_min` (0, 255 = 30초, 1, 5, 10, 30) | "끔" 또는 "N분마다". 체크한 내장 페이스(`rotate_faces`, 기본 전부) 차례, 직접 만든 페이스는 제외 |
| 비행기 화면 | aircraft takeover | 머리 위에 비행기가 있으면 어느 페이스든 이것으로 바뀌는 고정 장면 |
| 영역 파일, 영역 팩 | `/area.pack` (`studio/area.py`, `POST /api/area-pack`) | 근처 보기와 비행기 화면 뒤에 그리는 지도, 노선·정류장 표, 이름 그림. 설정 페이지 「교통 정보 파일」에서 업로드(`transit`이 든 빌드만) |
| 시각 표시 | `h12` (0, 1) | 24시간 또는 12시간 |
| 테마 | `theme` (0 자동, 1 어두움, 2 밝음) | 자동은 해가 떠 있는 동안 밝게 |
| 밝기 | `bri` (0 to 255) | 사용자에겐 0~100%, 5% 단위, 로그 눈금(5% = 1, 50% = 14, 100% = 255) |
| 밤 밝기 | `night_bri` | 0% = 꺼짐 |
| 밤 시간 (몇 시부터 몇 시까지) | `night_from`, `night_to` | |
| 시간대 | `tz` (POSIX 문자열) | 목록에서 선택. "직접 입력 (고급)" 에서만 `KST-9` 형식 |
| 위치 (위도, 경도) | `lat`, `lon` (micro-degrees) | 날씨와 비행기를 찾는 기준 |
| 저장 | `POST /api/settings` | |
| 와이파이 설정 | portal, setup AP `SmallTV-Setup` | 처음 켰을 때 뜨는 설정용 와이파이 |
| 접속 주소 | IP banner, `smalltv-xxxx.local` | 와이파이에 붙으면 화면에 10초 나옴 |
| 와이파이 끊김 | wifi lost (status 모서리) | 화면에 그려지는 글자 |
| 글꼴 (도스고딕 기반) | `kText16`, `kText32`, `kFontClock76/88` (`tools/gen_font.py`) | 화면의 모든 글자. 16 px 비트맵을 정수배로만 확대(글 16·32 px, 시계 5·6배). 원본 이름(DOSGothic)은 예약 글꼴 이름이라 이 부분집합을 그 이름으로 부르지 않음 |

바꾸지 않는 것: `/api/*` 필드명, `diag`, 코드 식별자, 파일명, 와이파이 이름 `SmallTV-Setup`(QR 화면에 그려진 값과 같아야 합니다), 복구용 업로드 페이지(`/update`, 펌웨어 파일을 직접 올리는 개발자 도구).
