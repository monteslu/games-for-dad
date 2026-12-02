#!/usr/bin/env bash
# spades' launcher art (art/) and README screenshot: the shared trick-table art script with spades' frames and labels.
#   games/spades/tools/make-art.sh [--compose-only|--shots-only]
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
exec "$HERE/../../common/tricktable/tools/make-art.sh" spades "430 1500 2400 3300" 2000 \
  "The bid: your pick on the panel, the other three bids already on the table|Between books: the hands face down before each chair, your partner's turn ringed in gold|Books squared by each seat, the one just taken sliding onto its pile|East takes the book: the winning card rings blue in the middle of the baize" "${1:-}"
