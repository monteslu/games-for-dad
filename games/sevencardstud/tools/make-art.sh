#!/usr/bin/env bash
# sevencardstud's launcher art and README screenshot: frames of sevencardstud_auto through romdev, composed by the poker games' shared
# art script (games/common/cardkit/tools/make-art.sh): four play frames with the HUD, a key frame without it.
# The cover and the icon centre on the cards, which sit left of the frame's middle (ART_CX, ART_CY).
#   games/sevencardstud/tools/make-art.sh [--shots-only | --compose-only]
set -euo pipefail
ART_CX=0.32 ART_CY=0.7 exec "$(cd "$(dirname "${BASH_SOURCE[0]}")/../../common/cardkit/tools" && pwd)/make-art.sh" sevencardstud ST_NO_HUD 700,1100,1500,2000 1100 "SEVEN CARD STUD" "${1:-}"
