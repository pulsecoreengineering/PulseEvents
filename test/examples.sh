#!/bin/bash
# Runs each example on the host with simulated keys and pins, and checks that
# it prints what its header comment says it does.  usage: bash test/examples.sh
cd "$(dirname "$0")" || exit 1
failed=0
run() {   # name, run_ms, steps, expected output lines...
  local name=$1 ms=$2 steps=$3; shift 3
  if ! g++ -std=gnu++11 -Wall -Wextra -Werror $CONFIG -I mock -I ../src -DEXAMPLE="\"../examples/$name/$name.ino\"" \
       -DRUN_MS=$ms "-DSTEPS=$steps" example_runner.cpp ../src/PulseEvents.cpp -o example_$name 2>build.log; then
    failed=1; echo "FAIL  $name does not build:"; sed 's/^/      /' build.log | head -5; return
  fi
  local out; out=$(./example_$name); local ok=1
  for want in "$@"; do
    grep -qF -- "$want" <<<"$out" || { ok=0; echo "      missing: $want"; }
  done
  if [ $ok = 1 ]; then printf 'ok    %s\n' "$name"; else failed=1; echo "FAIL  $name"; sed 's/^/      | /' <<<"$out" | head -20; fi
  rm -f example_$name build.log
}
# steps: {time ms, key typed, pin, level}; a key of 0 sets the pin instead, 1 the analog pin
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
run Diagnostics 3000  "{100,'f',0,0},{200,'b',0,0},{300,'p',0,0},{400,'t',0,0},{1500,'t',0,0}" \
                      "Problem 1 (queue full, event dropped)" "Problem 4 (no such signal)" "data: 1 slot(s)" "Peak queue use:" \
                      "Trace on" "1000 ms  tick (0)" "trace (116)" "Trace off"
run Analog      3000  "{0,1,A0,300},{500,1,A0,900},{1500,1,A0,600},{2200,1,A0,100}" \
                      "Below 512: LED off (300)" "Knob: 300" "Above 768: LED on" "Below 512: LED off (4"
run Encoder     3000  "{100,'+',0,0},{200,'+',0,0},{300,'-',0,0},{400,0,2,0},{402,0,3,0},{404,0,2,1},{406,0,3,1},{500,'0',0,0},{600,0,5,0},{1300,0,5,1}" \
                      "Value: 50" "Value: 52" "Value: 51" "Value: 0" "Value: 1" "Value: 3"
run Sensor      6000  "{0,1,A0,0},{2500,1,A0,640},{3500,'?',0,0}" \
                      "Reading changed to 0" "Reading changed to 10" "Last reading 10, changed 500 ms ago"
run DHT22       5100  "{0,0,0,0}" "temperature: 23.40" "humidity: 45.00"
CONFIG=-DDHT_FAIL run DHT22 11000 "{0,0,0,0}" "DHT22: no answer this time" "DHT22: no reading for 10 s, check the wiring"
run SHT31       2100  "{0,0,0,0}" "temperature: 25.00" "humidity: 50.00"
run SignalCount 4100  "{2500,'r',0,0}" "Signals used: 3 of 32" "Blinks so far: 4" "Count reset." "Blinks so far: 3"
run Settings    100   "{50,'p',0,0}" "Settings file: none found, using the defaults" "Preset: LARGE" \
                      "PE_MAX_SIGNALS: 32" "PE_ENABLE_PERFORMANCE: on" "PE_ENABLE_WIDE_ARG: off" "bytes of RAM." \
                      "PE_ENABLE_URGENT: on" "PE_MAX_SEQUENCES: 8" "PE_COMMAND_LINE: 96" "PE_SEQ_MAX_WAIT: 4" \
                      "PE_MAX_PLC_TIMERS: 8" "PE_MAX_KEYPADS: 2"
run UrgentStop  4000  "{100,'g',0,0},{1300,0,2,0},{1400,0,2,1},{3000,'g',0,0},{3100,'r',0,0}" \
                      "Job started: 5 moves" "  move 3" "EMERGENCY STOP" "  move 4 skipped" "  move 5 skipped" \
                      "Stopped: type r first." "Stop cleared."
