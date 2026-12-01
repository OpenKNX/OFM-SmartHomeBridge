#!/bin/sh
# Builds and runs the host unit tests of the platform-neutral Matter code (src/MatterConvert.h).
# Needs a C++17 compiler. Pattern and harness (mini_test.h) as in OFM-Network/test/native.
set -e
cd "$(dirname "$0")"
CXX="${CXX:-c++}"
OUT="${TMPDIR:-/tmp}/ofm-smarthomebridge-native-tests"
FLAGS="-std=c++17 -Wall -Wextra -Werror -g -fsanitize=address,undefined -fno-omit-frame-pointer -I ../../src"
mkdir -p "$OUT"
fail=0
for t in test_matter_convert; do
    echo "== $t"
    "$CXX" $FLAGS "$t.cpp" -o "$OUT/$t"
    "$OUT/$t" || fail=1
done
exit $fail
