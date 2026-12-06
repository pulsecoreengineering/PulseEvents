#!/bin/bash
# Every C++ block in the README is a complete sketch that compiles and runs, so
# a reader can paste it into the Arduino IDE as it is. The only exception is a
# block that starts with "// in PulseEventsSettings.h" (settings, not a sketch).
# A sketch that needs a feature the Uno does not have must stop with #error
# under the Uno's settings instead.   usage: bash test/readme.sh
cd "$(dirname "$0")" || exit 1
T=$(mktemp -d)
failed=0
python3 - "$T" <<'PY'
import re, sys
out = sys.argv[1]
blocks = re.findall(r'```cpp\n(.*?)```', open('../README.md').read(), re.S)
n = 0
for b in blocks:
    if b.startswith('// in PulseEventsSettings.h'):
        continue
    n += 1
    open('%s/sketch%02d.ino' % (out, n), 'w').write(b)
open(out + '/count', 'w').write(str(n))
PY
for f in "$T"/sketch*.ino; do
  name="README sketch $(basename "$f" .ino | tr -dc 0-9) ($(grep -m1 '^enum' "$f" | cut -c1-60))"
  if ! grep -q '^#include <PulseEvents.h>' "$f" || ! grep -q 'void setup()' "$f" || ! grep -q 'void loop()' "$f"; then
    failed=1; echo "FAIL  $name is not a complete sketch"; continue
  fi
  for cfg in "" "-DPE_PRESET_TINY"; do
    if g++ -std=gnu++11 -Wall -Wextra -Werror $cfg -I mock -I ../src -DEXAMPLE="\"$f\"" -DRUN_MS=300 \
         "-DSTEPS={0,0,0,0}" example_runner.cpp ../src/PulseEvents.cpp -o "$T/run" 2>"$T/log"; then
      if [ -n "$cfg" ] && grep -q '^#error' "$f"; then
        failed=1; echo "FAIL  $name built with the Uno's settings, but should stop with its #error"
      elif ! "$T/run" >/dev/null; then
        failed=1; echo "FAIL  $name crashed (${cfg:-default settings})"
      fi
    elif [ -n "$cfg" ] && grep -q '^#error' "$f" && grep -q 'PulseEventsSettings.h' "$T/log"; then
      :   # a feature that is off on the Uno: the sketch says how to turn it on
    else
      failed=1; echo "FAIL  $name does not build (${cfg:-default settings}):"; grep -m3 'error' "$T/log" | sed 's/^/      /'
    fi
  done
done
[ $failed = 0 ] && printf 'ok    %s README sketches build and run, with the default and the Uno settings\n' "$(cat "$T/count")"
rm -rf "$T"
exit $failed