run Sequence    9000  "{100,'h',0,0},{600,'l',0,0},{1500,'l',0,0},{2000,'h',0,0},{7500,'h',0,0},{7600,'x',0,0}" \
                      "Homing: moving toward the switch" "Switch closed: backing off" "Coming back slowly" \
                      "Homed: position 0" "Homing failed: the switch did not close within 5 s" "Homing stopped."
run Sequence    4000  "{100,'h',0,0},{500,0,3,0},{3500,0,3,1}" "Switch closed: backing off" "Homing failed: the switch stays closed"
run Channels    2100  "{500,0,2,0},{510,0,2,1},{700,'p',0,0},{1500,'p',0,0}" \
                      "Pulse 1 at 500000 us" "Pulse 2 at 700000 us" "Pulses so far: 2, the last two 200 ms apart" \
                      "Pulse 3 at 1500000 us" "Pulses so far: 3, the last two 800 ms apart"
run Commands    1000  "{100,2,0,0,\"help\\n\"},{200,2,0,0,\"led on\\r\\n\"},{300,2,0,0,\"BLINK 200\\n\"},{400,2,0,0,\"blink x\\n\"},{500,2,0,0,\"move 10 -2.5\\n\"},{600,2,0,0,\"move 1\\n\"},{700,2,0,0,\"fly 3\\n\"},{800,2,0,0,\"blink 0\\n\"}" \
                      "help        this list" "blink       <ms>: blink the LED, 0 stops" "LED on" "Blinking every 200 ms" \
                      "Type blink and a time" "Moving by x 10.00, y -2.50" "Type move and two numbers" \
                      "Unknown command: fly 3" "Blinking stopped."
run TimerControl 17000 "{100,'+',0,0},{200,'+',0,0},{300,'-',0,0},{400,'b',0,0},{5400,'?',0,0},{16000,'?',0,0}" \
                      "Blinking every 500 ms" "Blinking every 250 ms" "beep" "Screen off in 5000 ms" "Screen off" \
                      "The screen is off." "Screen on"
run Expander    3000  "{100,0,100,0},{200,0,100,1},{600,0,101,0},{1600,0,101,1},{2000,0,4,0},{2100,0,4,1}" \
                      "P0: click" "P1: long press" "pin 4: click"
run DisplayLCD  1200  "{0,1,A0,153}" "LCD: [Temp 24.8 C     |Set 22 C  off   ]  lines drawn: 2"
# two encoder clicks 20 ms apart give one redraw of one line; + turns the heater on
run DisplayLCD  3500  "{0,1,A0,153},{1500,0,2,0},{1502,0,3,0},{1504,0,2,1},{1506,0,3,1},{1520,0,2,0},{1522,0,3,0},{1524,0,2,1},{1526,0,3,1},{2500,'+',0,0},{2600,1,A0,133}" \
                      "Temp 15.0 C" "Set 25 C  heat" "lines drawn: 5"
# the knob sends dozens of readings while it moves; the screen gets 6 frames
run DisplayOLED 3000  "{0,1,A0,0},{500,1,A0,300},{520,1,A0,600},{540,1,A0,900},{560,1,A0,1000}" "OLED: [998|redraws 6]  frames: 6"
run PlcTimers   26000 "{1000,'d',0,0},{3000,'d',0,0},{4000,'d',0,0},{15000,'d',0,0},{16000,'m',0,0},{20000,'m',0,0}" \
                      "3.0 s  door closed" "14.0 s  ALARM: the door has been open for 10 s" "15.0 s  alarm off" \
                      "16.0 s  fan on" "16.0 s  lube pump on" "18.0 s  lube pump off" "25.0 s  fan off"
