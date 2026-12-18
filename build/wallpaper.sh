#!/bin/bash
# wallpaper.sh IN OUT: a large picture is copied as it is. A small one is enlarged to 3840 px:
# flat areas are smoothed to hide JPEG blocks, areas with edges keep their detail.
set -euo pipefail
[ "$(identify -format %w "$1")" -ge 2560 ] && exec cp "$1" "$2"
t=$(mktemp -d); trap 'rm -rf "$t"' EXIT
convert "$1" -depth 16 -selective-blur 0x2+3.5% -filter Mitchell -resize 3840x "$t/big.miff"
convert "$t/big.miff" -blur 0x10 "$t/soft.miff"
convert "$1" -depth 16 -colorspace gray -blur 0x1 -morphology Edge Diamond -level 3%,9% \
  -morphology Dilate Disk:2 -filter Mitchell -resize 3840x -blur 0x8 "$t/mask.miff"
convert "$t/soft.miff" "$t/big.miff" "$t/mask.miff" -composite -attenuate 0.03 +noise Gaussian -depth 8 -quality 96 "$2"
