#!/bin/bash
# Line coverage of src/SignalSlot.cpp by the host tests (default settings),
# and every line no test runs. Fails if coverage drops below MIN percent.
# usage: bash test/coverage.sh
MIN=${MIN:-97}
cd "$(dirname "$0")" || exit 1
work=$(mktemp -d)
src="$(cd ../src && pwd)/SignalSlot.cpp"      # full path: gcov reads the source from here
g++ -std=gnu++11 -O0 --coverage -I mock -I ../src -c "$src" -o "$work/SignalSlot.o" || exit 1
g++ -std=gnu++11 -O0 --coverage -I mock -I ../src test_core.cpp test_stress.cpp "$work/SignalSlot.o" -o "$work/test_cov" || exit 1
(cd "$work" && ./test_cov > /dev/null) || { echo "tests failed"; rm -rf "$work"; exit 1; }
summary=$(cd "$work" && gcov -o . "$src" 2>/dev/null | grep -A1 "SignalSlot.cpp'" | tail -1)
pct=$(sed -E 's/Lines executed:([0-9.]+)% of ([0-9]+)/\1/' <<<"$summary")
echo "SignalSlot.cpp: $summary"
echo "Lines no test runs (line: code):"
grep -E '^ +#####:' "$work/SignalSlot.cpp.gcov" | sed -E 's/^ +#####: +([0-9]+):/  \1:/'
rm -rf "$work"
awk -v p="$pct" -v m="$MIN" 'BEGIN { if (p + 0 < m) { printf "coverage %.2f%% is below %d%%\n", p, m; exit 1 } }'
