#!/usr/bin/env bash
# The launcher art (art/) and the README's screenshot from the game's own frames: the self-playing cart through romdev
# (scripts/romdev-shot.mjs, under the GPU lock), play frames with the HUD and 4K key frames without it, cropped and
# composited with ImageMagick. The logo is the name set in Cinzel (the Jewels font, used here only to draw the logo).
#   games/eightball/tools/make-art.sh [--shots-only | --compose-only]   (--frames: the frames alone, already inside the lock)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art/eightball"; ART="$ROOT/games/eightball/art"; FONT="$ROOT/games/jewels/assets/fonts/Cinzel.ttf"
CART="$ROOT/build/cart-wgpu/carts/eightball_auto.wasc"
SHOT() { node "$ROOT/scripts/romdev-shot.mjs" "$@"; }
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
if [ "${1:-}" = --frames ]; then # run inside the GPU lock by the call below
  SHOT "$CART" 420 "$OUT/play-0.png"
  SHOT "$CART" 1500 "$OUT/play-1.png"
  SHOT "$CART" 2700 "$OUT/play-2.png" --gl
  SHOT "$CART" 3900 "$OUT/play-3.png"
  SHOT "$CART" 60 "$OUT/key-0.png" --size 3840x2160 EB_NO_HUD=1
  exit 0
fi
if [ "${1:-}" != --compose-only ]; then
  # every frame in one hold of the shared GPU lock: one queue wait, not one a frame
  node "$ROOT/deps/cartwheel-engine/tools/with-gpu-suite.mjs" eightball-art "$0" --frames
fi
[ "${1:-}" = --shots-only ] && exit 0
convert -size 2600x720 xc:none -font "$FONT" -pointsize 380 -gravity center \
  -fill "#0c0a06" -stroke "#0c0a06" -strokewidth 30 -annotate +10+14 "EIGHT BALL" \
  -fill "#1f2a14" -stroke "#1f2a14" -strokewidth 44 -annotate +0+0 "EIGHT BALL" \
  -fill "#b38a3a" -stroke "#b38a3a" -strokewidth 18 -annotate +0+0 "EIGHT BALL" \
  -fill "#f6ead0" -stroke "#f6ead0" -strokewidth 5 -annotate +0+0 "EIGHT BALL" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 0 1 2 3; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$((i + 1)).jpg"; done
# the cover: the racked balls and the cloth round them, the name across the top
convert "$OUT/key-0.png" -crop 1440x2160+560+0 +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -20x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -30x-5 -fill "rgba(0,0,0,0.6)" -draw "rectangle 0,380 1920,700" \
  \( "$ART/logo.png" -resize 1500x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: the apex of the rack, close
convert "$OUT/key-0.png" -crop 760x760+880+760 +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-0.png" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/eightball.jpg"
ls -la "$ART"
