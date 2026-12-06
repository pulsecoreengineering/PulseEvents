#!/bin/bash
# Runs the host tests once per preset and once with each feature switched off,
# so code that only exists when a feature is compiled out is executed too.
# usage: bash test/matrix.sh        (from anywhere)
cd "$(dirname "$0")" || exit 1
OFF="-DPE_ENABLE_PRIORITIES=0 -DPE_ENABLE_CONSTRAINTS=0 -DPE_ENABLE_DEBOUNCING=0 -DPE_ENABLE_DEPENDENCIES=0
     -DPE_ENABLE_SCHEDULING=0 -DPE_ENABLE_CHAINS=0 -DPE_ENABLE_RECORDING=0 -DPE_ENABLE_PERFORMANCE=0
     -DPE_ENABLE_SLOW_WATCH=0 -DPE_ENABLE_HOOKS=0 -DPE_ENABLE_WATCHDOGS=0 -DPE_ENABLE_INPUTS=0
     -DPE_ENABLE_TRACE=0 -DPE_ENABLE_LAST_FIRED=0 -DPE_ENABLE_URGENT=0 -DPE_ENABLE_SEQUENCES=0
     -DPE_ENABLE_COMMANDS=0 -DPE_ENABLE_PLC_TIMERS=0 -DPE_ENABLE_KEYPADS=0"
configs=(
  ""                                                    # LARGE preset, everything on
  "-DPE_PRESET_TINY"
  "-DPE_PRESET_SMALL"
  "-DPE_ENABLE_PRIORITIES=0"
  "-DPE_ENABLE_CONSTRAINTS=0"
  "-DPE_ENABLE_DEBOUNCING=0"
  "-DPE_ENABLE_DEPENDENCIES=0"
  "-DPE_ENABLE_SCHEDULING=0 -DPE_ENABLE_CHAINS=0"       # chains need the scheduler
  "-DPE_ENABLE_CHAINS=0"
  "-DPE_ENABLE_RECORDING=0"
  "-DPE_ENABLE_PERFORMANCE=0"
  "-DPE_ENABLE_CONSTRAINTS=0 -DPE_ENABLE_PERFORMANCE=0" # no per-signal table at all
  "-DPE_ENABLE_SLOW_WATCH=0"
  "-DPE_ENABLE_HOOKS=0"
  "-DPE_ENABLE_WATCHDOGS=0"
  "-DPE_ENABLE_INPUTS=0"
  "-DPE_ENABLE_TRACE=0"
  "-DPE_ENABLE_LAST_FIRED=0"                            # the throttle keeps its own fire times
  "-DPE_ENABLE_URGENT=0"
  "-DPE_ENABLE_SEQUENCES=0"
  "-DPE_ENABLE_COMMANDS=0"
  "-DPE_ENABLE_PLC_TIMERS=0"
  "-DPE_ENABLE_KEYPADS=0"
  "-DPE_PRESET_TINY -DPE_ENABLE_URGENT=1 -DPE_ENABLE_SEQUENCES=1 -DPE_ENABLE_COMMANDS=1"   # off on TINY by default
  "-DPE_PRESET_TINY -DPE_ENABLE_PLC_TIMERS=1 -DPE_ENABLE_KEYPADS=1"
  "-DPE_ENABLE_WIDE_ARG=1"                              # off by default, so turn it on here
  "-DPE_PRESET_TINY -DPE_ENABLE_WIDE_ARG=1"
  "$(echo $OFF)"                                        # core only
)
failed=0
for c in "${configs[@]}"; do
  label=${c:-"(default: LARGE, all features)"}
  [ "$c" = "$(echo $OFF)" ] && label="(core only: every feature off)"
  out=$(make -s clean all CONFIG="$c" 2>&1)
  status=$?
  result=$(printf '%s\n' "$out" | grep -E 'checks, ' | tail -1)
  if [ $status -ne 0 ]; then
    failed=1
    printf 'FAIL  %s\n' "$label"
    printf '%s\n' "$out" | grep -E 'FAIL|error|runtime error' | head -20 | sed 's/^/      /'
  else
    printf 'ok    %-58s %s\n' "$label" "$result"
  fi
done
# A sketch compiled with other settings than the library must fail to link
# (see the settings check at the end of PulseEventsConfig.h), not corrupt memory.
printf '#include <Arduino.h>\n#include "PulseEvents.h"\nuint32_t g_millis, g_micros_step; uint8_t g_pinLevel[64], g_pinMode[64]; uint16_t g_analogLevel[64]; MockSerial Serial;\nint main() { PulseEvents events; events.update(); }\n' > mismatch_check.cpp
g++ -std=gnu++11 -I mock -I ../src -c ../src/PulseEvents.cpp -o PulseEvents.o
# positive control: the same program with matching settings must link
if ! g++ -std=gnu++11 -I mock -I ../src mismatch_check.cpp PulseEvents.o -o mismatch_check 2>mismatch_check.log; then
  failed=1; echo "FAIL  a matching build did not link:"; sed 's/^/      /' mismatch_check.log | head -5
