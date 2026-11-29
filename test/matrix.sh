#!/bin/bash
# Runs the host tests once per preset and once with each feature switched off,
# so code that only exists when a feature is compiled out is executed too.
# usage: bash test/matrix.sh        (from anywhere)
cd "$(dirname "$0")" || exit 1
OFF="-DSS_ENABLE_PRIORITIES=0 -DSS_ENABLE_CONSTRAINTS=0 -DSS_ENABLE_DEBOUNCING=0 -DSS_ENABLE_DEPENDENCIES=0
     -DSS_ENABLE_SCHEDULING=0 -DSS_ENABLE_CHAINS=0 -DSS_ENABLE_RECORDING=0 -DSS_ENABLE_PERFORMANCE=0
     -DSS_ENABLE_SLOW_WATCH=0 -DSS_ENABLE_HOOKS=0"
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
make -s clean
exit $failed
