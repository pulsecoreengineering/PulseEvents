#!/bin/bash
# usage: measure.sh <mcu> <label> [extra -D flags...]
# prints: RAM (bytes of the PulseEvents object) and flash (.text) for a representative program,
# built with -Os and -flto like the Arduino IDE
MCU=$1; LABEL=$2; shift 2
D=$(dirname "$0")
avr-g++ -mmcu=$MCU -Os -flto -std=gnu++11 -Wall -Wextra -Wconversion -Werror -DARDUINO_ARCH_AVR -ffunction-sections -fdata-sections -fno-exceptions -fno-rtti \
  -I "$D" -I "$D/../../src" "$@" "$D/main.cpp" "$D/../../src/PulseEvents.cpp" -Wl,--gc-sections -o /tmp/ss_$$.elf 2>/tmp/ss_err_$$.txt \
  || { echo "BUILD FAILED ($LABEL)"; head -20 /tmp/ss_err_$$.txt; exit 1; }
HEX=$(avr-nm -S /tmp/ss_$$.elf | awk '$4=="events"{print $2}')
RAM=$((16#$HEX))
FLASH=$(avr-size /tmp/ss_$$.elf | awk 'NR==2{print $1}')
printf "%-34s RAM %4s B   flash %5s B\n" "$LABEL" "$RAM" "$FLASH"
rm -f /tmp/ss_$$.elf /tmp/ss_err_$$.txt
