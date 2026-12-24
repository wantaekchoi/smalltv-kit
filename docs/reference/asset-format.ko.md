# 그림 파일(.stv)

[English](asset-format.md) · 한국어

컴패니언(`/companion.stv`)과 그림 컴포넌트(`/picture.stv`)가 LittleFS에 두고 쓰는 파일입니다. 일은 모두 스튜디오(`studio/pixel.html`, 인코더는 `studio/asset.js`)가 하고, 기기는 이어진 구간을 복사하기만 합니다(`lib/core/src/asset.cpp`. `studio/renderer.wasm`에도 같은 코드가 있습니다).

| 오프셋 | 바이트 | 무엇 |
|---|---|---|
| 0 | 4 | `STVA` |
| 4 | 1 | 버전, 1 |
| 5 | 1 | 플래그: 비트 0은 색 번호 0이 투명, 비트 1은 한 번만 재생(마지막 프레임에 머묾) |
| 6 | 2 | w, 1..240(컴패니언은 1..36) |
| 8 | 2 | h, 1..240(컴패니언은 1..36) |
| 10 | 2 | n 프레임, 1..255 |
| 12 | 2 | 프레임마다 ms |
| 14 | 1 | nc 색, 1..64 |
| 15 | 1 | 0 |
| 16 | 2·nc | 팔레트, RGB565 |
| 16+2·nc | 4·n·h | 행 표: 프레임 f의 행 y가 쓰는 구간의 파일 오프셋, 자리는 f·h + y |
| … | | 구간: `(count − 1, index)` 바이트 쌍, 행마다 w 픽셀 |
| 끝 − 4 | 4 | 앞의 모든 바이트의 crc32 |

모두 리틀 엔디언입니다. 파일은 최대 262,144 B입니다.

- 인코더는 서로 다른 행을 한 번씩만 저장합니다. 앞 프레임에서 바뀌지 않은 행(또는 어디서든 되풀이되는 행)은 표의 항목 하나만 차지합니다. 왕복 재생은 행을 모두 같이 쓰는 프레임을 더 넣어 만듭니다.
- 프레임 버퍼는 없습니다. 렌더러는 팔레트(스택에 ≤ 128 B)를 읽고, 타일 띠에 닿는 그림의 행마다 표 항목 하나와 구간을 64 B씩 읽어 `g_tile`에 바로 씁니다. 정적 RAM은 머리 둘과 열린 `File` 둘입니다.
- 컴패니언은 200 ms 틱에 움직이므로 프레임이 초당 최대 5번 바뀝니다. 프레임 k는 k·ms부터 나옵니다.
- 부팅할 때와 올릴 때 머리의 범위, 크기, crc를 봅니다(`AssetCheck`). 팔레트를 넘는 색 번호나 파일을 넘는 오프셋이 든 구간에서는 그 행을 거기서 끝냅니다.

올리기: `curl -H 'X-SmallTV: 1' -F companion=@companion.stv http://DEVICE/api/asset`(또는 `picture=`). `curl -X DELETE -H 'X-SmallTV: 1' 'http://DEVICE/api/asset?name=companion'`은 내장 티비 친구로 되돌립니다. 영상: `tools/video_frames.sh in.mp4 out.png --from 1 --to 4 --speed 2 --fps 10`이 가져올 수 있는 APNG를 만듭니다.
