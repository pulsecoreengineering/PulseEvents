#!/bin/bash
# Runs each example on the host with simulated keys and pins, and checks that
# it prints what its header comment says it does.  usage: bash test/examples.sh
cd "$(dirname "$0")" || exit 1
failed=0
run() {   # name, run_ms, steps, expected output lines...
  local name=$1 ms=$2 steps=$3; shift 3
  if ! g++ -std=gnu++11 -Wall -Wextra -Werror $CONFIG -I mock -I ../src -DEXAMPLE="\"../examples/$name/$name.ino\"" \
       -DRUN_MS=$ms "-DSTEPS=$steps" example_runner.cpp ../src/SignalSlot.cpp -o example_$name 2>build.log; then
    failed=1; echo "FAIL  $name does not build:"; sed 's/^/      /' build.log | head -5; return
  fi
  local out; out=$(./example_$name); local ok=1
  for want in "$@"; do
    grep -qF -- "$want" <<<"$out" || { ok=0; echo "      missing: $want"; }
  done
  if [ $ok = 1 ]; then printf 'ok    %s\n' "$name"; else failed=1; echo "FAIL  $name"; sed 's/^/      | /' <<<"$out" | head -20; fi
  rm -f example_$name build.log
}
# steps: {time ms, key typed, pin, level}; a key of 0 sets the pin instead
run FirstSketch 100   "{10,'t',0,0},{20,'t',0,0}" "LED on" "LED off"
run Blink       12000 "{0,0,0,0}" "Running for 2 s" "Running for 10 s" "Stopped blinking."
run Buttons     3000  "{100,0,2,0},{200,0,2,1},{800,0,2,0},{1800,0,2,1},{2200,0,2,0},{2260,0,2,1},{2320,0,2,0},{2380,0,2,1}" \
                      "click" "long press" "double click"
run Rules       5000  "{10,'r',0,0},{20,'r',0,0},{2100,'r',0,0},{2200,'e',0,0},{2300,'r',0,0},{2400,'s',0,0},{2500,'s',0,0},{2600,'s',0,0},{4000,'?',0,0}" \
                      "Report at 10 ms" "Report at 2100 ms" "Reports off" "Saved (1 so far)" "Blocked reports: 2" "merged saves: 2"
run Dependencies 20000 "{10,'r',0,0},{100,'h',0,0},{200,'r',0,0},{300,'x',0,0},{400,'r',0,0},{500,'h',0,0},{11000,'r',0,0}" \
                      "Not homed (or too long ago): run ignored." "Homed." "Running." "Stopped."
run Watchdog    12000 "{100,'o',0,0},{500,'l',0,0},{1000,'o',0,0},{4000,'k',0,0},{9000,'s',0,0}" \
                      "Limit switch: the valve is open." "FAULT: no limit switch report within 2 s" "Sensor off." "FAULT: no sensor data for 3 s" "Sensor on."
run Chains      6000  "{100,'g',0,0}" "Sequence started." "  valve open" "  pump on (2 s later)" "  mixer on (3 s later)"
run Recording   6000  "{100,'r',0,0},{200,'a',0,0},{700,'b',0,0},{800,'s',0,0},{1000,'f',0,0}" \
                      "Recorded 2 events." "Playing back at double speed..." "1050 ms: A" "1300 ms: B"
run LowPower    21000 "{0,0,0,0}" "Slept "
run Diagnostics 3000  "{100,'f',0,0},{200,'b',0,0},{300,'p',0,0}" \
                      "Problem 1 (queue full, event dropped)" "Problem 4 (no such signal)" "data: 1 slot(s)" "Peak queue use:"
# With the Uno's settings, the two examples for features that are off there say so
CONFIG=-DSS_PRESET_TINY run Chains    100 "{0,0,0,0}" "Chains are turned off on this board"
CONFIG=-DSS_PRESET_TINY run Recording 100 "{0,0,0,0}" "Recording is turned off on this board"
exit $failed
