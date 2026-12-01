#!/usr/bin/env bash
# spades' launcher art (art/) and README screenshot: the shared trick-table art script with spades' frames and labels.
#   games/spades/tools/make-art.sh [--compose-only]
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
exec "$HERE/../../common/tricktable/tools/make-art.sh" spades "1500 2400 3300 4500" 2700 \
  "The bid: your pick on the panel, the other three bids already on the table|A book in play: the cards in the middle of the baize, each toward the seat that played it|The winner of the book rings blue before it slides to the taker's pile|Later in the hand: books squared and crossed by each seat, fewer cards in every hand" "${1:-}"
