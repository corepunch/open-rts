#!/bin/bash
# Invoked inside the emulator runner, once per game APK.
set -euo pipefail
package=${1:?usage: android-smoke.sh PACKAGE [REPETITIONS]}
[[ $package =~ ^[a-zA-Z0-9_.]+$ ]] || exit 2
repetitions=${2:-1}
[[ $repetitions =~ ^[1-9][0-9]*$ ]] || { echo "invalid repetitions: $repetitions" >&2; exit 2; }
log=android-smoke.log
: > "$log"
cycle_log=$(mktemp)
cleanup() {
  if (( $? != 0 )); then
    cat "$cycle_log" >> "$log"
    adb logcat -d >> "$log" 2>/dev/null || true
    adb shell cmd overlay list --user 0 >> "$log" 2>/dev/null || true
    adb shell dumpsys activity activities >> "$log" 2>/dev/null || true
  fi
  rm -f "$cycle_log"
}
trap cleanup EXIT

snapshot() { adb logcat -d --pid="$ready_pid" -s SDL SDL/APP; }
has_marker() { snapshot | grep -F "OPEN_RTS_SMOKE_$1" >/dev/null; }
check_fatal() {
  if adb logcat -d -s AndroidRuntime ActivityManager libc DEBUG |
    grep -E 'FATAL EXCEPTION|Fatal signal|ANR in'; then
    echo "Android crash or ANR detected" >&2
    return 1
  fi
}
game_pid() { adb shell pidof "$package:game" '||' true | tr -d '\r'; }
marker_count() { snapshot | grep -F -c "OPEN_RTS_SMOKE_$1" || true; }
game_focused() {
  adb shell dumpsys window displays 2>/dev/null |
    grep -F mCurrentFocus | grep -F "$package/" | grep -F '.GameActivity' >/dev/null
}
game_stopped() {
  adb shell dumpsys activity -a activities "$package" 2>/dev/null |
    awk -v app="$package/" '
      /^[[:space:]]*\*?[[:space:]]*Hist[[:space:]]+#[0-9]+:/ { target = index($0, app) && index($0, ".GameActivity") }
      target && /mState=STOPPED|state=STOPPED|state STOPPED/ { found = 1 }
      END { exit !found }'
}
wait_boot() {
  # On the API 35 image SystemUI applies its initial palette after unlock.
  # Starting SDL before that asset change can recreate it on first resume.
  for ((attempt=1; attempt<=120; attempt++)); do
    if [[ $(adb shell getprop sys.boot_completed | tr -d '\r') == 1 ]] &&
       adb shell am get-started-user-state 0 | grep -F RUNNING_UNLOCKED >/dev/null &&
       adb shell cmd overlay list --user 0 | grep -F '[x] com.android.systemui:dynamic' >/dev/null; then
      return 0
    fi
    sleep 0.25
  done
  echo "timed out waiting for boot, user unlock and the initial SystemUI palette" >&2
  return 1
}
wait_ready() {
  local stable=0 current_pid
  ready_pid=
  for ((attempt=1; attempt<=120; attempt++)); do
    check_fatal
    current_pid=$(game_pid)
    if [[ -n $ready_pid && $current_pid != "$ready_pid" ]]; then
      echo "game process $ready_pid exited or changed during startup" >&2
      return 1
    fi
    ready_pid=$current_pid
    if [[ -n $ready_pid ]] && has_marker READY && game_focused; then
      ((stable+=1))
      ((stable >= 2)) && return 0
    else
      stable=0
    fi
    sleep 0.25
  done
  echo "timed out waiting for READY and game window focus" >&2
  return 1
}
wait_marker() {
  local name=$1 pid=$2 current_pid
  for ((attempt=1; attempt<=120; attempt++)); do
    check_fatal
    current_pid=$(game_pid)
    # OK can be the last log entry before Android destroys the process.
    if [[ $current_pid != "$pid" && ( $name != OK || -n $current_pid ) ]]; then
      echo "game process $pid exited or changed before $name" >&2
      return 1
    fi
    if has_marker "$name"; then return 0; fi
    sleep 0.25
  done
  echo "timed out waiting for $name" >&2
  return 1
}
wait_background() {
  local pid=$1 baseline=$2
  for ((attempt=1; attempt<=120; attempt++)); do
    check_fatal || return 1
    [[ $(game_pid) == "$pid" ]] || { echo "game process $pid exited before background confirmation" >&2; return 1; }
    if (( $(marker_count BACKGROUND) > baseline )) && ! game_focused && game_stopped; then return 0; fi
    sleep 0.25
  done
  echo "timed out waiting for background marker and loss of game focus" >&2
  return 1
}
wait_foreground() {
  local pid=$1 baseline=$2
  for ((attempt=1; attempt<=120; attempt++)); do
    check_fatal || return 1
    [[ $(game_pid) == "$pid" ]] || { echo "game process $pid exited before foreground confirmation" >&2; return 1; }
    if (( $(marker_count FOREGROUND) > baseline )) && game_focused; then return 0; fi
    sleep 0.25
  done
  echo "timed out waiting for a new foreground marker and game focus" >&2
  return 1
}
wait_process_exit() {
  local pid=$1 current_pid
  for ((attempt=1; attempt<=120; attempt++)); do
    check_fatal || return 1
    current_pid=$(game_pid)
    [[ -z $current_pid ]] && return 0
    [[ $current_pid == "$pid" ]] || { echo "unexpected replacement game process: $current_pid" >&2; return 1; }
    sleep 0.25
  done
  echo "game process $pid did not exit" >&2
  return 1
}
append_ok() { snapshot | grep -F 'OPEN_RTS_SMOKE_OK' | tail -n 1; }
ordered() {
  local file=$1 name index=0 line
  shift
  local -a expected=("$@")
  while IFS= read -r line; do
    if [[ $line == *"OPEN_RTS_SMOKE_${expected[index]}"* ]]; then
      ((index+=1))
      (( index == ${#expected[@]} )) && return 0
    fi
  done < "$file"
  name=${expected[index]:-none}
  echo "missing or out-of-order marker: $name" >&2
  return 1
}

wait_boot
for ((cycle=1; cycle<=repetitions; cycle++)); do
  echo "Android smoke cycle $cycle/$repetitions: lifecycle probe"
  : > "$cycle_log"
  adb logcat -c
  adb shell am start -W -n "$package/org.openrts.SmokeActivity"
  wait_ready
  first_pid=$ready_pid
  echo "Lifecycle process $first_pid"
  adb shell input tap 150 150
  wait_marker TOUCH "$first_pid"
  background_before=$(marker_count BACKGROUND)
  adb shell input keyevent KEYCODE_HOME
  wait_background "$first_pid" "$background_before"
  foreground_before=$(marker_count FOREGROUND)
  adb shell am start -W -n "$package/org.openrts.SmokeActivity"
  wait_foreground "$first_pid" "$foreground_before"
  snapshot >> "$cycle_log"
  ordered "$cycle_log" READY TOUCH BACKGROUND FOREGROUND
  adb shell input keyevent KEYCODE_ENTER
  wait_marker OK "$first_pid"
  append_ok >> "$cycle_log"
  ordered "$cycle_log" READY TOUCH BACKGROUND FOREGROUND OK
  wait_process_exit "$first_pid"

  echo "Android smoke cycle $cycle/$repetitions: fresh process probe"
  adb logcat -c
  adb shell am start -W -n "$package/org.openrts.SmokeActivity"
  wait_ready
  second_pid=$ready_pid
  [[ -n $second_pid && $second_pid != "$first_pid" ]] || {
    echo "fresh probe reused game process $first_pid" >&2; exit 1;
  }
  echo "Fresh process $second_pid"
  snapshot >> "$cycle_log"
  adb shell input keyevent KEYCODE_ENTER
  wait_marker OK "$second_pid"
  append_ok >> "$cycle_log"
  ordered "$cycle_log" READY TOUCH BACKGROUND FOREGROUND OK READY OK
  wait_process_exit "$second_pid"
  check_fatal
  cat "$cycle_log" >> "$log"
  echo "Android smoke cycle $cycle/$repetitions passed"
done
