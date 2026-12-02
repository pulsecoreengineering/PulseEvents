#!/bin/bash
# Runs the host tests once per preset and once with each feature switched off,
# so code that only exists when a feature is compiled out is executed too.
# usage: bash test/matrix.sh        (from anywhere)
cd "$(dirname "$0")" || exit 1
OFF="-DSS_ENABLE_PRIORITIES=0 -DSS_ENABLE_CONSTRAINTS=0 -DSS_ENABLE_DEBOUNCING=0 -DSS_ENABLE_DEPENDENCIES=0
     -DSS_ENABLE_SCHEDULING=0 -DSS_ENABLE_CHAINS=0 -DSS_ENABLE_RECORDING=0 -DSS_ENABLE_PERFORMANCE=0
     -DSS_ENABLE_SLOW_WATCH=0 -DSS_ENABLE_HOOKS=0 -DSS_ENABLE_WATCHDOGS=0 -DSS_ENABLE_INPUTS=0
     -DSS_ENABLE_TRACE=0 -DSS_ENABLE_LAST_FIRED=0 -DSS_ENABLE_URGENT=0 -DSS_ENABLE_SEQUENCES=0
     -DSS_ENABLE_COMMANDS=0 -DSS_ENABLE_PLC_TIMERS=0 -DSS_ENABLE_KEYPADS=0"
configs=(
  ""                                                    # LARGE preset, everything on
  "-DSS_PRESET_TINY"
  "-DSS_PRESET_SMALL"
  "-DSS_ENABLE_PRIORITIES=0"
  "-DSS_ENABLE_CONSTRAINTS=0"
  "-DSS_ENABLE_DEBOUNCING=0"
  "-DSS_ENABLE_DEPENDENCIES=0"
  "-DSS_ENABLE_SCHEDULING=0 -DSS_ENABLE_CHAINS=0"       # chains need the scheduler
  "-DSS_ENABLE_CHAINS=0"
  "-DSS_ENABLE_RECORDING=0"
  "-DSS_ENABLE_PERFORMANCE=0"
  "-DSS_ENABLE_CONSTRAINTS=0 -DSS_ENABLE_PERFORMANCE=0" # no per-signal table at all
  "-DSS_ENABLE_SLOW_WATCH=0"
  "-DSS_ENABLE_HOOKS=0"
  "-DSS_ENABLE_WATCHDOGS=0"
  "-DSS_ENABLE_INPUTS=0"
  "-DSS_ENABLE_TRACE=0"
  "-DSS_ENABLE_LAST_FIRED=0"                            # the throttle keeps its own fire times
  "-DSS_ENABLE_URGENT=0"
  "-DSS_ENABLE_SEQUENCES=0"
  "-DSS_ENABLE_COMMANDS=0"
  "-DSS_ENABLE_PLC_TIMERS=0"
  "-DSS_ENABLE_KEYPADS=0"
  "-DSS_PRESET_TINY -DSS_ENABLE_URGENT=1 -DSS_ENABLE_SEQUENCES=1 -DSS_ENABLE_COMMANDS=1"   # off on TINY by default
  "-DSS_PRESET_TINY -DSS_ENABLE_PLC_TIMERS=1 -DSS_ENABLE_KEYPADS=1"
  "-DSS_ENABLE_WIDE_ARG=1"                              # off by default, so turn it on here
  "-DSS_PRESET_TINY -DSS_ENABLE_WIDE_ARG=1"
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
# (see the settings check at the end of SignalSlotConfig.h), not corrupt memory.
printf '#include <Arduino.h>\n#include "SignalSlot.h"\nuint32_t g_millis, g_micros_step; uint8_t g_pinLevel[64], g_pinMode[64]; uint16_t g_analogLevel[64]; MockSerial Serial;\nint main() { SignalSlot ss; ss.update(); }\n' > mismatch_check.cpp
g++ -std=gnu++11 -I mock -I ../src -c ../src/SignalSlot.cpp -o SignalSlot.o
# positive control: the same program with matching settings must link
if ! g++ -std=gnu++11 -I mock -I ../src mismatch_check.cpp SignalSlot.o -o mismatch_check 2>mismatch_check.log; then
  failed=1; echo "FAIL  a matching build did not link:"; sed 's/^/      /' mismatch_check.log | head -5
fi
if g++ -std=gnu++11 -DSS_MAX_SLOTS=4 -I mock -I ../src mismatch_check.cpp SignalSlot.o -o mismatch_check 2>mismatch_check.log; then
  failed=1; echo "FAIL  mismatched settings linked without an error"
elif grep -q SignalSlot_settings_differ_from_library mismatch_check.log; then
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
printf '#include <Arduino.h>\n#include "SignalSlot.h"\nextern SignalSlot ss;\nint fired = 0;\nstatic void onPing() { fired++; }\nstruct Registrar { Registrar() { ss.connect(0, onPing); } } registrar;\n' > init_a.cpp
printf '#include <Arduino.h>\n#include "SignalSlot.h"\nuint32_t g_millis, g_micros_step; uint8_t g_pinLevel[64], g_pinMode[64]; uint16_t g_analogLevel[64]; MockSerial Serial;\nSignalSlot ss;\nextern int fired;\nint main() { ss.emit(0); ss.update(); return fired == 1 ? 0 : 1; }\n' > init_b.cpp
if g++ -std=gnu++11 -I mock -I ../src init_a.cpp init_b.cpp ../src/SignalSlot.cpp -o init_check && ./init_check; then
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
mkdir -p "$T/libraries/SignalSlot" "$T/include" && cp -r ../src "$T/libraries/SignalSlot/"
printf '#define SS_MAX_SIGNALS 12\n#define SS_ENABLE_CHAINS 0\n' > "$T/libraries/SignalSlotSettings.h"
printf '#define SS_MAX_SIGNALS 13\n#define SS_ENABLE_CHAINS 0\n' > "$T/include/SignalSlotSettings.h"
printf '#include <Arduino.h>\n#include "SignalSlot.h"\nuint32_t g_millis, g_micros_step; uint8_t g_pinLevel[64], g_pinMode[64]; uint16_t g_analogLevel[64]; MockSerial Serial;\nint main() { SignalSlot ss; ss.update(); return (SS_SETTINGS_FILE && SS_MAX_SIGNALS == WANT && !SS_ENABLE_CHAINS) ? 0 : 1; }\n' > settings_check.cpp
if g++ -std=gnu++11 -DWANT=12 -I mock -I "$T/libraries/SignalSlot/src" settings_check.cpp "$T/libraries/SignalSlot/src/SignalSlot.cpp" -o settings_check && ./settings_check; then
  printf 'ok    %-58s %s\n' "(settings file next to the library folder)" "read by both"
else
  failed=1; echo "FAIL  a settings file next to the library folder was not read by both parts"
fi
if g++ -std=gnu++11 -DWANT=13 -I mock -I ../src -I "$T/include" settings_check.cpp ../src/SignalSlot.cpp -o settings_check && ./settings_check; then
  printf 'ok    %-58s %s\n' "(settings file on the include path)" "read by both"
else
  failed=1; echo "FAIL  a settings file on the include path was not read by both parts"
fi
rm -rf "$T" settings_check.cpp settings_check
make -s clean
exit $failed