fi
if g++ -std=gnu++11 -DPE_MAX_SLOTS=4 -I mock -I ../src mismatch_check.cpp PulseEvents.o -o mismatch_check 2>mismatch_check.log; then
  failed=1; echo "FAIL  mismatched settings linked without an error"
elif grep -q PulseEvents_settings_differ_from_library mismatch_check.log; then
  printf 'ok    %-58s %s\n' "(sketch and library built with different settings)" "link refused"
else
  failed=1; echo "FAIL  mismatched settings failed for another reason:"; sed 's/^/      /' mismatch_check.log | head -5
fi
# The Arduino builder preprocesses sketches with -CC (comments kept inside macro
# expansions) before it compiles them. Headers must survive that pass too.
if g++ -std=gnu++11 -E -CC -I mock -I ../src mismatch_check.cpp -o /dev/null 2>mismatch_check.log; then
  printf 'ok    %-58s %s\n' "(preprocessed with -CC, like the Arduino builder)" "no errors"
else
  failed=1; echo "FAIL  headers break under -CC preprocessing:"; sed 's/^/      /' mismatch_check.log | head -5
fi
rm -f mismatch_check.cpp mismatch_check mismatch_check.log
# A global object in another file may connect to the global bus from its own
# constructor. That file is linked first, so its constructor runs first; the bus
# must not wipe the connection afterwards (it has no run-time constructor).
printf '#include <Arduino.h>\n#include "PulseEvents.h"\nextern PulseEvents events;\nint fired = 0;\nstatic void onPing() { fired++; }\nstruct Registrar { Registrar() { events.connect(0, onPing); } } registrar;\n' > init_a.cpp
printf '#include <Arduino.h>\n#include "PulseEvents.h"\nuint32_t g_millis, g_micros_step; uint8_t g_pinLevel[64], g_pinMode[64]; uint16_t g_analogLevel[64]; MockSerial Serial;\nPulseEvents events;\nextern int fired;\nint main() { events.emit(0); events.update(); return fired == 1 ? 0 : 1; }\n' > init_b.cpp
if g++ -std=gnu++11 -I mock -I ../src init_a.cpp init_b.cpp ../src/PulseEvents.cpp -o init_check && ./init_check; then
  printf 'ok    %-58s %s\n' "(connected from another file's global constructor)" "kept"
else
  failed=1; echo "FAIL  a connection made from another file's global constructor was lost"
fi
rm -f init_a.cpp init_b.cpp init_check
# A settings file must reach the sketch and the library alike: next to the
# library folder (the Arduino libraries folder), or on the include path
# (PlatformIO's include/ with -I include). Both builds link only if both parts
# saw the same settings.
T=$(mktemp -d)
mkdir -p "$T/libraries/PulseEvents" "$T/include" && cp -r ../src "$T/libraries/PulseEvents/"
printf '#define PE_MAX_SIGNALS 12\n#define PE_ENABLE_CHAINS 0\n' > "$T/libraries/PulseEventsSettings.h"
printf '#define PE_MAX_SIGNALS 13\n#define PE_ENABLE_CHAINS 0\n' > "$T/include/PulseEventsSettings.h"
printf '#include <Arduino.h>\n#include "PulseEvents.h"\nuint32_t g_millis, g_micros_step; uint8_t g_pinLevel[64], g_pinMode[64]; uint16_t g_analogLevel[64]; MockSerial Serial;\nint main() { PulseEvents events; events.update(); return (PE_SETTINGS_FILE && PE_MAX_SIGNALS == WANT && !PE_ENABLE_CHAINS) ? 0 : 1; }\n' > settings_check.cpp
if g++ -std=gnu++11 -DWANT=12 -I mock -I "$T/libraries/PulseEvents/src" settings_check.cpp "$T/libraries/PulseEvents/src/PulseEvents.cpp" -o settings_check && ./settings_check; then
  printf 'ok    %-58s %s\n' "(settings file next to the library folder)" "read by both"
else
  failed=1; echo "FAIL  a settings file next to the library folder was not read by both parts"
fi
if g++ -std=gnu++11 -DWANT=13 -I mock -I ../src -I "$T/include" settings_check.cpp ../src/PulseEvents.cpp -o settings_check && ./settings_check; then
  printf 'ok    %-58s %s\n' "(settings file on the include path)" "read by both"
else
  failed=1; echo "FAIL  a settings file on the include path was not read by both parts"
fi
rm -rf "$T" settings_check.cpp settings_check
make -s clean
exit $failed
