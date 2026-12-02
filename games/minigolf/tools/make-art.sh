#!/usr/bin/env bash
# Minigolf's launcher art (art/) and the README's screenshot, from the shipped cart's own frames through romdev
# (scripts/romdev-shot.mjs: the self-playing cart, started on a chosen hole with MINIGOLF_HOLE, the HUD off with
# MINIGOLF_NO_HUD for the key art), composed with ImageMagick. The logo is the name in the game's Atkinson Hyperlegible.
#   games/minigolf/tools/make-art.sh [--shots-only | --compose-only]
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$ROOT/out/art-minigolf"; ART="$ROOT/games/minigolf/art"; FONT="$ROOT/games/minigolf/assets/fonts/AtkinsonBold.ttf"
CART="$ROOT/build/cart-wgpu/carts/minigolf_auto.wasc"
SHOT="node $ROOT/scripts/romdev-shot.mjs"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
if [ "${1:-}" != --compose-only ]; then
  [ -f "$CART" ] || { echo "no $CART: run scripts/build.sh" >&2; exit 1; }
  $SHOT "$CART" 150 "$OUT/play-0.png" MINIGOLF_HOLE=13      # the spinning gate, the putter drawn back
  $SHOT "$CART" 150 "$OUT/play-1.png" MINIGOLF_HOLE=14      # ponds with stone copings, the bunker
  $SHOT "$CART" 150 "$OUT/play-2.png" MINIGOLF_HOLE=22      # the garden maze of raised beds
  $SHOT "$CART" 150 "$OUT/play-3.png" MINIGOLF_HOLE=20      # sand and the push zones
  # the cover: low and close at hole 14's cup, the ball at rest beside it (MINIGOLF_BALL), the flag, the lily pond and
  # the planter of flowers behind, the hedge on the horizon
  $SHOT "$CART" 60 "$OUT/key-0.png" --size 3840x2160 MINIGOLF_HOLE=14 MINIGOLF_NO_HUD=1 MINIGOLF_BALL=1355,610 MINIGOLF_LOWCAM=1660,1000,260,1300,470,150
  # the icon: hole 1's cup and flag from low across the carpet
  $SHOT "$CART" 40 "$OUT/icon-0.png" --size 2160x2160 MINIGOLF_NO_HUD=1 MINIGOLF_LOWCAM=1250,860,150,1548,690,85
fi
[ "${1:-}" = --shots-only ] && exit 0
# the logo: the name, white inside a deep green rim and a dark edge with a drop shadow, on transparency (it must read
# over any frame at a launcher's grid size; the art check wants it 1280 wide or more)
convert -size 2600x720 xc:none -font "$FONT" -pointsize 400 -gravity center \
  -fill "#06140a" -stroke "#06140a" -strokewidth 34 -annotate +10+16 MINIGOLF \
  -fill "#0c2a14" -stroke "#0c2a14" -strokewidth 44 -annotate +0+0 MINIGOLF \
  -fill "#2f8a3e" -stroke "#2f8a3e" -strokewidth 18 -annotate +0+0 MINIGOLF \
  -fill "#fbf7e8" -stroke "#fbf7e8" -strokewidth 4 -annotate +0+0 MINIGOLF \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in 0 1 2 3; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$((i + 1)).jpg"; done
# a touch warmer than the frame (late afternoon), cut to the cover's 2:3 round the cup and flag
convert "$OUT/key-0.png" -gravity center -crop 1440x2160+0+0 +repage -resize 1200x1800! \
  -channel R -evaluate multiply 1.05 -channel B -evaluate multiply 0.93 +channel -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -20x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key-0.png" -resize 1920x1080! -brightness-contrast -30x-5 -fill "rgba(0,0,0,0.55)" -draw "rectangle 0,380 1920,700" \
  \( "$ART/logo.png" -resize 1400x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: the cup and its flag, close
convert "$OUT/icon-0.png" -crop 1215x1215+500+0 +repage -resize 512x512! "$ART/icon.png" # the frame is 16:9: the square round the pin
convert "$OUT/play-0.png" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/minigolf.jpg"
cat > "$ART/art.json" <<'JSON'
{
  "icon": "icon.png",
  "cover": "cover.jpg",
  "background": "background.jpg",
  "logo": "logo.png",
  "title": "title.jpg",
  "screenshots": [
    { "path": "shot-1.jpg", "label": "Hole 13: the spinning timber gate between the sleepers, the putter drawn back behind the ball, planted beds in the corners" },
    { "path": "shot-2.jpg", "label": "Hole 14: ponds with stone copings, lily pads and a pebble bed under clear water" },
    { "path": "shot-3.jpg", "label": "Hole 22: a garden maze of raised stone beds planted with box and flowers" },
    { "path": "shot-4.jpg", "label": "Hole 20: bunkers of sand and chevron carpet that pushes the ball along" }
  ]
}
JSON
ls -la "$ART"
