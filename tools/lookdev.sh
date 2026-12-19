#!/usr/bin/env bash
# Renders a fixed set of look-dev shots and a contact sheet: out/lookdev/<tag>_sheet.png
# Usage: tools/lookdev.sh [tag] [extra viewer flags...]
set -euo pipefail
cd "$(dirname "$0")/.."
tag=${1:-current}; shift || true
out=out/lookdev; mkdir -p "$out"
V=./build/ophan_viewer
common=(--width 960 --height 540 --rays 1.5 "$@")
shot() { local name=$1; shift; "$V" --screenshot "$out/${tag}_$name" "${common[@]}" "$@" >/dev/null; }
shot e04 --preset "Classic display" --sun-elev 4 --pitch 10
shot e22 --preset "Classic display" --sun-elev 22 --pitch 18
shot e50 --preset "Classic display" --sun-elev 50 --pitch 35 --fov 100
shot ophan --preset "Complex display" --ophan --sun-elev 28 --pitch 28 --fov 100
shot north --preset "Classic display" --sun-elev 22 --yaw 0 --pitch 8
shot ground --preset "Classic display" --sun-elev 12 --yaw 140 --pitch -25 --fov 60
f=("$out/${tag}"_{e04,e22,e50,ophan,north,ground}.png)
ffmpeg -loglevel error -y -i "${f[0]}" -i "${f[1]}" -i "${f[2]}" -i "${f[3]}" -i "${f[4]}" -i "${f[5]}" -filter_complex \
  "[0]scale=640:-1[a];[1]scale=640:-1[b];[2]scale=640:-1[c];[3]scale=640:-1[d];[4]scale=640:-1[e];[5]scale=640:-1[f];[a][b][c]hstack=3[t];[d][e][f]hstack=3[u];[t][u]vstack" \
  -q:v 2 "$out/${tag}_sheet.jpg"
echo "$out/${tag}_sheet.jpg"
