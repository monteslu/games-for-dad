#!/usr/bin/env bash
# pinochle's launcher art (art/) and README screenshot: the shared trick-table art script with pinochle's frames and labels.
#   games/pinochle/tools/make-art.sh [--compose-only|--shots-only]
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
exec "$HERE/../../common/tricktable/tools/make-art.sh" pinochle "360 1500 2300 3100" 1800 \
  "The auction: each bid announced in turn, you bid last with every other bid on the table|Play under trump: trump and the bid under the score, the trick number and the points taken on the right|Your turn: the cards you may not play are dimmed, the gold cursor on the one you will play|Later in the hand: taken tricks squared by each seat, your next card lifted on the cursor" "${1:-}"
