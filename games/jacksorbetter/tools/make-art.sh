#!/usr/bin/env bash
# jacksorbetter's launcher art and README screenshot: frames of jacksorbetter_auto through romdev, composed by the poker games' shared
# art script (games/common/cardkit/tools/make-art.sh): four play frames with the HUD, a key frame without it.
#   games/jacksorbetter/tools/make-art.sh [--shots-only | --compose-only]
set -euo pipefail
exec "$(cd "$(dirname "${BASH_SOURCE[0]}")/../../common/cardkit/tools" && pwd)/make-art.sh" jacksorbetter JB_NO_HUD 400,560,1150,1700 560 "JACKS OR BETTER" "${1:-}"
