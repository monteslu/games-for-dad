#!/usr/bin/env bash
# pinochle's launcher art (art/) and README screenshot: the shared trick-table art script with pinochle's frames and labels.
#   games/pinochle/tools/make-art.sh [--compose-only]
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
exec "$HERE/../../common/tricktable/tools/make-art.sh" pinochle "1500 2800 3600 4600" 3000 \
  "The auction: the high bid and who made it, your bid in tens below the floor is a pass|A trick in play: the cards you may not play dimmed in your hand, trump under the score|The trick's winner rings blue and its points go to the team's count|Later in the hand: taken tricks squared by each seat, the running count of points" "${1:-}"
