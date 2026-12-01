#!/usr/bin/env bash
# One Android APK per game: each game's android-arm64 build (scripts/build.sh) packaged by the engine's cwexport
# with the game's project.cwproj (its android-arm64 preset, app id org.cartwheel.<game>) into out/apk/.
#
#   scripts/apk.sh                 every game a release ships (scripts/games.sh release)
#   scripts/apk.sh jewels          these games
#
# Needs the android-arm64 SDK and toolchain (CW_SDK_TARGETS=android-arm64 CW_TOOLCHAINS=1 scripts/fetch-deps.sh),
# the Android NDK 27.2 (ANDROID_NDK_HOME; default $ANDROID_HOME/ndk/27.2.12479018), the Android SDK (ANDROID_HOME:
# platform 36, build-tools 36) and a JDK 17. The APKs are debug-signed (cwexport signs a release build only with a
# keystore in the project).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
: "${ANDROID_HOME:=${ANDROID_SDK_ROOT:-$HOME/Android/Sdk}}"
: "${ANDROID_NDK_HOME:=$ANDROID_HOME/ndk/27.2.12479018}"
export ANDROID_HOME ANDROID_NDK_HOME
[ -d "$ANDROID_NDK_HOME" ] || { echo "no Android NDK at $ANDROID_NDK_HOME (set ANDROID_NDK_HOME)" >&2; exit 1; }
case "$(uname -s)-$(uname -m)" in
  Linux-x86_64) HOST=linux-x64 ;;
  Linux-aarch64) HOST=linux-arm64 ;;
  Darwin-arm64) HOST=macos-arm64 ;;
  *) echo "no host SDK for $(uname -s) $(uname -m)" >&2; exit 1 ;;
esac
CWEXPORT="$ROOT/deps/cartwheel-sdk/$HOST/tools/cwexport.mjs"
[ -f "$CWEXPORT" ] || { echo "no $CWEXPORT: run scripts/fetch-deps.sh" >&2; exit 1; }
if [ $# -gt 0 ]; then games="$*"; else games="$("$ROOT/scripts/games.sh" release | tr '\n' ' ')"; fi
for g in $games; do
  [ -f "$ROOT/games/$g/project.cwproj" ] || { echo "$g: no games/$g/project.cwproj (its android-arm64 preset)" >&2; exit 1; }
  grep -qE '^export\.android-arm64\.platform' "$ROOT/games/$g/project.cwproj" ||
    { echo "$g: games/$g/project.cwproj has no export.android-arm64 preset" >&2; exit 1; }
done
# shellcheck disable=SC2086 # the game list splits into words on purpose
TARGETS=android-arm64 "$ROOT/scripts/build.sh" $games
OUT="$ROOT/out/apk"
rm -rf "$OUT" && mkdir -p "$OUT"
for g in $games; do
  rm -rf "$ROOT/out/export/$g"
  r="$(node "$CWEXPORT" --project "$ROOT/games/$g" --preset android-arm64 --build "$ROOT/build/android-arm64" \
    --out "$ROOT/out/export/$g" | tee /dev/stderr | grep '^@result')" || { echo "$g: cwexport failed" >&2; exit 1; }
  case "$r" in *'"ok":true'*) ;; *) echo "$g: cwexport did not succeed: $r" >&2; exit 1 ;; esac
  apk="$(find "$ROOT/out/export/$g" -maxdepth 2 -name "$g-*.apk" | head -1)"
  [ -n "$apk" ] || { echo "$g: cwexport wrote no $g-*.apk" >&2; exit 1; }
  cp "$apk" "$OUT/"
  rm -rf "$ROOT/out/export/$g" # the Gradle project: hundreds of MB per game
done
ls -l "$OUT"
