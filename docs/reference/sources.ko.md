# 라이선스와 데이터 출처

[English](sources.md) · 한국어

MIT입니다([LICENSE](../../LICENSE)). 외부 저작물의 고지는 [licenses/](../../licenses/)에 있습니다. 화면 글꼴은 DOSGothic(Damheo Lee, MIT)의 16 px 비트맵에서 뽑은 1비트 부분집합이고 정수배로만 키웁니다(`tools/gen_font.py`. TTF는 들어 있지 않습니다). QR 코드는 QR-Code-generator(MIT)를 씁니다. 산수화(`ridges`)는 shan-shui-inf(LingDong-, MIT)의 구조를 따르고, 물고기(`fish`)는 fishdraw(LingDong-, MIT)의 종 매개변수, 몸 윤곽, 꼬리 모양을 가져왔습니다. 레니아의 Orbium(`lenia`)은 Lenia(Bert Chan, MIT)의 생물 배열입니다. JSON 파서는 jsmn(Serge Zaitsev, MIT. 라이선스는 `lib/core/src/jsmn.h` 맨 위)입니다. 비행기 고도 색은 tar1090의 고도 색 띠(2,000 ft 주황, 10,000 ft 초록, 40,000 ft 자홍)를 따라 여기서 다시 계산한 것이고, 코드는 가져오지 않았습니다.

## 데이터 출처

기기와 중계는 아래 서비스의 자료를 보여 줍니다. 화면을 찍은 사진이나 영상을 올릴 때는 출처를 함께 적으세요.

| 자료 | 출처와 조건 |
|---|---|
| 날씨, 미세먼지 | [Open-Meteo](https://open-meteo.com/), CC BY 4.0: "Weather data by Open-Meteo.com" |
| 영역 지도 | `studio/area.py`가 내 컴퓨터에서 OpenStreetMap으로 만드는 지도는 © OpenStreetMap contributors, ODbL([licenses/OpenStreetMap-ODbL.txt](../../licenses/OpenStreetMap-ODbL.txt)). 영역 파일이나 그 그림을 남에게 줄 때 이 표기를 함께 두세요 |
| 이름표 글꼴 | Noto Sans KR, SIL OFL 1.1. 영역 도구가 받아서(여기 들어 있지 않음) 영역 파일의 이름표 비트맵으로 그림 |
| 비행 노선 | [hexdb.io](https://hexdb.io/), 호출부호마다 한 번 물음. 중계에서 나가는 것은 호출부호뿐 |
| 비행기 위치 | [adsb.lol](https://adsb.lol/)(ODbL), [adsb.fi](https://adsb.fi/)(개인·비상업 용도, 출처 표기), 또는 내 수신기 |
| 1호선 실시간 위치 | 서울특별시 실시간 지하철 위치(서울 열린데이터광장). 이용 제한 없음. 출처 표기는 "Seoul Metropolitan Government"(서울특별시) |
| KTX, ITX, 무궁화호 시간표 | 코레일 여객열차 운행정보(data.go.kr). 이용 제한 없음. 출처 표기는 "Korea Railroad Corporation"(한국철도공사) |
| 교통 시간표와 실시간 피드 | 영역 설정에 적은 GTFS와 GTFS-realtime 피드. 조건은 각 기관을 따름 |
| 예시 차트 어댑터 | CoinGecko(`btc*.json`), Frankfurter(`usdkrw.json`), Open-Meteo 대기질(`pm25.json`). 조건은 각 서비스를 따름 |

근처 보기는 묶음의 `src`로 받은 출처를 띠에 보여 줍니다.
