#!/usr/bin/env bash
# The launcher art (art/) and the README's screenshot from the game's own frames, captured through romdev
# (scripts/romdev-shot.mjs, under the GPU lock) from the self-playing cart, then cropped and composited with ImageMagick.
# The logo is the name set in the game's own Atkinson Hyperlegible, in maple and white.
#   games/bowling/tools/make-art.sh [--shots-only | --compose-only]
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/bowling"; ART="$ROOT/games/bowling/art"; FONT="$ROOT/games/bowling/assets/fonts/AtkinsonBold.ttf"
CART="$ROOT/build/cart-wgpu/carts/bowling_auto.wasc"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
shot() { node "$ROOT/scripts/romdev-shot.mjs" "$CART" "$@"; }
if [ "${1:-}" != --compose-only ]; then
  # every frame in one hold of the GPU lock
  if [ -z "${BOWLING_ART_LOCKED:-}" ]; then
    BOWLING_ART_LOCKED=1 exec node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" bowling-art "$0" "$@"
  fi
  # play frames (the HUD on): aiming with the meter up, the ball on its way, the crash, a later frame
  shot "${SHOT_AIM:-160}" "$OUT/play-0.png"
  shot "${SHOT_ROLL:-350}" "$OUT/play-1.png"
  shot "${SHOT_HIT:-395}" "$OUT/play-2.png"
  shot "${SHOT_LATE:-3600}" "$OUT/play-3.png"
  # key frames without the HUD, at 4K: the crash, for the cover and the backgrounds
  shot "${SHOT_HIT:-395}" "$OUT/key-0.png" --size 3840x2160 BOWLING_NO_HUD=1
fi
[ "${1:-}" = --shots-only ] && exit 0
convert -size 2400x720 xc:none -font "$FONT" -pointsize 400 -gravity center \
  -fill "#120804" -stroke "#120804" -strokewidth 34 -annotate +10+14 BOWLING \
  -fill "#3a1d08" -stroke "#3a1d08" -strokewidth 44 -annotate +0+0 BOWLING \
  -fill "#d8913c" -stroke "#d8913c" -strokewidth 18 -annotate +0+0 BOWLING \
  -fill "#fff4e2" -stroke "#fff4e2" -strokewidth 4 -annotate +0+0 BOWLING \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 0 1 2 3; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$((i + 1)).jpg"; done
# the cover: a tall crop of the ball meeting the rack (the camera has closed in on it), the name across the top
convert "$OUT/key-0.png" -crop "${COVER_CROP:-1440x2160+1900+0}" +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -20x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -30x-5 -fill "rgba(0,0,0,0.55)" -draw "rectangle 0,360 1920,720" \
  \( "$ART/logo.png" -resize 1400x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: the rack, close
convert "$OUT/key-0.png" -crop "${ICON_CROP:-1120x1120+2020+640}" +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-2.png" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/bowling.jpg"
ls -la "$ART"
