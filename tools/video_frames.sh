#!/bin/sh
# Video (MP4, MOV, WebM, anything ffmpeg reads) -> an animated PNG the pixel studio imports (studio/pixel.html).
# The heavy part (decoding, speed, cut, frame rate, downscale) is ffmpeg's; colours, grid and size stay in the studio.
# usage: tools/video_frames.sh IN OUT.png [--from S] [--to S] [--speed X] [--fps N] [--width PX]
#   --from/--to: seconds into the video (default the whole), --speed: 2 = twice as fast (default 1),
#   --fps: frames per second kept (default 10), --width: scaled to this width, height by aspect (default 240)
set -eu
[ $# -ge 2 ] || { sed -n '2,6p' "$0"; exit 2; }
in=$1 out=$2; shift 2
from="" to="" speed=1 fps=10 width=240
while [ $# -gt 0 ]; do
  case $1 in
    --from) from=$2;; --to) to=$2;; --speed) speed=$2;; --fps) fps=$2;; --width) width=$2;;
    *) echo "unknown option $1" >&2; exit 2;;
  esac
  shift 2
done
command -v ffmpeg >/dev/null || { echo "ffmpeg not found (brew install ffmpeg)" >&2; exit 1; }
set -- -hide_banner -loglevel error -y
[ -n "$from" ] && set -- "$@" -ss "$from"
[ -n "$to" ] && set -- "$@" -to "$to"
# -ss/-to before -i cut the input; setpts changes the speed after the cut, fps then keeps N frames a second.
ffmpeg "$@" -i "$in" -an -vf "setpts=PTS/$speed,fps=$fps,scale=$width:-2:flags=area" -plays 0 -f apng "$out"
echo "video_frames: $(ffprobe -v error -count_frames -select_streams v:0 -show_entries stream=nb_read_frames -of csv=p=0 "$out") frames -> $out"
