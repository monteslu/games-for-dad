#!/usr/bin/env bash
# Launch smoke for the APKs on a running Android device or emulator (adb): each APK is installed, launched from its
# launcher intent, and must still be running WAIT seconds later with the engine's render backend in the log.
# CONTROL that must fail: launching a package that is not installed (org.cartwheel.<game>.control) must not be
# reported running, or the check could not tell a dead game from a live one.
#
#   scripts/apk-smoke.sh <dir with <game>-*.apk> [wait seconds, default 25]
set -euo pipefail
DIR="${1:?usage: scripts/apk-smoke.sh <apk dir> [wait seconds]}"
WAIT="${2:-25}"
shopt -s nullglob
apks=("$DIR"/*.apk)
[ ${#apks[@]} -gt 0 ] || { echo "no APKs in $DIR" >&2; exit 1; }
adb get-state >/dev/null || { echo "no Android device or emulator (adb get-state)" >&2; exit 1; }
running() { adb shell pidof "$1" 2>/dev/null | tr -d '\r' || true; }
failed=0
for f in "${apks[@]}"; do
  game="$(basename "$f" | cut -d- -f1)"; id="org.cartwheel.$game"
  adb install -r "$f" >/dev/null
  adb logcat -c
  adb shell monkey -p "$id" -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1 || true
  sleep "$WAIT"
  pid="$(running "$id")"
  backend="$(adb logcat -d -s 'cartwheel:*' 'SDL:*' | grep -E 'WebGPU|GL:' | head -3 || true)"
  if [ -z "$pid" ]; then
    echo "FAIL $game: not running after $WAIT s"
    echo "  -- crash buffer"; adb logcat -d -b crash | tail -60
    echo "  -- the game's process, ActivityManager and the engine"
    adb logcat -d | grep -E "$id|ActivityManager|lowmemorykiller|cartwheel|SDL|DEBUG|libc|F/" | tail -80
    failed=1
  elif [ -z "$backend" ]; then
    echo "FAIL $game: running (pid $pid) but logged no render backend"; adb logcat -d | tail -40; failed=1
  else
    echo "ok   $game: running (pid $pid) after $WAIT s"; echo "$backend" | sed 's/^/       /'
  fi
  adb shell am force-stop "$id" || true
  # the control: a package that is not installed is never reported running
  ctl="$id.control"
  adb shell monkey -p "$ctl" -c android.intent.category.LAUNCHER 1 >/dev/null 2>&1 || true
  sleep 3
  if [ -n "$(running "$ctl")" ]; then echo "FAIL control: $ctl reported running"; failed=1; else echo "ok   control: $ctl is caught as not running"; fi
done
exit $failed
