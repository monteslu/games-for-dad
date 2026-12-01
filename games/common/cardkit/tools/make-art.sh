#!/usr/bin/env bash
# The launcher art (games/<game>/art/) and the README's screenshot of a poker game, from the game's own frames: its
# self-playing cart through romdev (scripts/romdev-shot.mjs, one host, one frame each), play frames with the HUD and
# key frames without it at 3840 x 2160, then cropped and composited with ImageMagick. The logo is the name set in the
# games' Atkinson Hyperlegible Bold, in gold. Each game's tools/make-art.sh calls this with its frames.
#
#   games/common/cardkit/tools/make-art.sh <game> <NO_HUD switch> <shot frames: 4, comma separated> <key frame> <logo text>
#       [--shots-only | --compose-only]
# ART_CX (a fraction of the key frame's width, default 0.5) centres the cover and the icon on the cards across;
# ART_CY (default 0.54) the icon down.
set -euo pipefail
GAME="$1"; NOHUD="$2"; SHOTS="$3"; KEY="$4"; NAME="$5"; MODE="${6:-}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
OUT="$ROOT/out/art/$GAME"; ART="$ROOT/games/$GAME/art"; FONT="$ROOT/games/common/cardkit/assets/fonts/AtkinsonHyperlegible-Bold.ttf"
CART="$ROOT/build/cart-wgpu/carts/${GAME}_auto.wasc"
mkdir -p "$OUT" "$ART" "$ROOT/docs/screenshots"
IFS=, read -r -a FR <<< "$SHOTS"
if [ "$MODE" != --compose-only ]; then
  [ -f "$CART" ] || { echo "no $CART: scripts/build.sh ${GAME}_auto" >&2; exit 1; }
  for i in "${!FR[@]}"; do node "$ROOT/scripts/romdev-shot.mjs" "$CART" "${FR[$i]}" "$OUT/play-$i.png"; done
  node "$ROOT/scripts/romdev-shot.mjs" "$CART" "$KEY" "$OUT/key.png" --size 3840x2160 "$NOHUD=1"
fi
[ "$MODE" = --shots-only ] && exit 0
# the logo: the name thickened, pale gold inside a gold rim and a wide dark edge with a drop shadow, on transparency
convert -size 3000x640 xc:none -font "$FONT" -pointsize 300 -gravity center \
  -fill "#0c0702" -stroke "#0c0702" -strokewidth 30 -annotate +10+14 "$NAME" \
  -fill "#2a1a06" -stroke "#2a1a06" -strokewidth 40 -annotate +0+0 "$NAME" \
  -fill "#b8892a" -stroke "#b8892a" -strokewidth 16 -annotate +0+0 "$NAME" \
  -fill "#f8e6a8" -stroke "#f8e6a8" -strokewidth 4 -annotate +0+0 "$NAME" \
  -trim +repage -bordercolor none -border 24 "$ART/logo.png"
for i in "${!FR[@]}"; do convert "$OUT/play-$i.png" -resize 1920x1080! -quality 90 "$ART/shot-$((i + 1)).jpg"; done
read -r KW KH < <(identify -format '%w %h\n' "$OUT/key.png")
FX="${ART_CX:-0.5}"; FY="${ART_CY:-0.54}"
CW=$((KH * 2 / 3)); CX=$(awk -v w="$KW" -v c="$CW" -v f="$FX" 'BEGIN { x = int(w * f - c / 2); if (x < 0) x = 0; if (x > w - c) x = w - c; print x }')
convert "$OUT/key.png" -crop "${CW}x${KH}+${CX}+0" +repage -resize 1200x1800! -quality 92 "$ART/cover.jpg"
"$ROOT/scripts/cover-name.sh" "$ART/cover.jpg" "$ART/logo.png"
convert "$OUT/key.png" -resize 1920x1080! -brightness-contrast -20x-5 -quality 90 "$ART/background.jpg"
convert "$OUT/key.png" -resize 1920x1080! -brightness-contrast -30x-5 -fill "rgba(0,0,0,0.55)" -draw "rectangle 0,380 1920,700" \
  \( "$ART/logo.png" -resize 1500x260 \) -gravity center -composite -quality 92 "$ART/title.jpg"
# the icon: a square of the key frame round (ART_CX, ART_CY), on the cards under the lamp
S=$((KH * 3 / 5))
read -r IX IY < <(awk -v w="$KW" -v h="$KH" -v s="$S" -v fx="$FX" -v fy="$FY" 'BEGIN { x = int(w * fx - s / 2); y = int(h * fy - s / 2);
  if (x < 0) x = 0; if (x > w - s) x = w - s; if (y < 0) y = 0; if (y > h - s) y = h - s; print x, y }')
convert "$OUT/key.png" -crop "${S}x${S}+${IX}+${IY}" +repage -resize 512x512! "$ART/icon.png"
convert "$OUT/play-1.png" -resize 1600x900 -quality 88 "$ROOT/docs/screenshots/$GAME.jpg"
ls -la "$ART"
