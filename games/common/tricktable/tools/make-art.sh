#!/usr/bin/env bash
# The launcher art (games/<game>/art/) and the README screenshot of a trick game, from the cart's own frames through
# romdev (scripts/romdev-shot.mjs): play frames with the HUD for the screenshots, key frames without it (BK_NO_HUD=1)
# at 3840x2160 for the cover, the background and the title; then cropped and composed with ImageMagick. The logo is
# the name in the game's own Atkinson Hyperlegible Bold, pale gold in a dark edge.
#   games/common/tricktable/tools/make-art.sh <game> "<frames for 4 shots>" <key frame> "<labels...>" [--compose-only|--shots-only]
# (--shots-only takes the frames and stops: for a host without ImageMagick; --compose-only then composes them)
# Each game's tools/make-art.sh calls it with its own frames and labels.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
GAME="$1"; read -r -a SHOTS <<<"$2"; KEY="$3"; LABELS="$4"; MODE="${5:-}"
CART="$ROOT/build/cart-wgpu/carts/${GAME}_auto.wasc"
OUT="$ROOT/out/art/$GAME"; ART="$ROOT/games/$GAME/art"; FONT="$ROOT/games/common/tricktable/assets/fonts/AtkinsonBold.ttf"
NAME="$(echo "$GAME" | tr '[:lower:]' '[:upper:]')"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
[ -f "$CART" ] || { echo "no $CART: scripts/build.sh ${GAME}_auto" >&2; exit 1; }
if [ "$MODE" != --compose-only ]; then
  for i in "${!SHOTS[@]}"; do node "$ROOT/scripts/romdev-shot.mjs" "$CART" "${SHOTS[$i]}" "$OUT/play-$i.png"; done
  node "$ROOT/scripts/romdev-shot.mjs" "$CART" "$KEY" "$OUT/key.png" --size 3840x2160 BK_NO_HUD=1
fi
[ "$MODE" = --shots-only ] && exit 0
convert -size 2400x720 xc:none -font "$FONT" -pointsize 360 -gravity center \
  -fill "#0c0803" -stroke "#0c0803" -strokewidth 30 -annotate +10+14 "$NAME" \
  -fill "#22180a" -stroke "#22180a" -strokewidth 44 -annotate +0+0 "$NAME" \
  -fill "#b8862c" -stroke "#b8862c" -strokewidth 18 -annotate +0+0 "$NAME" \
  -fill "#f7e6b0" -stroke "#f7e6b0" -strokewidth 4 -annotate +0+0 "$NAME" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in "${!SHOTS[@]}"; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$((i + 1)).jpg"; done
# the cover: the table and its cards, tall (box art), the name across the top
convert "$OUT/key.png" -crop 1440x2160+1200+0 +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key.png" -resize 1920x1080! -brightness-contrast -20x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key.png" -resize 1920x1080! -brightness-contrast -30x-5 -fill "rgba(0,0,0,0.6)" -draw "rectangle 0,380 1920,700" \
  \( "$ART/logo.png" -resize 1300x \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: the trick in the middle of the baize, close
convert "$OUT/key.png" -crop 900x900+1470+400 +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-3.png" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/$GAME.jpg"
# art.json: the labels, one per shot, separated by |
IFS='|' read -r -a L <<<"$LABELS"
{
  echo '{'
  echo '  "icon": "icon.png",'
  echo '  "cover": "cover.jpg",'
  echo '  "background": "background.jpg",'
  echo '  "logo": "logo.png",'
  echo '  "title": "title.jpg",'
  echo '  "screenshots": ['
  for i in "${!SHOTS[@]}"; do
    sep=,; [ "$i" -eq $((${#SHOTS[@]} - 1)) ] && sep=
    echo "    { \"path\": \"shot-$((i + 1)).jpg\", \"label\": \"${L[$i]}\" }$sep"
  done
  echo '  ]'
  echo '}'
} > "$ART/art.json"
ls -la "$ART"