run PlcTimers   3000  "{1000,0,4,0},{2000,0,4,1}" "1.0 s  door closed" "2.0 s  door open"
# keypad keys 1 2 3 4 # (row pin, column pin), then 9 # typed in the Serial Monitor
run Keypad      2000  "{100,3,9,5},{200,4,9,5},{300,3,9,4},{400,4,9,4},{500,3,9,3},{600,4,9,3},{700,3,8,5},{800,4,8,5},{900,3,6,3},{1000,4,6,3},{1200,2,0,0,\"9#\\n\"}" \
                      "Unlocked." "Wrong code."
# With the Uno's settings: the pools are big enough for the examples that use the
# most inputs and keys, and the two examples for features that are off there say so
CONFIG=-DPE_PRESET_TINY run Encoder     3000 "{100,'+',0,0},{400,0,2,0},{402,0,3,0},{404,0,2,1},{406,0,3,1},{600,0,5,0},{1300,0,5,1}" \
                      "Value: 51" "Value: 52" "Value: 53" "Value: 55"
CONFIG=-DPE_PRESET_TINY run Diagnostics 3000 "{300,'p',0,0},{400,'t',0,0}" "Trace on" "1000 ms  tick (0)"
CONFIG=-DPE_PRESET_TINY run Settings    100 "{0,0,0,0}" "Preset: TINY" "PE_MAX_SIGNALS: 8" "PE_ENABLE_CHAINS: off" \
                      "PE_ENABLE_SEQUENCES: off" "PE_COMMAND_LINE: 32" "PE_ENABLE_PLC_TIMERS: off" "PE_ENABLE_KEYPADS: on"
CONFIG=-DPE_PRESET_TINY run DHT22       5100 "{0,0,0,0}" "temperature: 23.40" "humidity: 45.00"
CONFIG=-DPE_PRESET_TINY run SHT31       2100 "{0,0,0,0}" "temperature: 25.00" "humidity: 50.00"
CONFIG=-DPE_PRESET_TINY run Sensor      3000 "{0,1,A0,640},{1500,'?',0,0}" "Reading changed to 10" "changed 500 ms ago"
CONFIG=-DPE_PRESET_TINY run UrgentStop 3500 "{100,'g',0,0},{1300,0,2,0},{1400,0,2,1}" \
                      "Urgent signals are turned off" "  move 5" "EMERGENCY STOP"
CONFIG=-DPE_PRESET_TINY run Sequence  100 "{0,0,0,0}" "Sequences are turned off on this board"
CONFIG=-DPE_PRESET_TINY run Commands  100 "{0,0,0,0}" "Commands are turned off on this board"
CONFIG=-DPE_PRESET_TINY run TimerControl 2000 "{100,'+',0,0},{300,'b',0,0}" "Blinking every 500 ms" "beep"
CONFIG=-DPE_PRESET_TINY run Expander  2000 "{100,0,100,0},{200,0,100,1},{600,0,4,0},{1500,0,4,1}" "P0: click" "pin 4: long press"
CONFIG=-DPE_PRESET_TINY run Channels  1100 "{500,0,2,0},{700,'p',0,0}" "Pulse 1 at 500000 us" "Pulse 2 at 700000 us"
CONFIG=-DPE_PRESET_TINY run DisplayLCD 3500 "{0,1,A0,153},{2500,'+',0,0},{2600,1,A0,133}" "Set 23 C  heat" "lines drawn: 5"
CONFIG=-DPE_PRESET_TINY run DisplayOLED 3000 "{0,1,A0,0},{500,1,A0,1000}" "OLED: [1000|redraws"
CONFIG=-DPE_PRESET_TINY run PlcTimers 100 "{0,0,0,0}" "PLC timers are turned off on this board"
CONFIG=-DPE_PRESET_TINY run Keypad    2000 "{100,3,9,5},{200,4,9,5},{300,3,6,3},{400,4,6,3}" "Wrong code."
CONFIG=-DPE_PRESET_TINY run Chains    100 "{0,0,0,0}" "Chains are turned off on this board"
CONFIG=-DPE_PRESET_TINY run Recording 100 "{0,0,0,0}" "Recording is turned off on this board"
exit $failed
